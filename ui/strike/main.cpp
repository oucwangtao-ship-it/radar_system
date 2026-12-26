#include "mock_strike_backend.h"
#include "strike_widget.h"

#include <QApplication>
#include <QDir>
#include <QFont>
#include <QGuiApplication>
#include <QMainWindow>
#include <QScreen>
#include <QTimer>
#include <QWindow>
#include <algorithm>
#include <memory>

namespace {

QString buildStyleSheet() {
    return QStringLiteral(R"(
* {
    font-family: "Microsoft YaHei UI", "Segoe UI", sans-serif;
    font-size: 13px;
    color: #E2E8F0;
}

QMainWindow, QDialog {
    background-color: #11151B;
}

QWidget#TopStatusBar {
    background-color: #161C24;
    border-bottom: 1px solid #26303D;
}

QFrame#PaneFrame {
    background-color: #161C24;
    border: 1px solid #26303D;
    border-radius: 4px;
}

QWidget#PaneHeader {
    background-color: #1B232E;
    border-bottom: 1px solid #26303D;
    border-top-left-radius: 4px;
    border-top-right-radius: 4px;
}

QLabel#PaneTitle {
    font-size: 13px;
    font-weight: 600;
    color: #F1F5F9;
}

QLabel#MutedLabel {
    color: #8A9BB0;
    font-size: 12px;
}

QLabel#StatusKey {
    color: #7E90A6;
    font-size: 12px;
}

QLabel#StatusVal {
    color: #E2E8F0;
    font-weight: 600;
    font-size: 12px;
}

QFrame#VDivider {
    background-color: #2A3544;
    max-width: 1px;
    min-width: 1px;
}

QFrame#HDivider {
    background-color: #26303D;
    max-height: 1px;
    min-height: 1px;
}

QSplitter::handle {
    background-color: #11151B;
}

QSplitter::handle:horizontal {
    width: 6px;
}

QSplitter::handle:vertical {
    height: 6px;
}

/* 表格 */
QTableWidget {
    background-color: #141A22;
    alternate-background-color: #18202A;
    border: none;
    selection-background-color: #203247;
    selection-color: #F8FAFC;
    outline: 0;
}

QTableWidget::item {
    padding: 4px 8px;
    border-bottom: 1px solid #1E2733;
}

QHeaderView::section {
    background-color: #1B232E;
    color: #93A5BA;
    font-size: 12px;
    font-weight: 600;
    padding: 6px 8px;
    border: none;
    border-bottom: 1px solid #2A3544;
}

/* 按钮 */
QPushButton {
    background-color: #222C3A;
    color: #E2E8F0;
    border: 1px solid #334154;
    border-radius: 3px;
    padding: 5px 12px;
    font-size: 12px;
}

QPushButton:hover {
    background-color: #2B3748;
    border-color: #465870;
}

QPushButton:pressed {
    background-color: #1C2430;
}

QPushButton:disabled {
    background-color: #1A2029;
    color: #556478;
    border-color: #252E3B;
}

QPushButton#PrimaryButton {
    background-color: #2563EB;
    border-color: #3B82F6;
    color: #FFFFFF;
    font-weight: 600;
}

QPushButton#PrimaryButton:hover {
    background-color: #3170F2;
}

QPushButton#DangerButton {
    background-color: #B93838;
    border-color: #D14B4B;
    color: #FFFFFF;
    font-weight: 600;
    padding: 8px 16px;
    font-size: 13px;
}

QPushButton#DangerButton:hover {
    background-color: #CC4141;
}

QPushButton#DangerButton:disabled {
    background-color: #262024;
    border-color: #3A2C30;
    color: #6B5B60;
}

QPushButton#SegmentedBtn {
    background-color: #161C24;
    border: 1px solid #2C3747;
    padding: 3px 10px;
    color: #93A5BA;
}

QPushButton#SegmentedBtn:checked {
    background-color: #243447;
    border-color: #3B82F6;
    color: #F1F5F9;
    font-weight: 600;
}

QPushButton#SimToggleBtn {
    background-color: transparent;
    border: 1px solid #334154;
    color: #93A5BA;
    padding: 3px 9px;
}

QPushButton#SimToggleBtn:checked {
    background-color: #3B1F24;
    border-color: #C94A4A;
    color: #F5A3A3;
}

QPushButton#MiniRemoveBtn {
    background-color: transparent;
    border: 1px solid #354254;
    color: #93A5BA;
    padding: 1px 7px;
    font-size: 11px;
}

QPushButton#MiniRemoveBtn:hover {
    border-color: #C94A4A;
    color: #F28B82;
}

/* 卡片与指标块 */
QFrame#UnitCard {
    background-color: #1A222C;
    border: 1px solid #2A3544;
    border-radius: 4px;
}

