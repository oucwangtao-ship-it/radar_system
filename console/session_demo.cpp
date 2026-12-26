#include "session_demo.h"
#include "console_service.h"
#include <ostream>

namespace radar::cfg {
int runSimulation(std::string_view scenario, std::ostream& output, ConsoleService& session) {
    output << "Offline: " << ConsoleService::describeEvent(session.connect()) << '\n';
    const auto events = session.simulate(scenario);
    if (events.empty()) {
        output << simulationUsage;
        return 2;
    }
    for (const auto& event : events)
        output << "Offline: " << ConsoleService::describeEvent(event) << '\n';
    return events.back().kind == VirtualSession::Kind::success ? 0 : 3;
}
}
