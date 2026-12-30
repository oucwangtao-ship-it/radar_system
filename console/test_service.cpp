#include "console_service.h"
#include <filesystem>
#include <iostream>

#define CHECK(expr) do { if (!(expr)) { std::cerr << "Line " << __LINE__ << ": " << #expr; return 1; } } while (false)

int main() {
    using namespace radar::cfg;
    using namespace std::chrono_literals;
    std::filesystem::create_directories("service-test");
    std::filesystem::current_path("service-test");
    ConsoleService app;
    CHECK(app.logOk());
    const PositionConfig::Fields p{"-1.123456", "20.01", "-1"};
    const NetworkConfig::Fields n{"192.0.2.10", "255.255.255.0", "192.0.2.1", "80"};
    CHECK(app.setPosition(p, true).code == 0 && app.position() == p);
    CHECK(app.setPosition({"181", "0", "0"}, true).code == 2 && app.position() == p);
    CHECK(app.resetPosition().code == 0 && app.position() == PositionSpec::defaults());
    CHECK(app.loadPosition().code == 0 && app.position() == p);
    CHECK(app.setNetwork(n, true).code == 0 && app.network() == n);
    CHECK(app.resetNetwork().code == 0 && app.network() == NetworkSpec::defaults());
    CHECK(app.loadNetwork().code == 0 && app.network() == n);
    CHECK(app.setZone("350", "20", true).code == 0);
    CHECK(app.setZone("1", "2", false, true).code == 3);
    CHECK(app.zone()->start_001deg == 35000);
    CHECK(app.setZone("0", "1").code == 0);
    CHECK(app.loadZone().code == 0 && app.zone()->end_001deg == 2000);

    // 同一实例模拟界面连续点击，日志无需关闭窗口即可读取。
    using Kind = VirtualSession::Kind;
    CHECK(!app.status().radar);
    CHECK(app.connect().kind == Kind::connected);
    CHECK(app.status().radar->work == radar::proto::STATE_STANDBY);
    CHECK(app.status(StatusExample::search).radar->work == radar::proto::STATE_SEARCH);
    CHECK(app.status(StatusExample::track).radar->work == radar::proto::STATE_TRACK);
    CHECK(!app.status(StatusExample::retracted).radar->deployed);
    CHECK(app.status(StatusExample::fault).radar->faults[0] == 1);
    const auto request = app.start();
    CHECK(app.status().link == VirtualSession::State::waiting);
    CHECK(app.advance(1500ms).size() == 1);
    CHECK(app.respond(request.sequence, true).kind == Kind::success);
    CHECK(app.state() == VirtualSession::State::ready);
    CHECK(app.disconnect().kind == Kind::disconnected);
    CHECK(!app.status(StatusExample::search).radar);
    const auto recent = app.history({"session", "", 5});
    CHECK(recent.entries.size() == 5);
    CHECK(recent.entries[2].message == "scenario=manual event=retry seq=1 retries=1 elapsed=1000ms");
    CHECK(recent.entries[3].message.find("event=success") != std::string::npos);
    CHECK(app.history({"position", "invalid longitude", 1}).entries.size() == 1);

    // 只写入样例事件，验证两类日志可共存。
    ConsoleService remote("remote", ConsoleService::Mode::udp);
    remote.logLive("test-retry", 2);
    remote.logLive("test-rejected", 3);
    const auto mixed = remote.history({"session", "", 3});
    CHECK(mixed.entries.size() == 3 && !mixed.entries[0].udp);
    CHECK(mixed.entries[1].udp && mixed.entries[1].level == "WARN");
    CHECK(mixed.entries[2].udp && mixed.entries[2].level == "ERROR");

    remote.logLive("single-line\r\nsecond part");
    const auto clean = remote.history({"session", "single-line", 1});
    CHECK(clean.entries.size() == 1 && clean.entries.front().message == "single-line  second part");

    // 模拟文件不可写，原配置仍能回读。
    std::filesystem::create_directories("blocked/radar_cfg.network.tmp");
    std::filesystem::current_path("blocked");
    ConsoleService blocked;
    CHECK(blocked.setNetwork(n).code == 0);
    CHECK(blocked.resetNetwork(true).code == 5 && blocked.network() == n);
}
