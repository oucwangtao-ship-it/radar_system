// radar_strike_live —— B 的真态势 + E 的目标打击控制台联调入口
// 启动后监听 radar_sim 的 0x3001/0x3002 上报端口，把真航迹经威胁排序 V0.1
// 注入 StrikeWidget::setTargets / setRadarOnline，替换 MockStrikeBackend 的假想定。
#include "live_strike_backend.h"
#include "strike_widget.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QHostAddress>
#include <QMainWindow>
#include <QMessageBox>
#include <QTimer>

#include <memory>

int main(int argc, char* argv[]) {
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(
        Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
#endif

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("iEye 真态势目标打击控制台（联调）"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("B 真态势 + E 打击界面联调入口"));
    parser.addHelpOption();
    QCommandLineOption addrOpt({"a", "addr"}, QStringLiteral("监听地址"), QStringLiteral("address"), QStringLiteral("127.0.0.1"));
    QCommandLineOption portOpt({"p", "port"}, QStringLiteral("监听 0x3001/0x3002 的 UDP 端口"), QStringLiteral("port"), QStringLiteral("6281"));
    QCommandLineOption logOpt({"l", "log"}, QStringLiteral("审计日志路径"), QStringLiteral("path"),
                              QDir::current().filePath(QStringLiteral("strike_audit.log")));
    parser.addOption(addrOpt);
    parser.addOption(portOpt);
    parser.addOption(logOpt);
    parser.process(app);

    bool portOk = false;
    const quint16 port = static_cast<quint16>(parser.value(portOpt).toUInt(&portOk, 0));
    if (!portOk || port == 0) {
        QMessageBox::critical(nullptr, QStringLiteral("参数错误"), QStringLiteral("端口不合法"));
        return 2;
    }
    const QHostAddress addr(parser.value(addrOpt));
    if (addr.isNull()) {
        QMessageBox::critical(nullptr, QStringLiteral("参数错误"), QStringLiteral("监听地址不合法"));
        return 2;
    }

    auto backend = std::make_unique<radar::sim::LiveStrikeBackend>(port, addr);
    QString err;
    if (!backend->start(&err)) {
        QMessageBox::critical(nullptr, QStringLiteral("绑定失败"),
                              QStringLiteral("无法监听 %1:%2：%3").arg(addr.toString()).arg(port).arg(err));
        return 1;
    }

    QMainWindow win;
    win.setWindowTitle(QStringLiteral("iEye 反无人机系统 — 真态势联调（radar_sim → 威胁排序 → 打击控制台）"));
    win.setMinimumSize(920, 560);
    auto* backendPtr = backend.get();
    auto* widget = new radar::ui::StrikeWidget(std::move(backend), parser.value(logOpt), &win);
    // 后端 move 给界面后，必须把真态势/链路信号接到界面；否则界面停留在初始化时的 0 目标
    QObject::connect(backendPtr, &radar::sim::LiveStrikeBackend::targetsUpdated,
                     widget, &radar::ui::StrikeWidget::setTargets);
    QObject::connect(backendPtr, &radar::sim::LiveStrikeBackend::radarOnlineChanged,
                     widget, &radar::ui::StrikeWidget::setRadarOnline);
    win.setCentralWidget(widget);
    win.resize(1200, 740);
    win.show();

    return app.exec();
}
