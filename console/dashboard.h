#pragma once
#include <QWidget>
#include <QComboBox>
#include <QTimer>

class QVBoxLayout;
class QBoxLayout;
class QLabel;

namespace radar::cfg {
QString dashboardStyle();
bool confirmProfileImport(QWidget* parent);
QWidget* metricIcon(int index);
class Selector final : public QComboBox {
protected:
    void paintEvent(QPaintEvent* event) override;
};
QVBoxLayout* panel(QBoxLayout* parent, int stretch = 0);
QLabel* heading(const QString& name);

// 标识仅装饰界面，动画与任务、通信定时器相互独立。
class SweepLogo final : public QWidget {
public:
    SweepLogo();
    void setMotion(bool enabled);
protected:
    void paintEvent(QPaintEvent*) override;
    void hideEvent(QHideEvent*) override;
    void showEvent(QShowEvent*) override;
private:
    QTimer timer_;
    int angle_ = 32;
    bool motion_ = true;
};
}
