#include "link_monitor.h"

#include <algorithm>

namespace radar::display {

void LinkMonitor::onPacket(const proto::FrameHead& head, qint64 nowMs) {
    ++received_;
    lastMs_ = nowMs;
    arrivals_.push_back(nowMs);

    // 只保留最近 3 s 的到达时刻，避免长时间运行内存增长
    while (!arrivals_.empty() && nowMs - arrivals_.front() > 3000) {
        arrivals_.pop_front();
    }

    Stream& s = streams_[head.device_id];
    if (!s.started) {
        s.started = true;
        s.first   = head.counter;
        s.last    = head.counter;
        s.count   = 1;
        return;
    }
    s.last = head.counter;
    s.count += 1;
}

LinkStats LinkMonitor::stats(qint64 nowMs) const {
    LinkStats out;
    out.received   = received_;
    out.badPackets = badPackets_;

    if (lastMs_ >= 0) {
        out.ageMs  = static_cast<double>(nowMs - lastMs_);
        out.online = (nowMs - lastMs_) <= kTimeoutMs;
    }

    quint64 expected = 0;
    quint64 got      = 0;
    for (auto it = streams_.cbegin(); it != streams_.cend(); ++it) {
        if (!it->started) continue;
        // counter 是 32 位循环自增，用差值还原期望包数，避免回绕算成负数
        expected += static_cast<quint64>(static_cast<quint32>(it->last - it->first)) + 1u;
        got += it->count;
    }
    if (expected >= 2 && got < expected) {
        out.lossRate = static_cast<double>(expected - got) / static_cast<double>(expected);
    }

    int inWindow = 0;
    for (auto it = arrivals_.rbegin(); it != arrivals_.rend(); ++it) {
        if (nowMs - *it > kRateWindowMs) break;
        ++inWindow;
    }
    out.pps = static_cast<double>(inWindow) * (1000.0 / static_cast<double>(kRateWindowMs));
    return out;
}

void LinkMonitor::reset() {
    streams_.clear();
    arrivals_.clear();
    lastMs_     = -1;
    received_   = 0;
    badPackets_ = 0;
}

}  // namespace radar::display
