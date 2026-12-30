#include "profile.h"
#include "config.h"
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStringList>

namespace radar::cfg {
namespace {
constexpr int maxBytes = 64 * 1024;
const QStringList positionKeys{"longitude", "latitude", "altitude_m"};
const QStringList networkKeys{"ip", "mask", "gateway", "port"};
const QStringList zoneKeys{"start_deg", "end_deg"};

template<class Fields>
QJsonObject encode(const QStringList& keys, const Fields& fields) {
    QJsonObject object;
    for (int i = 0; i < keys.size(); ++i)
        object.insert(keys[i], QString::fromStdString(fields[i]));
    return object;
}

template<class Fields>
bool decode(const QJsonValue& value, const QStringList& keys, Fields& fields) {
    const auto object = value.toObject();
    if (object.size() != keys.size()) return false;
    for (int i = 0; i < keys.size(); ++i) {
        const auto item = object.value(keys[i]);
        if (!item.isString()) return false;
        fields[i] = item.toString().toStdString();
    }
    return true;
}
}

QString Profile::validate() const {
    if (PositionSpec::validate(position) != ConfigError::none) return "位置参数无效，请检查经纬度和海拔。";
    if (NetworkSpec::validate(network) != ConfigError::none) return "网络参数无效，请检查地址、掩码、网关和端口。";
    Store check;
    if ((!zone[0].empty() || !zone[1].empty()) && check.apply(zone[0], zone[1]) != Result::applied)
        return "静默区需同时填写有效的起止角，或同时留空。";
    return {};
}

QString Profile::save(const QString& filename) const {
    const auto error = validate();
    if (!error.isEmpty()) return error;
    // 数值保留十进制原文，避免经纬度精度或末尾零丢失。
    const QJsonObject root{{"format", "radar-cfg-v1"},
        {"position", encode(positionKeys, position)}, {"network", encode(networkKeys, network)},
        {"zone", encode(zoneKeys, zone)}};
    const auto bytes = QJsonDocument(root).toJson();
    if (bytes.size() > maxBytes) return "配置文件过大，请缩短输入。";
    QSaveFile file(filename);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        return "导出失败，请检查文件路径和写入权限。";
    return {};
}

QString Profile::load(const QString& filename) {
    QFile file(filename);
    if (!file.open(QIODevice::ReadOnly)) return "无法读取配置文件。";
    const auto bytes = file.read(maxBytes + 1);
    if (file.error() != QFile::NoError || bytes.size() > maxBytes) return "读取失败或文件超过 64 KB。";
    const auto root = QJsonDocument::fromJson(bytes).object();
    Profile candidate;
    if (root.size() != 4 || root.value("format").toString() != "radar-cfg-v1" ||
        !decode(root.value("position"), positionKeys, candidate.position) ||
        !decode(root.value("network"), networkKeys, candidate.network) ||
        !decode(root.value("zone"), zoneKeys, candidate.zone))
        return "配置版本、字段或文件格式不正确。";
    const auto error = candidate.validate();
    if (error.isEmpty()) *this = std::move(candidate);
    return error;
}
}
