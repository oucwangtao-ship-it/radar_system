#pragma once
#include "virtual_session.h"
#include <protocol/frame.h>
#include <array>
#include <optional>
#include <string>

namespace radar::cfg {
// 只读样例，选择场景不会改变设备或任务状态。
enum class StatusExample { standby, search, track, retracted, fault };

struct RadarSnapshot {
    proto::WorkState work = proto::STATE_STANDBY;
    unsigned rangeMeters = 5000;
    double frequencyGHz = 15.80;
    bool deployed = true;
    std::array<unsigned char, 4> faults{};
};

struct StatusView {
    VirtualSession::State link;
    std::optional<RadarSnapshot> radar;
};

StatusView sampleStatus(VirtualSession::State link, StatusExample example, unsigned report = 0);
std::string describeStatus(const StatusView& view);
}
