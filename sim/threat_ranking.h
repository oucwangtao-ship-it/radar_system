#pragma once
// ---------------------------------------------------------------------------
// 任务 5：威胁排序 V0.1（B 负责，口径对齐 E 的 docs/strike-ui-spec.md 5.1）
// 输入是协议内核的结构体 TrackPayload，不碰 UDP 字节；输出直接填 E 的
// radar::ui::ThreatScoredTarget，编译期锁定四维满分为 35 / 25 / 25 / 15。
// ---------------------------------------------------------------------------
#include "protocol/messages.h"
#include "strike_types.h"

#include <vector>

namespace radar::sim {

// 与 radar::ui::ThreatScoredTarget 的满分口径逐项对应（总分 100）
constexpr double kThreatMaxRange   = 35.0;  // 距离越近分越高
constexpr double kThreatMaxSpeed   = 25.0;  // 速度越快分越高
constexpr double kThreatMaxHeading = 25.0;  // 航向越正对我方逼近分越高
constexpr double kThreatMaxAlt     = 15.0;  // 高度越低分越高

// 归一化基准，均为可解释的工程量：
// 探测上限 15000 m（与 0x3002 的 detect_range_m 一致）、高速上限 60 m/s、低空上限 1000 m
constexpr double kThreatRangeRefM   = 15000.0;
constexpr double kThreatSpeedRefMps = 60.0;
constexpr double kThreatAltRefM     = 1000.0;

// 单条航迹 -> 四维分项 + 总分（0~100，保留一位小数，与 E 的 MockStrikeBackend 一致）
radar::ui::ThreatScoredTarget scoreTrack(const proto::TrackPayload& msg, bool alive = true);

// 多条航迹 -> 按总分降序（同分按 track_id 升序）排列的可解释威胁列表
std::vector<radar::ui::ThreatScoredTarget> rankTracks(
    const std::vector<proto::TrackPayload>& tracks,
    const std::vector<uint16_t>& aliveIds);

}  // namespace radar::sim
