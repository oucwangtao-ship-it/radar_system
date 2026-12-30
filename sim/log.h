#pragma once
// ---------------------------------------------------------------------------
// 日志：同时写 stderr 和文件，每写完一行立刻 flush。
//
// 为什么不直接用 qInfo：Qt 在 Windows 上没有检测到控制台时，会把 qDebug/qInfo
// 的输出去走 OutputDebugString —— 重定向到文件时文件是空的，联调时会误判
// "没收到包"。装一个自己的 message handler 就绕开了这个坑，还顺便把日志落了盘。
// ---------------------------------------------------------------------------
#include <QByteArray>
#include <QMessageLogContext>
#include <QString>
#include <QtGlobal>

#include <cstdio>
#include <ctime>

namespace radar::log {

namespace detail {
inline FILE* g_file = nullptr;

inline const char* levelTag(QtMsgType type) {
    switch (type) {
        case QtDebugMsg:    return "DEBUG";
        case QtInfoMsg:     return "INFO ";
        case QtWarningMsg:  return "WARN ";
        case QtCriticalMsg: return "ERROR";
        case QtFatalMsg:    return "FATAL";
    }
    return "INFO ";
}

inline void handler(QtMsgType type, const QMessageLogContext&, const QString& msg) {
    char stamp[32] = {0};
    const std::time_t now = std::time(nullptr);
    std::strftime(stamp, sizeof(stamp), "%H:%M:%S", std::localtime(&now));

    const QByteArray utf8 = msg.toUtf8();
    const char* tag = levelTag(type);

    std::fprintf(stderr, "%s [%s] %s\n", stamp, tag, utf8.constData());
    std::fflush(stderr);

    if (g_file != nullptr) {
        std::fprintf(g_file, "%s [%s] %s\n", stamp, tag, utf8.constData());
        std::fflush(g_file);
    }

    if (type == QtFatalMsg) {
        std::abort();
    }
}
}  // namespace detail

// logPath 传空字符串表示只输出到 stderr。返回是否成功打开了日志文件。
inline bool init(const QString& logPath = QStringLiteral("radar_sim.log")) {
    if (!logPath.isEmpty()) {
        detail::g_file = std::fopen(logPath.toLocal8Bit().constData(), "a");
    }
    qInstallMessageHandler(detail::handler);
    return !logPath.isEmpty() ? (detail::g_file != nullptr) : true;
}

inline void shutdown() {
    qInstallMessageHandler(nullptr);
    if (detail::g_file != nullptr) {
        std::fclose(detail::g_file);
        detail::g_file = nullptr;
    }
}

}  // namespace radar::log
