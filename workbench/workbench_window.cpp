#include "workbench_window.h"

#include "live_link.h"
#include "display/net/udp_receiver.h"
#include "display/view/ppi_widget.h"
#include "display/view/status_strip.h"
#include "display/view/target_table.h"
#include "protocol/codec.h"
#include "protocol/frame.h"
#include "protocol/messages.h"
#include "strike_widget.h"

#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSplitter>
#include <QTabWidget>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <memory>

namespace proto = radar::proto;

namespace {

// 全部为进程内回环通信，界面不展示端口或报文细节
constexpr quint16 kCmdPort     = 6280;
constexpr quint16 kDisplayPort = 6281;
constexpr quint16 kStrikePort  = 6282;

QLabel* makeLabel(const QString& text, const QString& objectName = QStringLiteral("MutedLabel")) {
    auto* label = new QLabel(text);
    label->setObjectName(objectName);
    return label;
}

QLabel* makeDot(const QString& color) {
    auto* dot = new QLabel;
    dot->setFixedSize(8, 8);
    dot->setStyleSheet(QStringLiteral("background-color:%1; border-radius:4px;").arg(color));
    return dot;
}

QFrame* makeSeparator(bool vertical = true) {
    auto* line = new QFrame;
    line->setObjectName(vertical ? QStringLiteral("VDivider") : QStringLiteral("HDivider"));
    return line;
}

}  // namespace

WorkbenchWindow::WorkbenchWindow(QWidget* parent)
    : QMainWindow(parent), sim_(3000, 12) {
    setWindowTitle(QStringLiteral("iEye 反无人机雷达综合工作台"));
    setMinimumSize(1180, 720);
    setObjectName(QStringLiteral("workbenchRoot"));
    startEngine();
    buildUi();

    statusTimer_->start(20);   // 50 Hz 状态上报
    trackTimer_->start(100);   // 10 Hz 航迹推进与上报
    uiTimer_->start(33);       // PPI 30 fps 扫描动画
    listTimer_->start(200);    // 列表 / 状态条 5 Hz 刷新（不拖慢 PPI 帧率）

    // 开机即进入搜索态，打开窗口就能看到实时目标
    QTimer::singleShot(400, this, [this]() { sendTask(1); });
}

WorkbenchWindow::~WorkbenchWindow() {
    stopEngine();
}

void WorkbenchWindow::startEngine() {
    receiverThread_ = new QThread(this);
    receiver_ = new radar::display::UdpReceiver();
    receiver_->moveToThread(receiverThread_);
    connect(receiverThread_, &QThread::started, receiver_, [this]() {
        QString error;
        receiver_->start(kDisplayPort, QHostAddress::LocalHost, &error);
    });
    connect(receiverThread_, &QThread::finished, receiver_, &QObject::deleteLater);
    receiverThread_->start(QThread::TimeCriticalPriority);

    strikeBackend_ = new radar::sim::LiveStrikeBackend(kStrikePort, QHostAddress::LocalHost, this);
    strikeBackend_->start();

    cmdSock_.bind(QHostAddress::LocalHost, kCmdPort);
    connect(&cmdSock_, &QUdpSocket::readyRead, this, &WorkbenchWindow::onCmdReadyRead);

    link_ = new radar::cfg::LiveLink(this);
    link_->bind(0);
    link_->setTarget(QStringLiteral("127.0.0.1"), kCmdPort);
    link_->setCallback([this](const radar::cfg::LiveEvent& ev) { onLiveEvent(ev); });

    statusTimer_ = new QTimer(this);
    statusTimer_->setTimerType(Qt::PreciseTimer);
    connect(statusTimer_, &QTimer::timeout, this, &WorkbenchWindow::onStatusTick);

    trackTimer_ = new QTimer(this);
    trackTimer_->setTimerType(Qt::PreciseTimer);
    connect(trackTimer_, &QTimer::timeout, this, &WorkbenchWindow::onTrackTick);

    uiTimer_ = new QTimer(this);
    uiTimer_->setTimerType(Qt::PreciseTimer);
    connect(uiTimer_, &QTimer::timeout, this, &WorkbenchWindow::onUiTick);

    listTimer_ = new QTimer(this);
    connect(listTimer_, &QTimer::timeout, this, &WorkbenchWindow::onListTick);
}

