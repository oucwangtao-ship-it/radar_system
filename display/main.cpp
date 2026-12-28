// ---------------------------------------------------------------------------
// radar_display —— 雷达显示端入口
//   -p/--port  监听端口（默认 0x1889 = 6281，即 radar_sim 的上报目的端口）
//   -a/--addr  监听地址（默认 127.0.0.1）
// ---------------------------------------------------------------------------
#include "view/main_window.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDebug>
#include <QFont>
#include <QHostAddress>
#include <QPixmap>
#include <QTimer>

int main(int argc, char* argv[]) {
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling, true);
    QApplication::setAttribute(Qt::AA_UseHighDpiPixmaps, true);

    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("radar_display"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0"));

    QFont font(QStringLiteral("Microsoft YaHei UI"));
    font.setPointSizeF(9.0);
    app.setFont(font);

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("iEye 雷达显示端（PPI / 航迹 / 威胁排序）"));
    parser.addHelpOption();
    parser.addVersionOption();

    const QCommandLineOption addrOpt({"a", "addr"},
                                     QStringLiteral("监听地址，默认 127.0.0.1"),
                                     QStringLiteral("addr"),
                                     QStringLiteral("127.0.0.1"));
    const QCommandLineOption portOpt({"p", "port"},
                                     QStringLiteral("监听端口，默认 0x1889（6281）"),
                                     QStringLiteral("port"),
                                     QStringLiteral("0x1889"));
    // 自截图：给报告/答辩材料取证用，抓完即退出，避免依赖第三方截屏工具
    const QCommandLineOption shotOpt(QStringLiteral("shot"),
                                     QStringLiteral("启动 N 毫秒后把窗口存成 PNG 并退出"),
                                     QStringLiteral("file"));
    const QCommandLineOption shotDelayOpt(QStringLiteral("shot-delay"),
                                          QStringLiteral("自截图延迟毫秒数，默认 6000"),
                                          QStringLiteral("ms"),
                                          QStringLiteral("6000"));
    const QCommandLineOption statsOpt(QStringLiteral("stats"),
                                      QStringLiteral("每秒追加一行渲染性能记录到 CSV"),
                                      QStringLiteral("file"));
    parser.addOption(addrOpt);
    parser.addOption(portOpt);
    parser.addOption(shotOpt);
    parser.addOption(shotDelayOpt);
    parser.addOption(statsOpt);
    parser.process(app);

    bool portOk = false;
    const quint16 port = parser.value(portOpt).toUShort(&portOk, 0);
    if (!portOk) {
        qCritical("端口参数不合法：%s", qPrintable(parser.value(portOpt)));
        return 2;
    }

    const QHostAddress addr(parser.value(addrOpt));
    if (addr.isNull()) {
        qCritical("地址参数不合法：%s", qPrintable(parser.value(addrOpt)));
        return 2;
    }

    radar::display::MainWindow window;
    if (parser.isSet(shotOpt)) {
        // 自截图时置顶，避免窗口被其它程序遮挡后 Windows 触发遮挡剔除，
        // 导致测到的帧率失真（被遮挡时可能只有 1 fps）
        window.setWindowFlag(Qt::WindowStaysOnTopHint, true);
    }
    window.show();
    window.startReceiver(port, addr);

    if (parser.isSet(statsOpt)) {
        window.startPerfLog(parser.value(statsOpt));
    }

    if (parser.isSet(shotOpt)) {
        const QString path = parser.value(shotOpt);
        const int delay = parser.value(shotDelayOpt).toInt();
        QTimer::singleShot(delay > 0 ? delay : 6000, &window, [&window, path]() {
            const QPixmap shot = window.grab();
            if (shot.save(path)) {
                qInfo("自截图已保存：%s (%dx%d)", qPrintable(path),
                      shot.width(), shot.height());
            } else {
                qCritical("自截图保存失败：%s", qPrintable(path));
            }
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
