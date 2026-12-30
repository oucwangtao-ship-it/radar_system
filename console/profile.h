#pragma once
#include "network_config.h"
#include "position_config.h"
#include <QString>

namespace radar::cfg {
// 配置包只包含表单草稿，不包含会话、日志或命令。
struct Profile {
    PositionSpec::Fields position;
    NetworkSpec::Fields network;
    std::array<std::string, 2> zone;
    QString validate() const;
    QString save(const QString& filename) const;
    QString load(const QString& filename);
};
}
