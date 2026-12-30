#include "simulation_graphs.h"
#include <QHostAddress>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QSvgRenderer>
#include <QtMath>

namespace radar::cfg {
QPixmap glyph(const QString &name, const QString &color, int size) {
    static const QHash<QString, QString> icons{
#include "lucide.inc"
    };
    QString svg =
        QString(
            R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="%1" stroke="%2" stroke-width="1.85" stroke-linecap="round" stroke-linejoin="round">%3</svg>)")
            .arg(name == "pause" || name == "play" ? color : "none", color, icons.value(name));
    QPixmap image(size * 2, size * 2);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    QSvgRenderer renderer(svg.toUtf8());
    renderer.render(&painter);
    painter.end();
    image.setDevicePixelRatio(2);
    return image;
}
namespace {
const QString cyan = "#34d5ff", muted = "#8da6bf", blue = "#539aff", aqua = "#22e3de";
void text(QPainter &p, QPointF at, const QString &value, const QString &color, int size = 13,
          bool mono = false, bool bold = false, int alignment = Qt::AlignCenter) {
    QFont f(mono ? "Consolas" : "Microsoft YaHei");
    f.setPixelSize(size);
    f.setBold(bold);
    p.setFont(f);
    p.setPen(QColor(color));
    p.drawText(QRectF(at.x() - (alignment == Qt::AlignCenter ? 150 : 0), at.y() - size, 300, size * 2),
               alignment | Qt::AlignVCenter, value);
}
double rate(int t, int k) {
    if (t < 0)
        return 0;
    const double n = t + (k ? 0 : 13), noise = sin(n * 351.71) * 43758.545;
    const auto wave =
        sin(n * .36) * 3 + cos(n * .86) * 2 + sin(n * .16) * 4 + (noise - floor(noise) - .5) * 11;
    return qRound(((k ? 13 : 30) + wave * (k ? .56 : 1)) * 10) / 10.;
}
QRectF chart(const QWidget *w) {
    return QRectF(w->rect()).adjusted(w->width() < 480 ? 34 : 50, w->height() < 155 ? 42 : 56,
                                      w->width() < 480 ? -20 : -29, -34);
}
QPointF at(double deg, double r = 115) {
    double rad = qDegreesToRadians(deg);
    return {r * sin(rad), -r * cos(rad)};
}
double scaleFor(const QWidget *w) { return qMin((w->height() - 26.) / 310, w->width() * .88 / 310); }
QPointF origin(const QWidget *w) { return {w->width() * .5, (w->height() - 24) * .5}; }
} // namespace
Traffic::Traffic(QWidget *parent) : QWidget(parent) {
    setMouseTracking(true);
    setCursor(Qt::CrossCursor);
}
void Traffic::mouseMoveEvent(QMouseEvent *e) {
    auto box = chart(this);
    hover =
        box.contains(e->pos()) ? qBound(0, qRound(60 * (e->pos().x() - box.left()) / box.width()), 60) : -1;
    update();
}
void Traffic::leaveEvent(QEvent *) {
    hover = -1;
    update();
}
void Traffic::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    auto box = chart(this);
    int fs = width() < 480 ? 10 : 12;
    auto x = [&](int i) { return box.left() + box.width() * i / 60; };
    const QString unit = demo ? "KB/s" : "次/s";
    int step = demo ? 10 : 1;
    // 只绘制当前时间窗内真实产生的本地采样，启动前的部分留空。
    QVector<QPointF> points[2];
    if (demo) {
        for (int k = 0; k < 2; ++k)
            for (int i = 0; i <= 60; ++i)
                points[k].append({x(i), rate(seconds - qRound((60 - i) * range / 60.), k)});
    } else {
        for (const auto &v : rates) {
            const double ago = (rates.last().time - v.time) / 1000.;
            if (ago > range)
                continue;
            const auto px = box.right() - box.width() * ago / range;
            step = qMax(step, qCeil(qMax(v.rx, v.tx) / 5));
            points[0].append({px, v.rx});
            points[1].append({px, v.tx});
        }
    }
    auto y = [&](double v) { return box.bottom() - box.height() * v / (step * 5); };
    int focus = points[0].size() - 1;
    if (hover >= 0 && focus >= 0) {
        if (x(hover) < points[0].first().x())
            focus = -1;
        else
            while (focus > 0 && x(hover) < (points[0][focus].x() + points[0][focus - 1].x()) / 2)
                --focus;
    }
    for (int i = 0; i <= 5; ++i) {
        p.setPen(QPen(QColor("#263746"), 1, Qt::DashLine));
        p.drawLine(QPointF(box.left(), y(i * step)), QPointF(box.right(), y(i * step)));
        text(p, {box.left() - 18, y(i * step)}, QString::number(i * step), muted, fs, true);
    }
    for (int i = 0; i <= 6; ++i) {
        p.setPen(QColor("#1c2b3a"));
        p.drawLine(QPointF(x(i * 10), box.top()), QPointF(x(i * 10), box.bottom()));
        text(p, {x(i * 10), box.bottom() + 18}, QString::number((i - 6) * range / 6) + " s", muted, fs, true);
    }
    for (int k = 0; k < 2; ++k) {
        int left = (width() < 480 ? 9 : 20) + k * qMin(166, width() / 2);
        int top = height() < 155 ? 17 : 23;
        auto color = k ? blue : aqua;
        if (width() > 325) {
            p.drawPixmap(left, top - 8, glyph(k ? "arrow-up" : "arrow-down", color, 16));
            left += 21;
        }
        text(p, {double(left), double(top)}, k ? "发送" : "接收", muted, 13, false, false, Qt::AlignLeft);
        text(p, {left + 57., double(top)}, QString::number(running && !points[k].isEmpty() ? points[k].last().y() : 0, 'f', 1), color,
             width() < 480 ? 16 : 19, true, true);
        text(p, {left + 102., double(top)}, unit, muted, 12);
        if (points[k].isEmpty())
            continue;
        QPainterPath line;
        line.moveTo(points[k].first().x(), y(points[k].first().y()));
        for (int i = 1; i < points[k].size(); ++i)
            line.lineTo(points[k][i].x(), y(points[k][i].y()));
        auto fill = line;
        fill.lineTo(box.bottomRight());
        fill.lineTo(points[k].first().x(), box.bottom());
        fill.closeSubpath();
        QLinearGradient grad(box.topLeft(), box.bottomLeft());
        QColor ink(k ? "#418eff" : "#22e3de");
        ink.setAlpha(92);
        grad.setColorAt(0, ink);
        ink.setAlpha(6);
        grad.setColorAt(1, ink);
        p.fillPath(fill, grad);
        ink.setAlpha(255);
        p.strokePath(line, QPen(ink, 2));
        if (focus < 0)
            continue;
        QPointF pos(points[k][focus].x(), y(points[k][focus].y()));
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        p.drawEllipse(pos, 3.6, 3.6);
        ink.setAlpha(45);
        p.setBrush(ink);
        p.drawEllipse(pos, 7, 7);
    }
    if (hover >= 0 && focus >= 0) {
        const double cx = points[0][focus].x();
        p.setPen(QColor("#80a8c8"));
        p.drawLine(QPointF(cx, box.top()), QPointF(cx, box.bottom()));
        double left = cx + (hover > 32 ? -136 : 8);
        p.setBrush(QColor("#f0091420"));
        p.drawRect(QRectF(left, box.top(), 128, 72));
        for (int i = 0; i < 3; ++i)
            text(p, {left + 64, box.top() + 13 + i * 22},
                 i ? QString(i == 1 ? "接收 %1 %2" : "发送 %1 %2")
                         .arg(points[i - 1][focus].y(), 0, 'f', 1).arg(unit)
                   : QString("%1 秒前").arg(qRound((box.right() - cx) * range / box.width())),
                 "white", 12);
    }
}
void Preview::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.fillRect(rect(), QColor("#0c1622"));
    p.setPen(QColor("#122032"));
    for (int x = 0; x < width(); x += 26)
        p.drawLine(x, 0, x, height());
    for (int y = 0; y < height(); y += 26)
        p.drawLine(0, y, width(), y);
    p.setRenderHint(QPainter::Antialiasing);
    auto mid = QRectF(rect()).center();
    if (!error.isEmpty()) {
        text(p, mid, "请修正" + error, "#ff717d", 14);
        return;
    }
    if (group == 0) {
        double lon = values[0].toDouble(), lat = values[1].toDouble(), center = floor(lon / 60 + .5) * 60,
               off = lon - center;
        double size = qMin(height() * .96, width() * .54);
        p.save();
        p.translate(width() * .31, mid.y());
        p.scale(size / 240, size / 240);
        QRadialGradient sea(0, 0, 99);
        sea.setColorAt(0, QColor("#0d233b"));
        sea.setColorAt(1, QColor("#123d5a"));
        p.setBrush(sea);
        p.setPen(QColor("#3899c9"));
        p.drawEllipse(QPointF(), 99, 99);
        auto projected = [](double a, double b) {
            return QPointF(99 * sin(qDegreesToRadians(a)) * cos(qDegreesToRadians(b)),
                           -99 * sin(qDegreesToRadians(b)));
        };
        auto grid = [&](double a, double b) {
            QPolygonF lonLine, latLine;
            for (int i = -90; i <= 90; i += 2) {
                lonLine << projected(a, i);
                latLine << projected(i, b);
            }
            p.drawPolyline(lonLine);
            p.drawPolyline(latLine);
        };
        p.setPen(QPen(QColor("#306487"), .6));
        for (int i = -90; i <= 90; i += 15)
            grid(i, i);
        p.setPen(QColor(cyan));
        grid(off, lat);
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(projected(off, lat), 8, 8);
        p.setBrush(Qt::white);
        p.drawEllipse(projected(off, lat), 3, 3);
        text(p, {0, -109}, "N", muted, 10);
        p.restore();
        QStringList coords{QString::number(qAbs(lon), 'g', 12) + (lon < 0 ? "° W" : "° E"),
                           QString::number(qAbs(lat), 'g', 12) + (lat < 0 ? "° S" : "° N"),
                           QString::number(center) + "°"};
        for (int i = 0; i < 3; ++i) {
            double x = width() * .63, y = mid.y() + (i - 1) * qMin(62., height() * .29);
            text(p, {x, y - 11}, i == 2 ? "中央经线" : simulationLabels[i], muted, 13, false, false, Qt::AlignLeft);
            text(p, {x, y + 11}, coords[i], cyan, width() < 500 ? 13 : 16, true, false, Qt::AlignLeft);
        }
    } else if (group == 1) {
        for (int i = 0; i < 2; ++i) {
            double x = width() * (i ? .77 : .23);
            p.drawPixmap(qRound(x) - 19, height() / 2 - 70, glyph(i ? "router" : "monitor", cyan, 38));
            text(p, {x, mid.y() - 12}, i ? "默认网关" : "虚拟终端", "#abd3f6", 14);
            text(p, {x, mid.y() + 15}, values[i ? 5 : 3], "#ecf7ff", width() < 500 ? 13 : 15, true);
        }
        p.drawPixmap(width() / 2 - 16, height() / 2 - 41, glyph("arrow-left-right", blue, 32));
        p.setPen(QColor("#29394b"));
        p.drawLine(20, height() / 2 + 43, width() - 20, height() / 2 + 43);
        auto mask = QHostAddress(values[4]).toIPv4Address();
        auto addr = QHostAddress(QHostAddress(values[3]).toIPv4Address() & mask);
        text(p, {mid.x(), mid.y() + 68},
             QString("网络地址  %1/%2     端口  %3")
                 .arg(addr.toString())
                 .arg(qPopulationCount(mask))
                 .arg(values[6]),
             "#abd3f6");
    } else {
        double start = values[7].toDouble(), end = values[8].toDouble(), span = fmod(end - start + 360, 360);
        p.save();
        p.translate(origin(this));
        p.scale(scaleFor(this), scaleFor(this));
        p.setBrush(QColor("#102944"));
        p.setPen(QColor("#4688b8"));
        p.drawEllipse(QPointF(), 115, 115);
        for (int i = 0; i < 360; i += 5) {
            p.setPen(QPen(QColor("#38638a"), 1, i % 30 ? Qt::SolidLine : Qt::DashLine));
            p.drawLine(at(i), at(i, i % 30 ? 109 : 0));
            if (i % 30 == 0)
                text(p, at(i, 134), QString::number(i) + "°", "#bdd8ed", 12);
        }
        p.setPen(QColor("#36dfff"));
        p.setBrush(QColor("#80129dec"));
        p.drawPie(QRectF(-115, -115, 230, 230), qRound((90 - start) * 16), -qRound(span * 16));
        p.setBrush(Qt::white);
        p.drawEllipse(QPointF(), 4, 4);
        p.setPen(Qt::white);
        p.setBrush(QColor("#208aff"));
        p.drawEllipse(at(start), 6, 6);
        p.setBrush(QColor("#ffbd52"));
        p.drawEllipse(at(end), 6, 6);
        p.restore();
        text(p, {mid.x(), height() - 14.}, "静默角宽　" + QString::number(span, 'g', 6) + "°", cyan, 14);
    }
}
void Preview::mousePressEvent(QMouseEvent *e) {
    if (group != 2 || !error.isEmpty() || e->button() != Qt::LeftButton)
        return;
    for (int i = 7; i <= 8; ++i)
        if (QLineF(e->localPos(), origin(this) + scaleFor(this) * at(values[i].toDouble())).length() < 11) {
            drag = i;
            break;
        }
}
void Preview::mouseMoveEvent(QMouseEvent *e) {
    if (group != 2 || !error.isEmpty())
        return;
    const auto v = e->localPos() - origin(this);
    if (drag < 0) {
        bool nearPoint = false;
        for (int i = 7; i <= 8; ++i)
            nearPoint |= QLineF(v, scaleFor(this) * at(values[i].toDouble())).length() < 11;
        setCursor(nearPoint ? Qt::OpenHandCursor : Qt::ArrowCursor);
        return;
    }
    const int angle = (qRound(qRadiansToDegrees(atan2(v.x(), -v.y()))) + 360) % 360;
    if (angle != values[15 - drag].toDouble())
        edit(drag, QString::number(angle));
}
QString Spectrum::value(int i) const {
    return ghz ? QString::number((9390 + 5 * i) / 1000., 'f', 3) : QString::number(9390 + 5 * i);
}
void Spectrum::mousePressEvent(QMouseEvent *e) {
    if (e->button() == Qt::LeftButton) {
        selected = qBound(0, e->x() * 9 / width(), 8);
        changed();
        update();
    }
}
void Spectrum::mouseMoveEvent(QMouseEvent *e) {
    hover = qBound(0, e->x() * 9 / width(), 8);
    update();
}
void Spectrum::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QColor("#223646"));
    for (int i = 1; i <= 5; ++i)
        p.drawLine(0, height() * i / 5 - 1, width(), height() * i / 5 - 1);
    double w = width() / 9.;
    for (int i = 0; i < 9; ++i) {
        bool active = i == selected || i == hover;
        if (active) {
            p.setPen(QColor("#266eb0"));
            p.setBrush(QColor("#45124376"));
            p.drawRect(QRectF(w * i + .5, 1, w - 1, height() - 2));
        }
        double x = w * (i + .5), b = height() - 48., y = b - (height() - 62) * (i == 4 ? .66 : .18);
        QColor c(i == 4 ? cyan : "#498be0");
        p.setPen(QPen(c, 3));
        p.drawLine(QPointF(x, b), QPointF(x, y));
        p.setBrush(c);
        p.drawEllipse(QPointF(x, y), 3, 3);
        QString ink = active ? "#dcefff" : "#93b3cf";
        text(p, {x, y - 25}, i == 4 ? "工作中" : "F0" + QString::number(i + 1), ink, w < 70 ? 12 : 14);
        text(p, {x, height() - 21.}, value(i), ink, w < 70 ? 12 : 14, true);
    }
}
} // namespace radar::cfg
