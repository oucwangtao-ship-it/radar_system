#include "network_config.h"
#include <charconv>
#include <cstdint>
#include <string_view>

namespace radar::cfg {
static bool decimal(std::string_view text, unsigned& value) {
    if (text.empty()) return false;
    const auto end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value);
    return result.ec == std::errc{} && result.ptr == end;
}

// IPv4 必须有四段，拒绝 01 这类有歧义的写法。
static bool ipv4(std::string_view text, uint32_t& value) {
    value = 0;
    for (int i = 0; i < 4; ++i) {
        const auto dot = text.find('.');
        if ((dot == text.npos) != (i == 3)) return false;
        const auto part = text.substr(0, dot);
        unsigned octet;
        if (part.size() > 1 && part.front() == '0') return false;
        if (!decimal(part, octet) || octet > 255) return false;
        value = (value << 8) | octet;
        if (i < 3) text.remove_prefix(dot + 1);
    }
    return true;
}

static bool isHost(uint32_t address, uint32_t hostBits) {
    if ((address >> 24) == 0 || (address >> 24) >= 224) return false;
    // /31 与 /32 不排除首尾地址。
    const auto host = address & hostBits;
    return hostBits <= 1 || (host != 0 && host != hostBits);
}

ConfigError NetworkSpec::validate(const Fields& fields) {
    const auto& [ip, maskText, gatewayText, portText] = fields;
    uint32_t address, mask, gateway;
    unsigned port;
    if (!ipv4(ip, address)) return ConfigError::address;
    if (!ipv4(maskText, mask)) return ConfigError::mask;
    // 合法掩码取反后，所有 1 必须从最低位连续排列。
    const uint32_t hostBits = ~mask;
    if ((hostBits & (hostBits + 1u)) != 0) return ConfigError::mask;
    if (!isHost(address, hostBits)) return ConfigError::address;
    if (!ipv4(gatewayText, gateway)) return ConfigError::gateway;
    // 0.0.0.0 表示不使用网关。
    if (gateway != 0 && (!isHost(gateway, hostBits) || gateway == address ||
                         (gateway & mask) != (address & mask)))
        return ConfigError::gateway;
    if (!decimal(portText, port) || port == 0 || port > 65535) return ConfigError::port;
    return ConfigError::none;
}
}