void WorkbenchWindow::stopEngine() {
    if (statusTimer_) statusTimer_->stop();
    if (trackTimer_) trackTimer_->stop();
    if (uiTimer_) uiTimer_->stop();
    if (listTimer_) listTimer_->stop();
    if (link_) link_->stop();
    if (receiverThread_ != nullptr) {
        receiverThread_->quit();
        receiverThread_->wait(2000);
    }
    cmdSock_.close();
    reportSock_.close();
}

template <typename T>
void WorkbenchWindow::broadcast(uint16_t msgId, const T& payload) {
    uint8_t buf[256];
    const std::size_t n = proto::encodeMsg(
        msgId, payload, txSeq_, ++txCounter_, buf, sizeof(buf));
    if (n == 0) return;
    txSeq_ = static_cast<uint8_t>(txSeq_ + 1);
    const QByteArray frame(reinterpret_cast<const char*>(buf), static_cast<int>(n));
    reportSock_.writeDatagram(frame, QHostAddress::LocalHost, kDisplayPort);
    reportSock_.writeDatagram(frame, QHostAddress::LocalHost, kStrikePort);
}

void WorkbenchWindow::onStatusTick() {
    proto::StatusPayload st{};
    sim_.fillStatus(st);
    broadcast(proto::MSG_STATUS, st);
}

void WorkbenchWindow::onTrackTick() {
    sim_.step(100);
    for (const auto& tr : sim_.tracks()) {
        broadcast(proto::MSG_TRACK, tr);
    }
}

void WorkbenchWindow::onCmdReadyRead() {
    while (cmdSock_.hasPendingDatagrams()) {
        QByteArray buf;
        buf.resize(static_cast<int>(cmdSock_.pendingDatagramSize()));
        QHostAddress peer;
        quint16 peerPort = 0;
        const qint64 n = cmdSock_.readDatagram(buf.data(), buf.size(), &peer, &peerPort);
        if (n <= 0) continue;

        proto::PacketView view{};
        if (!proto::decode(reinterpret_cast<const uint8_t*>(buf.constData()),
                           static_cast<std::size_t>(n), view)) {
            continue;
        }
        const radar::sim::CommandOutcome outcome = sim_.onMessage(
            view.head.device_id, view.head.seq, view.head.msg_id,
            view.payload, view.payload_len);
        if (!outcome.isCommand) continue;

        proto::AckPayload ack{};
        ack.cmd_msg_id = view.head.msg_id;
        ack.result     = outcome.result;
        uint8_t ackBuf[64];
        const std::size_t ackLen = proto::encodeMsg(
            proto::MSG_ACK, ack, view.head.seq, ++txCounter_, ackBuf, sizeof(ackBuf));
        if (ackLen > 0) {
            cmdSock_.writeDatagram(reinterpret_cast<const char*>(ackBuf),
                                   static_cast<qint64>(ackLen), peer, peerPort);
        }

        if (outcome.feedbackMsgId != 0 && outcome.result == 1) {
            if (outcome.feedbackMsgId == proto::MSG_SILENCE_FB) {
                proto::SilenceZonePayload p{};
                p.start_001deg = sim_.silenceStart();
                p.end_001deg   = sim_.silenceEnd();
                uint8_t fbBuf[64];
                const std::size_t fbLen = proto::encodeMsg(
                    proto::MSG_SILENCE_FB, p, view.head.seq, ++txCounter_, fbBuf, sizeof(fbBuf));
                if (fbLen > 0) {
                    cmdSock_.writeDatagram(reinterpret_cast<const char*>(fbBuf),
                                           static_cast<qint64>(fbLen), peer, peerPort);
                }
            } else if (outcome.feedbackMsgId == proto::MSG_POS_FB) {
                proto::PositionPayload p{};
                p.lon = sim_.radarLon();
                p.lat = sim_.radarLat();
                p.alt = sim_.radarAlt();
                uint8_t fbBuf[64];
                const std::size_t fbLen = proto::encodeMsg(
                    proto::MSG_POS_FB, p, view.head.seq, ++txCounter_, fbBuf, sizeof(fbBuf));
                if (fbLen > 0) {
                    cmdSock_.writeDatagram(reinterpret_cast<const char*>(fbBuf),
                                           static_cast<qint64>(fbLen), peer, peerPort);
                }
            }
        }
    }
}

