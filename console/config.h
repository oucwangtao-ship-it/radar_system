#pragma once
#include <protocol/messages.h>
#include <optional>
#include <string_view>

namespace radar::cfg {
enum class Result { applied, invalidStart, invalidEnd, simulatedFailure, fileError, badFile, empty };

// 管理本地静默区配置，尚未设置时 read() 返回空值。
class Store {
public:
    static constexpr auto filename = "radar_cfg.zone";
    // 起止角以度为单位，允许顺时针跨过零度。
    Result apply(std::string_view start, std::string_view end, bool simulateFailure = false);
    std::optional<proto::SilenceZonePayload> read() const { return current_; }
    Result save() const;
    Result load();
    // 只清空内存，保留已保存的配置文件。
    void reset() { current_.reset(); }
private:
    std::optional<proto::SilenceZonePayload> current_;
};
}
