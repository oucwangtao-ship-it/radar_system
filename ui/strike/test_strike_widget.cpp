#include "mock_strike_backend.h"
#include "radar_ppi_widget.h"
#include "strike_confirm_dialog.h"
#include "strike_widget.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QTableWidget>
#include <QTimer>

#include <cstdio>
#include <memory>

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

QPushButton* findButtonByText(QWidget* root, const QString& text) {
    for (auto* btn : root->findChildren<QPushButton*>()) {
        if (btn->text() == text) return btn;
    }
    return nullptr;
}

}  // namespace

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    using namespace radar::ui;

    const QString tmpLog = QDir::current().filePath(QStringLiteral("test_strike_widget_audit.log"));
    QFile::remove(tmpLog);

    {
        auto backend = std::make_unique<MockStrikeBackend>();
        const auto scenario = backend->loadScenarioTargets();

        // 1. 二次确认弹窗 PR #30 回归：无问号图标、等宽按钮、默认焦点锁定"取消"
        std::vector<ConfirmEntry> entries = {
            {QStringLiteral("打击单元 A"), scenario[0]},
            {QStringLiteral("打击单元 B"), scenario[1]},
        };
        StrikeConfirmDialog dlg(entries);
        CHECK(!(dlg.windowFlags() & Qt::WindowContextHelpButtonHint));

        QPushButton* cancelBtn  = findButtonByText(&dlg, QStringLiteral("取消"));
        QPushButton* confirmBtn = findButtonByText(&dlg, QStringLiteral("确认下发"));
        CHECK(cancelBtn != nullptr);
        CHECK(confirmBtn != nullptr);
        if (cancelBtn && confirmBtn) {
            CHECK(cancelBtn->width() == confirmBtn->width());
            CHECK(cancelBtn->height() == confirmBtn->height());
            CHECK(cancelBtn->width() == 112 && cancelBtn->height() == 36);
            CHECK(cancelBtn->isDefault());
            CHECK(!confirmBtn->isDefault());
        }

        // 2. StrikeWidget 工作台内嵌模式回归（隐藏小 PPI、演练注入与紧凑列）
        StrikeWidget widget(std::move(backend), tmpLog);
        widget.setEmbeddedPpiVisible(false);

        auto* ppi = widget.findChild<RadarPpiWidget*>();
        CHECK(ppi != nullptr);
        if (ppi) {
            CHECK(ppi->isHidden());
            auto* ppiTimer = ppi->findChild<QTimer*>();
            CHECK(ppiTimer != nullptr && !ppiTimer->isActive());
        }
        bool anySimToggleVisible = false;
        for (auto* btn : widget.findChildren<QPushButton*>()) {
            if (btn->objectName() == QStringLiteral("SimToggleBtn") && !btn->isHidden()) {
                anySimToggleVisible = true;
            }
        }
        CHECK(!anySimToggleVisible);

        auto* table = widget.findChild<QTableWidget*>();
        CHECK(table != nullptr);
        if (table) {
            CHECK(table->columnCount() == 6);
            CHECK(table->isColumnHidden(3));
            CHECK(table->horizontalScrollBarPolicy() == Qt::ScrollBarAlwaysOff);
            CHECK(table->rowCount() == static_cast<int>(scenario.size()));
        }

        // 3. 外部雷达状态文本透传与断链审计不含内部报文 ID
        widget.setRadarStateText(QStringLiteral("跟踪中"));
        bool foundTrackState = false;
        for (auto* lbl : widget.findChildren<QLabel*>()) {
            if (lbl->objectName() == QStringLiteral("StatusVal") &&
                lbl->text() == QStringLiteral("跟踪中")) {
                foundTrackState = true;
                break;
            }
        }
        CHECK(foundTrackState);

        widget.setRadarOnline(false);
        auto* audit = widget.findChild<QPlainTextEdit*>(QStringLiteral("AuditView"));
        CHECK(audit != nullptr);
        if (audit) {
            CHECK(!audit->toPlainText().contains(QStringLiteral("0x3002")));
            CHECK(audit->toPlainText().contains(QStringLiteral("雷达数据链路中断")));
        }
        widget.setRadarOnline(true);

        // 4. 自动分组 + 高频 setTargets() 幂等刷新 + 掉批/失活自动移出未下发编组
        QPushButton* autoBtn = findButtonByText(&widget, QStringLiteral("自动分组"));
        CHECK(autoBtn != nullptr);
        if (autoBtn) autoBtn->click();

        // 模拟 200 ms 高频刷新：相同批号轻微更新，行数与选中态稳定
        auto updated = scenario;
        updated[0].range_m -= 25.0f;
        widget.selectTrack(updated[1].track_id);
        widget.setTargets(updated);
        if (table) {
            CHECK(table->rowCount() == static_cast<int>(updated.size()));
        }

        // 模拟首目标彻底消失、次目标失活 -> 均应从未下发单元编组中自动清理
        std::vector<ThreatScoredTarget> pruned(updated.begin() + 1, updated.end());
        pruned[0].alive = false;
        widget.setTargets(pruned);

        const QString vanishedTag = QStringLiteral("#%1").arg(updated[0].track_id);
        const QString deadTag     = QStringLiteral("#%1").arg(pruned[0].track_id);
        bool ghostInCards = false;
        for (auto* lbl : widget.findChildren<QLabel*>()) {
            if (lbl->objectName() == QStringLiteral("UnitTargetRow")) {
                if (lbl->text().contains(vanishedTag) || lbl->text().contains(deadTag)) {
                    ghostInCards = true;
                }
            }
        }
        CHECK(!ghostInCards);
    }

    QFile::remove(tmpLog);

    std::printf("----------------------------------------\n");
    std::printf("通过 %d 项，失败 %d 项\n", g_passed, g_failed);
    if (g_failed == 0) {
        std::printf("打击界面控件回归自测：全部通过\n");
        return 0;
    }
    return 1;
}