void WorkbenchWindow::buildUi() {
    auto* root = new QWidget(this);
    root->setObjectName(QStringLiteral("centralRoot"));
    root->setStyleSheet(QStringLiteral("QWidget#centralRoot { background:#0B1017; }"));
    auto* rootLay = new QVBoxLayout(root);
    rootLay->setContentsMargins(0, 0, 0, 0);
    rootLay->setSpacing(0);
    rootLay->addWidget(buildTopBar());

    auto* line = new QFrame(root);
    line->setObjectName(QStringLiteral("HDivider"));
    rootLay->addWidget(line);

    auto* split = new QSplitter(Qt::Horizontal, root);
    split->setChildrenCollapsible(false);
    split->setContentsMargins(8, 8, 8, 8);
    split->addWidget(buildSituationPane());
    split->addWidget(buildControlPane());
    split->setStretchFactor(0, 62);
    split->setStretchFactor(1, 38);
    split->setSizes({860, 520});
    rootLay->addWidget(split, 1);
    strip_ = new radar::display::StatusStrip(root);
    rootLay->addWidget(strip_);
    setCentralWidget(root);

    // 真态势打击控件：复用 startEngine 已启动的后端，与显示区共享同一份内核上报
    std::unique_ptr<radar::sim::LiveStrikeBackend> backend(strikeBackend_);
    strikeWidget_ = new radar::ui::StrikeWidget(
        std::move(backend),
        QDir::current().filePath(QStringLiteral("strike_audit.log")),
        this);
    auto* strikeTab = new QWidget;
    auto* strikeLay = new QVBoxLayout(strikeTab);
    strikeLay->setContentsMargins(0, 0, 0, 0);
    strikeLay->addWidget(strikeWidget_);
    tabs_->addTab(strikeTab, QStringLiteral("打击指挥"));

    // 左侧正式 PPI 已覆盖态势显示，隐藏打击页内置占位小 PPI，避免重复
    strikeWidget_->setEmbeddedPpiVisible(false);

    connect(strikeBackend_, &radar::sim::LiveStrikeBackend::targetsUpdated,
            strikeWidget_, &radar::ui::StrikeWidget::setTargets);
    connect(strikeBackend_, &radar::sim::LiveStrikeBackend::radarOnlineChanged,
            strikeWidget_, &radar::ui::StrikeWidget::setRadarOnline);

    for (auto* btn : strikeWidget_->findChildren<QPushButton*>()) {
        if (btn->objectName() == QStringLiteral("SimToggleBtn")) btn->hide();
    }
    for (auto* label : strikeWidget_->findChildren<QLabel*>()) {
        if (label->text().contains(QStringLiteral("strike_audit.log"))) label->hide();
    }
    // 清掉初始化时那条含“模拟模式 / 落盘路径”的内部审计行
    if (auto* audit = strikeWidget_->findChild<QPlainTextEdit*>(
            QStringLiteral("AuditView"))) {
        audit->clear();
    }
}

QWidget* WorkbenchWindow::buildTopBar() {
    auto* bar = new QWidget(this);
    bar->setObjectName(QStringLiteral("TopStatusBar"));
    bar->setFixedHeight(58);
    auto* lay = new QHBoxLayout(bar);
    lay->setContentsMargins(16, 0, 16, 0);
    lay->setSpacing(10);

    auto* accent = new QFrame(bar);
    accent->setFixedSize(3, 22);
    accent->setStyleSheet(QStringLiteral("background:#2FD8FF; border-radius:1px;"));
    lay->addWidget(accent);

    auto* title = new QLabel(QStringLiteral("iEye 反无人机雷达综合工作台"), bar);
    title->setObjectName(QStringLiteral("PaneTitle"));
    QFont tf = title->font();
    tf.setPointSizeF(14.0);
    tf.setBold(true);
    title->setFont(tf);
    lay->addWidget(title);

    lay->addWidget(makeLabel(QStringLiteral("态势 · 配置 · 打击一体化")));
    lay->addWidget(makeSeparator());
    stateDot_ = makeDot(QStringLiteral("#2FD8FF"));
    stateText_ = makeLabel(QStringLiteral("待机"), QStringLiteral("StatusVal"));
    lay->addWidget(stateDot_);
    lay->addWidget(stateText_);
    lay->addStretch(1);
    clock_ = makeLabel(QStringLiteral("--:--:--"), QStringLiteral("MonoLabel"));
    lay->addWidget(clock_);
    lay->addWidget(makeSeparator());

    const QString names[] = {QStringLiteral("待机"), QStringLiteral("搜索"),
                             QStringLiteral("跟踪"), QStringLiteral("展开"),
                             QStringLiteral("撤收")};
    for (int i = 0; i < 5; ++i) {
        auto* btn = new QPushButton(names[i], bar);
        btn->setObjectName(QStringLiteral("wbQuickBtn%1").arg(i));
        btn->setProperty("task", i);
        connect(btn, &QPushButton::clicked, this, &WorkbenchWindow::onTaskButton);
        cmdButtons_.push_back(btn);
        lay->addWidget(btn);
    }
    return bar;
}

