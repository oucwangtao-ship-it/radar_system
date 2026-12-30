#include "console_service.h"
#include <charconv>
#include <cmath>
#include <filesystem>

namespace radar::cfg {
namespace {
enum class Rule { text, position, integer };

std::optional<bool> compare(const std::string& value, const std::string& sample, Rule rule) {
    if (value.empty()) return std::nullopt;
    if (rule == Rule::text) return value == sample;
    // 数值已通过表单校验，按数值比较以忽略末尾的零。
    double a{}, b{};
    const auto left = std::from_chars(value.data(), value.data() + value.size(), a);
    const auto right = std::from_chars(sample.data(), sample.data() + sample.size(), b);
    if (left.ec != std::errc{} || right.ec != std::errc{}) return false;
    if (rule == Rule::integer) return a == b;
    return std::abs(a - b) <= 1e-5 + 1e-12;
}

std::string show(const std::string& value, std::optional<bool> match) {
    if (!match.has_value()) return "n/a";
    return value + (*match ? "(match)" : "(different)");
}
}

std::string describeComparison(const Comparison& f) {
    return f.name + " current=" + show(f.current, f.currentMatches) +
           " saved=" + show(f.saved, f.savedMatches) + " sample=" + f.sample;
}

// 只读预览用于切换标签页，不产生操作日志。
QueryResult ConsoleService::inspect(ParameterGroup group, bool fixedExample) const {
    const bool connected = virtualOnline() && !fixedExample;
    const VirtualValues defaults;
    const auto& sampleValues = connected ? virtual_ : defaults;
    QueryResult result;
    const char* name = group == ParameterGroup::position ? "position" :
                       group == ParameterGroup::network ? "network" : "zone";
    const char* path = group == ParameterGroup::position ? PositionSpec::filename :
                       group == ParameterGroup::network ? NetworkSpec::filename : Store::filename;
    std::error_code ec;
    const bool exists = std::filesystem::exists(path, ec);
    bool loaded = false;
    int differences = 0;
    auto add = [&](std::string key, std::string current, std::string saved,
                   std::string sample, Rule rule = Rule::text) {
        if (!loaded) saved.clear();
        const auto a = compare(current, sample, rule);
        const auto b = compare(saved, sample, rule);
        if (a == false || b == false) ++differences;
        result.fields.push_back({key, current, saved, sample, a, b});
    };

    // 在临时对象中读取磁盘值。样例独立于当前输入和配置文件。
    if (group == ParameterGroup::position) {
        PositionConfig disk;
        loaded = exists && disk.load() == ConfigError::none;
        const auto& saved = disk.read();
        add("longitude", position()[0], saved[0], sampleValues.position[0], Rule::position);
        add("latitude", position()[1], saved[1], sampleValues.position[1], Rule::position);
        add("altitude_m", position()[2], saved[2], sampleValues.position[2], Rule::position);
    } else if (group == ParameterGroup::network) {
        NetworkConfig disk;
        loaded = exists && disk.load() == ConfigError::none;
        const auto& saved = disk.read();
        add("ip", network()[0], saved[0], sampleValues.network[0]);
        add("mask", network()[1], saved[1], sampleValues.network[1]);
        add("gateway", network()[2], saved[2], sampleValues.network[2]);
        add("port", network()[3], saved[3], sampleValues.network[3], Rule::integer);
    } else {
        Store disk;
        loaded = exists && disk.load() == Result::applied;
        const auto saved = disk.read();
        const auto current = zone();
        add("start_001deg", current ? std::to_string(current->start_001deg) : "",
            saved ? std::to_string(saved->start_001deg) : "", std::to_string(sampleValues.start));
        add("end_001deg", current ? std::to_string(current->end_001deg) : "",
            saved ? std::to_string(saved->end_001deg) : "", std::to_string(sampleValues.end));
    }
    const bool failed = ec || (exists && !loaded);
    const char* state = failed ? "invalid-or-unreadable" : loaded ? "loaded" : "missing";
    result.summary = std::string(name) + (connected ? " source=virtual" : " source=fixture") + " file=" + state +
                     " different_fields=" + std::to_string(differences);
    result.code = failed ? 5 : 0;
    return result;
}

QueryResult ConsoleService::query(ParameterGroup group) {
    auto result = inspect(group);
    bool warning = false;
    for (const auto& field : result.fields)
        if (field.currentMatches == false || field.savedMatches != true) warning = true;
    const auto feedback = record("query", {result.code, result.summary}, !result.code && warning);
    result.code = feedback.code;
    result.summary = feedback.message;
    return result;
}
}
