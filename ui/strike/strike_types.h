#pragma once

#include <QString>
#include <cstdint>
#include <vector>

namespace radar::ui {

enum TargetTypeCode : uint8_t {
    kTargetUnknown = 0x00,
    kTargetRotor   = 0x01,
    kTargetFixed   = 0x02,
    kTargetHeli    = 0x03,
    kTargetCivil   = 0x04,
    kTargetCar     = 0x05,
};

enum class TargetStrikeState : uint8_t {
    Idle = 0,       // 未分配
    Grouped,        // 已编组待下发
    Dispatched,     // 已下发模拟打击（锁定防重复）
    Lost,           // 航迹老化丢失
};

// 与 docs/strike-ui-spec.md 第 5.1 节保持一致
struct ThreatScoredTarget {
    uint16_t track_id      = 0;
    uint8_t  target_type   = kTargetUnknown;
    float    range_m       = 0.0f;
    float    azimuth_deg   = 0.0f;
    float    speed_mps     = 0.0f;
    float    alt_m         = 0.0f;
    float    heading_deg   = 0.0f;
    double   score_total   = 0.0;   // 0 ~ 100
    double   score_range   = 0.0;   // 满分 35
    double   score_speed   = 0.0;   // 满分 25
    double   score_heading = 0.0;   // 满分 25
    double   score_alt     = 0.0;   // 满分 15
    bool     alive         = true;
};

struct StrikeUnit {
    uint16_t unit_id      = 0;
    QString  name;
    QString  channel_type;
    int      max_capacity = 3;
    bool     available    = true;
};

struct StrikeAssignment {
    uint16_t              unit_id = 0;
    std::vector<uint16_t> track_ids;
};

struct StrikeDispatchResult {
    uint16_t unit_id  = 0;
    uint16_t track_id = 0;
    int8_t   result   = 0;   // 1 成功/执行中，负数失败/拦截
    uint8_t  seq      = 0;
    QString  message;
};

inline QString targetTypeName(uint8_t code) {
    switch (code) {
    case kTargetRotor: return QStringLiteral("旋翼无人机");
    case kTargetFixed: return QStringLiteral("固定翼无人机");
    case kTargetHeli:  return QStringLiteral("直升机");
    case kTargetCivil: return QStringLiteral("民航目标");
    case kTargetCar:   return QStringLiteral("地面车辆");
    default:           return QStringLiteral("未知目标");
    }
}

inline QString threatLevelLabel(double score) {
    if (score >= 75.0) return QStringLiteral("高");
    if (score >= 45.0) return QStringLiteral("中");
    return QStringLiteral("低");
}

// 后端抽象：当前由 MockStrikeBackend 驱动，待 C/D 模块就绪后接入真信号槽
class IStrikeBackend {
public:
    virtual ~IStrikeBackend() = default;

    virtual std::vector<ThreatScoredTarget> loadScenarioTargets() const = 0;
    virtual std::vector<StrikeUnit> loadStrikeUnits() const = 0;

    virtual std::vector<StrikeAssignment> computeGroups(
        const std::vector<ThreatScoredTarget>& sorted,
        const std::vector<StrikeUnit>& units) const = 0;

    virtual std::vector<StrikeDispatchResult> dispatchStrike(
        const StrikeAssignment& assign,
        bool radarOnline,
        const std::vector<ThreatScoredTarget>& latestTargets) = 0;
};

}  // namespace radar::ui