QWidget* WorkbenchWindow::buildSituationPane() {
    auto* pane = new QWidget;
    auto* lay = new QVBoxLayout(pane);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(8);

    banner_ = new QLabel(pane);
    banner_->setObjectName(QStringLiteral("wbBanner"));
    banner_->setVisible(false);
    banner_->setStyleSheet(QStringLiteral(
        "QLabel#wbBanner { background:rgba(47,216,255,16); border:1px solid rgba(47,216,255,80);"
        " color:#7FE3FF; border-radius:4px; padding:6px 10px; font-size:12px; }"));
    lay->addWidget(banner_);

    ppi_ = new radar::display::PpiWidget(pane);
    lay->addWidget(ppi_, 1);

    auto* head = new QHBoxLayout;
    head->setContentsMargins(2, 0, 2, 0);
    head->addWidget(makeLabel(QStringLiteral("威胁排序目标"), QStringLiteral("PaneTitle")));
    head->addWidget(makeLabel(QStringLiteral("按威胁分降序 · 点击行联动 PPI")));
    head->addStretch(1);
    count_ = makeLabel(QStringLiteral("0 批"), QStringLiteral("StatusVal"));
    head->addWidget(count_);
    lay->addLayout(head);

    model_ = new radar::display::TrackTableModel(this);
    table_ = new radar::display::TargetTableView(pane);
    table_->setTrackModel(model_);
    table_->setFixedHeight(180);
    lay->addWidget(table_);

    connect(ppi_, &radar::display::PpiWidget::trackClicked,
            this, &WorkbenchWindow::onTrackSelected);
    connect(table_, &radar::display::TargetTableView::trackActivated,
            this, &WorkbenchWindow::onTrackSelected);
    return pane;
}

static QLineEdit* makeLineEdit(const QString& placeholder, QWidget* parent) {
    auto* edit = new QLineEdit(parent);
    edit->setPlaceholderText(placeholder);
    edit->setClearButtonEnabled(true);
    return edit;
}

