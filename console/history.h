#pragma once
#include <cstddef>
#include <ctime>
#include <deque>
#include <string>

namespace radar::cfg {
inline constexpr auto logFile = "radar_cfg.log";

struct HistoryQuery {
    std::string group;
    std::string contains;
    std::size_t limit = 20;
    std::string level;
};

struct HistoryEntry {
    std::time_t timestamp;
    std::string group;
    std::string message;
    std::string level = "UNKNOWN";
    bool udp = false;
};

struct HistoryResult {
    enum class Status { ok, invalidQuery, readError };
    Status status = Status::ok;
    std::deque<HistoryEntry> entries;
    std::size_t skipped = 0;
};

// 先筛选再取最近的记录，结果保留文件中的先后顺序。
HistoryResult readHistory(const HistoryQuery& query = {});
}
