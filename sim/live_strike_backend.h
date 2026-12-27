#pragma once
// ---------------------------------------------------------------------------
// 真态势适配器（B 实现 E 的 IStrikeBackend 契约）
// 收 radar_sim 主动上报的 0x3001（142 B）与 0x3002（200 B），按 track_id 聚合、
// 老化并用威胁排序 V0.1 输出 radar::ui::ThreatScoredTarget；分组与下发口径
// 直接委托 E 的 MockStrikeBackend，保证与 ui/strike 的 23 项逻辑单测一致。
// ---------------------------------------------------------------------------
#include "mock_strike_backend.h"
#include "strike_types.h"
#include "threat_ranking.h"

#include <QByteArray>
#include <QHostAddress>
#include <QObject>
#include <QUdpSocket>

#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace radar::sim {

class LiveStrikeBackend : public QObject, public radar::ui::IStrikeBackend {
    Q_OBJECT

public:
    // 与 docs/strike-ui-spec.md 第 4 节一致的 3 秒口径
    static constexpr qint64 kLinkTimeoutMs = 3000;
    static constexpr qint64 kTrackAliveMs  = 3000;   // 超过则 alive=false（目标丢失）
    static constexpr qint64 kTrackKeepMs   = 10000;  // 超过则从航迹表移除

    explicit LiveStrikeBackend(quint16 listenPort = 0x1889,
                               const QHostAddress& listenAddr = QHostAddress::LocalHost,
                               QObject* parent = nullptr);

    bool start(QString* error = nullptr);
    quint16 listenPort() const { return listenPort_; }

    // 喂入一帧原始 UDP 报文，nowMs 可注入以便确定性单测；只走 protocol 解码
    void feedPacket(const uint8_t* data, std::size_t len, qint64 nowMs);
    void feedPacket(const QByteArray& datagram, qint64 nowMs);

    bool radarOnline() const { return radarOnline(nowMs()); }
    bool radarOnline(qint64 atMs) const;
    std::vector<radar::ui::ThreatScoredTarget> currentTargets() const { return currentTargets(nowMs()); }
    std::vector<radar::ui::ThreatScoredTarget> currentTargets(qint64 atMs) const;

    // IStrikeBackend
    std::vector<radar::ui::ThreatScoredTarget> loadScenarioTargets() const override;
    std::vector<radar::ui::StrikeUnit> loadStrikeUnits() const override;
    std::vector<radar::ui::StrikeAssignment> computeGroups(
        const std::vector<radar::ui::ThreatScoredTarget>& sorted,
        const std::vector<radar::ui::StrikeUnit>& units) const override;
    std::vector<radar::ui::StrikeDispatchResult> dispatchStrike(
        const radar::ui::StrikeAssignment& assign,
        bool radarOnline,
        const std::vector<radar::ui::ThreatScoredTarget>& latestTargets) override;

signals:
    void targetsUpdated(const std::vector<radar::ui::ThreatScoredTarget>& targets);
    void radarOnlineChanged(bool online);

private slots:
    void onReadyRead();
    void expireAndEmit();

private:
    struct TrackEntry {
        proto::TrackPayload payload{};
        qint64              lastMs = -1;
    };

    static qint64 nowMs();

    quint16            listenPort_;
    QHostAddress       listenAddr_;
    QUdpSocket         socket_;
    radar::ui::MockStrikeBackend mock_;
    std::unordered_map<uint16_t, TrackEntry> tracks_;
    qint64             lastStatusMs_ = -1;
    bool               lastOnline_   = false;
};

}  // namespace radar::sim
