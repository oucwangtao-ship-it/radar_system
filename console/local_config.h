#pragma once
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>

namespace radar::cfg {
enum class ConfigError {
    none, longitude, latitude, altitude, address, mask, gateway, port, io, corrupt
};

// 位置和网络共用本地读写逻辑。保留原始十进制文本，避免回读时丢失精度。
template<class Spec>
class LocalConfig {
public:
    using Fields = typename Spec::Fields;
    const Fields& read() const { return values_; }
    void reset() { values_ = Spec::defaults(); }

    ConfigError apply(const Fields& input) {
        const auto error = Spec::validate(input);
        if (error == ConfigError::none) values_ = input;
        return error;
    }

    ConfigError save() const {
        const std::filesystem::path path(Spec::filename);
        auto temp = path;
        temp += ".tmp";
        std::ofstream out(temp);
        out << Spec::version;
        for (const auto& field : values_) out << ' ' << field;
        out << '\n';
        out.close();
        if (!out) return ConfigError::io;

        // 完整写入后才替换旧文件。
        std::error_code ec;
        std::filesystem::rename(temp, path, ec);
        return ec ? ConfigError::io : ConfigError::none;
    }

    ConfigError load() {
        std::ifstream in(Spec::filename);
        if (!in) return ConfigError::io;
        std::string version;
        in.width(32);
        if (!(in >> version) || version != Spec::version) return ConfigError::corrupt;
        Fields candidate;
        for (auto& field : candidate) {
            if (!(in >> field)) return ConfigError::corrupt;
        }
        in >> std::ws;
        if (in.bad()) return ConfigError::io;
        // 禁止多余字段，损坏的文件不能覆盖内存中的有效值。
        if (!in.eof() || Spec::validate(candidate) != ConfigError::none)
            return ConfigError::corrupt;
        values_ = std::move(candidate);
        return ConfigError::none;
    }
private:
    Fields values_ = Spec::defaults();
};
}