QWidget* WorkbenchWindow::buildControlPane() {
    auto* pane = new QWidget;
    auto* lay = new QVBoxLayout(pane);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(8);

    feedback_ = makeLabel(QStringLiteral("工作台已就绪"), QStringLiteral("StatusVal"));
    feedback_->setObjectName(QStringLiteral("wbFeedback"));
    feedback_->setWordWrap(true);
    feedback_->setStyleSheet(QStringLiteral(
        "QLabel#wbFeedback { background:#152A38; border:1px solid #1F4B60;"
        " color:#8AE2FF; border-radius:4px; padding:8px 10px; font-size:12px; }"));
    lay->addWidget(feedback_);

    tabs_ = new QTabWidget(pane);
    tabs_->setObjectName(QStringLiteral("wbTabs"));
    lay->addWidget(tabs_, 1);

    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    auto* content = new QWidget;
    auto* form = new QVBoxLayout(content);
    form->setContentsMargins(10, 10, 10, 10);
    form->setSpacing(8);

    auto* cmdBox = new QFrame(content);
    cmdBox->setObjectName(QStringLiteral("PaneFrame"));
    auto* cmdLay = new QVBoxLayout(cmdBox);
    cmdLay->setContentsMargins(10, 8, 10, 10);
    cmdLay->setSpacing(6);
    cmdLay->addWidget(makeLabel(QStringLiteral("任务控制"), QStringLiteral("PaneTitle")));
    auto* btnRow = new QHBoxLayout;
    const QString names[] = {QStringLiteral("待机"), QStringLiteral("搜索"),
                             QStringLiteral("跟踪"), QStringLiteral("展开"),
                             QStringLiteral("撤收")};
    for (int i = 0; i < 5; ++i) {
        auto* btn = new QPushButton(names[i], cmdBox);
        btn->setObjectName(QStringLiteral("wbPanelTaskBtn%1").arg(i));
        btn->setProperty("task", i);
        connect(btn, &QPushButton::clicked, this, &WorkbenchWindow::onTaskButton);
        btnRow->addWidget(btn);
    }
    cmdLay->addLayout(btnRow);
    cmdLay->addWidget(makeLabel(QStringLiteral("选择任务后立即下发至雷达，无需手动连接设备。")));
    form->addWidget(cmdBox);

    auto* trackBox = new QFrame(content);
    trackBox->setObjectName(QStringLiteral("PaneFrame"));
    auto* trackLay = new QVBoxLayout(trackBox);
    trackLay->setContentsMargins(10, 8, 10, 10);
    trackLay->setSpacing(6);
    trackLay->addWidget(makeLabel(QStringLiteral("跟踪参数"), QStringLiteral("PaneTitle")));
    trackLay->addWidget(makeLabel(QStringLiteral("留空或填 0 表示保持当前值不变")));

    auto* grid = new QFormLayout;
    batchEdit_     = makeLineEdit(QStringLiteral("批号（可选）"), trackBox);
    distanceEdit_  = makeLineEdit(QStringLiteral("距离 m，0 = 忽略"), trackBox);
    azimuthEdit_   = makeLineEdit(QStringLiteral("方位 °，0 = 忽略"), trackBox);
    elevationEdit_ = makeLineEdit(QStringLiteral("俯仰 °，0 = 忽略"), trackBox);
    courseEdit_    = makeLineEdit(QStringLiteral("航向 °，0 = 忽略"), trackBox);
    speedEdit_     = makeLineEdit(QStringLiteral("速度 m/s，0 = 忽略"), trackBox);
    grid->setVerticalSpacing(2);
    grid->addRow(QStringLiteral("目标批号"), batchEdit_);
    grid->addRow(QStringLiteral("距离 (m)"), distanceEdit_);
    grid->addRow(QStringLiteral("方位 (°)"), azimuthEdit_);
    grid->addRow(QStringLiteral("俯仰 (°)"), elevationEdit_);
    grid->addRow(QStringLiteral("航向 (°)"), courseEdit_);
    grid->addRow(QStringLiteral("速度 (m/s)"), speedEdit_);
    trackLay->addLayout(grid);
    auto* applyTrackBtn = new QPushButton(QStringLiteral("应用跟踪参数"), trackBox);
    applyTrackBtn->setObjectName(QStringLiteral("wbApplyTrack"));
    applyTrackBtn->setProperty("primary", true);
    connect(applyTrackBtn, &QPushButton::clicked, this, &WorkbenchWindow::onApplyTrack);
    trackLay->addWidget(applyTrackBtn);
    form->addWidget(trackBox);

    auto* ipBox = new QFrame(content);
    ipBox->setObjectName(QStringLiteral("PaneFrame"));
    auto* ipLay = new QVBoxLayout(ipBox);
    ipLay->setContentsMargins(10, 8, 10, 10);
    ipLay->setSpacing(6);
    ipLay->addWidget(makeLabel(QStringLiteral("雷达网络参数"), QStringLiteral("PaneTitle")));
    ipLay->addWidget(makeLabel(QStringLiteral("保存后需下电重启雷达生效")));

    ipModeCombo_ = new QComboBox(ipBox);
    ipModeCombo_->addItem(QStringLiteral("静态 IP"), 0);
    ipModeCombo_->addItem(QStringLiteral("DHCP 自动获取"), 1);
    dspCombo_ = new QComboBox(ipBox);
    for (int i = 0; i <= 7; ++i) dspCombo_->addItem(QStringLiteral("DSP %1").arg(i), i);
    ipEdit_     = makeLineEdit(QStringLiteral("192.0.2.10"), ipBox);
    maskEdit_   = makeLineEdit(QStringLiteral("255.255.255.0"), ipBox);
    gatewayEdit_= makeLineEdit(QStringLiteral("192.0.2.1"), ipBox);
    ipPortEdit_ = makeLineEdit(QStringLiteral("6280"), ipBox);
    ipEdit_->setText(QStringLiteral("192.0.2.10"));
    maskEdit_->setText(QStringLiteral("255.255.255.0"));
    gatewayEdit_->setText(QStringLiteral("192.0.2.1"));
    ipPortEdit_->setText(QStringLiteral("6280"));

    auto addPairRow = [ipBox](const QString& l1, QWidget* w1,
                              const QString& l2, QWidget* w2) {
        auto* row = new QHBoxLayout;
        row->setSpacing(6);
        row->addWidget(makeLabel(l1));
        row->addWidget(w1, 1);
        row->addWidget(makeLabel(l2));
        row->addWidget(w2, 1);
        return row;
    };
    ipLay->addLayout(addPairRow(QStringLiteral("地址模式"), ipModeCombo_,
                                QStringLiteral("处理单元"), dspCombo_));
    ipLay->addLayout(addPairRow(QStringLiteral("IP 地址"), ipEdit_,
                                QStringLiteral("子网掩码"), maskEdit_));
    ipLay->addLayout(addPairRow(QStringLiteral("默认网关"), gatewayEdit_,
                                QStringLiteral("服务端口"), ipPortEdit_));
    auto* applyIpBtn = new QPushButton(QStringLiteral("保存网络参数"), ipBox);
    applyIpBtn->setObjectName(QStringLiteral("wbApplyIp"));
    connect(applyIpBtn, &QPushButton::clicked, this, &WorkbenchWindow::onApplyIp);
    ipLay->addWidget(applyIpBtn);
    form->addWidget(ipBox);
    form->addStretch(1);

    scroll->setWidget(content);
    tabs_->addTab(scroll, QStringLiteral("任务控制"));
    return pane;
}

