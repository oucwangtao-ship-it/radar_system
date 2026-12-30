#include "radar_ppi_widget.h"

#include <QConicalGradient>
#include <QFont>
#include <QHideEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QShowEvent>
#include <QTimer>
#include <algorithm>
#include <cmath>

namespace radar::ui {

namespace {

constexpr double kPi = 3.14159265358979323846;

double degToRad(double deg) {
    return deg * kPi / 180.0;
}

}  // namespace

RadarPpiWidget::RadarPpiWidget(QWidget* parent)
    : QWidget(parent) {
    setMinimumSize(200, 180);
    setCursor(Qt::CrossCursor);

    // 约 30 fps 平滑推进扫描线（与 UI 限频规范一致）
    sweep_timer_ = new QTimer(this);
    sweep_timer_->setInterval(33);
    connect(sweep_timer_, &QTimer::timeout, this, &RadarPpiWidget::advanceSweep);
    sweep_timer_->start();
}

void RadarPpiWidget::setTargets(const std::vector<ThreatScoredTarget>& targets,
                                const std::unordered_map<uint16_t, TargetStrikeState>& states) {
    targets_ = targets;
    states_  = states;
    update();
}

void RadarPpiWidget::setSelectedTrack(uint16_t trackId) {
    if (selected_track_id_ == trackId) return;
    selected_track_id_ = trackId;
    update();
}

void RadarPpiWidget::setMaxRangeMeters(float rangeM) {
    if (rangeM <= 0.0f) return;
    max_range_m_ = rangeM;
    update();
}

void RadarPpiWidget::setRadarOnline(bool online) {
    radar_online_ = online;
    update();
}

void RadarPpiWidget::advanceSweep() {
    if (!radar_online_ || !isVisible()) return;
    sweep_deg_ += 2.4;  // 约 5 秒一圈（12 rpm）
    if (sweep_deg_ >= 360.0) sweep_deg_ -= 360.0;
    update();
}

void RadarPpiWidget::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    if (sweep_timer_ && !sweep_timer_->isActive()) {
        sweep_timer_->start();
    }
}

void RadarPpiWidget::hideEvent(QHideEvent* event) {
    if (sweep_timer_ && sweep_timer_->isActive()) {
        sweep_timer_->stop();
    }
    QWidget::hideEvent(event);
}

QPointF RadarPpiWidget::polarToScreen(float rangeM, float azimuthDeg,
                                      const QPointF& center, double radius) const {
    const double ratio = std::clamp(static_cast<double>(rangeM) / static_cast<double>(max_range_m_),
                                    0.0, 1.0);
    const double r   = ratio * radius;
    const double rad = degToRad(static_cast<double>(azimuthDeg));
    // 正北 0° 向上，顺时针递增
    return QPointF(center.x() + r * std::sin(rad),
                   center.y() - r * std::cos(rad));
}

void RadarPpiWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    // 外部底色
    p.fillRect(rect(), QColor(QStringLiteral("#10151C")));

    const double margin = 26.0;
    const double side   = std::max(80.0, std::min(width(), height()) - margin * 2.0);
    const double radius = side * 0.5;
    const QPointF center(width() * 0.5, height() * 0.5);

    // 1. 圆形雷达盘底色
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(QStringLiteral("#0B1118")));
    p.drawEllipse(center, radius, radius);

    // 2. 扫描余晖扇形（仅在线时显示，克制低饱和战术绿）
    if (radar_online_) {
        p.save();
        QPainterPath clip;
        clip.addEllipse(center, radius - 1.0, radius - 1.0);
        p.setClipPath(clip);

        // QConicalGradient 0° 在正右逆时针；换算到正北顺时针的 sweep_deg_
        const double qtAngle = std::fmod(90.0 - sweep_deg_ + 360.0, 360.0);
        QConicalGradient grad(center, qtAngle);
        grad.setColorAt(0.00, QColor(45, 164, 111, 58));
        grad.setColorAt(0.11, QColor(45, 164, 111, 14));
        grad.setColorAt(0.16, QColor(45, 164, 111, 0));
        grad.setColorAt(1.00, QColor(45, 164, 111, 0));

        p.setBrush(grad);
        p.setPen(Qt::NoPen);
        p.drawEllipse(center, radius, radius);
        p.restore();
    }

    // 3. 方位径向线（每 30° 一条）与外圈 10° 细刻度
    QPen spokePen(QColor(QStringLiteral("#1D2A38")), 1.0);
    p.setPen(spokePen);
    for (int deg = 0; deg < 360; deg += 30) {
        const double rad = degToRad(deg);
        const QPointF edge(center.x() + radius * std::sin(rad),
                           center.y() - radius * std::cos(rad));
        p.drawLine(center, edge);
    }

    QPen tickPen(QColor(QStringLiteral("#2D3F54")), 1.0);
    p.setPen(tickPen);
    for (int deg = 0; deg < 360; deg += 10) {
        const double rad = degToRad(deg);
        const double len = (deg % 30 == 0) ? 6.0 : 3.0;
        const QPointF p1(center.x() + (radius - len) * std::sin(rad),
                         center.y() - (radius - len) * std::cos(rad));
        const QPointF p2(center.x() + radius * std::sin(rad),
                         center.y() - radius * std::cos(rad));
        p.drawLine(p1, p2);
    }

    // 4. 4 圈同心距离环 + 距离标尺文字
    const QFont monoSmall(QStringLiteral("Consolas"), 8);
    p.setFont(monoSmall);
    for (int i = 1; i <= 4; ++i) {
        const double r = radius * (static_cast<double>(i) / 4.0);
        QPen ringPen(i == 4 ? QColor(QStringLiteral("#33475E")) : QColor(QStringLiteral("#1E2C3B")),
                     i == 4 ? 1.2 : 1.0);
        p.setPen(ringPen);
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(center, r, r);

        const float km = (max_range_m_ * static_cast<float>(i) / 4.0f) / 1000.0f;
        p.setPen(QColor(QStringLiteral("#4F657D")));
        p.drawText(QPointF(center.x() + 4.0, center.y() - r + 11.0),
                   QStringLiteral("%1k").arg(km, 0, 'f', 1));
    }

    // 5. 四向方位标识（N / E / S / W）
    p.setFont(QFont(QStringLiteral("Consolas"), 9, QFont::DemiBold));
    p.setPen(QColor(QStringLiteral("#7E90A6")));
    const double lblOff = radius + 14.0;
    auto drawCard = [&](double deg, const QString& text) {
        const double rad = degToRad(deg);
        const QPointF pt(center.x() + lblOff * std::sin(rad),
                         center.y() - lblOff * std::cos(rad));
        const QRectF box(pt.x() - 24.0, pt.y() - 8.0, 48.0, 16.0);
        p.drawText(box, Qt::AlignCenter, text);
    };
    drawCard(0.0,   QStringLiteral("0° N"));
    drawCard(90.0,  QStringLiteral("90° E"));
    drawCard(180.0, QStringLiteral("180° S"));
    drawCard(270.0, QStringLiteral("270° W"));

    // 6. 当前扫描主线
    if (radar_online_) {
        const double rad = degToRad(sweep_deg_);
        const QPointF tip(center.x() + radius * std::sin(rad),
                          center.y() - radius * std::cos(rad));
        p.setPen(QPen(QColor(QStringLiteral("#38B77C")), 1.4));
        p.drawLine(center, tip);
    }

    // 中心原点（雷达站位）
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(QStringLiteral("#64748B")));
    p.drawEllipse(center, 2.5, 2.5);

    // 7. 绘制存活目标点、航向矢量、编组/选中标记
    hit_cache_.clear();
    p.setFont(monoSmall);

    for (const auto& t : targets_) {
        if (!t.alive) continue;

        const QPointF pt = polarToScreen(t.range_m, t.azimuth_deg, center, radius - 4.0);
        hit_cache_.push_back({t.track_id, pt});

        auto stIt = states_.find(t.track_id);
        const TargetStrikeState st =
            (stIt != states_.end()) ? stIt->second : TargetStrikeState::Idle;

        QColor dotColor(QStringLiteral("#8FA0B5"));
        if (t.score_total >= 75.0) {
            dotColor = QColor(QStringLiteral("#F28B82"));
        } else if (t.score_total >= 45.0) {
            dotColor = QColor(QStringLiteral("#F0C36D"));
        }

        // 航向速度短矢量（13 px）
        const double hRad = degToRad(static_cast<double>(t.heading_deg));
        const QPointF hTip(pt.x() + 13.0 * std::sin(hRad),
                           pt.y() - 13.0 * std::cos(hRad));
        QColor vecColor = dotColor;
        vecColor.setAlpha(170);
        p.setPen(QPen(vecColor, 1.2));
        p.drawLine(pt, hTip);

        // 已编组 / 已下发外框标识
        if (st == TargetStrikeState::Dispatched) {
            p.setPen(QPen(QColor(QStringLiteral("#6FD4A4")), 1.3));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(pt, 7.0, 7.0);
        } else if (st == TargetStrikeState::Grouped) {
            p.setPen(QPen(QColor(QStringLiteral("#60A5FA")), 1.2, Qt::DashLine));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(pt, 7.0, 7.0);
        }

        // 目标实心点
        p.setPen(Qt::NoPen);
        p.setBrush(dotColor);
        p.drawEllipse(pt, 3.6, 3.6);

        // 当前选中目标的战术锁定方框（四角括号）
        if (t.track_id == selected_track_id_) {
            const double b = 10.5;
            const double c = 4.0;
            p.setPen(QPen(QColor(QStringLiteral("#F8FAFC")), 1.4));
            // 左上
            p.drawLine(QPointF(pt.x() - b, pt.y() - b), QPointF(pt.x() - b + c, pt.y() - b));
            p.drawLine(QPointF(pt.x() - b, pt.y() - b), QPointF(pt.x() - b, pt.y() - b + c));
            // 右上
            p.drawLine(QPointF(pt.x() + b, pt.y() - b), QPointF(pt.x() + b - c, pt.y() - b));
            p.drawLine(QPointF(pt.x() + b, pt.y() - b), QPointF(pt.x() + b, pt.y() - b + c));
            // 左下
            p.drawLine(QPointF(pt.x() - b, pt.y() + b), QPointF(pt.x() - b + c, pt.y() + b));
            p.drawLine(QPointF(pt.x() - b, pt.y() + b), QPointF(pt.x() - b, pt.y() + b - c));
            // 右下
            p.drawLine(QPointF(pt.x() + b, pt.y() + b), QPointF(pt.x() + b - c, pt.y() + b));
            p.drawLine(QPointF(pt.x() + b, pt.y() + b), QPointF(pt.x() + b, pt.y() + b - c));
        }

        // 批号标注
        p.setPen(t.track_id == selected_track_id_ ? QColor(QStringLiteral("#F8FAFC"))
                                                  : QColor(QStringLiteral("#B5C4D6")));
        p.drawText(QPointF(pt.x() + 9.0, pt.y() + 3.0), QStringLiteral("#%1").arg(t.track_id));
    }

    // 8. 断链覆盖提示
    if (!radar_online_) {
        const QRectF warnRect(center.x() - 78.0, center.y() - 16.0, 156.0, 32.0);
        p.setPen(QPen(QColor(QStringLiteral("#C94A4A")), 1.0));
        p.setBrush(QColor(30, 18, 22, 220));
        p.drawRoundedRect(warnRect, 3.0, 3.0);
        p.setPen(QColor(QStringLiteral("#F28B82")));
        p.setFont(QFont(QStringLiteral("Microsoft YaHei UI"), 9, QFont::DemiBold));
        p.drawText(warnRect, Qt::AlignCenter, QStringLiteral("雷达链路断开 · 扫描暂停"));
    }
}

void RadarPpiWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }

    const QPointF clickPos = event->localPos();
    double bestDistSq      = 16.0 * 16.0;  // 16 px 点击命中半径
    uint16_t bestId        = 0;

    for (const auto& h : hit_cache_) {
        const double dx = clickPos.x() - h.pos.x();
        const double dy = clickPos.y() - h.pos.y();
        const double d2 = dx * dx + dy * dy;
        if (d2 < bestDistSq) {
            bestDistSq = d2;
            bestId     = h.track_id;
        }
    }

    if (bestId != 0) {
        selected_track_id_ = bestId;
        update();
        emit targetClicked(bestId);
    }
}

}  // namespace radar::ui