QFrame#MetricBox {
    background-color: #1A222C;
    border: 1px solid #263140;
    border-radius: 3px;
}

QLabel#MetricValue {
    font-family: "Consolas", "Cascadia Mono", monospace;
    font-size: 15px;
    font-weight: 600;
    color: #F1F5F9;
}

QLabel#MonoLabel {
    font-family: "Consolas", "Cascadia Mono", monospace;
    font-size: 12px;
}

QLabel#DetailTitle {
    font-size: 15px;
    font-weight: 600;
    color: #F8FAFC;
}

/* 进度条 */
QProgressBar {
    background-color: #11161D;
    border: 1px solid #263140;
    border-radius: 2px;
    text-align: center;
    height: 7px;
}

QProgressBar::chunk {
    background-color: #3B82F6;
    border-radius: 1px;
}

QProgressBar#CapBarNormal::chunk { background-color: #2DA46F; }
QProgressBar#CapBarWarn::chunk   { background-color: #D99B26; }
QProgressBar#CapBarFull::chunk   { background-color: #D14B4B; }

QComboBox {
    background-color: #1A222C;
    border: 1px solid #334154;
    border-radius: 3px;
    padding: 4px 10px;
    min-height: 22px;
}

QComboBox QAbstractItemView {
    background-color: #1B232E;
    border: 1px solid #334154;
    selection-background-color: #243447;
}

/* 审计日志区 */
QPlainTextEdit#AuditView {
    background-color: #10141A;
    border: none;
    font-family: "Consolas", "Cascadia Mono", monospace;
    font-size: 12px;
    color: #CBD5E1;
    padding: 6px 10px;
}

/* 二次确认弹窗 */
QFrame#ConfirmBanner {
    background-color: #1E1A1E;
    border: 1px solid #3D2A2E;
    border-left: 3px solid #D14B4B;
    border-radius: 3px;
}

QLabel#ConfirmTitle {
    font-size: 14px;
    font-weight: 600;
    color: #F8FAFC;
}

QScrollArea {
    background-color: transparent;
    border: none;
}

QScrollArea > QWidget > QWidget {
    background-color: transparent;
}

QScrollBar:vertical {
    background: #141A22;
    width: 8px;
    margin: 0;
}

QScrollBar::handle:vertical {
    background: #2E3A4A;
    border-radius: 4px;
    min-height: 24px;
}

QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
    height: 0;
}
)");
}

}  // namespace

int main(int argc, char* argv[]) {
    // 禁用 Qt 5.14+ 默认的整数倍四舍五入（150% -> 200%），精确跟随 Windows 实际缩放比例
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(
        Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
#endif

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("iEye 目标打击控制台"));
    app.setStyleSheet(buildStyleSheet());

    QMainWindow win;
    win.setWindowTitle(QStringLiteral("iEye 反无人机系统 — 态势与目标打击控制（任务 7）"));
    win.setMinimumSize(920, 560);

    const QString logPath = QDir::current().filePath(QStringLiteral("strike_audit.log"));
    auto backend = std::make_unique<radar::ui::MockStrikeBackend>();
    auto* strikeWidget = new radar::ui::StrikeWidget(std::move(backend), logPath, &win);
    win.setCentralWidget(strikeWidget);

    if (const QScreen* screen = QGuiApplication::primaryScreen()) {
        const QRect avail = screen->availableGeometry();
        const int targetW = std::min(1260, static_cast<int>(avail.width() * 0.90));
        const int targetH = std::min(780, static_cast<int>(avail.height() * 0.90));
        win.resize(std::max(win.minimumWidth(), targetW),
                   std::max(win.minimumHeight(), targetH));
        win.move(avail.x() + (avail.width() - win.width()) / 2,
                 avail.y() + (avail.height() - win.height()) / 2);
    } else {
        win.resize(1160, 700);
    }
    win.show();

    // 解决 Qt 5.15 Windows 双屏不同 DPI 拖动时 BackingStore 未及时重建导致的画面裁切
    if (QWindow* handle = win.windowHandle()) {
        QObject::connect(handle, &QWindow::screenChanged, &win, [&win](QScreen* newScreen) {
            QTimer::singleShot(40, &win, [&win, newScreen]() {
                if (newScreen) {
                    const QRect avail = newScreen->availableGeometry();
                    const int maxW = std::max(win.minimumWidth(), static_cast<int>(avail.width() * 0.94));
                    const int maxH = std::max(win.minimumHeight(), static_cast<int>(avail.height() * 0.94));
                    if (win.width() > maxW || win.height() > maxH) {
                        win.resize(std::min(win.width(), maxW), std::min(win.height(), maxH));
                    }
                }
                const QSize cur = win.size();
                win.resize(cur.width() + 1, cur.height());
                win.resize(cur);
                win.update();
            });
        });
    }

    return app.exec();
}