void WorkbenchWindow::onTaskButton() {
    const auto* btn = qobject_cast<QPushButton*>(sender());
    if (btn == nullptr) return;
    sendTask(btn->property("task").toInt());
}

void WorkbenchWindow::sendTask(int task) {
    if (link_ == nullptr || task < 0 || task > 4) return;
    lastCommandWasIp_ = false;
    using MsgId = proto::MsgId;
    static const uint16_t ids[] = {MsgId::MSG_CMD_STANDBY, MsgId::MSG_CMD_SEARCH,
                                   MsgId::MSG_CMD_TRACK, MsgId::MSG_CMD_DEPLOY,
                                   MsgId::MSG_CMD_DEPLOY};
    static const uint8_t tasks[] = {1, 1, 1, 1, 0};
    bool ok = false;
    if (task == 2) {
        quint32 batch = 0;
        if (!batchEdit_->text().trimmed().isEmpty()) batch = batchEdit_->text().toUInt(&ok);
        if (!ok) batch = 0;
        const float distance  = distanceEdit_->text().trimmed().toFloat();
        const float azimuth   = azimuthEdit_->text().trimmed().toFloat();
        const float elevation = elevationEdit_->text().trimmed().toFloat();
        const float course    = courseEdit_->text().trimmed().toFloat();
        const float speed     = speedEdit_->text().trimmed().toFloat();
        ok = link_->sendTrackCommand(1, batch, distance, azimuth, elevation, course, speed);
    } else {
        ok = link_->sendSimpleCommand(ids[task], tasks[task]);
    }
    if (!ok) setFeedback(QStringLiteral("指令发送失败，请稍后重试。"), true);
}

void WorkbenchWindow::onApplyTrack() {
    sendTask(2);
}

void WorkbenchWindow::onApplyIp() {
    if (link_ == nullptr) return;
    lastCommandWasIp_ = true;
    bool portOk = false;
    const quint16 port = ipPortEdit_->text().trimmed().toUShort(&portOk);
    if (!portOk || port == 0) {
        setFeedback(QStringLiteral("服务端口不合法，请输入 1~65535。"), true);
        return;
    }
    const bool ok = link_->sendIpConfig(
        static_cast<uint8_t>(ipModeCombo_->currentData().toInt()),
        static_cast<uint8_t>(dspCombo_->currentData().toInt()),
        ipEdit_->text().trimmed(), maskEdit_->text().trimmed(),
        gatewayEdit_->text().trimmed(), port);
    if (!ok) setFeedback(QStringLiteral("网络参数保存失败，请稍后重试。"), true);
}

