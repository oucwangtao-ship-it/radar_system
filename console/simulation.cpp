#include <algorithm>
#include "simulation.h"
#include "profile.h"
#include <QDateTime>
#include <QFileInfo>
#include <QDir>
#include <QStandardPaths>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>

namespace radar::cfg {
const QStringList pages{"运行概览",   "虚拟会话", "位置参数", "网络参数",
                        "静默区配置", "频点信息", "操作日志", "配置文件"};
const QStringList scenes{"正常成功", "重试后恢复", "连接超时", "连接拒绝", "中途断开"};
const Values simulationLabels{"经度",     "纬度", "海拔",   "虚拟 IP 地址", "子网掩码",
                    "默认网关", "端口", "起始角", "终止角"};
const Values units{"°", "°", "m", "", "", "", "", "°", "°"};
const Values rules{"−180° 至 180°，东经为正", "−90° 至 90°，北纬为正",   "−500 至 10 000 米",
                   "四段十进制 IPv4 地址",    "连续的网络位，/1 至 /31", "与虚拟 IP 同网段且不同址",
                   "1 至 65535 的整数",       "0° ≤ 起始角 < 360°",      "0° ≤ 终止角 < 360°，与起始角不同"};
static QString now(int ago = 0) { return QTime::currentTime().addSecs(-ago).toString("HH:mm:ss"); }
static Profile profile(const Values &v) {
    Profile p;
    for (int i = 0; i < 3; ++i)
        p.position[i] = v[i].toStdString();
    for (int i = 0; i < 4; ++i)
        p.network[i] = v[i + 3].toStdString();
    for (int i = 0; i < 2; ++i)
        p.zone[i] = v[i + 7].toStdString();
    return p;
}
static QString localPath() {
    const auto dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    return dir.isEmpty() ? QString() : QDir(dir).filePath("offline.json");
}
Simulation::Simulation(QString path) : storage(path.isEmpty() ? localPath() : path) {
    service.started();
    service.connect();
    // 初始化本地样例后再加载用户配置，两份数据独立保留。
    for (int g = 0; g < 3; ++g) {
        checks[g] = writeVirtual(g, defaults) ? Check::Pending : Check::Failed;
    }
    snapshot("内置默认配置", defaults);
    log("普通离线会话已启动");
    restore();
    if (!service.logOk())
        startupWarning += "日志不可写，请检查工作目录权限。";
    if (!startupWarning.isEmpty())
        log(startupWarning, "警告", "配置文件");
}
Simulation::~Simulation() { service.stopped(0); }
void Simulation::log(QString msg, QString level, QString source) {
    events.prepend({now(), level, source, msg, sessionId(), demo});
    service.logLive((sessionId() + " " + source + " " + msg).toStdString(), level == "信息" ? 0 : level == "警告" ? 2 : 3);
}
QString Simulation::sessionId() const {
    return QString(demo ? "DEMO-%1" : "SIM-%1").arg(serial, 3, 10, QChar('0'));
}
void Simulation::resetClock(int initial) {
    seconds = initial;
    elapsed = qint64(initial) * 1000;
    received = sent = 0;
    reportHz = 0;
    rates.clear();
}
void Simulation::setDemo(bool enabled) {
    if (demo == enabled)
        return;
    if (service.virtualOnline())
        service.disconnect();
    service.connect();
    demo = enabled;
    reply = Reply::Normal;
    ++serial;
    scene = 0;
    state = Running;
    checks.fill(Check::Pending);
    resetClock(demo ? 5028 : 0);
    // 示例只存在于演示视图，不写入服务日志。
    events.erase(std::remove_if(events.begin(), events.end(), [](const Entry &e) { return e.sample; }),
                 events.end());
    if (demo) {
        auto example = [this](int ago, QString level, QString source, QString message) {
            events.prepend({now(ago), level, source, "[示例] " + message, sessionId(), true, true});
        };
        example(5031, "信息", "虚拟会话", "虚拟会话连接成功");
        example(5028, "信息", "虚拟会话", "模拟运行已启动");
        example(30, "警告", "模拟通信", "网络响应延迟，已自动重试");
        example(16, "信息", "参数配置", "静默区配置保存成功");
        example(4, "信息", "参数配置", "位置参数回读完成，数据一致");
    }
    log(demo ? "已进入演示模式，时长和曲线为示例" : "普通离线会话已启动");
}
QString Simulation::status() const {
    static const QStringList names{"未连接",   "已连接",   "已连接",  "重试中",
                                   "连接超时", "连接拒绝", "异常断开"};
    return names[state];
}
void Simulation::select(int i) {
    if (i < 0 || i >= scenes.size() || scene == i)
        return;
    if (service.virtualOnline())
        service.disconnect();
    scene = i;
    state = Idle;
    resetClock();
    log("场景切换为" + scenes[i] + "，请模拟连接");
}
void Simulation::toggle() {
    if (state == Retry)
        return;
    if (online()) {
        service.disconnect();
        state = Idle;
        log("虚拟会话已断开");
        return;
    }
    ++serial;
    resetClock();
    checks.fill(Check::Pending);
    service.connect();
    if (scene == 1) {
        state = Retry;
        service.start();
        log("首次连接失败，正在重试", "警告");
        return;
    }
    if (scene == 2 || scene == 3) {
        service.simulate(scene == 2 ? "timeout" : "reject");
        service.disconnect();
        state = scene == 2 ? Timeout : Rejected;
        log(scene == 2 ? "模拟连接超时" : "模拟连接被拒绝", "错误");
        return;
    }
    state = Running;
    log(scene == 4 ? "已连接，将在 6 秒后断开" : "模拟连接成功，已开始运行", scene == 4 ? "警告" : "信息");
}
void Simulation::recover() {
    if (state != Retry)
        return;
    auto retry = service.advance(VirtualSession::Millis{1800});
    if (retry.empty() || service.respond(retry.back().sequence, true).kind != VirtualSession::Kind::success) {
        service.disconnect();
        state = Timeout;
        log("模拟连接超时", "错误");
        return;
    }
    state = Running;
    log("重试成功，已恢复运行");
}
void Simulation::pause() {
    if (!online())
        return;
    state = state == Running ? Paused : Running;
    log(state == Paused ? "已暂停模拟运行" : "已恢复模拟运行");
}
void Simulation::tick(qint64 elapsedMs) {
    if (state != Running || elapsedMs <= 0)
        return;
    elapsed += elapsedMs;
    seconds = int(elapsed / 1000);
    if (scene == 4 && seconds >= 6)
        service.simulate("disconnect");
    else {
        service.tickReport(true);
        ++received;
    }
    // 普通模式统计本地仿真消息次数，按实际采样间隔换算。
    reportHz = 1000.0 / elapsedMs;
    rates.append(TrafficSample{elapsed, received * reportHz, sent * reportHz});
    while (rates.front().time < elapsed - 120000)
        rates.removeFirst();
    received = sent = 0;
    if (!service.virtualOnline()) {
        state = Lost;
        log("模拟连接中途断开", "错误");
    }
}

Values Simulation::errors(const Values &v) {
    Values e;
    static const QRegularExpression number(R"(^[-+]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)$)");
    static const QRegularExpression ip(
        R"(^(?:(?:[1-9]?[0-9]|1[0-9]{2}|2[0-4][0-9]|25[0-5])\.){3}(?:[1-9]?[0-9]|1[0-9]{2}|2[0-4][0-9]|25[0-5])$)");
    auto fail = [&](int i) { e[i] = "请输入有效值：" + rules[i]; };
    for (int i = 0; i < 9; ++i) {
        if (v[i].size() > 18 || v[i].trimmed() != v[i] ||
            !(i >= 3 && i <= 5 ? ip : number).match(v[i]).hasMatch())
            fail(i);
    }
    if (qAbs(v[0].toDouble()) > 180)
        fail(0);
    if (qAbs(v[1].toDouble()) > 90)
        fail(1);
    if (v[2].toDouble() < -500 || v[2].toDouble() > 10000)
        fail(2);
    if (v[4] == "0.0.0.0" || v[4] == "255.255.255.255")
        fail(4);
    if (v[3] == v[5])
        e[5] = "网关不能与虚拟 IP 相同";
    if (v[5] == "0.0.0.0")
        fail(5);
    if (v[6].toUInt() == 0 || v[6].toUInt() > 65535 || v[6].startsWith('+'))
        fail(6);
    auto p = profile(v);
    switch (NetworkSpec::validate(p.network)) {
    case ConfigError::address:
        fail(3);
        break;
    case ConfigError::mask:
        fail(4);
        break;
    case ConfigError::gateway:
        if (e[5].isEmpty())
            e[5] = "请使用同一网段内的有效网关";
        break;
    case ConfigError::port:
        fail(6);
        break;
    default:
        break;
    }
    for (int i = 7; i <= 8; ++i) {
        Store zone;
        if (v[i].toDouble() >= 360)
            fail(i);
        else if (e[i].isEmpty() && zone.apply(v[i].toStdString(), "0") != Result::applied)
            e[i] = "请输入非负角度，最多两位小数";
    }
    if (e[7].isEmpty() && v[7].toDouble() == v[8].toDouble())
        fail(8);
    return e;
}
int Simulation::differences(const Values &a, const Values &b, int g) {
    int n = 0;
    for (int i = g < 0 ? 0 : offsets[g]; i < (g < 0 ? 9 : offsets[g + 1]); ++i)
        n += a[i] != b[i];
    return n;
}
bool Simulation::save(int g) {
    if (g < -1 || g >= 3)
        return false;
    auto next = saved;
    QStringList changed;
    for (int i = g < 0 ? 0 : offsets[g]; i < (g < 0 ? 9 : offsets[g + 1]); ++i) {
        if (draft[i] != saved[i])
            changed << simulationLabels[i];
        next[i] = draft[i];
    }
    if (changed.isEmpty() || !persist(next))
        return false;
    saved = next;
    log((g < 0 ? QString("所有参数") : pages[g + 2]) + "保存成功：" + changed.join("、"), "信息", "参数配置");
    return true;
}
bool Simulation::writeVirtual(int g, const Values &values) {
    auto p = profile(values);
    for (auto &x : p.position)
        if (!x.empty() && x.front() == '+')
            x.erase(0, 1);
    const auto result = g == 0   ? service.setPosition(p.position)
                        : g == 1 ? service.setNetwork(p.network)
                                 : service.setZone(p.zone[0], p.zone[1]);
    if (result.code)
        return false;
    const auto event = service.applyVirtual(static_cast<ParameterGroup>(g), "success");
    return event && event->kind == VirtualSession::Kind::success;
}

bool Simulation::applyVirtual(int g) {
    if (g < 0 || g >= 3)
        return false;
    if (!online() || !writeVirtual(g, saved)) {
        log(pages[g + 2] + "应用失败，请检查虚拟会话和日志目录。", "错误", "参数配置");
        return false;
    }
    ++sent;
    ++received;
    checks[g] = Check::Pending;
    log(pages[g + 2] + "已应用至虚拟端，请回读核对", "信息", "参数配置");
    return true;
}

bool Simulation::matches(int i) const {
    if (read[i].isEmpty())
        return false;
    if (i >= 3 && i <= 5)
        return saved[i] == read[i];
    return saved[i].toDouble() == read[i].toDouble();
}

int Simulation::mismatches(int group) const {
    int n = 0;
    for (int i = group < 0 ? 0 : offsets[group]; i < (group < 0 ? 9 : offsets[group + 1]); ++i)
        n += !matches(i);
    return n;
}

bool Simulation::readback(int group) {
    if (group < -1 || group >= 3)
        return false;
    const int first = group < 0 ? 0 : group;
    const int end = group < 0 ? 3 : group + 1;
    const QString name = group < 0 ? QString("全部参数") : pages[group + 2];
    auto failed = [&](const QString &reason) {
        for (int g = first; g < end; ++g)
            checks[g] = Check::Failed;
        log(name + "回读失败：" + reason + "，保留上次回读值", "错误", "参数配置");
        return false;
    };
    if (!online() || !service.virtualOnline())
        return failed("会话未连接");
    if (!service.logOk())
        return failed("日志不可写");
    ++sent;
    const auto replies = service.simulate(reply == Reply::Timeout ? "timeout" : "success");
    if (replies.empty() || replies.back().kind != VirtualSession::Kind::success)
        return failed(reply == Reply::Timeout ? "模拟超时（重试 3 次）" : "虚拟端未响应");

    ++received;
    // 只读虚拟副本，全部成功后一次替换，保留草稿和上次有效结果。
    auto next = read;
    for (int g = first; g < end; ++g) {
        const auto report = service.inspect(static_cast<ParameterGroup>(g));
        if (report.fields.size() != static_cast<size_t>(offsets[g+1] - offsets[g]))
            return failed("模拟数据不完整");
        for (int i = offsets[g]; i < offsets[g+1]; ++i) {
            const auto value = QString::fromStdString(report.fields.at(i - offsets[g]).sample);
            next[i] = g == 2 ? QString::number(value.toInt() / 100.0, 'g', 6) : value;
        }
        // 异常演示只修改此次响应，不写回虚拟端。
        if (reply == Reply::Different) {
            const int i = g == 0 ? 2 : g == 1 ? 6 : 8;
            int alternative = g == 0 ? 50 : g == 1 ? 8081 : 270;
            while (alternative == saved[i].toDouble() || (g == 2 && alternative == next[7].toDouble()))
                ++alternative;
            next[i] = QString::number(alternative);
        }
    }
    read = next;
    for (int g = first; g < end; ++g)
        checks[g] = Check::Ready;
    const int count = mismatches(group);
    log(name + (count ? QString("回读完成，%1 项差异").arg(count) : "回读完成，数据一致"),
        count ? "警告" : "信息", "参数配置");
    return true;
}
void Simulation::snapshot(QString name, const Values &values) {
    history.prepend({name, QDateTime::currentDateTime().toString("yyyy/M/d HH:mm:ss"), values});
}
bool Simulation::apply(int i) {
    if (i < 0 || i >= history.size() || draft != saved || history[i].values == saved)
        return false;
    auto next = history[i].values;
    if (!persist(next))
        return false;
    snapshot("应用前备份", saved);
    draft = saved = next;
    log("本地配置已更新，虚拟端未改变", "信息", "配置文件");
    return true;
}
QString Simulation::loadValues(const QString &file, Values &values) {
    QFile input(file);
    if (!input.open(QIODevice::ReadOnly))
        return "无法读取配置文件";
    auto raw = input.read(65537);
    if (raw.size() > 65536 || input.error() != QFile::NoError)
        return "文件读取失败或超过 64 KB";
    auto obj = QJsonDocument::fromJson(raw).object();
    if (obj.contains("format")) {
        Profile p;
        auto msg = p.load(file);
        if (!msg.isEmpty())
            return msg;
        for (int i = 0; i < 9; ++i)
            values[i] = QString::fromStdString(i < 3   ? p.position[i]
                                               : i < 7 ? p.network[i - 3]
                                                       : p.zone[i - 7]);
    } else {
        if (obj.size() != 9)
            return "请使用包含全部 9 项参数的 JSON 文件。";
        for (int i = 0; i < 9; ++i) {
            auto item = obj.value(simulationLabels[i]);
            values[i] = item.isDouble() ? QString::number(item.toDouble(), 'g', 16) : item.toString();
        }
    }
    auto e = errors(values);
    for (int i = 0; i < 9; ++i)
        if (!e[i].isEmpty())
            return simulationLabels[i] + "：" + e[i];
    return {};
}
QString Simulation::importFile(const QString &file) {
    Values values;
    auto error = loadValues(file, values);
    if (!error.isEmpty())
        return error;
    snapshot(QFileInfo(file).completeBaseName(), values);
    return {};
}
static bool writeFile(const QString &path, const QByteArray &bytes) {
    QSaveFile out(path);
    return out.open(QIODevice::WriteOnly) && out.write(bytes) == bytes.size() && out.commit();
}
static QByteArray encoded(const Values &v) {
    QJsonObject obj;
    for (int i = 0; i < 9; ++i)
        obj.insert(simulationLabels[i], v[i]);
    return QJsonDocument(obj).toJson();
}
QString Simulation::exportFile(const QString &file, int index) const {
    const auto &v = index < 0 ? saved : history.at(index).values;
    return writeFile(file, encoded(v)) ? QString() : "导出失败，请检查路径和写入权限";
}

void Simulation::restore() {
    if (storage.isEmpty()) {
        startupWarning = "找不到用户配置目录。";
        return;
    }
    const auto backup = storage + ".bak";
    if (!QFileInfo::exists(storage) && !QFileInfo::exists(backup))
        return;
    Values candidate;
    if (!loadValues(storage, candidate).isEmpty()) {
        if (!loadValues(backup, candidate).isEmpty()) {
            startupWarning = "本地配置读取失败，已使用内置默认值，原文件未改动。";
            return;
        }
        startupWarning = "本地配置读取失败，已恢复上一次有效备份。";
    }
    saved = draft = candidate;
    snapshot("启动配置", saved);
    log("已加载本地配置", "信息", "配置文件");
}

bool Simulation::persist(const Values &values) {
    const auto issues = errors(values);
    for (int i = 0; i < 9; ++i) {
        if (!issues[i].isEmpty()) {
            log(simulationLabels[i] + "：" + issues[i], "错误", "参数配置");
            return false;
        }
    }
    auto fail = [this] {
        log("保存失败，原配置已保留。请检查配置目录和写入权限。", "错误", "配置文件");
        return false;
    };
    if (storage.isEmpty() || !QDir().mkpath(QFileInfo(storage).absolutePath()))
        return fail();
    // 先保留上一份有效配置，再原子替换主文件。损坏文件单独保留。
    Values previous;
    if (QFileInfo::exists(storage) && !loadValues(storage, previous).isEmpty()) {
        auto suffix = QDateTime::currentDateTime().toString(".yyyyMMddHHmmsszzz.broken");
        if (!QFile::copy(storage, storage + suffix))
            return fail();
        previous = saved;
    } else if (!QFileInfo::exists(storage)) {
        previous = saved;
    }
    if (!writeFile(storage + ".bak", encoded(previous)) || !writeFile(storage, encoded(values)))
        return fail();
    return true;
}
bool Simulation::exportCsv(const QString &file, const QVector<Entry> &rows) {
    QByteArray csv("\xef\xbb\xbf");
    csv += QString("时间,等级,来源模块,日志内容,会话编号,运行模式\r\n").toUtf8();
    for (auto &row : rows) {
        QStringList parts;
        for (QString s : {row.time, row.level, row.source, row.message, row.session,
                          QString(row.demo ? "演示模式" : "普通离线")}) {
            auto v = s.trimmed();
            if (!v.isEmpty() && QString("=+-@").contains(v.front()))
                s.prepend('\'');
            parts << ('"' + s.replace("\"", "\"\"") + '"');
        }
        csv += parts.join(',').toUtf8() + "\r\n";
    }
    return writeFile(file, csv);
}
} // namespace radar::cfg
