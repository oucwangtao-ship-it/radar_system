#pragma once
// ---------------------------------------------------------------------------
// 底部状态条：把 0x3002 的关键字段做成分段式仪表条（状态 / 探测范围 / 频点 /
// 静默区 / 目标数 / 报文速率 / 丢包 / 链路）。自绘而非堆 QLabel，保证对齐稳定。
// ---------------------------------------------------------------------------
#include "model/scene.h"

#include <QWidget>

namespace radar::display {

class StatusStrip : public QWidget {
    Q_OBJECT

public:
    explicit StatusStrip(QWidget* parent = nullptr);

    void setScene(const Scene& scene, qint64 nowMs);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    struct Chip {
        QString label;
        QString value;
        QColor  accent;
        bool    alert = false;
    };

    QVector<Chip> buildChips(qint64 nowMs) const;

    Scene  scene_;
    qint64 nowMs_ = 0;
};

}  // namespace radar::display
