#include "main_window.h"

#include "net/udp_receiver.h"
#include "view/ppi_widget.h"
#include "view/status_strip.h"
#include "view/target_table.h"

#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QDebug>
#include <QFile>
#include <QFontMetrics>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QScreen>
#include <QTextStream>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace radar::display {

namespace {

const QColor kAccent  (0x2F, 0xD8, 0xFF);
const QColor kTextMain(0xD7, 0xE6, 0xF5);
const QColor kTextDim (0x6F, 0x87, 0x9E);
const QColor kHigh    (0xFF, 0x4D, 0x5E);
const QColor kMid     (0xFF, 0xB0, 0x20);
const QColor kLow     (0x35, 0xE0, 0xA1);

QColor levelColor(int level) {
    if (level >= 2) return kHigh;
    if (level == 1) return kMid;
    return kLow;
}

QString levelText(int level) {
    if (level >= 2) return QStringLiteral("高威胁");
    if (level == 1) return QStringLiteral("中威胁");
    return QStringLiteral("低威胁");
}

}  // namespace

// ---------------------------------------------------------------------------
// 威胁分项卡片：选中目标的四维得分条，答辩时"指着屏幕说明为什么排第一"
// ---------------------------------------------------------------------------
class ThreatDetail : public QWidget {
public:
    explicit ThreatDetail(QWidget* parent = nullptr) : QWidget(parent) {
        setFixedHeight(186);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

    void setTrack(const SceneTrack* track) {
        has_ = (track != nullptr);
        if (has_) {
            track_ = *track;
        }
        update();
    }

protected:
    void paintEvent(QPaintEvent* event) override {
        Q_UNUSED(event);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QRectF box = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        p.setPen(QPen(QColor(0x16, 0x22, 0x2F), 1.0));
        p.setBrush(QColor(0x0B, 0x13, 0x1C));
        p.drawRoundedRect(box, 6.0, 6.0);

        QFont labelFont(QStringLiteral("Microsoft YaHei UI"));
        labelFont.setPointSizeF(9.0);

        if (!has_) {
            p.setFont(labelFont);
            p.setPen(kTextDim);
            p.drawText(box, Qt::AlignCenter,
                       QStringLiteral("点击 PPI 目标或列表行，查看四维威胁分项"));
            return;
        }

        const QColor accent = levelColor(track_.threat.level);
        const QColor base   = track_.alive ? kTextMain : kTextDim;

        // 标题行：批号 + 等级
        QFont titleFont = labelFont;
        titleFont.setBold(true);
        titleFont.setPointSizeF(10.0);
        p.setFont(titleFont);
        p.setPen(base);
        p.drawText(QPointF(16.0, 24.0),
                   QStringLiteral("批号 %1").arg(track_.info.track_id));

        p.setFont(labelFont);
        p.setPen(accent);
        p.drawText(QRectF(76.0, 10.0, 90.0, 18.0), Qt::AlignLeft | Qt::AlignVCenter,
                   levelText(track_.threat.level));

        if (!track_.alive) {
            p.setPen(QColor(0xFF, 0xB0, 0x20));
            p.drawText(QRectF(150.0, 10.0, 100.0, 18.0), Qt::AlignLeft | Qt::AlignVCenter,
                       QStringLiteral("航迹已丢失"));
        }

        // 右上角总分
        QFont scoreFont(QStringLiteral("Consolas"));
        scoreFont.setPointSizeF(20.0);
        scoreFont.setBold(true);
        p.setFont(scoreFont);
        p.setPen(accent);
        p.drawText(QRectF(box.right() - 90.0, 6.0, 74.0, 30.0),
                   Qt::AlignRight | Qt::AlignVCenter,
                   QString::number(track_.threat.total, 'f', 1));
        p.setFont(labelFont);
        p.setPen(kTextDim);
        p.drawText(QRectF(box.right() - 90.0, 32.0, 74.0, 14.0),
                   Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("威胁总分 / 100"));

        // 四维分项条
        struct Row { const char* name; double value; double maxValue; };
        const Row rows[4] = {
            {"距离", track_.threat.range,   35.0},
            {"速度", track_.threat.speed,   25.0},
            {"航向", track_.threat.heading, 25.0},
            {"高度", track_.threat.alt,     15.0},
        };

        const double barLeft  = 58.0;
        const double barRight = box.right() - 62.0;
        double y = 56.0;
        for (const Row& r : rows) {
            p.setFont(labelFont);
            p.setPen(kTextDim);
            p.drawText(QRectF(16.0, y - 9.0, 40.0, 18.0), Qt::AlignLeft | Qt::AlignVCenter,
                       QString::fromUtf8(r.name));

            const QRectF trackRect(barLeft, y - 4.0, barRight - barLeft, 8.0);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0x12, 0x1D, 0x28));
            p.drawRoundedRect(trackRect, 3.0, 3.0);

            const double ratio = (r.maxValue > 0.0) ? std::clamp(r.value / r.maxValue, 0.0, 1.0) : 0.0;
            if (ratio > 0.0) {
                p.setBrush(accent);
                p.drawRoundedRect(QRectF(trackRect.left(), trackRect.top(),
                                         trackRect.width() * ratio, trackRect.height()),
                                  3.0, 3.0);
            }

            QFont mono(QStringLiteral("Consolas"));
            mono.setPointSizeF(9.0);
            mono.setBold(true);
            p.setFont(mono);
            p.setPen(base);
            p.drawText(QRectF(barRight + 8.0, y - 9.0, 56.0, 18.0),
                       Qt::AlignRight | Qt::AlignVCenter,
                       QStringLiteral("%1/%2")
                           .arg(QString::number(r.value, 'f', 1))
                           .arg(QString::number(r.maxValue, 'f', 0)));
            y += 28.0;
        }

