#include "ppi_widget.h"

#include "model/ppi_math.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QConicalGradient>
#include <QFontMetricsF>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QCoreApplication>
#include <QRadialGradient>
#include <QTimer>

#include <algorithm>

namespace radar::display {

namespace {

// 深色雷达盘配色：低饱和背景 + 单一强调色，避免"五颜六色的黑"
const QColor kPageBg    (0x05, 0x08, 0x0D);
const QColor kDialCore  (0x0B, 0x18, 0x26);
const QColor kDialEdge  (0x06, 0x0B, 0x12);
const QColor kAccent    (0x2F, 0xD8, 0xFF);
const QColor kTextMain  (0xD7, 0xE6, 0xF5);
const QColor kTextDim   (0x6F, 0x87, 0x9E);
const QColor kHigh      (0xFF, 0x4D, 0x5E);
const QColor kMid       (0xFF, 0xB0, 0x20);
const QColor kLow       (0x35, 0xE0, 0xA1);
const QColor kLost      (0x6B, 0x7C, 0x8E);

QColor withAlpha(const QColor& c, int a) {
    QColor out = c;
    out.setAlpha(std::clamp(a, 0, 255));
    return out;
}

QColor threatColor(int level) {
    if (level >= 2) return kHigh;
    if (level == 1) return kMid;
    return kLow;
}

QFont monoFont(double pt, bool bold = true) {
    QFont f(QStringLiteral("Consolas"));
    f.setStyleHint(QFont::Monospace);
    f.setPointSizeF(pt);
    f.setBold(bold);
    return f;
}

QFont uiFont(double pt, bool bold = false) {
    QFont f(QStringLiteral("Microsoft YaHei UI"));
    f.setStyleHint(QFont::SansSerif);
    f.setPointSizeF(pt);
    f.setBold(bold);
    return f;
}

// ---------------------------------------------------------------------------
// 程序化地形噪声：用来生成"地图感"底图。
// 不联网、不读瓦片、不依赖任何外部素材，答辩现场断网也能出图；
// 注意这是示意地形，不是真实地理数据，讲解时不能说成"实际地图"。
// ---------------------------------------------------------------------------
inline double fadeCurve(double t) { return t * t * (3.0 - 2.0 * t); }

inline double hash01(int x, int y, int seed) {
    quint32 h = static_cast<quint32>(x) * 374761393u
              + static_cast<quint32>(y) * 668265263u
              + static_cast<quint32>(seed) * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= (h >> 16);
    return static_cast<double>(h & 0x00FFFFFFu) / static_cast<double>(0x00FFFFFF);
}

double valueNoise(double x, double y, int seed) {
    const int    xi = static_cast<int>(std::floor(x));
    const int    yi = static_cast<int>(std::floor(y));
    const double tx = fadeCurve(x - xi);
    const double ty = fadeCurve(y - yi);
    const double v00 = hash01(xi, yi, seed);
    const double v10 = hash01(xi + 1, yi, seed);
    const double v01 = hash01(xi, yi + 1, seed);
    const double v11 = hash01(xi + 1, yi + 1, seed);
    const double a = v00 + (v10 - v00) * tx;
    const double b = v01 + (v11 - v01) * tx;
    return a + (b - a) * ty;
}

double fbm(double x, double y, int octaves, int seed) {
    double sum = 0.0, amp = 0.5, freq = 1.0, norm = 0.0;
    for (int i = 0; i < octaves; ++i) {
        sum  += amp * valueNoise(x * freq, y * freq, seed + i * 17);
        norm += amp;
        amp  *= 0.5;
        freq *= 2.0;
    }
    return (norm > 0.0) ? sum / norm : 0.0;
}

}  // namespace

PpiWidget::PpiWidget(QWidget* parent) : QWidget(parent) {
    setMinimumSize(420, 420);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setAttribute(Qt::WA_OpaquePaintEvent, true);

    timer_ = new QTimer(this);
    timer_->setTimerType(Qt::PreciseTimer);
    timer_->setInterval(33);   // 渲染限 30 fps，与 50 Hz 报文解耦
    connect(timer_, &QTimer::timeout, this, &PpiWidget::onFrame);
    timer_->start();

    buildGlowCache();
}

void PpiWidget::buildGlowCache() {
    auto make = [this](const QColor& color, double diameter) {
        const qreal dpr = devicePixelRatioF() > 0.0 ? devicePixelRatioF() : 1.0;
        QPixmap pm(QSize(static_cast<int>(diameter * dpr), static_cast<int>(diameter * dpr)));
        pm.setDevicePixelRatio(dpr);
        pm.fill(Qt::transparent);

        QPainter g(&pm);
        g.setRenderHint(QPainter::Antialiasing, true);
        QRadialGradient rg(QPointF(diameter / 2.0, diameter / 2.0), diameter / 2.0);
        rg.setColorAt(0.0, withAlpha(color, 190));
        rg.setColorAt(0.38, withAlpha(color, 70));
        rg.setColorAt(1.0, withAlpha(color, 0));
        g.setPen(Qt::NoPen);
        g.setBrush(rg);
        g.drawEllipse(QRectF(0.0, 0.0, diameter, diameter));
        return pm;
    };

    glowHigh_ = make(kHigh, 34.0);
    glowMid_  = make(kMid, 28.0);
    glowLow_  = make(kLow, 26.0);
    glowLost_ = make(kLost, 26.0);
}

void PpiWidget::setScene(const Scene& scene, qint64 now) {
    scene_  = scene;
    nowMs_  = now;
    // 选中的批号消失后自动取消选中，避免高亮一个不存在的目标
    if (selected_ != 0) {
        bool stillThere = false;
        for (const SceneTrack& t : scene_.tracks) {
            if (t.info.track_id == selected_) {
                stillThere = true;
                break;
            }
        }
        if (!stillThere) selected_ = 0;
    }
}

void PpiWidget::setMaxRangeM(double meters) {
    if (meters <= 0.0 || qFuzzyCompare(meters, maxRangeM_)) return;
    maxRangeM_ = meters;
    rebuildStatic();
    update();
}

void PpiWidget::setSelectedTrack(uint16_t trackId) {
    selected_ = trackId;
    update();
}

QRectF PpiWidget::dialRect() const {
    const double side = std::max(240.0, std::min(width(), height()) - 28.0);
    return QRectF((width() - side) / 2.0, (height() - side) / 2.0, side, side);
}

QPointF PpiWidget::dialCenter() const {
    return dialRect().center();
}

double PpiWidget::dialRadius() const {
    // 留出刻度与方位标签的环带
    return dialRect().width() / 2.0 - 34.0;
}

void PpiWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    rebuildStatic();
}

