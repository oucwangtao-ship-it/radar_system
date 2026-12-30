#include "position_config.h"
#include <charconv>
#include <cmath>

namespace radar::cfg {
// 必须完整解析，拒绝 NaN、无穷大和带单位的输入。
template<class Number>
static bool parseNumber(const std::string& input, Number& value) {
    const auto end = input.data() + input.size();
    const auto result = std::from_chars(input.data(), end, value);
    return result.ec == std::errc{} && result.ptr == end && std::isfinite(value);
}

ConfigError PositionSpec::validate(const Fields& fields) {
    const auto& [lon, lat, alt] = fields;
    double degrees;
    float meters;
    if (!parseNumber(lon, degrees) || std::abs(degrees) > 180)
        return ConfigError::longitude;
    if (!parseNumber(lat, degrees) || std::abs(degrees) > 90)
        return ConfigError::latitude;
    if (!parseNumber(alt, meters)) return ConfigError::altitude;
    return ConfigError::none;
}
}
