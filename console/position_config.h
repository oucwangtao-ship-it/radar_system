#pragma once
#include "local_config.h"
#include <array>

namespace radar::cfg {
struct PositionSpec {
    // 顺序为经度、纬度、海拔（米）。
    using Fields = std::array<std::string, 3>;
    static constexpr auto filename = "radar_cfg.position";
    static constexpr auto version = "position-v1";
    static Fields defaults() { return {"0", "0", "0"}; }
    static ConfigError validate(const Fields& fields);
};
using PositionConfig = LocalConfig<PositionSpec>;
}
