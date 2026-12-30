#pragma once
#include "console_service.h"
#include <QStringList>
#include <QVector>
namespace radar::cfg {
using Values = std::array<QString, 9>;
extern const Values simulationLabels, units, rules;
extern const QStringList pages, scenes;
constexpr int offsets[] = {0, 3, 7, 9};
struct Snapshot {
    QString name, time;
    Values values;
};
struct Entry {
    QString time, level, source, message, session;
    bool demo = false, sample = false;
};
struct TrafficSample {
    qint64 time;
    double rx, tx;
};
struct Simulation {
    ConsoleService service{"offline-ui"};
    const Values defaults{"116.397128", "39.916527", "48.0", "192.168.1.100", "255.255.255.0", "192.168.1.1",
                 "8080",       "215",       "250"};
    Values saved = defaults, draft = saved, read{};
    const QString storage;
    QString startupWarning;
    QVector<Snapshot> history;
    QVector<Entry> events;
    int scene = 0, seconds = 0;
    bool demo = false;
    double reportHz = 0;
    QVector<TrafficSample> rates;
    QString sessionId() const;
    void setDemo(bool enabled);
    enum State { Idle, Running, Paused, Retry, Timeout, Rejected, Lost };
    State state = Running;
    explicit Simulation(QString path = {});
    ~Simulation();
    bool online() const { return state == Running || state == Paused; }
    QString status() const;
    void log(QString message, QString level = "信息", QString source = "虚拟会话");
    void select(int index);
    void toggle();
    void recover();
    void pause();
    void tick(qint64 elapsedMs = 1000);
    static Values errors(const Values &v);
    static int differences(const Values &a, const Values &b, int group = -1);
    bool save(int group = -1);
    enum class Reply { Normal, Different, Timeout };
    enum class Check { Ready, Pending, Failed };
    Reply reply = Reply::Normal;
    std::array<Check, 3> checks{};
    bool applyVirtual(int group);
    bool readback(int group = -1);
    int mismatches(int group = -1) const;
    bool matches(int field) const;
    void snapshot(QString name, const Values &values);
    bool apply(int index);
    QString importFile(const QString &file);
    QString exportFile(const QString &file, int index) const;
    static bool exportCsv(const QString &file, const QVector<Entry> &rows);

  private:
    int serial = 1, received = 0, sent = 0;
    qint64 elapsed = 0;
    void resetClock(int initial = 0);
    static QString loadValues(const QString &file, Values &values);
    bool persist(const Values &values);
    void restore();
    bool writeVirtual(int group, const Values &values);
};
} // namespace radar::cfg
