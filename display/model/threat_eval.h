#pragma once
// ---------------------------------------------------------------------------
// 威胁评分适配层：display 只认这个封装，不直接散落调用 sim 的排序实现，
// 万一 B 改口径只需改 threat_eval.cpp 一处（对应分工表"任务 5 归 B"）。
// ---------------------------------------------------------------------------
#include "protocol/messages.h"

namespace radar::display {

struct ThreatView {
    double total   = 0.0;
    double range   = 0.0;   // 满分 35
    double speed   = 0.0;   // 满分 25
    double heading = 0.0;   // 满分 25
    double alt     = 0.0;   // 满分 15
    int    level   = 0;     // 0 低 / 1 中 / 2 高，阈值与威胁度标签一致（75 / 45）
};

ThreatView evaluate(const proto::TrackInfo& info);

}  // namespace radar::display