        // 底部量测摘要
        p.setFont(labelFont);
        p.setPen(kTextDim);
        p.drawText(QRectF(16.0, box.bottom() - 26.0, box.width() - 32.0, 18.0),
                   Qt::AlignLeft | Qt::AlignVCenter,
                   QStringLiteral("量测：%1 km  ·  方位 %2°  ·  %3 m/s  ·  高度 %4 m")
                       .arg(QString::number(track_.info.range / 1000.0, 'f', 2))
                       .arg(QString::number(track_.info.azimuth, 'f', 1))
                       .arg(QString::number(track_.info.speed, 'f', 1))
                       .arg(QString::number(track_.info.alt, 'f', 0)));
    }

private:
    bool       has_ = false;
    SceneTrack track_;
};

// ---------------------------------------------------------------------------
// MainWindow
// ---------------------------------------------------------------------------

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setWindowTitle(QStringLiteral("反无人机雷达显示系统 · 显示端"));
    setMinimumSize(1024, 640);

    // 按可用桌面自适应：高分屏 150% 缩放下写死 1440x880 会把右侧面板挤出屏幕
    const QRect avail = QGuiApplication::primaryScreen()->availableGeometry();
    const int w = std::min(1440, std::max(1024, avail.width() - 60));
    const int h = std::min(900, std::max(640, avail.height() - 80));
    resize(w, h);
    move(avail.x() + (avail.width() - w) / 2, avail.y() + (avail.height() - h) / 2);

    buildUi();
    applyTheme();

    tick_ = new QTimer(this);
    tick_->setTimerType(Qt::PreciseTimer);
    tick_->setInterval(33);   // 与 PPI 同频，视图之间不错帧
    connect(tick_, &QTimer::timeout, this, &MainWindow::onTick);
    tick_->start();

    connect(this, &MainWindow::startupFailed, this, &MainWindow::onStartupFailed);
}

MainWindow::~MainWindow() {
    if (thread_ != nullptr) {
        thread_->quit();
        thread_->wait(2000);
    }
}

void MainWindow::applyTheme() {
    setStyleSheet(QStringLiteral(
        "QMainWindow, QWidget#centralRoot { background: #05080D; }"
        "QLabel { color: #D7E6F5; background: transparent; }"
        "QComboBox {"
        "  background: #0E1721; color: #C2D4E4;"
        "  border: 1px solid #16222F; border-radius: 5px;"
        "  padding: 3px 10px; font-size: 11px; min-width: 74px;"
        "}"
        "QComboBox:hover { border-color: #22475C; }"
        "QComboBox::drop-down { border: 0px; width: 16px; }"
        "QComboBox QAbstractItemView {"
        "  background: #0E1721; color: #C2D4E4;"
        "  border: 1px solid #16222F; selection-background-color: #12293A;"
        "}"));
}

