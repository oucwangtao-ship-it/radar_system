#include "status_strip.h"

#include <QFontMetrics>
#include <QPainter>
#include <QPaintEvent>

#include <algorithm>

namespace radar::display {

namespace {

const QColor kPanelBg  (0x0B, 0x13, 0x1C);
const QColor kPanelEdge(0x16, 0x22, 0x2F);
const QColor kTextMain (0xD7, 0xE6, 0xF5);
const QColor kTextDim  (0x6F, 0x87, 0x9E);
const QColor kAccent   (0x2F, 0xD8, 0xFF);
const QColor kGreen    (0x35, 0xE0, 0xA1);
const QColor kAmber    (0xFF, 0xB0, 0x20);
const QColor kRed      (0xFF, 0x4D, 0x5E);
const QColor kGrey     (0x6B, 0x7C, 0x8E);

QString stateText(const proto::StatusPayload& st, bool valid) {
    if (!valid) return QStringLiteral("无数据");
    if (st.retracted != 0) return QStringLiteral("已撤收");
    switch (st.work_state) {
    case proto::STATE_INIT:    return QStringLiteral("初始化");
    case proto::STATE_CALIB:   return QStringLiteral("自校准");
    case proto::STATE_STANDBY: return QStringLiteral("待机");
    case proto::STATE_SEARCH:  return QStringLiteral("搜索");
    case proto::STATE_TRACK:   return QStringLiteral("跟踪");
    default:                   return QStringLiteral("未知");
    }
}

QColor stateColor(const proto::StatusPayload& st, bool valid) {
    if (!valid) return kGrey;
    if (st.retracted != 0) return kGrey;
    switch (st.work_state) {
    case proto::STATE_SEARCH: return kAccent;
    case proto::STATE_TRACK:  return kGreen;
    default:                  return kTextMain;
    }
}

}  // namespace

StatusStrip::StatusStrip(QWidget* parent) : QWidget(parent) {
    setFixedHeight(64);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setAttribute(Qt::WA_OpaquePaintEvent, true);
}

void StatusStrip::setScene(const Scene& scene, qint64 nowMs) {
    scene_ = scene;
    nowMs_ = nowMs;
    update();
}

QVector<StatusStrip::Chip> StatusStrip::buildChips(qint64 nowMs) const {
    QVector<Chip> chips;
    const proto::StatusPayload& st = scene_.status;

    // 硬件/软件故障位：anomaly[0] 是硬件，[1..3] 是软件
    bool fault = false;
    for (int i = 0; i < 4; ++i) {
        if (st.anomaly[i] != 0) fault = true;
    }

    chips.push_back({QStringLiteral("工作状态"),
                     stateText(st, scene_.statusValid),
                     stateColor(st, scene_.statusValid),
                     fault});

    chips.push_back({QStringLiteral("探测范围"),
                     scene_.statusValid
                         ? QStringLiteral("%1 km").arg(QString::number(st.detect_range_m / 1000.0, 'f', 1))
                         : QStringLiteral("—"),
                     kAccent, false});

    chips.push_back({QStringLiteral("工作频点"),
                     scene_.statusValid
                         ? QStringLiteral("%1 GHz").arg(QString::number(st.freq_ghz, 'f', 2))
                         : QStringLiteral("—"),
                     kAccent, false});

    QString zone = QStringLiteral("无");
    if (st.silence_start_001deg != 0 || st.silence_end_001deg != 0) {
        zone = QStringLiteral("%1° – %2°")
                   .arg(QString::number(st.silence_start_001deg / 100.0, 'f', 1))
                   .arg(QString::number(st.silence_end_001deg / 100.0, 'f', 1));
    }
    chips.push_back({QStringLiteral("静默区"), zone, kTextMain, false});

    chips.push_back({QStringLiteral("目标批数"),
                     QStringLiteral("%1 / %2").arg(scene_.activeCount).arg(scene_.totalCount),
                     kTextMain, false});

    chips.push_back({QStringLiteral("报文速率"),
                     QStringLiteral("%1 pkt/s").arg(QString::number(scene_.link.pps, 'f', 0)),
                     kTextMain, false});

    const double lossPct = std::clamp(scene_.link.lossRate * 100.0, 0.0, 100.0);
    chips.push_back({QStringLiteral("丢包率"),
                     QStringLiteral("%1%").arg(QString::number(lossPct, 'f', 1)),
                     lossPct > 5.0 ? kAmber : kTextMain,
                     lossPct > 5.0});

    if (scene_.link.received == 0) {
        chips.push_back({QStringLiteral("数据链路"), QStringLiteral("等待数据"), kGrey, false});
    } else if (scene_.link.online) {
        chips.push_back({QStringLiteral("数据链路"), QStringLiteral("在线"), kGreen, false});
    } else {
        chips.push_back({QStringLiteral("数据链路"),
                         QStringLiteral("中断 %1 s")
                             .arg(QString::number((nowMs - scene_.statusMs) / 1000.0, 'f', 1)),
                         kRed, true});
    }

    return chips;
}

void StatusStrip::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(rect(), kPanelBg);

    // 顶部一条细分隔线，和上方内容区划开
    p.setPen(QPen(kPanelEdge, 1.0));
    p.drawLine(0, 0, width(), 0);

    const QVector<Chip> chips = buildChips(nowMs_);
    const int n = chips.size();
    if (n == 0) return;

    const double padX = 12.0;
    const double gap  = 8.0;
    const double padY = 8.0;
    const double chipW = (width() - padX * 2.0 - gap * (n - 1)) / static_cast<double>(n);
    const double chipH = height() - padY * 2.0;

    QFont labelFont(QStringLiteral("Microsoft YaHei UI"));
    labelFont.setPointSizeF(7.8);

    QFont valueFont(QStringLiteral("Microsoft YaHei UI"));
    valueFont.setPointSizeF(10.0);
    valueFont.setBold(true);

    for (int i = 0; i < n; ++i) {
        const Chip& c = chips.at(i);
        const QRectF box(padX + i * (chipW + gap), padY, chipW, chipH);

        p.setPen(QPen(c.alert ? QColor(0xFF, 0x4D, 0x5E, 130) : kPanelEdge, 1.0));
        p.setBrush(c.alert ? QColor(0x2A, 0x11, 0x16) : QColor(0x0E, 0x17, 0x21));
        p.drawRoundedRect(box, 6.0, 6.0);

        // 左侧竖条强调色
        p.setPen(Qt::NoPen);
        p.setBrush(c.accent);
        p.drawRoundedRect(QRectF(box.left() + 5.0, box.top() + 9.0, 2.5, box.height() - 18.0), 1.2, 1.2);

        p.setFont(labelFont);
        p.setPen(kTextDim);
        p.drawText(QRectF(box.left() + 13.0, box.top() + 6.0, box.width() - 18.0, 14.0),
                   Qt::AlignLeft | Qt::AlignVCenter, c.label);

        p.setFont(valueFont);
        p.setPen(c.alert ? kRed : c.accent);
        const QFontMetrics fm(valueFont);
        const QString text = fm.elidedText(c.value, Qt::ElideRight,
                                          static_cast<int>(box.width() - 20.0));
        p.drawText(QRectF(box.left() + 13.0, box.top() + 20.0, box.width() - 18.0, box.height() - 24.0),
                   Qt::AlignLeft | Qt::AlignVCenter, text);
    }
}

}  // namespace radar::display
