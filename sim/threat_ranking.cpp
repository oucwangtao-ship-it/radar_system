#include "threat_ranking.h"

#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace radar::sim {

namespace {

// 目标航向与目标->雷达连线的夹角，归一化到 [0, 180] 度。
// 0° = 正对我方逼近，180° = 正背离我方，与 docs/strike-ui-spec.md 草图的“夹角 8°”同义。
double headingApproachAngleDeg(float azimuthDeg, float courseDeg) {
    const double toRadarDeg = std::fmod(static_cast<double>(azimuthDeg) + 180.0, 360.0);
    double diff = std::fmod(static_cast<double>(courseDeg) - toRadarDeg, 360.0);
    if (diff < 0.0) diff += 360.0;
    return diff > 180.0 ? 360.0 - diff : diff;
}

double clamp01(double v) {
    return std::clamp(v, 0.0, 1.0);
}

double round1(double v) {
    return std::round(v * 10.0) / 10.0;
}

}  // namespace

radar::ui::ThreatScoredTarget scoreTrack(const proto::TrackPayload& msg, bool alive) {
    const proto::TrackInfo& t = msg.track;

    radar::ui::ThreatScoredTarget out;
    out.track_id    = t.track_id;
    out.target_type = t.target_type;
    out.range_m     = t.range;
    out.azimuth_deg = t.azimuth;
    out.speed_mps   = t.speed;
    out.alt_m       = t.alt;
    out.heading_deg = t.course;
    out.alive       = alive;

    out.score_range = round1(kThreatMaxRange *
                             clamp01(1.0 - static_cast<double>(t.range) / kThreatRangeRefM));
    out.score_speed = round1(kThreatMaxSpeed *
                             clamp01(static_cast<double>(t.speed) / kThreatSpeedRefMps));
    out.score_heading = round1(kThreatMaxHeading *
                               (1.0 - headingApproachAngleDeg(t.azimuth, t.course) / 180.0));
    out.score_alt = round1(kThreatMaxAlt *
                           clamp01(1.0 - static_cast<double>(t.alt) / kThreatAltRefM));

    // 总分 = 四维分项之和，与 E 的 makeTarget / threatLevelLabel 口径一致
    out.score_total = round1(out.score_range + out.score_speed +
                             out.score_heading + out.score_alt);
    return out;
}

std::vector<radar::ui::ThreatScoredTarget> rankTracks(
    const std::vector<proto::TrackPayload>& tracks,
    const std::vector<uint16_t>& aliveIds) {
    const std::unordered_set<uint16_t> aliveSet(aliveIds.begin(), aliveIds.end());
    std::vector<radar::ui::ThreatScoredTarget> out;
    out.reserve(tracks.size());
    for (const proto::TrackPayload& msg : tracks) {
        out.push_back(scoreTrack(msg, aliveSet.count(msg.track.track_id) != 0));
    }
    std::sort(out.begin(), out.end(),
              [](const radar::ui::ThreatScoredTarget& a,
                 const radar::ui::ThreatScoredTarget& b) {
                  if (a.score_total != b.score_total) return a.score_total > b.score_total;
                  return a.track_id < b.track_id;
              });
    return out;
}

}  // namespace radar::sim
