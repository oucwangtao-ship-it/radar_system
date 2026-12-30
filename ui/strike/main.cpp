#include "mock_strike_backend.h"
#include "strike_style.h"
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

int main(int argc, char* argv[]) {
    // 禁用 Qt 5.14+ 默认的整数倍四舍五入（150% -> 200%），精确跟随 Windows 实际缩放比例
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#if QT_VERSION >= QT_VERSION_CHECK(5, 10, 0)
    QCoreApplication::setAttribute(Qt::AA_DisableWindowContextHelpButton);
#endif
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(
        Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
#endif

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("iEye 目标打击控制台"));
    app.setStyleSheet(radar::ui::strikeStyleSheet());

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
