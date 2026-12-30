#include "live_strike_backend.h"

#include "protocol/codec.h"
#include "protocol/frame.h"

#include <QDateTime>
#include <QTimer>

namespace radar::sim {

LiveStrikeBackend::LiveStrikeBackend(quint16 listenPort,
                                     const QHostAddress& listenAddr,
                                     QObject* parent)
    : QObject(parent), listenPort_(listenPort), listenAddr_(listenAddr) {}

qint64 LiveStrikeBackend::nowMs() {
    return QDateTime::currentMSecsSinceEpoch();
}

bool LiveStrikeBackend::start(QString* error) {
    if (!socket_.bind(listenAddr_, listenPort_)) {
        if (error != nullptr) *error = socket_.errorString();
        return false;
    }
    listenPort_ = socket_.localPort();
    connect(&socket_, &QUdpSocket::readyRead, this, &LiveStrikeBackend::onReadyRead);

    // 200 ms 统一刷新一次：0x3001 是 10 Hz × 多目标，逐包刷 UI 会抖动
    auto* timer = new QTimer(this);
    timer->setTimerType(Qt::PreciseTimer);
    timer->setInterval(200);
    connect(timer, &QTimer::timeout, this, &LiveStrikeBackend::expireAndEmit);
    timer->start();
    return true;
}

void LiveStrikeBackend::onReadyRead() {
    while (socket_.hasPendingDatagrams()) {
        const qint64 size = socket_.pendingDatagramSize();
        if (size <= 0 || size > static_cast<qint64>(proto::kMaxPacket)) {
            socket_.readDatagram(nullptr, 0);
            continue;
        }
        QByteArray buf(static_cast<int>(size), Qt::Uninitialized);
        socket_.readDatagram(buf.data(), buf.size());
        feedPacket(buf, nowMs());
    }
}

void LiveStrikeBackend::feedPacket(const QByteArray& datagram, qint64 nowMs) {
    feedPacket(reinterpret_cast<const uint8_t*>(datagram.constData()),
               static_cast<std::size_t>(datagram.size()), nowMs);
}

void LiveStrikeBackend::feedPacket(const uint8_t* data, std::size_t len, qint64 atMs) {
    if (data == nullptr) return;
    proto::PacketView view{};
    if (!proto::decode(data, len, view)) return;

    if (view.head.msg_id == proto::MSG_TRACK &&
        view.payload_len == sizeof(proto::TrackPayload)) {
        proto::TrackPayload tp{};
        if (!proto::asPayload(view, tp)) return;
        TrackEntry& entry = tracks_[tp.track.track_id];
        entry.payload = tp;
        entry.lastMs  = atMs;
    } else if (view.head.msg_id == proto::MSG_STATUS &&
               view.payload_len == sizeof(proto::StatusPayload)) {
        lastStatusMs_ = atMs;
    }
    // 纯态势接收，不对命令报文产生应答；命令应答仍由 radar_sim 负责
}

bool LiveStrikeBackend::radarOnline(qint64 atMs) const {
    return lastStatusMs_ >= 0 && (atMs - lastStatusMs_) <= kLinkTimeoutMs;
}

std::vector<radar::ui::ThreatScoredTarget> LiveStrikeBackend::currentTargets(qint64 atMs) const {
    std::vector<proto::TrackPayload> snapshots;
    std::vector<uint16_t> aliveIds;
    snapshots.reserve(tracks_.size());
    aliveIds.reserve(tracks_.size());
    for (const auto& kv : tracks_) {
        const qint64 age = atMs - kv.second.lastMs;
        if (age > kTrackKeepMs) continue;
        snapshots.push_back(kv.second.payload);
        if (age <= kTrackAliveMs) aliveIds.push_back(kv.first);
    }
    return rankTracks(snapshots, aliveIds);
}

void LiveStrikeBackend::expireAndEmit() {
    const qint64 now = nowMs();
    for (auto it = tracks_.begin(); it != tracks_.end();) {
        if (now - it->second.lastMs > kTrackKeepMs) {
            it = tracks_.erase(it);
        } else {
            ++it;
        }
    }
    if (lastStatusMs_ >= 0 && now - lastStatusMs_ > kLinkTimeoutMs * 2) {
        lastStatusMs_ = -1;
    }

    const bool online = radarOnline();
    if (online != lastOnline_) {
        lastOnline_ = online;
        emit radarOnlineChanged(online);
    }
    emit targetsUpdated(currentTargets());
}

std::vector<radar::ui::ThreatScoredTarget> LiveStrikeBackend::loadScenarioTargets() const {
    return currentTargets();
}

std::vector<radar::ui::StrikeUnit> LiveStrikeBackend::loadStrikeUnits() const {
    return mock_.loadStrikeUnits();
}

std::vector<radar::ui::StrikeAssignment> LiveStrikeBackend::computeGroups(
    const std::vector<radar::ui::ThreatScoredTarget>& sorted,
    const std::vector<radar::ui::StrikeUnit>& units) const {
    return mock_.computeGroups(sorted, units);
}

std::vector<radar::ui::StrikeDispatchResult> LiveStrikeBackend::dispatchStrike(
    const radar::ui::StrikeAssignment& assign,
    bool linkOnline,
    const std::vector<radar::ui::ThreatScoredTarget>& latestTargets) {
    // 以真态势的链路状态为准：外部（模拟断链开关）与真实断链任一断开即拦截
    const bool effectiveOnline = linkOnline && radarOnline();
    return mock_.dispatchStrike(assign, effectiveOnline, latestTargets);
}

}  // namespace radar::sim
