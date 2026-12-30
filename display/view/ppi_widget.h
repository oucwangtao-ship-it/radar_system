#pragma once
// ---------------------------------------------------------------------------
// 圆形 PPI 显示控件（任务 4 主责产物）
//   - 静态层（圆盘 / 距离环 / 方位刻度）缓存在 QPixmap，只在尺寸变化时重绘
//   - 动态层（扫描线 + 余晖 + 目标点 + HUD）按 30 fps 重绘
// 北向 0°、顺时针为正，与 0x3001 的 azimuth 字段一致。
// ---------------------------------------------------------------------------
#include "model/scene.h"

#include <QPixmap>
#include <QHash>
#include <QImage>
#include <QPointF>
#include <QRectF>
#include <QVector>
#include <QWidget>

#include <deque>

class QPainter;
class QTimer;

namespace radar::display {

class PpiWidget : public QWidget {
    Q_OBJECT

public:
    explicit PpiWidget(QWidget* parent = nullptr);

    void     setScene(const Scene& scene, qint64 nowMs);
    void     setMaxRangeM(double meters);
    double   maxRangeM() const { return maxRangeM_; }
    void     setSelectedTrack(uint16_t trackId);
    uint16_t selectedTrack() const { return selected_; }
    double   fps() const { return fps_; }
    double   paintMs() const { return paintMs_; }

signals:
    void trackClicked(uint16_t trackId);

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;

private:
    void onFrame();
    void rebuildStatic();
    void buildGlowCache();
    QPixmap makeGlyphPixmap(uint8_t targetType, int level, bool alive) const;
    QPixmap makeLabelPixmap(uint16_t trackId, int level, bool alive) const;
    void drawTerrain(QPainter& p, const QPointF& center, double radius);
    void drawSweep(QPainter& p);
    void drawTracks(QPainter& p);
    void drawHudStatic(QPainter& p);   // 静态 HUD：烘进 staticLayer_，避免每帧排版
    void drawHud(QPainter& p);         // 动态 HUD：批数 / 帧率 / 单帧耗时

    QRectF  dialRect() const;
    QPointF dialCenter() const;
    double  dialRadius() const;

    Scene    scene_;
    qint64   nowMs_       = 0;
    qint64   lastFrameMs_ = 0;
    double   maxRangeM_   = 15000.0;
    double   sweepDeg_    = 0.0;
    double   fps_         = 0.0;
    double   paintMs_     = 0.0;
    uint16_t selected_    = 0;
    QPixmap  staticLayer_;
    // 地形底图只和随机种子有关，与量程/窗口尺寸无关：生成一次后长期复用，
    // 这样换量程、拖窗口都不会重新算噪声
    QImage   terrain_;
    // 目标光晕预烘焙：每帧只做一次贴图，避免 12 个径向渐变拖慢到 6 fps
    QPixmap  glowHigh_;
    QPixmap  glowMid_;
    QPixmap  glowLow_;
    QPixmap  glowLost_;
    // 机型图标与批号标签分别预烘焙：图标要按航向旋转，标签必须保持水平
    QHash<QString, QPixmap> glyphCache_;
    QHash<QString, QPixmap> labelCache_;
    QTimer*  timer_       = nullptr;
    QVector<QPair<uint16_t, QPointF>> hits_;
    // 用最近 1 s 内真实完成的重绘次数统计帧率，比按定时器间隔推算可靠
    std::deque<qint64> frameTimes_;
};

}  // namespace radar::display
