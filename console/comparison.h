#pragma once
#include <optional>
#include <string>
#include <vector>

namespace radar::cfg {
enum class ParameterGroup { position, network, zone };
struct Comparison {
    std::string name;
    std::string current;
    std::string saved;
    std::string sample;
    // 无可用数据时留空，不能把缺失值算作不一致。
    std::optional<bool> currentMatches;
    std::optional<bool> savedMatches;
};

struct QueryResult {
    int code = 0;
    std::string summary;
    std::vector<Comparison> fields;
};

std::string describeComparison(const Comparison& field);
}