void PpiWidget::onFrame() {
    const qint64 t = QDateTime::currentMSecsSinceEpoch();
    double dtMs = (lastFrameMs_ > 0) ? static_cast<double>(t - lastFrameMs_) : 33.0;
    lastFrameMs_ = t;
    dtMs = std::clamp(dtMs, 1.0, 200.0);   // 挂起恢复后不要跳一大段

    // 90°/s ≈ 15 rpm，接近真实警戒雷达的扇扫节奏
    sweepDeg_ = wrap360(sweepDeg_ + 90.0 * dtMs / 1000.0);
    update();
}

void PpiWidget::rebuildStatic() {
    const qreal dpr = devicePixelRatioF();
    staticLayer_ = QPixmap(QSize(static_cast<int>(width() * dpr),
                                 static_cast<int>(height() * dpr)));
    staticLayer_.setDevicePixelRatio(dpr);
    staticLayer_.fill(kPageBg);

    QPainter p(&staticLayer_);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRectF dial = dialRect();
    const QPointF c   = dialCenter();
    const double  R   = dialRadius();

    // 盘面：中心稍亮的径向渐变，边缘压暗，形成"玻璃罩"观感
    QRadialGradient bg(c, R);
    bg.setColorAt(0.0, kDialCore);
    bg.setColorAt(0.72, QColor(0x08, 0x11, 0x1C));
    bg.setColorAt(1.0, kDialEdge);
    p.setPen(Qt::NoPen);
    p.setBrush(bg);
    p.drawEllipse(c, R, R);

    // 地图底图：海陆 + 海岸线 + 等高线 + 经纬网格（程序化生成，离线可用）
    drawTerrain(p, c, R);

    // 外圈双环
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(withAlpha(kAccent, 90), 1.6));
    p.drawEllipse(c, R, R);
    p.setPen(QPen(withAlpha(kAccent, 34), 1.0));
    p.drawEllipse(c, R + 7.0, R + 7.0);

    // 四角括号，给方形容器一点"设备面板"的秩序感
    const QRectF bb = dial.adjusted(2, 2, -2, -2);
    p.setPen(QPen(withAlpha(kAccent, 70), 1.4));
    const double arm = 16.0;
    p.drawLine(bb.topLeft(), bb.topLeft() + QPointF(arm, 0));
    p.drawLine(bb.topLeft(), bb.topLeft() + QPointF(0, arm));
    p.drawLine(bb.topRight(), bb.topRight() - QPointF(arm, 0));
    p.drawLine(bb.topRight(), bb.topRight() + QPointF(0, arm));
    p.drawLine(bb.bottomLeft(), bb.bottomLeft() + QPointF(arm, 0));
    p.drawLine(bb.bottomLeft(), bb.bottomLeft() - QPointF(0, arm));
    p.drawLine(bb.bottomRight(), bb.bottomRight() - QPointF(arm, 0));
    p.drawLine(bb.bottomRight(), bb.bottomRight() + QPointF(0, -arm));

    // 三层防区：预警 / 交战 / 核心保护（对齐参考态势图的分区表达）。
    // 用奇偶填充画环带，避免内外圆叠加把内圈颜色反复加深。
    auto annulus = [](const QPointF& center, double rOuter, double rInner) {
        QPainterPath path;
        path.setFillRule(Qt::OddEvenFill);
        path.addEllipse(center, rOuter, rOuter);
        if (rInner > 0.5) {
            path.addEllipse(center, rInner, rInner);
        }
        return path;
    };

    const double zCore = R * 0.33;
    const double zMid  = R * 0.66;

    p.setPen(Qt::NoPen);
    p.setBrush(withAlpha(QColor(0xFF, 0x4D, 0x5E), 13));
    p.drawPath(annulus(c, zCore, 0.0));
    p.setBrush(withAlpha(QColor(0xFF, 0xB0, 0x20), 8));
    p.drawPath(annulus(c, zMid, zCore));
    p.setBrush(withAlpha(kAccent, 8));
    p.drawPath(annulus(c, R, zMid));

    // 防区分界线：内核实感最强，向外逐层减弱
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(withAlpha(QColor(0xFF, 0x4D, 0x5E), 90), 1.1, Qt::DashLine));
    p.drawEllipse(c, zCore, zCore);
    p.setPen(QPen(withAlpha(QColor(0xFF, 0xB0, 0x20), 78), 1.1, Qt::DashLine));
    p.drawEllipse(c, zMid, zMid);

    // 十字基准线与 30° 辐条
    p.setPen(QPen(withAlpha(kAccent, 22), 1.0));
    p.drawLine(QPointF(c.x() - R, c.y()), QPointF(c.x() + R, c.y()));
    p.drawLine(QPointF(c.x(), c.y() - R), QPointF(c.x(), c.y() + R));
    for (int deg = 0; deg < 360; deg += 30) {
        p.setPen(QPen(withAlpha(kAccent, 14), 1.0));
        p.drawLine(c, azRadiusToScreen(deg, R, c));
    }

    // 方位刻度：2° 短、10° 中、30° 长
    for (int deg = 0; deg < 360; deg += 2) {
        double len = 3.0;
        int alpha = 40;
        if (deg % 30 == 0) {
            len = 11.0;
            alpha = 110;
        } else if (deg % 10 == 0) {
            len = 6.5;
            alpha = 70;
        }
        QPointF a = azRadiusToScreen(static_cast<double>(deg), R, c);
        QPointF b = azRadiusToScreen(static_cast<double>(deg), R + len, c);
        p.setPen(QPen(withAlpha(kAccent, alpha), 1.0));
        p.drawLine(a, b);
    }

    // 方位标签：每 30° 一个数字，正方向用 N/E/S/W 强化
    p.setFont(monoFont(7.5, false));
    for (int deg = 0; deg < 360; deg += 30) {
        const QPointF pos = azRadiusToScreen(static_cast<double>(deg), R + 24.0, c);
        QString label = QString::number(deg).rightJustified(3, QLatin1Char('0'));
        QColor color = withAlpha(kTextDim, 210);
        if (deg == 0)       { label = QStringLiteral("N"); color = withAlpha(kAccent, 235); }
        else if (deg == 90) { label = QStringLiteral("E"); color = withAlpha(kAccent, 235); }
        else if (deg == 180){ label = QStringLiteral("S"); color = withAlpha(kAccent, 235); }
        else if (deg == 270){ label = QStringLiteral("W"); color = withAlpha(kAccent, 235); }

        const QRectF box(pos.x() - 11.0, pos.y() - 8.0, 22.0, 16.0);
        p.setPen(Qt::NoPen);
        p.setBrush(withAlpha(kPageBg, 190));
        p.drawRoundedRect(box, 3.0, 3.0);
        p.setPen(color);
        p.drawText(box, Qt::AlignCenter, label);
    }

    // 防区名称不压在盘面上（核心区标签必然与目标群重叠），统一放到左上图例区，
    // 盘面只保留分界虚线与颜色，视觉更干净。

    // 中心基站（本站）：同心环 + 四向刻线 + 雷达塔符号。
    // 底图、防区、坐标全部以它为原点，所以必须在盘心明确标出来。
    {
        p.save();
        p.translate(c);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(withAlpha(kAccent, 80), 1.0));
        p.drawEllipse(QPointF(0.0, 0.0), 13.0, 13.0);
        QPen innerPen(withAlpha(kAccent, 120), 1.0, Qt::DotLine);
        p.setPen(innerPen);
        p.drawEllipse(QPointF(0.0, 0.0), 8.2, 8.2);

        p.setPen(QPen(withAlpha(kAccent, 130), 1.2));
        for (int i = 0; i < 4; ++i) {
            const double a = static_cast<double>(i) * 90.0;
            p.drawLine(azRadiusToScreen(a, 6.5, QPointF(0.0, 0.0)),
                       azRadiusToScreen(a, 13.0, QPointF(0.0, 0.0)));
        }

        // 雷达塔：塔架 + 顶部阵面
        p.setPen(QPen(withAlpha(kTextMain, 205), 1.2));
        p.drawLine(QPointF(-3.4, 4.8), QPointF(0.0, -1.4));
        p.drawLine(QPointF(3.4, 4.8), QPointF(0.0, -1.4));
        p.drawLine(QPointF(-3.8, 4.8), QPointF(3.8, 4.8));

        p.setPen(Qt::NoPen);
        p.setBrush(withAlpha(kAccent, 210));
        QPolygonF array;
        array << QPointF(-2.0, -6.6) << QPointF(2.8, -4.8)
              << QPointF(2.4, -2.4) << QPointF(-2.4, -4.2);
        p.drawPolygon(array);
        p.restore();
    }

    // 静态 HUD 一起烘进来：每帧只剩批数 / fps 两个数字要画
    drawHudStatic(p);
}

