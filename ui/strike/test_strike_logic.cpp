#include "audit_logger.h"
#include "mock_strike_backend.h"

#include <QDir>
#include <QFile>
#include <cstdio>

namespace {

int g_passed = 0;
int g_failed = 0;

void check(bool cond, const char* expr, int line) {
    if (cond) {
        ++g_passed;
    } else {
        ++g_failed;
        std::printf("[FAIL] line %d: %s\n", line, expr);
    }
}

#define CHECK(expr) check((expr), #expr, __LINE__)

}  // namespace

int main() {
    using namespace radar::ui;

    MockStrikeBackend backend;
    auto targets = backend.loadScenarioTargets();
    auto units   = backend.loadStrikeUnits();

    // 1. 威胁排序降序验证（TC-UI-005）
    CHECK(targets.size() >= 6);
    for (std::size_t i = 1; i < targets.size(); ++i) {
        CHECK(targets[i - 1].score_total >= targets[i].score_total);
    }

    // 2. 容量约束贪心分组验证（TC-UI-006）
    auto groups = backend.computeGroups(targets, units);
    CHECK(groups.size() == units.size());
    int totalAssigned = 0;
    int totalCap      = 0;
    for (std::size_t i = 0; i < units.size(); ++i) {
        const int assigned = static_cast<int>(groups[i].track_ids.size());
        CHECK(assigned <= units[i].max_capacity);
        totalAssigned += assigned;
        totalCap += units[i].max_capacity;
    }
    CHECK(totalAssigned == (static_cast<int>(targets.size()) < totalCap
                                ? static_cast<int>(targets.size())
                                : totalCap));

    // 3. 正常下发与异常拦截（TC-UI-007）
    StrikeAssignment a1;
    a1.unit_id   = units[0].unit_id;
    a1.track_ids = {targets[0].track_id};

    // 3a. 断链拦截
    auto resOffline = backend.dispatchStrike(a1, false, targets);
    CHECK(resOffline.size() == 1);
    CHECK(resOffline[0].result < 0);

    // 3b. 目标丢失拦截
    auto lostTargets = targets;
    lostTargets[0].alive = false;
    auto resLost = backend.dispatchStrike(a1, true, lostTargets);
    CHECK(resLost.size() == 1);
    CHECK(resLost[0].result < 0);

    // 3c. 正常在线下发
    auto resOk = backend.dispatchStrike(a1, true, targets);
    CHECK(resOk.size() == 1);
    CHECK(resOk[0].result == 1);

    // 4. 审计日志实时落盘验证（TC-NFR-004）
    const QString tmpLog = QDir::current().filePath(QStringLiteral("test_strike_audit_unit.log"));
    QFile::remove(tmpLog);
    {
        AuditLogger logger(tmpLog);
        CHECK(logger.isFileOpen());
        logger.log(AuditLevel::Info, QStringLiteral("模拟下发"),
                   QStringLiteral("打击单元 A"), QStringLiteral("#1001"),
                   QStringLiteral("result=1"));
    }
    QFile f(tmpLog);
    CHECK(f.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString content = QString::fromUtf8(f.readAll());
    CHECK(content.contains(QStringLiteral("[INFO]")));
    CHECK(content.contains(QStringLiteral("#1001")));
    f.close();
    QFile::remove(tmpLog);

    std::printf("----------------------------------------\n");
    std::printf("通过 %d 项，失败 %d 项\n", g_passed, g_failed);
    if (g_failed == 0) {
        std::printf("打击界面逻辑自测：全部通过\n");
        return 0;
    }
    return 1;
}