QWidget* MainWindow::buildHeader() {
    QWidget* header = new QWidget(this);
    header->setFixedHeight(56);

    QHBoxLayout* lay = new QHBoxLayout(header);
    lay->setContentsMargins(18, 0, 18, 0);
    lay->setSpacing(12);

    // 左侧强调条
    QFrame* accent = new QFrame(header);
    accent->setFixedSize(3, 22);
    accent->setStyleSheet(QStringLiteral("background: #2FD8FF; border-radius: 1px;"));
    lay->addWidget(accent);

    QLabel* title = new QLabel(QStringLiteral("反无人机雷达显示系统"), header);
    QFont tf = title->font();
    tf.setPointSizeF(13.5);
    tf.setBold(true);
    title->setFont(tf);
    lay->addWidget(title);

    QLabel* sub = new QLabel(QStringLiteral("显示端  ·  PPI / 航迹 / 威胁排序"), header);
    QFont sf = sub->font();
    sf.setPointSizeF(9.5);
    sub->setFont(sf);
    sub->setStyleSheet(QStringLiteral("color: #5C7386;"));
    lay->addWidget(sub);

    lay->addStretch(1);

    source_ = new QLabel(QStringLiteral("数据源 127.0.0.1:6281"), header);
    source_->setStyleSheet(QStringLiteral("color: #6F879E; font-family: Consolas; font-size: 12px;"));
    lay->addWidget(source_);

    QLabel* sep = new QLabel(QStringLiteral("│"), header);
    sep->setStyleSheet(QStringLiteral("color: #16222F;"));
    lay->addWidget(sep);

    clock_ = new QLabel(QStringLiteral("--:--:--"), header);
    clock_->setStyleSheet(QStringLiteral("color: #C2D4E4; font-family: Consolas; font-size: 13px;"));
    lay->addWidget(clock_);

    return header;
}

QWidget* MainWindow::buildRightPanel() {
    QWidget* panel = new QWidget(this);
    panel->setFixedWidth(438);

    QVBoxLayout* lay = new QVBoxLayout(panel);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(8);

    // 列表标题行
    QHBoxLayout* head = new QHBoxLayout;
    head->setContentsMargins(2, 0, 2, 0);
    head->setSpacing(8);

    QLabel* listTitle = new QLabel(QStringLiteral("目标列表"), panel);
    QFont lf = listTitle->font();
    lf.setPointSizeF(11.0);
    lf.setBold(true);
    listTitle->setFont(lf);
    head->addWidget(listTitle);

    QLabel* listSub = new QLabel(QStringLiteral("按威胁分降序 · 点击行选中"), panel);
    listSub->setStyleSheet(QStringLiteral("color: #5C7386; font-size: 11px;"));
    head->addWidget(listSub);

    head->addStretch(1);

    count_ = new QLabel(QStringLiteral("0 批"), panel);
    count_->setStyleSheet(QStringLiteral("color: #2FD8FF; font-family: Consolas; font-size: 12px;"));
    head->addWidget(count_);

    lay->addLayout(head);

    // 量程选择与列表并列的一行控制条
    QHBoxLayout* ctrl = new QHBoxLayout;
    ctrl->setContentsMargins(2, 0, 2, 0);
    ctrl->setSpacing(8);

    QLabel* rangeLabel = new QLabel(QStringLiteral("量程"), panel);
    rangeLabel->setStyleSheet(QStringLiteral("color: #6F879E; font-size: 11px;"));
    ctrl->addWidget(rangeLabel);

    range_ = new QComboBox(panel);
    range_->addItem(QStringLiteral("3 km"), 3000.0);
    range_->addItem(QStringLiteral("5 km"), 5000.0);
    range_->addItem(QStringLiteral("10 km"), 10000.0);
    range_->addItem(QStringLiteral("15 km"), 15000.0);
    range_->setCurrentIndex(3);
    ctrl->addWidget(range_);

    ctrl->addStretch(1);
    lay->addLayout(ctrl);

    model_ = new TrackTableModel(this);
    table_ = new TargetTableView(panel);
    table_->setTrackModel(model_);
    lay->addWidget(table_, 1);

    detail_ = new ThreatDetail(panel);
    lay->addWidget(detail_);

    connect(range_, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged),
            this, &MainWindow::onRangeChanged);
    connect(table_, &TargetTableView::trackActivated, this, &MainWindow::onTrackClicked);

    return panel;
}

