// ---------------------------------------------------------------------------
// 航迹表单测：批号聚合、老化判活、超期移除（TC-UI-002 的纯逻辑依据）
// 口径与 B 的 LiveStrikeBackend 一致：3 s 判丢失、10 s 移出。
// ---------------------------------------------------------------------------
#include "model/track_store.h"

#include <cstdio>

using radar::display::TrackEntry;
using radar::display::TrackStore;
using radar::proto::TrackPayload;

namespace {

int g_pass = 0;
int g_fail = 0;

void check(bool ok, const char* name) {
    if (ok) {
        ++g_pass;
    } else {
        ++g_fail;
        std::printf("  [FAIL] %s\n", name);
    }
}

TrackPayload makeTrack(uint16_t id, float rangeM) {
    TrackPayload p{};
    p.ins_valid        = 1;
    p.track.track_id   = id;
    p.track.range      = rangeM;
    p.track.azimuth    = 45.0f;
    p.track.speed      = 30.0f;
    p.track.alt        = 200.0f;
    p.track.target_type = 1;
    return p;
}

const TrackEntry* find(const QVector<TrackEntry>& list, uint16_t id) {
    for (const TrackEntry& e : list) {
        if (e.info.track_id == id) return &e;
    }
    return nullptr;
}

}  // namespace

int main() {
    const qint64 t0 = 100000;

    TrackStore store;
    for (uint16_t id = 1; id <= 10; ++id) {
        store.update(makeTrack(id, 1000.0f * id), t0);
    }
    check(store.size() == 10, "10 批目标全部入表");

    // 同一批号重复上报只更新、不新增
    store.update(makeTrack(1, 2500.0f), t0 + 500);
    {
        const QVector<TrackEntry> snap = store.snapshot();
        check(snap.size() == 10, "重复批号不新增记录");
        const TrackEntry* e = find(snap, 1);
        check(e != nullptr && e->updates == 2, "同批号更新次数累加");
        check(e != nullptr && e->info.range > 2499.0f && e->info.range < 2501.0f,
              "同批号量测被最新值覆盖");
    }

    // 快照按批号升序，保证渲染顺序可复现
    {
        const QVector<TrackEntry> snap = store.snapshot();
        bool ordered = true;
        for (int i = 1; i < snap.size(); ++i) {
            if (snap.at(i - 1).info.track_id > snap.at(i).info.track_id) ordered = false;
        }
        check(ordered, "快照按批号升序");
    }

    // 3 s 判活：批号 1 刚更新，批号 2 已 3.5 s 未更新
    {
        const QVector<TrackEntry> snap = store.snapshot();
        const TrackEntry* fresh = find(snap, 1);
        const TrackEntry* stale = find(snap, 2);
        check(fresh != nullptr && TrackStore::alive(*fresh, t0 + 500 + 1000),
              "1 s 内更新的批号判为存活");
        check(stale != nullptr && !TrackStore::alive(*stale, t0 + 3500),
              "3 s 未更新的批号判为丢失");
    }

    // 10 s 之内即使丢失也保留在表里（画灰点），避免目标一闪就消失
    {
        const int removed = store.expire(t0 + 9000);
        check(removed == 0, "10 s 内不移除任何批号");
        check(store.size() == 10, "丢失批仍在表中");
    }

    // 超过 10 s 未更新 -> 移出，杜绝幽灵点（批号 1 在 t0+500 更新过，此时仅 9.5 s，仍保留）
    {
        const int removed = store.expire(t0 + 10001);
        check(removed == 9, "超期批号被批量移除");
        check(store.size() == 1, "仅保留仍在更新的批号 1");
        const QVector<TrackEntry> snap = store.snapshot();
        check(!snap.isEmpty() && snap.first().info.track_id == 1, "留下的正是批号 1");
    }

    // 清空
    store.clear();
    check(store.size() == 0, "clear 后表为空");

    std::printf("航迹表单测：通过 %d 项，失败 %d 项\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
