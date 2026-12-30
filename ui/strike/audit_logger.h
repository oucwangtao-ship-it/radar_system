#pragma once

#include <QFile>
#include <QObject>
#include <QString>

namespace radar::ui {

enum class AuditLevel {
    Info,
    Warn,
    Error,
};

// 双写审计日志：发信号给 UI 面板，并逐行 flush 写入 strike_audit.log
class AuditLogger : public QObject {
    Q_OBJECT

public:
    explicit AuditLogger(const QString& filePath = QStringLiteral("strike_audit.log"),
                         QObject* parent = nullptr);
    ~AuditLogger() override;

    bool open(const QString& filePath);
    QString filePath() const { return file_path_; }
    bool isFileOpen() const { return file_.isOpen(); }

    QString log(AuditLevel level,
                const QString& action,
                const QString& unitText,
                const QString& targetText,
                const QString& detail);

signals:
    void entryAdded(int level, const QString& formattedLine);

private:
    QString file_path_;
    QFile   file_;
};

}  // namespace radar::ui
