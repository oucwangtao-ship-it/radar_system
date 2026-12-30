#pragma once

#include "strike_types.h"

namespace radar::ui {

class MockStrikeBackend : public IStrikeBackend {
public:
    std::vector<ThreatScoredTarget> loadScenarioTargets() const override;
    std::vector<StrikeUnit> loadStrikeUnits() const override;

    // 按威胁总分降序进行容量约束贪心均衡分配
    std::vector<StrikeAssignment> computeGroups(
        const std::vector<ThreatScoredTarget>& sorted,
        const std::vector<StrikeUnit>& units) const override;

    // 下发前二次校验链路与目标存活状态，返回逐批号模拟回执
    std::vector<StrikeDispatchResult> dispatchStrike(
        const StrikeAssignment& assign,
        bool radarOnline,
        const std::vector<ThreatScoredTarget>& latestTargets) override;

    uint8_t nextSeq() const { return next_seq_; }

private:
    uint8_t next_seq_ = 1;
};

}  // namespace radar::ui
