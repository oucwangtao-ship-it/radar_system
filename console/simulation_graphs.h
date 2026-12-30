#pragma once
#include "simulation.h"
#include <QIcon>
#include <QWidget>
#include <functional>
namespace radar::cfg {
QPixmap glyph(const QString &name, const QString &color, int size = 18);
class Traffic : public QWidget {
    int hover = -1;

  public:
    int seconds = 0, range = 60;
    bool running = true, demo = false;
    QVector<TrafficSample> rates;
    explicit Traffic(QWidget *parent = nullptr);
    void paintEvent(QPaintEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void leaveEvent(QEvent *) override;
};
class Preview : public QWidget {
    int drag = -1;

  public:
    int group;
    Values values;
    QString error;
    std::function<void(int, QString)> edit;
    explicit Preview(int g) : group(g) { setMouseTracking(true); }
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override { drag = -1; }
};
class Spectrum : public QWidget {
  public:
    bool ghz = true;
    int selected = 4, hover = -1;
    std::function<void()> changed;
    Spectrum() {
        setMouseTracking(true);
        setCursor(Qt::PointingHandCursor);
    }
    QString value(int index) const;
    void paintEvent(QPaintEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void leaveEvent(QEvent *) override {
        hover = -1;
        update();
    }
    void mousePressEvent(QMouseEvent *) override;
};
} // namespace radar::cfg