QWidget* MainWindow::buildCenter() {
    QWidget* center = new QWidget(this);
    QHBoxLayout* lay = new QHBoxLayout(center);
    lay->setContentsMargins(16, 8, 16, 12);
    lay->setSpacing(14);

    // 左列：告警横幅 + PPI
    QWidget* left = new QWidget(center);
    QVBoxLayout* leftLay = new QVBoxLayout(left);
    leftLay->setContentsMargins(0, 0, 0, 0);
    leftLay->setSpacing(8);

    banner_ = new QFrame(left);
    banner_->setObjectName(QStringLiteral("alertBanner"));
    banner_->setAttribute(Qt::WA_StyledBackground, true);
    banner_->setVisible(false);
    QHBoxLayout* bannerLay = new QHBoxLayout(banner_);
    bannerLay->setContentsMargins(14, 8, 14, 8);
    bannerText_ = new QLabel(banner_);
    QFont bf = bannerText_->font();
    bf.setPointSizeF(10.0);
    bf.setBold(true);
    bannerText_->setFont(bf);
    bannerLay->addWidget(bannerText_);
    leftLay->addWidget(banner_);

    ppi_ = new PpiWidget(left);
    leftLay->addWidget(ppi_, 1);
    connect(ppi_, &PpiWidget::trackClicked, this, &MainWindow::onTrackClicked);

    lay->addWidget(left, 1);
    lay->addWidget(buildRightPanel(), 0);

    return center;
}

void MainWindow::buildUi() {
    QWidget* root = new QWidget(this);
    root->setObjectName(QStringLiteral("centralRoot"));
    QVBoxLayout* rootLay = new QVBoxLayout(root);
    rootLay->setContentsMargins(0, 0, 0, 0);
    rootLay->setSpacing(0);

    rootLay->addWidget(buildHeader());

    QFrame* line = new QFrame(root);
    line->setFixedHeight(1);
    line->setStyleSheet(QStringLiteral("background: #111C27;"));
    rootLay->addWidget(line);

    rootLay->addWidget(buildCenter(), 1);

    strip_ = new StatusStrip(root);
    rootLay->addWidget(strip_);

    setCentralWidget(root);
}

void MainWindow::startReceiver(quint16 port, const QHostAddress& addr) {
    port_ = port;
    source_->setText(QStringLiteral("数据源 %1:%2").arg(addr.toString()).arg(port));

    thread_   = new QThread(this);
    receiver_ = new UdpReceiver();
    receiver_->moveToThread(thread_);

    connect(thread_, &QThread::started, receiver_, [this, port, addr]() {
        QString error;
        if (!receiver_->start(port, addr, &error)) {
            emit startupFailed(QStringLiteral("绑定 %1:%2 失败：%3")
                                   .arg(addr.toString())
                                   .arg(port)
                                   .arg(error));
        }
    });
    connect(thread_, &QThread::finished, receiver_, &QObject::deleteLater);
    thread_->start(QThread::TimeCriticalPriority);
}

void MainWindow::startPerfLog(const QString& path) {
    QFile* log = new QFile(path, this);
    if (!log->open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        qWarning().noquote() << "性能日志无法写入：" << path;
        delete log;
        return;
    }
    QTextStream* out = new QTextStream(log);
    *out << "time,fps,paint_ms,active,total,pps,loss_rate,age_ms\n";

    QTimer* perf = new QTimer(this);
    perf->setInterval(1000);
    connect(perf, &QTimer::timeout, this, [this, out]() {
        // age_ms：最近一帧 0x3002 的年龄，即"报文到达 → 画面呈现"的延迟上界
        // （含 20 ms 报文周期与 33 ms 渲染周期），用来回答验收要求的"延迟"一项
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        const qint64 age = scene_.statusValid ? (now - scene_.statusMs) : -1;
        *out << QDateTime::currentDateTime().toString(QStringLiteral("hh:mm:ss")) << ','
             << QString::number(ppi_->fps(), 'f', 0) << ','
             << QString::number(ppi_->paintMs(), 'f', 1) << ','
             << scene_.activeCount << ','
             << scene_.totalCount << ','
             << QString::number(scene_.link.pps, 'f', 0) << ','
             << QString::number(scene_.link.lossRate, 'f', 4) << ','
             << age << '\n';
        out->flush();
    });
    perf->start();
}

