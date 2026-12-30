#pragma once
// ---------------------------------------------------------------------------
// 航迹表：按 track_id 聚合 0x3001，负责老化与丢批移除。
// 老化口径与 B 的 sim/live_strike_backend.h 保持一致：3 s 判丢失、10 s 移出。
// ---------------------------------------------------------------------------
#include "protocol/messages.h"

#include <QHash>
#include <QVector>

namespace radar::display {

struct TrackEntry {
    proto::TrackInfo info{};
    qint64           lastMs  = 0;   // 最近一次收到该批号的时刻
    qint64           firstMs = 0;   // 首次发现时刻
    quint32          updates = 0;   // 累计更新次数
};

class TrackStore {
public:
    static constexpr qint64 kAliveMs = 3000;   // 超过则判丢失（点变灰、不再算活跃）
    static constexpr qint64 kKeepMs  = 10000;  // 超过则从表中移除，避免幽灵点

    void update(const proto::TrackPayload& payload, qint64 nowMs);
    int  expire(qint64 nowMs);   // 返回被移除的批数
    void clear() { tracks_.clear(); }

    QVector<TrackEntry> snapshot() const;   // 按批号升序，保证渲染顺序可复现
    int size() const { return tracks_.size(); }

    static bool alive(const TrackEntry& e, qint64 nowMs) { return nowMs - e.lastMs <= kAliveMs; }

private:
    QHash<uint16_t, TrackEntry> tracks_;
};

}  // namespace radar::display
