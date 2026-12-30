#include "audit_logger.h"
#include "mock_strike_backend.h"

#include <QDir>
#include <QFile>
#include <cmath>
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

    // 1. 威胁排序降序与四维分项口径验证（TC-UI-005）
    CHECK(targets.size() >= 6);
    int highCnt = 0;
    int midCnt  = 0;
    int lowCnt  = 0;
    for (std::size_t i = 0; i < targets.size(); ++i) {
        const auto& t = targets[i];
        CHECK(t.score_range >= 0.0 && t.score_range <= 35.0);
        CHECK(t.score_speed >= 0.0 && t.score_speed <= 25.0);
        CHECK(t.score_heading >= 0.0 && t.score_heading <= 25.0);
        CHECK(t.score_alt >= 0.0 && t.score_alt <= 15.0);
        const double sum = t.score_range + t.score_speed + t.score_heading + t.score_alt;
        CHECK(std::fabs(sum - t.score_total) <= 0.15);
        if (t.score_total >= 75.0) ++highCnt;
        else if (t.score_total >= 50.0) ++midCnt;
        else ++lowCnt;
        if (i > 0) {
            CHECK(targets[i - 1].score_total >= targets[i].score_total);
        }
    }
    CHECK(highCnt >= 2 && midCnt >= 2 && lowCnt >= 1);
    CHECK(threatLevelLabel(75.0) == QStringLiteral("高"));
    CHECK(threatLevelLabel(74.9) == QStringLiteral("中"));
    CHECK(threatLevelLabel(45.0) == QStringLiteral("中"));
    CHECK(threatLevelLabel(44.9) == QStringLiteral("低"));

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

    // 2b. 失活目标不参与自动分组，不可用单元不分配
    auto mixedTargets = targets;
    mixedTargets[0].alive = false;
    auto partialUnits = units;
    partialUnits[1].available = false;
    auto partialGroups = backend.computeGroups(mixedTargets, partialUnits);
    CHECK(partialGroups[1].track_ids.empty());
    bool deadAssigned = false;
    int partialTotal  = 0;
    for (const auto& g : partialGroups) {
        partialTotal += static_cast<int>(g.track_ids.size());
        for (uint16_t id : g.track_ids) {
            if (id == mixedTargets[0].track_id) deadAssigned = true;
        }
    }
    CHECK(!deadAssigned);
    CHECK(partialTotal == 5);  // 单元 A(3) + 单元 C(2) = 5（7 批存活中取前 5）

    // 2c. 12 批超容场景：总容量 8，不得超容且优先分配最高威胁前 8 批
    auto overflowTargets = targets;
    for (int k = 0; k < 4; ++k) {
        ThreatScoredTarget extra = targets.back();
        extra.track_id    = static_cast<uint16_t>(2001 + k);
        extra.score_total = 10.0 - k;
        overflowTargets.push_back(extra);
    }
    auto overflowGroups = backend.computeGroups(overflowTargets, units);
    int overflowAssigned = 0;
    for (std::size_t i = 0; i < units.size(); ++i) {
        const int sz = static_cast<int>(overflowGroups[i].track_ids.size());
        CHECK(sz <= units[i].max_capacity);
        overflowAssigned += sz;
    }
    CHECK(overflowAssigned == totalCap);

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

    // 3d. 混合批次下发：在线批成功、失活批与不存在批分别拦截
    StrikeAssignment aMix;
    aMix.unit_id   = units[0].unit_id;
    aMix.track_ids = {targets[1].track_id, targets[0].track_id, 9999};
    auto resMix = backend.dispatchStrike(aMix, true, lostTargets);
    CHECK(resMix.size() == 3);
    CHECK(resMix[0].result == 1);
    CHECK(resMix[1].result == -1);
    CHECK(resMix[2].result == -1);

    // 3e. seq 循环自增且跳过 0
    bool seqZeroSeen = false;
    for (int k = 0; k < 260; ++k) {
        auto r = backend.dispatchStrike(a1, true, targets);
        if (r[0].seq == 0) seqZeroSeen = true;
    }
    CHECK(!seqZeroSeen);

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

    // 4b. 空日志路径安全降级（不崩溃、不建文件）
    AuditLogger memOnly(QString{});
    CHECK(!memOnly.isFileOpen());
    memOnly.log(AuditLevel::Warn, QStringLiteral("链路拦截"), QStringLiteral("全部"),
                QStringLiteral("-"), QStringLiteral("离线拦截"));

    std::printf("----------------------------------------\n");
    std::printf("通过 %d 项，失败 %d 项\n", g_passed, g_failed);
    if (g_failed == 0) {
        std::printf("打击界面逻辑自测：全部通过\n");
        return 0;
    }
    return 1;
}
