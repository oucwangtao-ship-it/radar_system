#include "udp_receiver.h"

#include "protocol/codec.h"
#include "protocol/frame.h"
#include "protocol/messages.h"

#include <QDateTime>

#include <algorithm>
#include <vector>

namespace radar::display {

namespace {
qint64 nowMs() {
    return QDateTime::currentMSecsSinceEpoch();
}
}  // namespace

UdpReceiver::UdpReceiver(QObject* parent) : QObject(parent) {}

UdpReceiver::~UdpReceiver() {
    delete socket_;
    socket_ = nullptr;
}

bool UdpReceiver::start(quint16 port, const QHostAddress& addr, QString* error) {
    socket_ = new QUdpSocket(this);
    if (!socket_->bind(addr, port)) {
        if (error != nullptr) {
            *error = socket_->errorString();
        }
        delete socket_;
        socket_ = nullptr;
        return false;
    }
    connect(socket_, &QUdpSocket::readyRead, this, &UdpReceiver::onReadyRead);
    return true;
}

void UdpReceiver::onReadyRead() {
    if (socket_ == nullptr) return;

    while (socket_->hasPendingDatagrams()) {
        const qint64 pending = socket_->pendingDatagramSize();
        if (pending <= 0) {
            break;
        }

        // 超过协议单包上限的脏数据：读掉丢弃，只计数，不分配大缓冲
        if (pending > static_cast<qint64>(proto::kMaxPacket)) {
            QByteArray junk;
            junk.resize(static_cast<int>(pending));
            socket_->readDatagram(junk.data(), junk.size(), nullptr, nullptr);
            QMutexLocker lock(&mutex_);
            link_.onBadPacket();
            continue;
        }

        QByteArray buf;
        buf.resize(static_cast<int>(pending));
        const qint64 n = socket_->readDatagram(buf.data(), buf.size(), nullptr, nullptr);
        if (n <= 0) {
            continue;
        }

        proto::PacketView view{};
        if (!proto::decode(reinterpret_cast<const uint8_t*>(buf.constData()),
                           static_cast<std::size_t>(n), view)) {
            QMutexLocker lock(&mutex_);
            link_.onBadPacket();
            continue;
        }

        const qint64 t = nowMs();
        QMutexLocker lock(&mutex_);
        link_.onPacket(view.head, t);

        if (view.head.msg_id == proto::MSG_TRACK) {
            proto::TrackPayload track{};
            if (proto::asPayload<proto::TrackPayload>(view, track)) {
                store_.update(track, t);
            } else {
                link_.onBadPacket();
            }
        } else if (view.head.msg_id == proto::MSG_STATUS) {
            proto::StatusPayload st{};
            if (proto::asPayload<proto::StatusPayload>(view, st)) {
                status_      = st;
                statusMs_    = t;
                statusValid_ = true;
            } else {
                link_.onBadPacket();
            }
        }

        if (t - lastExpireMs_ > 500) {
            lastExpireMs_ = t;
            store_.expire(t);
        }
    }
}

Scene UdpReceiver::snapshot(qint64 now) const {
    Scene scene;
    {
        QMutexLocker lock(&mutex_);

        const QVector<TrackEntry> entries = store_.snapshot();
        scene.tracks.reserve(entries.size());
        for (const TrackEntry& e : entries) {
            SceneTrack st;
            st.info   = e.info;
            st.threat = evaluate(e.info);
            st.lastMs = e.lastMs;
            st.alive  = TrackStore::alive(e, now);
            if (st.alive) {
                ++scene.activeCount;
            }
            scene.tracks.push_back(st);
        }
        scene.totalCount  = scene.tracks.size();
        scene.status      = status_;
        scene.statusValid = statusValid_;
        scene.statusMs    = statusMs_;
        scene.link        = link_.stats(now);
    }

    // 威胁分降序、同分按批号升序：列表顺序就是排序结果，前端不再重排
    std::sort(scene.tracks.begin(), scene.tracks.end(),
              [](const SceneTrack& a, const SceneTrack& b) {
                  if (a.alive != b.alive) return a.alive;
                  if (a.threat.total != b.threat.total) return a.threat.total > b.threat.total;
                  return a.info.track_id < b.info.track_id;
              });
    return scene;
}

}  // namespace radar::display