void WorkbenchWindow::onLiveEvent(const radar::cfg::LiveEvent& ev) {
    // 只转成业务反馈，绝不显示 seq / 重发次数 / 报文 ID / 地址等内部信息
    switch (ev.kind) {
    case radar::cfg::LiveEvent::Kind::success:
        if (lastCommandWasIp_) {
            setFeedback(QStringLiteral("雷达网络参数已保存，需下电重启后生效。"));
        } else {
            setFeedback(QStringLiteral("指令已生效 · 当前状态：%1")
                            .arg(QString::fromUtf8(sim_.stateName())));
        }
        lastCommandWasIp_ = false;
        refreshStateText();
        break;
    case radar::cfg::LiveEvent::Kind::rejected:
        setFeedback(QStringLiteral("指令未获执行，请确认雷达当前工作状态。"), true);
        break;
    case radar::cfg::LiveEvent::Kind::timeout:
        setFeedback(QStringLiteral("雷达未响应，请稍后重试。"), true);
        break;
    default:
        break;
    }
}

void WorkbenchWindow::setFeedback(const QString& text, bool error) {
    if (feedback_ == nullptr) return;
    feedback_->setText(text);
    feedback_->setStyleSheet(error
        ? QStringLiteral("QLabel#wbFeedback { background:#2E1A1C; border:1px solid #6E3034;"
                         " color:#F5A3A3; border-radius:4px; padding:8px 10px; font-size:12px; }")
        : QStringLiteral("QLabel#wbFeedback { background:#152A38; border:1px solid #1F4B60;"
                         " color:#8AE2FF; border-radius:4px; padding:8px 10px; font-size:12px; }"));
}

void WorkbenchWindow::refreshStateText() {
    if (stateText_ == nullptr) return;
    const proto::WorkState st = sim_.state();
    const char* name = (st == proto::STATE_SEARCH) ? "搜索中" :
                       (st == proto::STATE_TRACK)  ? "跟踪中" : "待机";
    stateText_->setText(QString::fromUtf8(name));
    stateDot_->setStyleSheet(
        QStringLiteral("background-color:%1; border-radius:4px;")
            .arg(st == proto::STATE_STANDBY ? QStringLiteral("#2FD8FF")
                                            : QStringLiteral("#35E0A1")));
}

void WorkbenchWindow::updateBanner(const radar::display::Scene& scene) {
    QString message;
    if (scene.link.received == 0) {
        message = QStringLiteral("等待雷达上报，请点击「搜索」或「跟踪」启动探测。");
    } else if (!scene.link.online) {
        message = QStringLiteral("雷达数据链路中断，请稍候或重新下发任务。");
    }
    if (message.isEmpty()) {
        banner_->setVisible(false);
        return;
    }
    banner_->setText(message);
    banner_->setVisible(true);
}

void WorkbenchWindow::onUiTick() {
    scene_ = (receiver_ != nullptr)
        ? receiver_->snapshot(QDateTime::currentMSecsSinceEpoch())
        : radar::display::Scene{};
    ppi_->setScene(scene_, QDateTime::currentMSecsSinceEpoch());
}

void WorkbenchWindow::onListTick() {
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    model_->setScene(scene_);
    strip_->setScene(scene_, now);
    count_->setText(QStringLiteral("%1 批").arg(scene_.totalCount));
    clock_->setText(QDateTime::currentDateTime().toString(QStringLiteral("hh:mm:ss")));
    refreshStateText();
    updateBanner(scene_);

    if (ppi_->selectedTrack() != 0) {
        const int row = model_->rowOfTrack(ppi_->selectedTrack());
        if (row >= 0 && table_->selectionModel()->currentIndex().row() != row) {
            table_->selectRow(row);
        }
    }
}

void WorkbenchWindow::onTrackSelected(uint16_t trackId) {
    if (trackId == 0) return;
    ppi_->setSelectedTrack(trackId);
    const int row = model_->rowOfTrack(trackId);
    if (row >= 0) {
        table_->selectRow(row);
        table_->scrollTo(model_->index(row, 0), QAbstractItemView::PositionAtCenter);
    }
    // 大 PPI / 威胁列表选中与打击页目标详情联动
    if (strikeWidget_ != nullptr) {
        strikeWidget_->selectTrack(trackId);
    }
}

void WorkbenchWindow::closeEvent(QCloseEvent* event) {
    stopEngine();
    QMainWindow::closeEvent(event);
}