void PpiWidget::drawTerrain(QPainter& p, const QPointF& c, double R) {
    // 地形只生成一次（与量程、窗口尺寸无关），之后每次重建静态层只做缩放贴图。
    // 因此可以放心用高分辨率 + 多遍着色换取质感。
    if (terrain_.isNull()) {
        // 生成一次后落盘缓存：Debug 下噪声着色约需数秒，命中缓存则启动无延迟。
        // 调整地形参数时把 v1 改成 v2 即可强制重算。
        const QString cachePath =
            QCoreApplication::applicationDirPath() + QStringLiteral("/terrain_cache_v1.png");
        const QImage  cached(cachePath);
        if (!cached.isNull() && cached.width() == 420) {
            terrain_ = cached;
        } else {
        // 目标观感：暗色调卫星/航拍底图。手法是"域扭曲 + 地表覆盖分类 + 山体阴影"，
        // 而不是简单的双色噪声——后者只能得到等高线图的观感。
        constexpr int    N         = 420;
        constexpr double kSeaLevel = 0.60;
        constexpr double kLandCx   = 0.40;   // 陆地重心，让岸线穿过盘面
        constexpr double kLandCy   = 0.56;

        auto gaussian = [](double x, double y, double cx, double cy, double sigma) {
            const double dx = x - cx;
            const double dy = y - cy;
            return std::exp(-(dx * dx + dy * dy) / (2.0 * sigma * sigma));
        };
        auto to8 = [](double v) {
            return std::clamp(static_cast<int>(v), 0, 255);
        };

        // 第一遍：域扭曲后的高度场
        QVector<float> heights(N * N);
        for (int y = 0; y < N; ++y) {
            const double v = static_cast<double>(y) / (N - 1);
            for (int x = 0; x < N; ++x) {
                const double u = static_cast<double>(x) / (N - 1);
                // 域扭曲：海岸线与山脊有了"走向"，不再是圆斑状噪声
                const double wx = fbm(u * 2.0, v * 2.0, 2, 101) - 0.5;
                const double wy = fbm(u * 2.0 + 5.2, v * 2.0 + 1.3, 2, 202) - 0.5;
                const double su = u + wx * 0.13;
                const double sv = v + wy * 0.13;

                const double base = fbm(su * 2.2, sv * 2.2, 5, 20260101);
                const double d    = std::hypot(u - kLandCx, v - kLandCy);
                heights[y * N + x] = static_cast<float>(
                    base * 0.94 + 0.36 * (1.0 - std::min(1.0, d * 1.45)));
            }
        }

        // 第二遍：地表覆盖着色（植被/旱地/农田/城区）+ 山体阴影
        terrain_ = QImage(N, N, QImage::Format_RGB32);
        for (int y = 0; y < N; ++y) {
            QRgb* row = reinterpret_cast<QRgb*>(terrain_.scanLine(y));
            const double v = static_cast<double>(y) / (N - 1);
            for (int x = 0; x < N; ++x) {
                const double u = static_cast<double>(x) / (N - 1);
                const int    x0 = std::max(0, x - 1), x1 = std::min(N - 1, x + 1);
                const int    y0 = std::max(0, y - 1), y1 = std::min(N - 1, y + 1);
                const double h  = heights[y * N + x];
                const double dzdx = (heights[y * N + x1] - heights[y * N + x0]) * 0.5;
                const double dzdy = (heights[y1 * N + x] - heights[y0 * N + x]) * 0.5;

                // 西北向平行光：地形明暗是"航拍感"的骨架
                const double shade = std::clamp(0.66 - (dzdx + dzdy) * 26.0, 0.34, 1.26);

                double r = 0.0, g = 0.0, b = 0.0;
                if (h > kSeaLevel) {
                    const double t   = std::clamp((h - kSeaLevel) / 0.40, 0.0, 1.0);
                    const double wet = fbm(u * 3.4 + 11.0, v * 3.4 + 7.0, 3, 303);
                    const double pt  = fbm(u * 16.0, v * 16.0, 2, 404);

                    // 植被（湿）-> 旱地 的自然色带
                    double vr = 18.0 + 14.0 * (1.0 - wet);
                    double vg = 30.0 + 20.0 * wet;
                    double vb = 19.0 + 7.0 * (1.0 - wet);
                    // 农田拼块：量化后产生地块色差
                    const double band = std::floor(pt * 7.0) / 7.0 - 0.5;
                    vr += band * 15.0; vg += band * 17.0; vb += band * 9.0;
                    // 高程提亮，形成从谷地到山脊的层次
                    vr += t * 20.0; vg += t * 22.0; vb += t * 15.0;
                    // 城区：两处灰白聚落
                    const double urban = std::min(1.0, 1.25 * (gaussian(u, v, 0.34, 0.42, 0.055)
                                                             + 0.85 * gaussian(u, v, 0.60, 0.64, 0.048)));
                    vr = vr * (1.0 - urban) + 72.0 * urban;
                    vg = vg * (1.0 - urban) + 74.0 * urban;
                    vb = vb * (1.0 - urban) + 68.0 * urban;

                    r = vr * shade; g = vg * shade; b = vb * shade;

                    const double lv = h * 30.0;            // 极淡等高线
                    if (lv - std::floor(lv) < 0.045) { r += 6.0; g += 7.0; b += 6.0; }
                } else {
                    const double depth = std::clamp((kSeaLevel - h) / 0.60, 0.0, 1.0);
                    const double rip   = fbm(u * 22.0, v * 22.0, 2, 505) - 0.5;
                    r = 5.0 + 5.0 * (1.0 - depth) + rip * 4.0;
                    g = 15.0 + 13.0 * (1.0 - depth) + rip * 5.0;
                    b = 24.0 + 13.0 * (1.0 - depth) + rip * 6.0;
                }

                // 岸线：浅滩过渡带 + 一道沙/浪花细线
                const double dc = std::fabs(h - kSeaLevel);
                if (dc < 0.016) { r += 10.0; g += 15.0; b += 13.0; }
                if (dc < 0.0026) { r = 98.0; g = 94.0; b = 76.0; }

                // 颗粒噪点：航拍影像的"胶片感"，同时抹掉渐变色带
                const double grain = (hash01(x, y, 4099) - 0.5) * 7.0;
                row[x] = qRgb(to8(r + grain), to8(g + grain), to8(b + grain));
            }
        }
        terrain_.save(cachePath, "PNG");
        }
    }

    p.save();
    QPainterPath clip;
    clip.addEllipse(c, R, R);
    p.setClipPath(clip);

    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.setOpacity(0.95);
    p.drawImage(QRectF(c.x() - R, c.y() - R, 2.0 * R, 2.0 * R), terrain_);
    p.setOpacity(1.0);

    // 经纬网格：给底图一副"海图骨架"
    p.setPen(QPen(withAlpha(QColor(0x5C, 0xC8, 0xE0), 16), 1.0));
    for (int i = 1; i <= 3; ++i) {
        const double t = i / 4.0;
        p.drawLine(QPointF(c.x() - R, c.y() - R + 2.0 * R * t),
                   QPointF(c.x() + R, c.y() - R + 2.0 * R * t));
        p.drawLine(QPointF(c.x() - R + 2.0 * R * t, c.y() - R),
                   QPointF(c.x() - R + 2.0 * R * t, c.y() + R));
    }

    // 边缘压暗：注意力收回圆心目标区，同时让圆盘边界自然过渡
    QRadialGradient vignette(c, R);
    vignette.setColorAt(0.62, QColor(0, 0, 0, 0));
    vignette.setColorAt(0.88, QColor(0x03, 0x06, 0x0A, 120));
    vignette.setColorAt(1.00, QColor(0x03, 0x06, 0x0A, 228));
    p.setPen(Qt::NoPen);
    p.setBrush(vignette);
    p.drawEllipse(c, R, R);

    p.restore();
}

