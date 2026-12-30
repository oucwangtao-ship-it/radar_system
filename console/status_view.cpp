#include "status_view.h"
#include <iomanip>
#include <sstream>

namespace radar::cfg {
StatusView sampleStatus(VirtualSession::State link, StatusExample example, unsigned report) {
    // 无连接时不回显上一次的工作状态。
    if (link == VirtualSession::State::disconnected) return {link, std::nullopt};
    RadarSnapshot data;
    switch (example) {
    case StatusExample::standby: break;
    case StatusExample::search: data.work = proto::STATE_SEARCH; break;
    case StatusExample::track: data.work = proto::STATE_TRACK; break;
    case StatusExample::retracted: data.deployed = false; break;
    case StatusExample::fault: data.faults[0] = 1; break;
    }
    // 轮播虚构的只读样例，暂停期间沿用上一次读数。
    if (example == StatusExample::search || example == StatusExample::track) {
        constexpr std::array<unsigned, 6> ranges{5000, 5050, 5100, 5050, 5000, 4950};
        data.rangeMeters = ranges[report % ranges.size()];
    }
    return {link, data};
}

std::string describeStatus(const StatusView& view) {
    if (!view.radar) return "sample link=disconnected data=unavailable";
    const auto& data = *view.radar;
    const char* work = "unknown";
    switch (data.work) {
    case proto::STATE_STANDBY: work = "standby"; break;
    case proto::STATE_SEARCH: work = "search"; break;
    case proto::STATE_TRACK: work = "track"; break;
    case proto::STATE_INIT: work = "init"; break;
    case proto::STATE_CALIB: work = "calibration"; break;
    }
    std::ostringstream out;
    out << "sample link=" << (view.link == VirtualSession::State::waiting ? "waiting" : "ready")
        << " work=" << work << " range_m=" << data.rangeMeters
        << " frequency_GHz=" << std::fixed << std::setprecision(2) << data.frequencyGHz
        << " deployed=" << data.deployed << " faults=";
    for (auto value : data.faults)
        out << std::hex << std::setw(2) << std::setfill('0') << static_cast<unsigned>(value);
    return out.str();
}
}
