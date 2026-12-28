#include "console_service.h"
#include <filesystem>
#include <iostream>

#define CHECK(expr) do { if (!(expr)) { std::cerr << "Line " << __LINE__ << ": " << #expr; return 1; } } while (false)

int main() {
    using namespace radar::cfg;
    using Group = ParameterGroup;
    std::filesystem::create_directories("query-test");
    std::filesystem::current_path("query-test");
    ConsoleService app;

    // 三份值相互独立。查询不能把已保存值写回当前表单。
    CHECK(app.setPosition({"112.123456", "-34.50", "10"}, true).code == 0);
    CHECK(app.setPosition({"112.123466", "1", "10.00002"}).code == 0);
    const auto p = app.query(Group::position);
    CHECK(p.code == 0 && p.fields.size() == 3);
    CHECK(p.fields[0].currentMatches == true && p.fields[0].savedMatches == true);
    CHECK(p.fields[1].currentMatches == false && p.fields[1].savedMatches == true);
    CHECK(p.fields[2].currentMatches == false);
    CHECK(app.position()[1] == "1");
    CHECK(app.loadPosition().code == 0 && app.position()[1] == "-34.50");

    CHECK(app.setNetwork({"192.0.2.10", "255.255.255.0", "192.0.2.1", "06280"}, true).code == 0);
    CHECK(app.resetNetwork().code == 0);
    const auto n = app.query(Group::network);
    CHECK(n.code == 0 && n.fields.size() == 4);
    CHECK(n.fields[0].savedMatches == true && n.fields[0].currentMatches == false);
    CHECK(n.fields[3].savedMatches == true && n.fields[3].currentMatches == true);

    CHECK(app.setZone("350.25", "10", true).code == 0);
    CHECK(app.setZone("1", "10").code == 0);
    auto z = app.query(Group::zone);
    CHECK(z.code == 0 && z.fields.size() == 2);
    CHECK(z.fields[0].savedMatches == true && z.fields[0].currentMatches == false);
    CHECK(z.fields[1].currentMatches == true);
    std::ofstream(Store::filename) << "zone-v1 1 broken";
    z = app.query(Group::zone);
    CHECK(z.code == 5 && !z.fields[0].savedMatches.has_value());
    CHECK(app.zone()->start_001deg == 100);

    std::filesystem::create_directories("empty");
    std::filesystem::current_path("empty");
    ConsoleService empty;
    const auto unavailable = empty.query(Group::zone);
    CHECK(unavailable.code == 0 && unavailable.summary.find("file=missing") != std::string::npos);
    CHECK(!unavailable.fields[0].currentMatches && !unavailable.fields[0].savedMatches);
    CHECK(!std::filesystem::exists(Store::filename));
}