void PpiWidget::drawSweep(QPainter& p) {
    const QPointF c = dialCenter();
    const double  R = dialRadius();

    // 余晖扇面：只填 60° 扇形 + 切向线性渐变。
    // 试过 QConicalGradient 填整圆：软件光栅下每像素都要算角度，单帧 215 ms（4 fps），
    // 扇区面积只有整圆的 1/6，且线性渐变是点积运算，单帧降到 10 ms 量级。
    constexpr double kTailDeg = 60.0;
    const QPointF    head    = azRadiusToScreen(sweepDeg_, R, c);
    const QPointF    tailEnd = azRadiusToScreen(sweepDeg_ - kTailDeg, R, c);

    QLinearGradient trail(head, tailEnd);
    trail.setColorAt(0.00, withAlpha(kAccent, 100));
    trail.setColorAt(0.45, withAlpha(kAccent, 34));
    trail.setColorAt(1.00, withAlpha(kAccent, 0));

    QPainterPath fan;
    fan.moveTo(c);
    fan.lineTo(head);
    // Qt 的 arcTo 角度：0° 在 3 点方向、逆时针为正，故方位角 az 对应 90 - az
    fan.arcTo(QRectF(c.x() - R, c.y() - R, 2.0 * R, 2.0 * R),
              90.0 - sweepDeg_, kTailDeg);
    fan.closeSubpath();

    p.setRenderHint(QPainter::Antialiasing, false);
    p.setPen(Qt::NoPen);
    p.setBrush(trail);
    p.drawPath(fan);

    // 前沿：三层叠加做出辉光（收窄一点，避免粗光柱压住目标图标）
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(withAlpha(kAccent, 34), 5.0, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(c, head);
    p.setPen(QPen(withAlpha(kAccent, 120), 2.2, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(c, head);
    p.setPen(QPen(withAlpha(QColor(0xEA, 0xFB, 0xFF), 235), 1.2, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(c, head);
}

QPixmap PpiWidget::makeGlyphPixmap(uint8_t targetType, int level, bool alive) const {
    // 机型符号（俯视，机头朝上=正北），绘制时按 course 旋转
    constexpr double kBox = 34.0;
    const qreal dpr = devicePixelRatioF() > 0.0 ? devicePixelRatioF() : 1.0;

    QPixmap pm(QSize(static_cast<int>(kBox * dpr), static_cast<int>(kBox * dpr)));
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);

    QPainter g(&pm);
    g.setRenderHint(QPainter::Antialiasing, true);
    g.translate(kBox / 2.0, kBox / 2.0);

    const QColor base = alive ? threatColor(level) : kLost;
    QPen pen(base, 1.7);
    pen.setJoinStyle(Qt::RoundJoin);
    pen.setCapStyle(Qt::RoundCap);
    if (!alive) {
        pen.setStyle(Qt::DashLine);
    }
    g.setPen(pen);
    g.setBrush(withAlpha(base, alive ? 60 : 0));

    switch (targetType) {
    case 1: {   // 旋翼机：十字机臂 + 四个旋翼 + 机头指向标
        g.drawLine(QPointF(-6.0, -6.0), QPointF(6.0, 6.0));
        g.drawLine(QPointF(-6.0, 6.0), QPointF(6.0, -6.0));
        g.setBrush(withAlpha(base, alive ? 205 : 0));
        for (int sx = -1; sx <= 1; sx += 2) {
            for (int sy = -1; sy <= 1; sy += 2) {
                g.drawEllipse(QPointF(6.0 * sx, 6.0 * sy), 2.4, 2.4);
            }
        }
        g.setBrush(withAlpha(base, 245));
        g.drawEllipse(QPointF(0.0, 0.0), 1.9, 1.9);
        QPainterPath nose;
        nose.moveTo(0.0, -11.0);
        nose.lineTo(-2.7, -6.8);
        nose.lineTo(2.7, -6.8);
        nose.closeSubpath();
        g.setPen(Qt::NoPen);
        g.drawPath(nose);
        break;
    }
    case 2: {   // 固定翼：后掠三角翼
        QPainterPath path;
        path.moveTo(0.0, -11.0);
        path.lineTo(7.6, 6.4);
        path.lineTo(0.0, 3.0);
        path.lineTo(-7.6, 6.4);
        path.closeSubpath();
        g.drawPath(path);
        g.setPen(Qt::NoPen);
        g.setBrush(withAlpha(base, 245));
        g.drawEllipse(QPointF(0.0, -2.2), 1.3, 1.3);
        break;
    }
    case 3: {   // 直升机：机身 + 主旋翼横杆 + 尾梁
        g.drawEllipse(QPointF(0.0, 1.6), 3.2, 4.6);
        g.drawLine(QPointF(-8.0, -3.6), QPointF(8.0, -3.6));   // 主旋翼
        g.drawLine(QPointF(0.0, -3.6), QPointF(0.0, 6.2));     // 机身轴
        g.drawLine(QPointF(-2.4, 8.6), QPointF(2.4, 8.6));     // 尾桨
        break;
    }
    case 4: {   // 民航：细长机身 + 大后掠翼
        QPainterPath path;
        path.moveTo(0.0, -11.0);
        path.lineTo(2.0, -2.4);
        path.lineTo(9.0, 3.6);
        path.lineTo(9.0, 5.6);
        path.lineTo(2.0, 3.4);
        path.lineTo(2.0, 8.2);
        path.lineTo(-2.0, 8.2);
        path.lineTo(-2.0, 3.4);
        path.lineTo(-9.0, 5.6);
        path.lineTo(-9.0, 3.6);
        path.lineTo(-2.0, -2.4);
        path.closeSubpath();
        g.drawPath(path);
        break;
    }
    case 5: {   // 车辆：俯视车体 + 车头
        g.drawRoundedRect(QRectF(-4.4, -6.8, 8.8, 13.6), 2.2, 2.2);
        g.setPen(Qt::NoPen);
        g.setBrush(withAlpha(base, 235));
        g.drawRoundedRect(QRectF(-3.2, -8.6, 6.4, 2.2), 1.0, 1.0);
        break;
    }
    default: {  // 未知目标：菱形
        QPainterPath path;
        path.moveTo(0.0, -8.4);
        path.lineTo(8.4, 0.0);
        path.lineTo(0.0, 8.4);
        path.lineTo(-8.4, 0.0);
        path.closeSubpath();
        g.drawPath(path);
        break;
    }
    }

    return pm;
}

QPixmap PpiWidget::makeLabelPixmap(uint16_t trackId, int level, bool alive) const {
    const QString     label = QString::number(trackId);
    const QColor      base  = alive ? threatColor(level) : kLost;
    const QFont       font  = monoFont(8.0, true);
    const QFontMetricsF fm(font);
    const double tw = fm.horizontalAdvance(label) + 8.0;
    const double th = fm.height() + 1.0;
    const qreal dpr = devicePixelRatioF() > 0.0 ? devicePixelRatioF() : 1.0;

    QPixmap pm(QSize(static_cast<int>(tw * dpr), static_cast<int>(th * dpr)));
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);

    QPainter g(&pm);
    g.setRenderHint(QPainter::Antialiasing, true);
    g.setFont(font);
    g.setPen(Qt::NoPen);
    g.setBrush(QColor(3, 8, 14, 185));
    g.drawRoundedRect(QRectF(0.0, 0.0, tw, th), 2.0, 2.0);
    g.setPen(base);
    g.drawText(QRectF(0.0, 0.0, tw, th), Qt::AlignCenter, label);
    return pm;
}

void PpiWidget::drawTracks(QPainter& p) {
    const QPointF c = dialCenter();
    const double  R = dialRadius();

    hits_.clear();
    hits_.reserve(scene_.tracks.size());

    for (const SceneTrack& t : scene_.tracks) {
        const QPointF pos = polarToScreen(static_cast<double>(t.info.range),
                                         static_cast<double>(t.info.azimuth),
                                         c, R, maxRangeM_);
        hits_.push_back(qMakePair(t.info.track_id, pos));

        // 余晖亮度：扫描线刚扫过最亮，转过 150° 后压到 0.45
        // 下限不能太低——目标现在是有形状的机型图标，压到 0.18 就看不出机型了
        double glow = 0.55;
        if (t.alive) {
            const double lag = angleLag(sweepDeg_, static_cast<double>(t.info.azimuth));
            glow = std::clamp(1.0 - lag / 220.0, 0.45, 1.0);
        }
        if (t.info.track_id == selected_) glow = 1.0;   // 选中目标不被余晖压暗

        const int level = t.alive ? std::clamp(t.threat.level, 0, 2) : -1;

        // 光晕单独贴：它不旋转，只做余晖明暗
        const QPixmap& glowPm = !t.alive
                                    ? glowLost_
                                    : (level >= 2 ? glowHigh_ : (level == 1 ? glowMid_ : glowLow_));
        const qreal  gdpr = glowPm.devicePixelRatio() > 0.0 ? glowPm.devicePixelRatio() : 1.0;
        const double half = glowPm.width() / gdpr / 2.0;
        p.setOpacity(std::clamp(glow, 0.0, 1.0));
        p.drawPixmap(QPointF(pos.x() - half, pos.y() - half), glowPm);

        // 机型图标：按航向 course 旋转（0° 正北），图元中心对准目标位置
        const QString glyphKey = QStringLiteral("%1|%2|%3")
                                     .arg(static_cast<int>(t.info.target_type))
                                     .arg(level)
                                     .arg(t.alive ? 1 : 0);
        auto git = glyphCache_.find(glyphKey);
        if (git == glyphCache_.end()) {
            if (glyphCache_.size() > 128) glyphCache_.clear();
            git = glyphCache_.insert(glyphKey, makeGlyphPixmap(t.info.target_type, level, t.alive));
        }
        p.save();
        p.translate(pos);
        p.rotate(static_cast<double>(t.info.course));
        p.drawPixmap(QPointF(-17.0, -17.0), git.value());
        p.restore();

        // 批号标签：必须保持水平，不能跟着图标一起转
        const QString labelKey = QStringLiteral("%1|%2|%3")
                                     .arg(t.info.track_id)
                                     .arg(level)
                                     .arg(t.alive ? 1 : 0);
        auto lit = labelCache_.find(labelKey);
        if (lit == labelCache_.end()) {
            if (labelCache_.size() > 256) labelCache_.clear();
            lit = labelCache_.insert(labelKey, makeLabelPixmap(t.info.track_id, level, t.alive));
        }
        const QPixmap& labelPm = lit.value();
        const qreal ldpr = labelPm.devicePixelRatio() > 0.0 ? labelPm.devicePixelRatio() : 1.0;
        const double lw = labelPm.width() / ldpr;
        const double lh = labelPm.height() / ldpr;

        // 批号沿"由圆心向外"的方向摆放：中心密集的批号不会再挤成一团
        QPointF dir = pos - c;
        double  len = std::hypot(dir.x(), dir.y());
        if (len < 1.0) {
            dir = QPointF(1.0, 0.0);
            len = 1.0;
        }
        dir /= len;
        const QPointF anchor = pos + dir * 16.0;
        const QPointF lp(dir.x() < 0.0 ? anchor.x() - lw : anchor.x(),
                         dir.y() < 0.0 ? anchor.y() - lh : anchor.y());
        p.drawPixmap(lp, labelPm);
        p.setOpacity(1.0);
    }

    // 选中标记：四角准星 + 呼吸环
    if (selected_ != 0) {
        for (const auto& hit : hits_) {
            if (hit.first != selected_) continue;
            const QPointF pos = hit.second;
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(withAlpha(kAccent, 220), 1.2, Qt::DashLine));
            p.drawEllipse(pos, 15.0, 15.0);
            p.setPen(QPen(withAlpha(kAccent, 235), 1.6));
            const double in = 10.0, out = 19.0;
            p.drawLine(QPointF(pos.x() - out, pos.y()), QPointF(pos.x() - in, pos.y()));
            p.drawLine(QPointF(pos.x() + in, pos.y()), QPointF(pos.x() + out, pos.y()));
            p.drawLine(QPointF(pos.x(), pos.y() - out), QPointF(pos.x(), pos.y() - in));
            p.drawLine(QPointF(pos.x(), pos.y() + in), QPointF(pos.x(), pos.y() + out));
            break;
        }
    }
}

void PpiWidget::drawHudStatic(QPainter& p) {
    // 静态 HUD 烘进背景层：这些文字不会变，每帧重排是纯浪费（实测多耗 10 ms 以上）
    const QRectF r = QRectF(rect());
    const double m = 16.0;

    const QRectF block(r.left() + m - 6.0, r.top() + m - 6.0, 136.0, 46.0);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(5, 8, 13, 170));
    p.drawRoundedRect(block, 6.0, 6.0);

    p.setFont(uiFont(9.5, true));
    p.setPen(withAlpha(kTextMain, 235));
    p.drawText(QPointF(block.left() + 9.0, block.top() + 20.0), QStringLiteral("PPI 扫描"));

    p.setFont(monoFont(7.5, false));
    p.setPen(withAlpha(kTextDim, 225));
    p.drawText(QPointF(block.left() + 9.0, block.top() + 34.0),
               QStringLiteral("15 rpm  ·  90°/s"));

    // 防区图例：与盘面分界线同色，替代压在目标群上的环上文字
    const QRectF zoneBox(block.left(), block.bottom() + 8.0, 168.0, 84.0);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(5, 8, 13, 170));
    p.drawRoundedRect(zoneBox, 6.0, 6.0);

    p.setFont(uiFont(7.5, false));
    p.setPen(withAlpha(kTextDim, 200));
    p.drawText(QPointF(zoneBox.left() + 9.0, zoneBox.top() + 15.0), QStringLiteral("防区"));

    const struct {
        QColor color;
        const char* name;
        double ratio;
    } zoneRows[3] = {
        {QColor(0xFF, 0x4D, 0x5E), "核心保护", 0.33},
        {QColor(0xFF, 0xB0, 0x20), "交战区",   0.66},
        {kAccent,                  "预警区",   1.00},
    };
    double ry = zoneBox.top() + 31.0;
    for (const auto& row : zoneRows) {
        p.setPen(Qt::NoPen);
        p.setBrush(withAlpha(row.color, 225));
        p.drawRoundedRect(QRectF(zoneBox.left() + 9.0, ry - 7.0, 8.0, 8.0), 2.0, 2.0);
        p.setFont(uiFont(7.5, false));
        p.setPen(withAlpha(kTextMain, 210));
        p.drawText(QPointF(zoneBox.left() + 22.0, ry), QString::fromUtf8(row.name));
        p.setFont(monoFont(7.5, false));
        p.setPen(withAlpha(kTextDim, 215));
        p.drawText(QRectF(zoneBox.left() + 60.0, ry - 9.0, 96.0, 14.0),
                   Qt::AlignRight | Qt::AlignVCenter,
                   QStringLiteral("%1 km")
                       .arg(QString::number(maxRangeM_ * row.ratio / 1000.0, 'f', 1)));
        ry += 13.0;
    }

    // 本站（中心基站）：与盘心符号对应
    const QPointF sitePos(zoneBox.left() + 13.0, ry - 3.0);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(withAlpha(kAccent, 200), 1.0));
    p.drawEllipse(sitePos, 3.6, 3.6);
    p.setPen(Qt::NoPen);
    p.setBrush(withAlpha(kAccent, 225));
    p.drawEllipse(sitePos, 1.4, 1.4);
    p.setFont(uiFont(7.5, false));
    p.setPen(withAlpha(kTextMain, 215));
    p.drawText(QPointF(zoneBox.left() + 22.0, ry), QStringLiteral("本站 · 中心基站"));

    // 左下：威胁等级图例
    const struct { QColor color; const char* text; } legend[3] = {
        {kHigh, "高"},
        {kMid,  "中"},
        {kLow,  "低"},
    };
    double lx = r.left() + m;
    const double ly = r.bottom() - m - 2.0;
    for (const auto& item : legend) {
        p.setPen(Qt::NoPen);
        p.setBrush(item.color);
        p.drawRoundedRect(QRectF(lx, ly - 9.0, 9.0, 9.0), 2.0, 2.0);
        p.setFont(uiFont(7.5, false));
        p.setPen(withAlpha(kTextDim, 225));
        p.drawText(QPointF(lx + 13.0, ly), QString::fromUtf8(item.text));
        lx += 42.0;
    }

    // 右下：量程（随下拉框变化，由 setMaxRangeM -> rebuildStatic 一起重建）
    // 靠左放，右侧留给每帧刷新的 fps / 单帧耗时
    p.setFont(monoFont(7.5, false));
    p.setPen(withAlpha(kTextDim, 225));
    p.drawText(QRectF(r.right() - m - 400.0, r.bottom() - m - 16.0, 130.0, 16.0),
               Qt::AlignRight | Qt::AlignVCenter,
               QStringLiteral("量程 %1 km")
                   .arg(QString::number(maxRangeM_ / 1000.0, 'f', 1)));
}

