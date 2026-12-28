#pragma once
#include <iosfwd>
#include <string_view>

namespace radar::cfg {
class ConsoleService;
inline constexpr auto simulationUsage =
    "  radar_cfg --simulate success|recover|timeout|reject|disconnect\n";
int runSimulation(std::string_view scenario, std::ostream& output, ConsoleService& session);
}
