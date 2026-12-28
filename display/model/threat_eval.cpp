#include "threat_eval.h"

#include "threat_ranking.h"

namespace radar::display {

ThreatView evaluate(const proto::TrackInfo& info) {
    proto::TrackPayload payload{};
    payload.track = info;

    const radar::ui::ThreatScoredTarget s = radar::sim::scoreTrack(payload, true);

    ThreatView v;
    v.total   = s.score_total;
    v.range   = s.score_range;
    v.speed   = s.score_speed;
    v.heading = s.score_heading;
    v.alt     = s.score_alt;
    if (s.score_total >= 75.0) {
        v.level = 2;
    } else if (s.score_total >= 45.0) {
        v.level = 1;
    } else {
        v.level = 0;
    }
    return v;
}

}  // namespace radar::display
