#include "console_service.h"
#include <sstream>
#include <utility>

namespace radar::cfg {
namespace {
// 将校验结果转换为提示，便于定位具体的错误字段。
Feedback describe(ConfigError error) {
    switch (error) {
    case ConfigError::longitude: return {2, "invalid longitude (-180..180 degrees)", 0};
    case ConfigError::latitude: return {2, "invalid latitude (-90..90 degrees)", 1};
    case ConfigError::altitude: return {2, "invalid altitude (finite float in meters)", 2};
    case ConfigError::address: return {2, "invalid IPv4 host address", 0};
    case ConfigError::mask: return {2, "invalid subnet mask (expected contiguous bits)", 1};
    case ConfigError::gateway: return {2, "invalid gateway (use another host in this subnet or 0.0.0.0)", 2};
    case ConfigError::port: return {2, "invalid port (1..65535)", 3};
    case ConfigError::io: return {5, "configuration I/O error (check the working directory, file and permissions)"};
    case ConfigError::corrupt: return {5, "invalid configuration file (check version and fields)"};
    case ConfigError::none: break;
    }
    return {0, ""};
}

std::string summary(const PositionConfig::Fields& f) {
    return "longitude=" + f[0] + " latitude=" + f[1] + " altitude_m=" + f[2];
}

std::string summary(const NetworkConfig::Fields& f) {
    return "ip=" + f[0] + " mask=" + f[1] + " gateway=" + f[2] + " port=" + f[3]
        + " (simulation only; device IP changes require a power cycle) 需下电重启生效";
}


template<class Config>
Feedback update(Config& current, const typename Config::Fields* input, bool save) {
    // 校验和写盘均成功后才替换当前配置。
    auto candidate = current;
    auto error = input ? candidate.apply(*input) : candidate.load();
    if (save && error == ConfigError::none) error = candidate.save();
    const std::string action = !input ? "load: " : save ? "save: " : "preview: ";
    if (error != ConfigError::none) {
        auto result = describe(error);
        result.message = action + result.message;
        return result;
    }
    current = std::move(candidate);
    return {0, action + summary(current.read())};
}

Feedback zoneFeedback(const Store& candidate, Result result, const std::string& prefix) {
    switch (result) {
    case Result::fileError: return {5, prefix + "configuration I/O error (check radar_cfg.zone and permissions)"};
    case Result::badFile: return {5, prefix + "invalid configuration file (expected zone-v1 and two angles)"};
    case Result::empty: return {5, prefix + "no configuration"};
    case Result::invalidStart: return {2, prefix + "invalid start (expected 0..360 degrees, up to two decimals)", 0};
    case Result::invalidEnd: return {2, prefix + "invalid end (expected 0..360 degrees, up to two decimals)", 1};
    case Result::simulatedFailure: return {3, "simulated failure"};
    case Result::applied: break;
    }
    const auto p = candidate.read().value();
    return {0, prefix + "readback (0.01 deg) start=" + std::to_string(p.start_001deg)
                       + " end=" + std::to_string(p.end_001deg)};
}


using Kind = VirtualSession::Kind;

static const char* label(Kind kind) {
    switch (kind) {
    case Kind::connected: return "connected";
    case Kind::disconnected: return "disconnected";
    case Kind::started: return "started";
    case Kind::retry: return "retry";
    case Kind::success: return "success";
    case Kind::rejected: return "rejected";
    case Kind::timeout: return "timeout";
    case Kind::cancelled: return "disconnected (cancelled)";
    case Kind::busy: return "busy";
    case Kind::offline: return "offline";
    case Kind::ignored: return "ignored";
    case Kind::unchanged: return "unchanged";
    }
    return "unknown";
}


}

ConsoleService::ConsoleService(std::string scenario, Mode mode)
    : scenario_(std::move(scenario)), mode_(mode) {
    if (scenario_.empty() || scenario_.find_first_not_of("abcdefghijklmnopqrstuvwxyz") != std::string::npos)
        scenario_ = "manual";
}

Feedback ConsoleService::record(std::string_view group, Feedback feedback, bool warning) {
    const char* level = warning || feedback.code == 2 ? "WARN" : feedback.code == 0 ? "INFO" : "ERROR";
    // 一条事件始终占一行，避免换行被历史解析器当成新记录。
    auto line = feedback.message;
    for (char& ch : line)
        if (ch == '\r' || ch == '\n') ch = ' ';
    log_ << std::time(nullptr) << (mode_ == Mode::udp ? " udp " : " offline ") << group << " [" << level << "] "
         << line << std::endl;
    if (!log_) return {4, "Log write failed"};
    return feedback;
}

void ConsoleService::stopped(int code) {
    record("app", {code, "shutdown exit=" + std::to_string(code)});
}

Feedback ConsoleService::invalidArguments(std::string_view group) {
    if (group != "frequency" && group != "query" && group != "status" &&
        group != "position" && group != "network" && group != "session" && group != "zone")
        group = "app";
    return record(group, {2, "invalid arguments"});
}

Feedback ConsoleService::setPosition(const PositionConfig::Fields& fields, bool save) {
    if (!logOk()) return {4, "Log unavailable"};
    return record("position", update(position_, &fields, save));
}

Feedback ConsoleService::loadPosition() {
    if (!logOk()) return {4, "Log unavailable"};
    return record("position", update(position_, nullptr, false));
}

Feedback ConsoleService::setNetwork(const NetworkConfig::Fields& fields, bool save) {
    if (!logOk()) return {4, "Log unavailable"};
    return record("network", update(network_, &fields, save));
}

Feedback ConsoleService::loadNetwork() {
    if (!logOk()) return {4, "Log unavailable"};
    return record("network", update(network_, nullptr, false));
}

Feedback ConsoleService::setZone(std::string_view start, std::string_view end,
                                 bool save, bool simulateFailure) {
    if (!logOk()) return {4, "Log unavailable"};
    auto candidate = zone_;
    auto result = candidate.apply(start, end, simulateFailure);
    if (save && result == Result::applied) result = candidate.save();
    if (result == Result::applied) zone_ = candidate;
    return record("zone", zoneFeedback(candidate, result, save ? "save: " : ""));
}

Feedback ConsoleService::resetZone() {
    if (!logOk()) return {4, "Log unavailable"};
    zone_.reset();
    return record("zone", {0, "cleared preview"});
}

Feedback ConsoleService::loadZone() {
    if (!logOk()) return {4, "Log unavailable"};
    const auto result = zone_.load();
    return record("zone", zoneFeedback(zone_, result, "load: "));
}

// 协议未定义可写频点参数，只返回本地提示。
Feedback ConsoleService::frequencyNotice() {
    return record("frequency", {0, "ack-only: 该版本协议未定义频点参数"});
}

Feedback ConsoleService::showStatus(StatusExample example) {
    const auto view = status(example);
    return record("status", {0, describeStatus(view)}, !view.radar || example == StatusExample::fault);
}

std::string ConsoleService::describeEvent(const Event& event) {
    std::ostringstream line;
    line << label(event.kind);
    if (event.sequence != 0)
        line << " seq=" << event.sequence << " retries=" << event.retries
             << " elapsed=" << event.elapsed.count() << "ms";
    return line.str();
}

ConsoleService::Event ConsoleService::record(Event event) {
    int severity = 0;
    switch (event.kind) {
    case Kind::timeout: case Kind::rejected: severity = 3; break;
    case Kind::retry: case Kind::busy: case Kind::offline:
    case Kind::ignored: case Kind::cancelled: severity = 2; break;
    default: break;
    }
    record("session", {severity, "scenario=" + scenario_ + " event=" + describeEvent(event)});
    return event;
}

std::vector<ConsoleService::Event> ConsoleService::advance(VirtualSession::Millis delta) {
    auto events = session_.advance(delta);
    for (const auto& event : events) record(event);
    return events;
}

ConsoleService::Event ConsoleService::connect() {
    const auto event = session_.connect();
    if (event.kind == Kind::connected) reports_ = missed_ = 0;
    return record(event);
}

void ConsoleService::tickReport(bool received) {
    if (!virtualOnline()) return;
    if (received) {
        ++reports_;
        if (missed_) record("status", {0, "virtual reports resumed"});
        missed_ = 0;
    } else if (++missed_ == 3) {
        record("status", {3, "virtual link lost after 3 missed reports"});
        disconnect();
    } else if (missed_ == 1) {
        record("status", {2, "virtual report missing"});
    }
}

// 只把已校验的当前页复制到进程内的模拟副本，不写盘，也没有网络调用。
std::optional<ConsoleService::Event> ConsoleService::applyVirtual(
        ParameterGroup group, std::string_view scenario) {
    if (!virtualOnline() || missed_ || state() != VirtualSession::State::ready || !logOk()) return {};
    if (group == ParameterGroup::zone && !zone()) return {};
    const auto events = simulate(scenario);
    if (events.empty()) return {};
    const auto& last = events.back();
    const bool success = last.kind == Kind::success;
    const char* category = group == ParameterGroup::position ? "position" :
                           group == ParameterGroup::network ? "network" : "zone";
    record(category, {success ? 0 : 3, "virtual apply " + describeEvent(last)});
    if (!logOk()) return {};
    if (success) {
        switch (group) {
        case ParameterGroup::position: virtual_.position = position(); break;
        case ParameterGroup::network: virtual_.network = network(); break;
        case ParameterGroup::zone:
            virtual_.start = zone()->start_001deg;
            virtual_.end = zone()->end_001deg;
            break;
        }
    }
    return last;
}

// 命令行和窗口共用虚拟时间线。只有已就绪的本地会话能演示。
std::vector<ConsoleService::Event> ConsoleService::simulate(std::string_view scenario) {
    using namespace std::chrono_literals;
    if (scenario != "success" && scenario != "recover" && scenario != "timeout" &&
        scenario != "reject" && scenario != "disconnect") {
        invalidArguments("session");
        return {};
    }
    const auto previous = scenario_;
    scenario_ = scenario;
    const auto request = start();
    std::vector<Event> events{request};
    if (request.kind == Kind::started) {
        auto delay = 100ms;
        if (scenario == "recover") delay = 2500ms;
        if (scenario == "timeout") delay = 4000ms;
        if (scenario == "disconnect") delay = 1500ms;
        const auto ticks = advance(delay);
        events.insert(events.end(), ticks.begin(), ticks.end());
        if (scenario == "disconnect") events.push_back(disconnect());
        else if (state() == VirtualSession::State::waiting)
            events.push_back(respond(request.sequence, scenario != "reject"));
    }
    scenario_ = previous;
    return events;
}
}
