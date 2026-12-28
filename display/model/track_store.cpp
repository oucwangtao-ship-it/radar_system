#include "track_store.h"

#include <algorithm>

namespace radar::display {

void TrackStore::update(const proto::TrackPayload& payload, qint64 nowMs) {
    const uint16_t id = payload.track.track_id;
    auto it = tracks_.find(id);
    if (it == tracks_.end()) {
        TrackEntry e;
        e.info    = payload.track;
        e.lastMs  = nowMs;
        e.firstMs = nowMs;
        e.updates = 1;
        tracks_.insert(id, e);
        return;
    }
    // 只在字段层面刷新，避免把 firstMs / updates 一起覆盖掉
    it->info    = payload.track;
    it->lastMs  = nowMs;
    it->updates = it->updates + 1;
}

int TrackStore::expire(qint64 nowMs) {
    int removed = 0;
    for (auto it = tracks_.begin(); it != tracks_.end();) {
        if (nowMs - it->lastMs > kKeepMs) {
            it = tracks_.erase(it);
            ++removed;
        } else {
            ++it;
        }
    }
    return removed;
}

QVector<TrackEntry> TrackStore::snapshot() const {
    QVector<TrackEntry> out;
    out.reserve(tracks_.size());
    for (auto it = tracks_.cbegin(); it != tracks_.cend(); ++it) {
        out.push_back(it.value());
    }
    std::sort(out.begin(), out.end(), [](const TrackEntry& a, const TrackEntry& b) {
        return a.info.track_id < b.info.track_id;
    });
    return out;
}

}  // namespace radar::display
