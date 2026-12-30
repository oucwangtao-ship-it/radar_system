#include "history.h"
#include <charconv>
#include <filesystem>
#include <fstream>
#include <string_view>
#include <utility>

namespace radar::cfg {
static bool knownGroup(std::string_view group) {
    return group == "app" || group == "zone" || group == "position" ||
           group == "network" || group == "session" || group == "status" ||
           group == "query" || group == "frequency";
}

static bool knownLevel(std::string_view level) {
    return level == "INFO" || level == "WARN" || level == "ERROR";
}

static bool parseLine(std::string_view line, HistoryEntry& entry) {
    const auto pos = line.find(' ');
    if (pos == line.npos || pos == 0) return false;
    const auto end = line.data() + pos;
    const auto time = std::from_chars(line.data(), end, entry.timestamp);
    if (time.ec != std::errc{} || time.ptr != end || entry.timestamp < 0) return false;
    line.remove_prefix(pos + 1);
    if (line.substr(0, 8) == "offline ") line.remove_prefix(8);
    else if (line.substr(0, 4) == "udp ") {
        entry.udp = true;
        line.remove_prefix(4);
    } else return false;
    const auto space = line.find(' ');
    if (space == line.npos || !knownGroup(line.substr(0, space))) return false;
    entry.group = line.substr(0, space);
    line.remove_prefix(space + 1);
    if (line.empty() || line.find_first_of("\r\n") != line.npos) return false;
    // 旧日志没有等级，保留原文并标为 UNKNOWN。
    if (line.front() == '[') {
        const auto close = line.find("] ");
        if (close == line.npos || !knownLevel(line.substr(1, close - 1))) return false;
        entry.level = line.substr(1, close - 1);
        line.remove_prefix(close + 2);
        if (line.empty()) return false;
    }
    entry.message = line;
    return true;
}

HistoryResult readHistory(const HistoryQuery& query) {
    HistoryResult result;
    using Status = HistoryResult::Status;
    if ((!query.level.empty() && !knownLevel(query.level) && query.level != "UNKNOWN") ||
        query.limit == 0 || query.limit > 1000 ||
        (!query.group.empty() && !knownGroup(query.group))) {
        result.status = Status::invalidQuery;
        return result;
    }

    // 首次运行时可能还没有日志。查询不创建文件，也不追加记录。
    std::error_code ec;
    const bool exists = std::filesystem::exists(logFile, ec);
    if (!exists && !ec) return result;
    if (ec || !std::filesystem::is_regular_file(logFile, ec)) {
        result.status = Status::readError;
        return result;
    }
    std::ifstream file(logFile);
    if (!file) {
        result.status = Status::readError;
        return result;
    }
    std::string line;
    while (std::getline(file, line)) {
        HistoryEntry entry{};
        if (!parseLine(line, entry)) {
            ++result.skipped;
            continue;
        }
        if (!query.group.empty() && entry.group != query.group) continue;
        if (!query.level.empty() && entry.level != query.level) continue;
        if (entry.message.find(query.contains) == std::string::npos) continue;
        if (result.entries.size() == query.limit) result.entries.pop_front();
        result.entries.push_back(std::move(entry));
    }
    if (file.bad() || !file.eof()) result.status = Status::readError;
    return result;
}
}
