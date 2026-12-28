#pragma once
// ---------------------------------------------------------------------------
// 链路监视：断链判定 + 丢包率 + 报文速率。
// 断链阈值 3 s，与 docs/test-cases.md 的 TC-UI-003 和 B 的 kLinkTimeoutMs 一致。
// 丢包用帧头 counter 的连续性估算（counter 是发送方全局自增），按 device_id 分流。
// ---------------------------------------------------------------------------
#include "protocol/frame.h"

#include <QHash>
#include <cstdint>
#include <deque>

namespace radar::display {

struct LinkStats {
    bool    online     = false;
    double  ageMs      = 0.0;   // 距最后一次成功收包
    double  lossRate   = 0.0;   // 0~1
    double  pps        = 0.0;   // 最近 1 s 的包速率
    quint64 received   = 0;
    quint64 badPackets = 0;
};

class LinkMonitor {
public:
    static constexpr qint64 kTimeoutMs   = 3000;
    static constexpr qint64 kRateWindowMs = 1000;

    void onPacket(const proto::FrameHead& head, qint64 nowMs);
    void onBadPacket() { ++badPackets_; }

    LinkStats stats(qint64 nowMs) const;
    void reset();

private:
    struct Stream {
        bool    started = false;
        quint32 first   = 0;
        quint32 last    = 0;
        quint64 count   = 0;
    };

    QHash<uint16_t, Stream> streams_;
    std::deque<qint64>      arrivals_;
    qint64  lastMs_     = -1;
    quint64 received_   = 0;
    quint64 badPackets_ = 0;
};

}  // namespace radar::display