void MainWindow::onStartupFailed(const QString& message) {
    banner_->setStyleSheet(QStringLiteral(
        "#alertBanner { background: rgba(255, 77, 94, 34); border: 1px solid rgba(255, 77, 94, 130);"
        " border-radius: 6px; }"));
    bannerText_->setStyleSheet(QStringLiteral("color: #FF8A95;"));
    bannerText_->setText(message);
    banner_->setVisible(true);

    // 端口占用是联调最常见的阻塞点，直接把排查命令写在界面上
    qWarning().noquote() << message;
}

void MainWindow::updateBanner(const Scene& scene) {
    QString message;
    bool    alert = false;

    bool fault = false;
    quint8 faultBits = 0;
    for (int i = 0; i < 4; ++i) {
        if (scene.status.anomaly[i] != 0) {
            fault = true;
            if (i == 0) faultBits = scene.status.anomaly[0];
        }
    }

    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    if (scene.link.received == 0) {
        message = QStringLiteral("等待雷达上报：radar_sim 待机状态不发送 0x3001，请先下发 0x1004（搜索）"
                                 " 或 0x1005（跟踪）");
    } else if (!scene.link.online) {
        alert = true;
        message = QStringLiteral("数据链路中断：已 %1 s 未收到雷达上报（%2）")
                      .arg(QString::number((now - scene.statusMs) / 1000.0, 'f', 1))
                      .arg(scene.statusValid ? QStringLiteral("最后状态帧有效")
                                             : QStringLiteral("尚未收到状态帧"));
    } else if (fault) {
        alert = true;
        message = QStringLiteral("雷达故障告警：硬件故障位 anomaly[0]=0x%1，软件故障位 anomaly[1..3]")
                      .arg(faultBits, 2, 16, QLatin1Char('0'));
    }

    if (message.isEmpty()) {
        banner_->setVisible(false);
        return;
    }

    if (alert) {
        banner_->setStyleSheet(QStringLiteral(
            "#alertBanner { background: rgba(255, 77, 94, 30); border: 1px solid rgba(255, 77, 94, 130);"
            " border-radius: 6px; }"));
        bannerText_->setStyleSheet(QStringLiteral("color: #FF8A95;"));
    } else {
        banner_->setStyleSheet(QStringLiteral(
            "#alertBanner { background: rgba(47, 216, 255, 20); border: 1px solid rgba(47, 216, 255, 80);"
            " border-radius: 6px; }"));
        bannerText_->setStyleSheet(QStringLiteral("color: #7FE3FF;"));
    }
    bannerText_->setText(message);
    banner_->setVisible(true);
}

void MainWindow::onTick() {
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    scene_ = (receiver_ != nullptr) ? receiver_->snapshot(now) : Scene{};

    // PPI 需要 30 fps 的扫描动画；列表与状态条的数据源只有 10 Hz（0x3001），
    // 每 6 拍（200 ms / 5 Hz）刷一次即可。实测：按 33 ms 刷表格会把帧率压到 14 fps。
    ppi_->setScene(scene_, now);

    if (++tickCount_ % 6 != 0) {
        return;
    }

    model_->setScene(scene_);
    strip_->setScene(scene_, now);
    count_->setText(QStringLiteral("%1 批").arg(scene_.totalCount));

    // 选中的批号可能已被老化移除，这里重新定位并刷新分项卡
    const SceneTrack* selected = nullptr;
    if (ppi_->selectedTrack() != 0) {
        for (const SceneTrack& t : scene_.tracks) {
            if (t.info.track_id == ppi_->selectedTrack()) {
                selected = &t;
                break;
            }
        }
    }
    detail_->setTrack(selected);

    clock_->setText(QDateTime::currentDateTime().toString(QStringLiteral("hh:mm:ss")));
    updateBanner(scene_);
}

void MainWindow::onRangeChanged(int index) {
    if (range_ == nullptr || ppi_ == nullptr) return;
    const double meters = range_->itemData(index).toDouble();
    if (meters > 0.0) {
        ppi_->setMaxRangeM(meters);
    }
}

void MainWindow::onTrackClicked(uint16_t trackId) {
    if (trackId == 0) return;
    ppi_->setSelectedTrack(trackId);
    const int row = model_->rowOfTrack(trackId);
    if (row >= 0) {
        table_->selectRow(row);
        table_->scrollTo(model_->index(row, 0), QAbstractItemView::PositionAtCenter);
    }
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (tick_ != nullptr) {
        tick_->stop();
    }
    if (thread_ != nullptr) {
        thread_->quit();
        thread_->wait(2000);
    }
    QMainWindow::closeEvent(event);
}

}  // namespace radar::display