void PpiWidget::drawHud(QPainter& p) {
    // 只剩真正会变的两个读数
    const QRectF r = QRectF(rect());
    const double m = 16.0;

    p.setFont(monoFont(8.5, true));
    p.setPen(withAlpha(kAccent, 235));
    p.drawText(QRectF(r.right() - m - 170.0, r.top() + m - 2.0, 170.0, 18.0),
               Qt::AlignRight | Qt::AlignVCenter,
               QStringLiteral("%1 / %2 批").arg(scene_.activeCount).arg(scene_.totalCount));

    p.setFont(monoFont(7.5, false));
    p.setPen(withAlpha(kTextDim, 225));
    p.drawText(QRectF(r.right() - m - 240.0, r.bottom() - m - 16.0, 240.0, 16.0),
               Qt::AlignRight | Qt::AlignVCenter,
               QStringLiteral("%1 fps  ·  %2 ms")
                   .arg(QString::number(fps_, 'f', 0))
                   .arg(QString::number(paintMs_, 'f', 1)));
}

void PpiWidget::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);

    if (staticLayer_.size() != QSize(static_cast<int>(width() * devicePixelRatioF()),
                                     static_cast<int>(height() * devicePixelRatioF()))) {
        rebuildStatic();
    }

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    QElapsedTimer paintTimer;
    paintTimer.start();

    // 静态层里既有圆盘也有四角 HUD，必须整幅贴；只贴圆盘会把 HUD 裁掉
    p.fillRect(rect(), kPageBg);
    if (!staticLayer_.isNull()) {
        p.drawPixmap(0, 0, staticLayer_);
    }

    drawSweep(p);
    drawTracks(p);

    // 用真实完成的重绘次数统计帧率：1 s 窗口内的帧数即 fps
    const qint64 nowFrame = QDateTime::currentMSecsSinceEpoch();
    frameTimes_.push_back(nowFrame);
    while (!frameTimes_.empty() && nowFrame - frameTimes_.front() > 1000) {
        frameTimes_.pop_front();
    }
    fps_ = static_cast<double>(frameTimes_.size());

    drawHud(p);

    const double ms = static_cast<double>(paintTimer.nsecsElapsed()) / 1.0e6;
    paintMs_ = (paintMs_ <= 0.0) ? ms : paintMs_ * 0.85 + ms * 0.15;
}

void PpiWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    const QPointF pos = event->localPos();

    uint16_t best  = 0;
    double   bestD = 16.0;   // 命中半径，避免点空白处误选
    for (const auto& hit : hits_) {
        const QPointF d = hit.second - pos;
        const double dist = std::hypot(d.x(), d.y());
        if (dist < bestD) {
            bestD = dist;
            best  = hit.first;
        }
    }
    if (best != 0) {
        selected_ = best;
        update();
        emit trackClicked(best);
    }
}

}  // namespace radar::display
