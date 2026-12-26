#pragma once
#include "local_config.h"
#include <array>

namespace radar::cfg {
struct NetworkSpec {
    // 仅供离线表单使用：IPv4、掩码、网关、端口。
    using Fields = std::array<std::string, 4>;
    static constexpr auto filename = "radar_cfg.network";
    static constexpr auto version = "network-v1";
    static Fields defaults() { return {"127.0.0.1", "255.0.0.0", "0.0.0.0", "6280"}; }
    static ConfigError validate(const Fields& fields);
};
using NetworkConfig = LocalConfig<NetworkSpec>;
}
