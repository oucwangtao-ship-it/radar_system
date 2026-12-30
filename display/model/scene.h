#pragma once
// ---------------------------------------------------------------------------
// 一帧画面所需的数据快照：UI 线程每 33 ms 取一次，之后不再碰锁。
// ---------------------------------------------------------------------------
#include "link_monitor.h"
#include "threat_eval.h"
#include "protocol/messages.h"

#include <QVector>

namespace radar::display {

struct SceneTrack {
    proto::TrackInfo info{};
    ThreatView       threat{};
    qint64           lastMs = 0;
    bool             alive  = true;
};

struct Scene {
    QVector<SceneTrack> tracks;          // 按威胁分降序（列表顺序即排序结果）
    proto::StatusPayload status{};
    bool                 statusValid = false;
    qint64               statusMs    = 0;
    LinkStats            link{};
    int                  activeCount = 0;
    int                  totalCount  = 0;
};

}  // namespace radar::display
