#include "audit_logger.h"

#include <QDateTime>
#include <QFileInfo>
#include <QDir>

namespace radar::ui {

namespace {

QString levelTag(AuditLevel level) {
    switch (level) {
    case AuditLevel::Info:  return QStringLiteral("INFO");
    case AuditLevel::Warn:  return QStringLiteral("WARN");
    case AuditLevel::Error: return QStringLiteral("ERR ");
    }
    return QStringLiteral("INFO");
}

}  // namespace

AuditLogger::AuditLogger(const QString& filePath, QObject* parent)
    : QObject(parent) {
    open(filePath);
}

AuditLogger::~AuditLogger() {
    if (file_.isOpen()) {
        file_.flush();
        file_.close();
    }
}

bool AuditLogger::open(const QString& filePath) {
    if (file_.isOpen()) {
        file_.flush();
        file_.close();
    }
    file_path_ = filePath;

    const QFileInfo fi(filePath);
    if (!fi.dir().exists()) {
        fi.dir().mkpath(QStringLiteral("."));
    }

    file_.setFileName(filePath);
    return file_.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text);
}

QString AuditLogger::log(AuditLevel level,
                         const QString& action,
                         const QString& unitText,
                         const QString& targetText,
                         const QString& detail) {
    const QString ts = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    const QString line = QStringLiteral("%1 [%2] %3 | 单元:%4 | 目标:%5 | %6")
                             .arg(ts,
                                  levelTag(level),
                                  action,
                                  unitText.isEmpty() ? QStringLiteral("-") : unitText,
                                  targetText.isEmpty() ? QStringLiteral("-") : targetText,
                                  detail);

    if (file_.isOpen()) {
        QByteArray utf8 = line.toUtf8();
        utf8.append('\n');
        file_.write(utf8);
        file_.flush();
    }

    emit entryAdded(static_cast<int>(level), line);
    return line;
}

}  // namespace radar::ui
