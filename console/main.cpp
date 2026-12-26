#include "console_service.h"
#include "session_demo.h"
#ifdef RADAR_CFG_GUI
#include "config_window.h"
#endif
#include <charconv>
#include <iostream>

namespace {
using namespace radar::cfg;
constexpr auto usage =
    "Offline usage:\n"
    "  radar_cfg START_DEG END_DEG [--fail|--save]\n"
    "  radar_cfg --frequency (read-only notice)\n"
    "  radar_cfg --query position|network|zone [--preview VALUES...]\n"
    "  radar_cfg --status [standby|search|track|retracted|fault|offline]\n"
    "  radar_cfg --load\n"
    "  radar_cfg --position LON LAT ALT_M [--save]\n"
    "  radar_cfg --network IP MASK GATEWAY PORT [--save]\n"
    "  radar_cfg (--position|--network) --load\n"
    "  radar_cfg (--position|--network) --reset [--save]\n";

constexpr auto historyUsage =
    "  radar_cfg --history [--group zone|position|network|session|app|status|query|frequency] [--level INFO|WARN|ERROR|UNKNOWN] [--contains TEXT] [--limit 1..1000]\n";

int showHistory(int argc, char** argv) {
    HistoryQuery query;
    bool hasLimit = false;
    for (int i = 2; i < argc; i += 2) {
        if (i + 1 >= argc || !*argv[i + 1]) return 2;
        const std::string_view key = argv[i];
        const std::string_view value = argv[i + 1];
        if (key == "--group" && query.group.empty()) query.group = value;
        else if (key == "--level" && query.level.empty()) query.level = value;
        else if (key == "--contains" && query.contains.empty()) query.contains = value;
        else if (key == "--limit" && !hasLimit) {
            const auto end = value.data() + value.size();
            const auto n = std::from_chars(value.data(), end, query.limit);
            if (n.ec != std::errc{} || n.ptr != end) return 2;
            hasLimit = true;
        } else return 2;
    }
    const auto result = ConsoleService::history(query);
    if (result.status == HistoryResult::Status::invalidQuery) return 2;
    if (result.status == HistoryResult::Status::readError) {
        std::cerr << "Cannot read radar_cfg.log\n";
        return 4;
    }
    for (const auto& entry : result.entries)
        std::cout << entry.timestamp << ' ' << entry.level << ' ' << entry.group << ' ' << entry.message << '\n';
    if (result.entries.empty()) std::cout << "No matching records\n";
    if (result.skipped) std::cerr << "Skipped malformed lines: " << result.skipped << '\n';
    return 0;
}


// 命令行只拆分参数，校验、持久化与日志由服务层处理。
template<class Spec>
Feedback settings(ConsoleService& service, int count, char** args, std::string_view group,
                  Feedback (ConsoleService::*set)(const typename Spec::Fields&, bool),
                  Feedback (ConsoleService::*load)()) {
    const bool save = count > 0 && std::string_view(args[count - 1]) == "--save";
    if (save) --count;
    if (count == 1 && std::string_view(args[0]) == "--load" && !save)
        return (service.*load)();
    if (count == 1 && std::string_view(args[0]) == "--reset")
        return (service.*set)(Spec::defaults(), save);
    typename Spec::Fields input;
    if (count != static_cast<int>(input.size())) return service.invalidArguments(group);
    for (int i = 0; i < count; ++i) input[i] = args[i];
    return (service.*set)(input, save);
}

Feedback queryParameters(ConsoleService& service, int argc, char** argv) {
    if (argc < 3) return service.invalidArguments("query");
    const std::string_view name = argv[2];
    const bool preview = argc > 3;
    if (preview && std::string_view(argv[3]) != "--preview")
        return service.invalidArguments("query");
    ParameterGroup group;
    Feedback input{0, ""};
    if (name == "position" && (!preview || argc == 7)) {
        group = ParameterGroup::position;
        if (preview) input = service.setPosition({argv[4], argv[5], argv[6]});
    } else if (name == "network" && (!preview || argc == 8)) {
        group = ParameterGroup::network;
        if (preview) input = service.setNetwork({argv[4], argv[5], argv[6], argv[7]});
    } else if (name == "zone" && (!preview || argc == 6)) {
        group = ParameterGroup::zone;
        if (preview) input = service.setZone(argv[4], argv[5]);
    } else return service.invalidArguments("query");
    if (input.code != 0) return input;
    auto result = service.query(group);
    for (const auto& field : result.fields) result.summary += "\n  " + describeComparison(field);
    return {result.code, result.summary};
}

Feedback configure(ConsoleService& service, int argc, char** argv) {
    const std::string_view option = argv[1];
    if (option == "--frequency")
        return argc == 2 ? service.frequencyNotice() : service.invalidArguments("frequency");
    if (option == "--query") return queryParameters(service, argc, argv);
    if (option == "--status") {
        if (argc > 3) return service.invalidArguments("status");
        const std::string_view name = argc == 3 ? argv[2] : "standby";
        StatusExample example = StatusExample::standby;
        if (name == "search") example = StatusExample::search;
        else if (name == "track") example = StatusExample::track;
        else if (name == "retracted") example = StatusExample::retracted;
        else if (name == "fault") example = StatusExample::fault;
        else if (name != "standby" && name != "offline") return service.invalidArguments("status");
        if (name != "offline") service.connect();
        return service.showStatus(example);
    }
    if (option == "--position")
        return settings<PositionSpec>(service, argc - 2, argv + 2, "position",
            &ConsoleService::setPosition, &ConsoleService::loadPosition);
    if (option == "--network")
        return settings<NetworkSpec>(service, argc - 2, argv + 2, "network",
            &ConsoleService::setNetwork, &ConsoleService::loadNetwork);
    if (option == "--load" && argc == 2) return service.loadZone();
    if (option.substr(0, 2) == "--") return service.invalidArguments("app");
    const bool save = argc == 4 && std::string_view(argv[3]) == "--save";
    const bool fail = argc == 4 && std::string_view(argv[3]) == "--fail";
    if (!save && !fail && argc != 3) return service.invalidArguments("zone");
    return service.setZone(argv[1], argv[2], save, fail);
}
}

int main(int argc, char** argv) {
    const std::string_view option = argc > 1 ? argv[1] : "";
#ifdef RADAR_CFG_GUI
    if (argc == 1 || (argc == 2 && option == "--gui")) return runWindow(argc, argv);
    if (option == "--help") std::cout << "  radar_cfg [--gui]  Open offline window\n";
#endif
    if (argc == 1 || option == "--help") {
        std::cout << usage << simulationUsage << historyUsage;
        return argc == 1 ? 2 : 0;
    }
    if (option == "--history") {
        const auto code = showHistory(argc, argv);
        if (code == 2) std::cerr << historyUsage;
        return code;
    }

    const bool demo = option == "--simulate";
    ConsoleService service(demo && argc == 3 ? argv[2] : "manual");
    if (!service.logOk()) {
        std::cerr << "Cannot open radar_cfg.log in current directory\n";
        return 4;
    }
    // 历史查询和帮助不生成启停日志。
    service.started();
    int code;
    if (demo) {
        code = runSimulation(argc == 3 ? argv[2] : "", std::cout, service);
    } else {
        const auto result = configure(service, argc, argv);
        if (result.message == "invalid arguments") std::cout << usage << simulationUsage << historyUsage;
        else std::cout << "Offline: " << result.message << '\n';
        code = result.code;
    }
    service.stopped(code);
    if (!service.logOk()) {
        std::cerr << "Log write failed\n";
        return 4;
    }
    return code;
}
