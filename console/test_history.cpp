#include "history.h"
#include <filesystem>
#include <fstream>
#include <iostream>

#define CHECK(expr) do { if (!(expr)) { std::cerr << "Line " << __LINE__ << ": " << #expr; return 1; } } while (false)

int main() {
    using namespace radar::cfg;
    using Status = HistoryResult::Status;
    std::filesystem::create_directories("history-test");
    std::filesystem::current_path("history-test");

    // 同一秒内的多条日志按写入顺序展示，损坏的行单独计数。
    std::ofstream(logFile)
        << "100 offline zone invalid start\n"
        << "101 offline session event=retry seq=1\n"
        << "bad line\n"
        << "102 offline session event=retry seq=2\n"
        << "102 offline session event=timeout seq=2\n"
        << "1x offline zone broken\n"
        << "102 offline network invalid port\n"
        << "103 offline position load: longitude=0\n";
    const auto bytes = std::filesystem::file_size(logFile);
    const auto all = readHistory();
    CHECK(all.status == Status::ok && all.entries.size() == 6 && all.skipped == 2);
    CHECK(all.entries.front().timestamp == 100 && all.entries.back().group == "position");
    CHECK(all.entries.front().level == "UNKNOWN");
    CHECK(readHistory({"", "", 20, "UNKNOWN"}).entries.size() == 6);
    CHECK(readHistory({"", "", 20, "INFO"}).entries.empty());
    const auto tail = readHistory({"session", "event=retry", 1});
    CHECK(tail.entries.size() == 1 && tail.entries.front().message == "event=retry seq=2");
    const auto errors = readHistory({"", "invalid", 20});
    CHECK(errors.entries.size() == 2 && errors.entries.back().group == "network");
    CHECK(readHistory({"zone", "missing", 5}).entries.empty());
    CHECK(readHistory({"other", "", 1}).status == Status::invalidQuery);
    CHECK(readHistory({"", "", 0}).status == Status::invalidQuery);
    CHECK(readHistory({"", "", 1001}).status == Status::invalidQuery);
    CHECK(std::filesystem::file_size(logFile) == bytes);
}
