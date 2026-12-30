#include "simulation.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <iostream>
#define CHECK(expr)                                                                                          \
    do {                                                                                                     \
        if (!(expr)) {                                                                                       \
            std::cerr << __LINE__ << ": " << #expr;                                                          \
            return 1;                                                                                        \
        }                                                                                                    \
    } while (false)
using namespace radar::cfg;
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    auto cwd = QDir::currentPath();
    QTemporaryDir temp;
    CHECK(temp.isValid() && QDir::setCurrent(temp.path()));
    {
        Simulation m(temp.filePath("offline.json"));
        CHECK(m.checks[0] == Simulation::Check::Pending && m.read[0].isEmpty());
        CHECK(m.online() && m.readback() && m.saved == m.read);
        CHECK(!m.demo && m.seconds == 0 && m.rates.isEmpty() && m.sessionId() == "SIM-001");
        m.tick(1250);
        CHECK(m.seconds == 1 && m.reportHz == 0.8 && m.rates.last().rx == 1.6 && m.rates.last().tx == 0.8);
        m.tick(1800);
        CHECK(m.seconds == 3 && m.rates.last().tx == 0);
        m.draft[0] = "112";
        m.setDemo(true);
        CHECK(m.demo && m.seconds == 5028 && m.rates.isEmpty() && m.sessionId() == "DEMO-002");
        CHECK(m.events[1].sample && m.events[1].demo && m.events[1].message.startsWith("[示例]"));
        CHECK(m.exportCsv("demo.csv", m.events));
        QFile csv("demo.csv");
        CHECK(csv.open(QIODevice::ReadOnly));
        const auto content = QString::fromUtf8(csv.readAll());
        CHECK(content.contains("[示例]") && content.contains("DEMO-002") && content.contains("演示模式"));
        m.setDemo(false);
        CHECK(!m.demo && m.seconds == 0 && m.draft[0] == "112" && m.sessionId() == "SIM-003");
        for (const auto &entry : m.events)
            CHECK(!entry.sample);
        for (int i = 0; i < 150; ++i)
            m.tick();
        CHECK(m.rates.size() == 121);
        auto original = m.saved;
        m.draft[0] = "181";
        m.draft[6] = "0";
        m.draft[8] = m.draft[7];
        CHECK(!m.save(0) && !m.save(1) && !m.save(2));
        m.draft[0] = "-32.5";
        CHECK(m.save(0) && m.read != m.saved);
        m.draft[0] = "11";
        CHECK(m.readback(0) && m.read == original && m.mismatches(0) == 1 && m.draft[0] == "11");
        CHECK(m.applyVirtual(0) && m.checks[0] == Simulation::Check::Pending && m.read == original);
        CHECK(m.readback(0) && m.read == m.saved && m.draft[0] == "11");
        m.reply = Simulation::Reply::Different;
        CHECK(m.readback() && m.mismatches() == 3 && m.events.front().level == "警告");
        const auto previous = m.read;
        m.reply = Simulation::Reply::Timeout;
        CHECK(!m.readback() && m.read == previous && m.checks[1] == Simulation::Check::Failed);
        m.reply = Simulation::Reply::Normal;
        CHECK(m.readback(1) && !m.mismatches(1) && m.mismatches() == 2);
        CHECK(m.readback() && m.read == m.saved);
        m.draft = m.saved;
        m.draft[7] = "350.25";
        m.draft[8] = "10";
        CHECK(m.save(2) && m.applyVirtual(2) && m.readback() && m.read == m.saved);
        m.draft[4] = "255.0.255.0";
        CHECK(!m.save(1));
        m.draft[4] = "255.255.255.0";
        m.draft[5] = "192.168.3.2";
        CHECK(!m.save(1));
        m.draft[5] = "192.168.1.3";
        CHECK(m.save(1) && m.applyVirtual(1) && m.readback(1) && m.saved == m.read);
        CHECK(m.exportFile("profile.json", -1).isEmpty());
        m.draft[0] = "2";
        CHECK(!m.apply(0));
        m.draft = m.saved;
        CHECK(m.apply(0) && m.saved == original && m.history.size() == 2);
        CHECK(m.importFile("profile.json").isEmpty() && m.saved == original && m.apply(0) &&
              m.saved == m.read);
        QFile bad("bad.json");
        CHECK(bad.open(QIODevice::WriteOnly));
        bad.write(QByteArray(65537, 'a'));
        bad.close();
        CHECK(!m.importFile("bad.json").isEmpty());
        m.select(1);
        m.toggle();
        CHECK(m.state == Simulation::Retry);
        m.recover();
        CHECK(m.online());
        m.select(2);
        m.toggle();
        CHECK(m.state == Simulation::Timeout && !m.readback());
        m.select(3);
        m.toggle();
        CHECK(m.state == Simulation::Rejected);
        m.select(4);
        m.toggle();
        m.pause();
        m.tick();
        CHECK(m.seconds == 0);
        m.pause();
        for (int i = 0; i < 6; ++i)
            m.tick();
        CHECK(m.state == Simulation::Lost && !m.online());
        m.select(0);
        m.toggle();
        CHECK(m.online() && m.readback());
        CHECK(m.exportCsv("events.csv", m.events));
    }
    {
        const auto path = temp.filePath("restore.json");
        Simulation first(path);
        first.draft[0] = "121";
        first.draft[6] = "0";
        CHECK(first.save(0) && !first.save());
        Simulation second(path);
        CHECK(second.saved[0] == "121" && second.draft[6] == "8080");
        second.draft[6] = "9001";
        CHECK(second.save());
        QFile broken(path);
        CHECK(broken.open(QIODevice::WriteOnly));
        broken.write("{");
        broken.close();
        Simulation recovered(path);
        CHECK(!recovered.startupWarning.isEmpty() && recovered.saved == first.saved);
        CHECK(recovered.apply(recovered.history.size() - 1));
        Simulation restored(path);
        CHECK(restored.saved == restored.defaults && restored.startupWarning.isEmpty());
        Simulation blocked(temp.filePath("restore.json/blocked.json"));
        blocked.draft[0] = "123";
        CHECK(!blocked.save(0) && blocked.saved == blocked.defaults && blocked.draft[0] == "123");
    }
    CHECK(QDir::setCurrent(cwd));
}
