#include "strike_style.h"
#include "workbench_window.h"

#include <QApplication>
#include <QGuiApplication>
#include <QScreen>

int main(int argc, char* argv[]) {
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(
        Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
#endif

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("iEye 反无人机雷达综合工作台"));
    app.setStyleSheet(radar::ui::strikeStyleSheet());

    WorkbenchWindow win;
    if (const QScreen* screen = QGuiApplication::primaryScreen()) {
        const QRect avail = screen->availableGeometry();
        win.resize(avail.width() - 40, avail.height() - 50);
        win.move(avail.x() + 20, avail.y() + 20);
    } else {
        win.resize(1440, 860);
    }
    win.show();
    return app.exec();
}
