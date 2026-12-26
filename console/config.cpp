#include "config.h"
#include <charconv>
#include <string>
#include <filesystem>
#include <fstream>

namespace radar::cfg {
// 按十进制拆分角度，直接换算成 0.01 度，避免浮点舍入。
static std::optional<uint16_t> angle(std::string_view input) {
    const auto dot = input.find('.');
    const auto whole = input.substr(0, dot);
    unsigned degrees = 0;
    if (whole.empty()) return {};
    const auto end = whole.data() + whole.size();
    const auto parsed = std::from_chars(whole.data(), end, degrees);
    if (parsed.ec != std::errc{} || parsed.ptr != end || degrees > 360) return {};
    unsigned units = degrees * 100;
    if (dot != input.npos) {
        const auto fraction = input.substr(dot + 1);
        if (fraction.empty() || fraction.size() > 2 ||
            fraction.find_first_not_of("0123456789") != input.npos) return {};
        units += (fraction[0] - '0') * 10;
        if (fraction.size() == 2) units += fraction[1] - '0';
    }
    // 合并小数后再次检查上限，拒绝 360.01 这样的输入。
    if (units > 36000) return {};
    return static_cast<uint16_t>(units);
}

// 校验失败或模拟失败时，保留上一次有效配置。
Result Store::apply(std::string_view start, std::string_view end, bool simulateFailure) {
    const auto a = angle(start);
    if (!a) return Result::invalidStart;
    const auto b = angle(end);
    if (!b) return Result::invalidEnd;
    if (simulateFailure) return Result::simulatedFailure;
    current_ = proto::SilenceZonePayload{*a, *b, {}};
    return Result::applied;
}
}

namespace radar::cfg {

Result Store::save() const {
    if (!current_) return Result::empty;
    // 先写临时文件，成功后再替换旧配置。
    const auto temp = "radar_cfg.zone.tmp";
    std::ofstream out(temp);
    out << "zone-v1 " << current_->start_001deg << ' ' << current_->end_001deg << '\n';
    out.close();
    if (!out) return Result::fileError;
    std::error_code ec;
    std::filesystem::rename(temp, filename, ec);
    return ec ? Result::fileError : Result::applied;
}

Result Store::load() {
    std::ifstream in(filename);
    if (!in) return Result::fileError;
    // 文件内角度单位为 0.01 度，整份校验通过后再更新。
    std::string version;
    int start, end;
    in.width(16);
    if (!(in >> version >> start) || version != "zone-v1" ||
        in.get() != ' ' || !(in >> end) || start < 0 || start > 36000 || end < 0 || end > 36000)
        return Result::badFile;
    // 最后一个字段后只允许空白字符。
    in >> std::ws;
    if (!in.eof() || in.bad()) return Result::badFile;
    current_ = proto::SilenceZonePayload{static_cast<uint16_t>(start),
                                         static_cast<uint16_t>(end), {}};
    return Result::applied;
}
}
