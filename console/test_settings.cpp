#include "network_config.h"
#include "position_config.h"
#include <filesystem>
#include <fstream>
#include <iostream>

#define CHECK(expr) do { if (!(expr)) { std::cerr << "Line " << __LINE__ << ": " << #expr; return 1; } } while (false)

int main() {
    using namespace radar::cfg;
    using Error = ConfigError;
    // 即使在 Qt Creator 里单独运行测试，也不触碰用户配置。
    std::filesystem::create_directories("settings-test");
    std::filesystem::current_path("settings-test");
    PositionConfig position;
    NetworkConfig network;
    CHECK(position.apply({"-180", "90", "-30.5"}) == Error::none);
    CHECK(position.apply({"180", "-90", "0"}) == Error::none);
    const PositionConfig::Fields sample = {"112.123456789", "-34.000012", "10.75"};
    CHECK(position.apply(sample) == Error::none);
    for (auto lon : {"", "180.01", "-181", "12E", " 4", "NaN", "inf", "1e999"})
        CHECK(position.apply({lon, "0", "0"}) == Error::longitude);
    for (auto lat : {"90.01", "-91", "12N"})
        CHECK(position.apply({"0", lat, "0"}) == Error::latitude);
    for (auto alt : {"10m", "1e50", "-inf", "nan"})
        CHECK(position.apply({"0", "0", alt}) == Error::altitude);
    CHECK(position.read() == sample);

    const auto mask = "255.255.255.0";
    const auto ip = "192.0.2.10";
    const auto gw = "192.0.2.1";
    CHECK(network.apply({ip, mask, gw, "1"}) == Error::none);
    CHECK(network.apply({ip, "255.255.255.254", "192.0.2.11", "1"}) == Error::none);
    CHECK(network.apply({ip, "255.255.255.255", "0.0.0.0", "1"}) == Error::none);
    const NetworkConfig::Fields valid = {ip, mask, gw, "65535"};
    CHECK(network.apply(valid) == Error::none);
    for (auto bad : {"", "1.2.3", "1.2.3.4.5", "192.0.2.01", "192.0.2.256",
                     "0.0.0.0", "192.0.2.0", "192.0.2.255", "224.0.0.1"})
        CHECK(network.apply({bad, mask, gw, "1"}) == Error::address);
    for (auto bad : {"255.0.255.0", "255.256.0.0", "24"})
        CHECK(network.apply({ip, bad, gw, "1"}) == Error::mask);
    for (auto bad : {ip, "192.0.3.1", "192.0.2.255", "x"})
        CHECK(network.apply({ip, mask, bad, "1"}) == Error::gateway);
    for (auto bad : {"0", "-1", "65536", "80x", "1.5", ""})
        CHECK(network.apply({ip, mask, gw, bad}) == Error::port);
    CHECK(network.read() == valid);

    // 两套设置分别保存，重置内存后仍能完整回读。
    CHECK(position.save() == Error::none);
    CHECK(network.save() == Error::none);
    position.reset();
    network.reset();
    CHECK(position.read() == PositionSpec::defaults());
    CHECK(network.read() == NetworkSpec::defaults());
    CHECK(NetworkSpec::validate(network.read()) == Error::none);
    CHECK(position.load() == Error::none && position.read() == sample);
    CHECK(network.load() == Error::none && network.read() == valid);

    // 文件损坏时保留上一次成功的配置。
    for (auto bad : {"", "position-v2 1 2 3", "position-v1 1 2", "position-v1 181 0 0",
                     "position-v1 1 2 3 extra"}) {
        std::ofstream(PositionSpec::filename) << bad;
        CHECK(position.load() == Error::corrupt && position.read() == sample);
    }
    std::ofstream(NetworkSpec::filename) << "network-v1 127.0.0.1 255.0.0.0 0.0.0.0 0";
    CHECK(network.load() == Error::corrupt && network.read() == valid);
}

