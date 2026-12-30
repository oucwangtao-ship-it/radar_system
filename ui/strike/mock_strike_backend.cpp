#include "mock_strike_backend.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace radar::ui {

namespace {

ThreatScoredTarget makeTarget(uint16_t id, uint8_t type, float rangeM, float azDeg,
                              float speedMps, float altM, float headingDeg,
                              double sRange, double sSpeed, double sHeading, double sAlt) {
    ThreatScoredTarget t;
    t.track_id      = id;
    t.target_type   = type;
    t.range_m       = rangeM;
    t.azimuth_deg   = azDeg;
    t.speed_mps     = speedMps;
    t.alt_m         = altM;
    t.heading_deg   = headingDeg;
    t.score_range   = sRange;
    t.score_speed   = sSpeed;
    t.score_heading = sHeading;
    t.score_alt     = sAlt;
    t.score_total   = std::round((sRange + sSpeed + sHeading + sAlt) * 10.0) / 10.0;
    t.alive         = true;
    return t;
}

}  // namespace

std::vector<ThreatScoredTarget> MockStrikeBackend::loadScenarioTargets() const {
    std::vector<ThreatScoredTarget> list = {
        makeTarget(1001, kTargetRotor,   1180.0f,  38.5f, 27.4f, 115.0f, 214.0f, 34.0, 22.0, 23.5, 13.0),
        makeTarget(1004, kTargetFixed,   1640.0f, 112.0f, 36.8f, 180.0f, 290.0f, 30.5, 24.5, 21.0, 11.5),
        makeTarget(1008, kTargetRotor,   2050.0f, 316.2f, 24.0f,  95.0f, 132.0f, 27.5, 19.0, 20.5, 14.0),
        makeTarget(1007, kTargetRotor,   2890.0f,  74.4f, 19.5f, 230.0f, 250.0f, 22.0, 16.0, 16.5,  9.5),
        makeTarget(1011, kTargetFixed,   3420.0f, 198.6f, 29.2f, 310.0f,  25.0f, 19.0, 20.5, 14.0,  7.5),
        makeTarget(1003, kTargetHeli,    4680.0f, 265.0f, 41.0f, 460.0f,  88.0f, 14.5, 18.0, 12.0,  5.5),
        makeTarget(1002, kTargetUnknown, 5820.0f, 152.3f, 14.2f, 390.0f, 175.0f, 10.5, 10.0,  8.5,  6.0),
        makeTarget(1015, kTargetCivil,   8950.0f,  15.8f, 68.0f, 920.0f,  92.0f,  5.0,  6.0,  3.5,  2.5),
    };

    std::sort(list.begin(), list.end(),
              [](const ThreatScoredTarget& a, const ThreatScoredTarget& b) {
                  if (a.score_total != b.score_total) return a.score_total > b.score_total;
                  return a.track_id < b.track_id;
              });
    return list;
}

std::vector<StrikeUnit> MockStrikeBackend::loadStrikeUnits() const {
    return {
        {1, QStringLiteral("打击单元 A"), QStringLiteral("定向射频干扰"), 3, true},
        {2, QStringLiteral("打击单元 B"), QStringLiteral("光电激光拦截"), 3, true},
        {3, QStringLiteral("打击单元 C"), QStringLiteral("备用网捕通道"), 2, true},
    };
}

std::vector<StrikeAssignment> MockStrikeBackend::computeGroups(
    const std::vector<ThreatScoredTarget>& sorted,
    const std::vector<StrikeUnit>& units) const {
    std::vector<StrikeAssignment> result;
    std::vector<int> caps;
    std::vector<bool> avail;

    for (const auto& u : units) {
        StrikeAssignment a;
        a.unit_id = u.unit_id;
        result.push_back(a);
        caps.push_back(u.max_capacity);
        avail.push_back(u.available);
    }

    // 过滤出存活目标并按威胁分降序确保确定性
    std::vector<ThreatScoredTarget> active;
    active.reserve(sorted.size());
    for (const auto& t : sorted) {
        if (t.alive) active.push_back(t);
    }
    std::sort(active.begin(), active.end(),
              [](const ThreatScoredTarget& a, const ThreatScoredTarget& b) {
                  if (a.score_total != b.score_total) return a.score_total > b.score_total;
                  return a.track_id < b.track_id;
              });

    // 贪心均衡：每条高威胁目标分配给当前负载最轻且未满额的可用单元
    for (const auto& t : active) {
        int bestIdx = -1;
        for (std::size_t i = 0; i < result.size(); ++i) {
            if (!avail[i]) continue;
            const int used = static_cast<int>(result[i].track_ids.size());
            if (used >= caps[i]) continue;
            if (bestIdx < 0 ||
                used < static_cast<int>(result[static_cast<std::size_t>(bestIdx)].track_ids.size())) {
                bestIdx = static_cast<int>(i);
            }
        }
        if (bestIdx >= 0) {
            result[static_cast<std::size_t>(bestIdx)].track_ids.push_back(t.track_id);
        }
    }

    return result;
}

std::vector<StrikeDispatchResult> MockStrikeBackend::dispatchStrike(
    const StrikeAssignment& assign,
    bool radarOnline,
    const std::vector<ThreatScoredTarget>& latestTargets) {
    std::vector<StrikeDispatchResult> results;
    results.reserve(assign.track_ids.size());

    std::unordered_map<uint16_t, bool> aliveMap;
    for (const auto& t : latestTargets) {
        aliveMap[t.track_id] = t.alive;
    }

    const uint8_t seq = next_seq_++;
    if (next_seq_ == 0) next_seq_ = 1;

    for (uint16_t id : assign.track_ids) {
        StrikeDispatchResult r;
        r.unit_id  = assign.unit_id;
        r.track_id = id;
        r.seq      = seq;

        if (!radarOnline) {
            r.result  = -2;
            r.message = QStringLiteral("雷达链路断开，拦截下发");
        } else {
            auto it = aliveMap.find(id);
            if (it == aliveMap.end() || !it->second) {
                r.result  = -1;
                r.message = QStringLiteral("目标 #%1 已丢失，拦截下发").arg(id);
            } else {
                r.result  = 1;
                r.message = QStringLiteral("模拟打击指令已受理（执行中）");
            }
        }
        results.push_back(r);
    }

    return results;
}

}  // namespace radar::ui
