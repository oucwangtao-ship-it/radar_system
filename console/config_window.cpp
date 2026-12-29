#include "config_window.h"
#include "live_link.h"
#include <QApplication>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace radar::cfg {
namespace {
QString text(const std::string& value) { return QString::fromStdString(value); }
QLabel* title(const QString& value) {
    auto label = new QLabel(value);
    label->setStyleSheet("font-size:16px;font-weight:600;");
    return label;
}
}

ConfigWindow::ConfigWindow(LiveLink* live) : live_(live) {
    setWindowTitle(live_ ? "雷达配置端 · 真链路 UDP" : "雷达配置端 · 离线仿真");
    setObjectName("configWindow");
#ifdef Q_OS_WIN
    setFont(QFont("Microsoft YaHei UI"));
#endif
    setStyleSheet(R"(
        #configWindow { background: #f4f6f9; }
        QWidget { color:#20344b; font-size:14px; }
        QLineEdit, QComboBox, QPushButton { min-height:26px; padding:1px 7px;
            background:white; border:1px solid #c5ced9; border-radius:4px; }
        QLineEdit:focus, QPushButton:focus, QComboBox:focus { border-color:#1667a6; }
        QPushButton { padding:1px 13px; }
        QPushButton:hover { background:#e3edf8; }
        QPushButton[primary="true"] { background:#17659b; color:white; border-color:#17659b; }
        QPushButton[primary="true"]:hover { background:#105381; }
        QPushButton:disabled, QComboBox:disabled { color:#8292a3; background:#e8edf3; }
        QTabWidget::pane { border:1px solid #cbd6e1; background:white; }
        QTabBar::tab { padding:6px 15px; background:#e6edf4; }
        QTabBar::tab:selected { color:#135888; background:white; border-top:2px solid #17659b; }
        QTableWidget { background:white; alternate-background-color:#f7f9fc;
            border:1px solid #d4dce6; selection-background-color:#d6e9fa; selection-color:#153b61; }
        QHeaderView::section { background:#e8eef5; border:0; padding:5px; font-weight:600; }
    )");
    auto root = new QVBoxLayout(this);
    root->setContentsMargins(20, 15, 20, 12);
    root->setSpacing(10);
    buildSession(root);
    buildParameters(root);
    feedback_ = new QLabel;
    feedback_->setObjectName("feedback");
    feedback_->setTextFormat(Qt::PlainText);
    feedback_->setWordWrap(true);
    root->addWidget(feedback_);
    buildHistory(root);
    auto path = new QLabel("工作目录   " + QDir::toNativeSeparators(QDir::currentPath()));
    path->setTextInteractionFlags(Qt::TextSelectableByMouse);
    path->setStyleSheet("font-size:12px;color:#526980;");
    path->setWordWrap(true);
    root->addWidget(path);

    service_.started();
    resize(1020, 730);
    if (live_) {
        live_->setCallback([this](const LiveEvent& ev) {
            const QString line = QString("live kind=%1 seq=%2 retries=%3 elapsed=%4ms %5")
                .arg(static_cast<int>(ev.kind)).arg(ev.seq).arg(ev.retries)
                .arg(ev.elapsedMs).arg(ev.detail);
            service_.logLive(line.toStdString());
            const bool ok = ev.kind == LiveEvent::Kind::success ||
                            ev.kind == LiveEvent::Kind::connected ||
                            ev.kind == LiveEvent::Kind::sent;
            notify(line, !ok);
        });
        notify("真链路 UDP 已就绪。选择任务后点“下发命令”，按 1 s × 3 次同 seq 重发并等 0xF000。");
    } else {
        notify("仅使用本地样例，不连接设备。点击“模拟连接”后可演示任务反馈。");
    }
}

ConfigWindow::~ConfigWindow() {
    if (live_) live_->stop();
    if (service_.state() != VirtualSession::State::disconnected) service_.disconnect();
    service_.stopped(service_.logOk() ? 0 : 4);
}

void ConfigWindow::buildSession(QVBoxLayout* root) {
    auto bar = new QHBoxLayout;
    auto heading = title("雷达配置端");
    heading->setStyleSheet("font-size:22px;font-weight:600;");
    bar->addWidget(heading);
    auto badge = new QLabel(live_ ? "真链路 UDP" : "离线仿真");
    badge->setStyleSheet("background:#daebf8;color:#175885;padding:3px 8px;border-radius:4px;");
    bar->addWidget(badge);
    bar->addStretch();
    endpoint_ = new QLabel;
    link_ = new QLabel;
    link_->setObjectName("link");
    toggle_ = new QPushButton;
    toggle_->setObjectName("toggle");
    toggle_->setProperty("primary", true);
    bar->addWidget(endpoint_);
    bar->addSpacing(10);
    bar->addWidget(link_);
    bar->addWidget(toggle_);
    root->addLayout(bar);

    auto row = new QHBoxLayout;
    row->addWidget(title("任务演示"));
    task_ = new QComboBox;
    task_->setObjectName("task");
    task_->addItems({"待机", "搜索", "跟踪", "展开（待机）", "撤收", "故障样例"});
    // 真链路下“故障样例”仅是离线演示项，隐藏以免越界下发（Issue #19）
    if (live_) task_->removeItem(5);
    scenario_ = new QComboBox;
    scenario_->setObjectName("scenario");
    scenario_->addItem("正常成功", "success");
    scenario_->addItem("重试后恢复", "recover");
    scenario_->addItem("超时", "timeout");
    scenario_->addItem("拒绝", "reject");
    scenario_->addItem("中途断开", "disconnect");
    play_ = new QPushButton(live_ ? "下发命令" : "运行演示");
    play_->setObjectName("play");
    row->addWidget(task_);
    row->addSpacing(8);
    auto scenarioLabel = new QLabel("模拟结果");
    row->addWidget(scenarioLabel);
    row->addWidget(scenario_);
    if (live_) {
        scenarioLabel->hide();
        scenario_->hide();
    }
    row->addWidget(play_);
    row->addStretch();
    root->addLayout(row);
    status_ = new QLabel;
    status_->setObjectName("status");
    status_->setStyleSheet("background:#e6eef7;padding:9px;border-radius:4px;");
    status_->setWordWrap(true);
    root->addWidget(status_);
    connect(toggle_, &QPushButton::clicked, this, &ConfigWindow::toggleLink);
    connect(play_, &QPushButton::clicked, this, &ConfigWindow::play);
}

void ConfigWindow::toggleLink() {
    if (live_) {
        if (live_->isBound()) {
            live_->close();
            notify("已断开真 UDP 链路。");
        } else {
            const auto& net = service_.network();
            bool portOk = false;
            const quint16 port = text(net[3]).toUShort(&portOk);
            if (!portOk || !live_->bind(0) || !live_->setTarget(text(net[0]), port)) {
                notify("真链路目标无效，请检查网络页 IP 与端口。", true);
                return;
            }
            notify(QString("已连接真链路 UDP：%1").arg(live_->targetText()));
        }
        return;
    }
    if (service_.state() == VirtualSession::State::disconnected) {
        service_.connect();
        sample_ = StatusExample::standby;
        service_.showStatus(sample_);
        notify("已连接本地虚拟会话，当前为待机样例。");
    } else {
        service_.disconnect();
        notify("虚拟会话已断开，状态区已清空。");
    }
}

void ConfigWindow::play() {
    if (live_) {
        using MsgId = proto::MsgId;
        const int idx = task_->currentIndex();
        const uint16_t ids[] = {MsgId::MSG_CMD_STANDBY, MsgId::MSG_CMD_SEARCH,
                                MsgId::MSG_CMD_TRACK, MsgId::MSG_CMD_DEPLOY,
                                MsgId::MSG_CMD_DEPLOY};
        const uint8_t tasks[] = {1, 1, 1, 1, 0};
        if (idx < 0 || idx >= 5) {
            notify("真链路任务项无效。", true);
            return;
        }
        // Issue #18：0x1005 必须走 41 B TrackCmdPayload（整包 75 B）
        const bool ok = (idx == 2)
            ? live_->sendTrackCommand(1, 0, 0, 0, 0, 0, 0)
            : live_->sendSimpleCommand(ids[idx], tasks[idx]);
        if (!ok) notify("真链路未就绪，请先连接雷达。", true);
        return;
    }
    const auto events = service_.simulate(scenario_->currentData().toString().toStdString());
    if (events.empty()) return notify("无法识别演示场景。", true);
    const auto& last = events.back();
    const bool ok = last.kind == VirtualSession::Kind::success;
    // 仅成功时替换只读样例。拒绝和超时保留原状态。
    if (ok) {
        constexpr StatusExample examples[] = {StatusExample::standby, StatusExample::search,
            StatusExample::track, StatusExample::standby, StatusExample::retracted, StatusExample::fault};
        sample_ = examples[task_->currentIndex()];
        service_.showStatus(sample_);
    }
    notify(QString("%1 · %2    序号 %3    重试 %4 次    虚拟耗时 %5 ms")
           .arg(task_->currentText(), scenario_->currentText())
           .arg(last.sequence).arg(last.retries).arg(last.elapsed.count()), !ok);
}

void ConfigWindow::refreshStatus() {
    if (live_) {
        const bool online = live_->isBound();
        endpoint_->setText("雷达地址   " + live_->targetText());
        link_->setText(online ? "● 已连接" : "● 未连接");
        link_->setStyleSheet(online ? "color:#087553;" : "color:#61758a;");
        toggle_->setText(online ? "断开连接" : "连接雷达");
        play_->setEnabled(true);
        status_->setText("真链路 UDP   下发命令后等待 0xF000 应答   超时按协议 1 s × 3 次同 seq 重发");
        return;
    }
    const auto view = service_.status(sample_);
    const bool online = view.radar.has_value();
    const auto& network = service_.network();
    endpoint_->setText("虚拟地址   " + text(network[0]) + ":" + text(network[3]));
    link_->setText(online ? "● 已连接" : "● 未连接");
    link_->setStyleSheet(online ? "color:#087553;" : "color:#61758a;");
    toggle_->setText(online ? "断开连接" : "模拟连接");
    play_->setEnabled(online);
    if (!online) {
        status_->setText("工作状态    —           探测范围    —           频点    —           展开状态    —           故障    —");
        return;
    }
    const auto& snapshot = *view.radar;
    const auto work = snapshot.work == proto::STATE_SEARCH ? "搜索" :
                      snapshot.work == proto::STATE_TRACK ? "跟踪" : "待机";
    status_->setText(QString("工作状态    %1        探测范围    %2 m        频点    %3 GHz        展开状态    %4        故障    %5")
        .arg(work).arg(snapshot.rangeMeters).arg(snapshot.frequencyGHz, 0, 'f', 2)
        .arg(snapshot.deployed ? "已展开" : "已撤收").arg(snapshot.faults[0] ? "硬件异常 01" : "无"));
}

void ConfigWindow::buildHistory(QVBoxLayout* root) {
    auto row = new QHBoxLayout;
    row->addWidget(title("操作日志"));
    count_ = new QLabel;
    row->addWidget(count_);
    row->addStretch();
    group_ = new QComboBox;
    group_->setObjectName("group");
    group_->addItem("全部类别", "");
    group_->addItem("程序", "app");
    group_->addItem("位置", "position");
    group_->addItem("网络", "network");
    group_->addItem("静默区", "zone");
    group_->addItem("会话", "session");
    group_->addItem("状态", "status");
    group_->addItem("对比", "query");
    group_->addItem("频点", "frequency");
    level_ = new QComboBox;
    level_->setObjectName("level");
    level_->addItems({"全部等级", "INFO", "WARN", "ERROR", "UNKNOWN"});
    keyword_ = new QLineEdit;
    keyword_->setPlaceholderText("输入关键词，回车查询");
    keyword_->setClearButtonEnabled(true);
    auto reload = new QPushButton("刷新");
    row->addWidget(group_);
    row->addWidget(level_);
    row->addWidget(keyword_);
    row->addWidget(reload);
    root->addLayout(row);
    history_ = new QTableWidget(0, 4);
    history_->setObjectName("history");
    history_->setHorizontalHeaderLabels({"本地时间", "等级", "类别", "记录内容"});
    history_->verticalHeader()->hide();
    history_->verticalHeader()->setDefaultSectionSize(26);
    history_->setColumnWidth(0, 166);
    history_->setColumnWidth(1, 87);
    history_->setColumnWidth(2, 92);
    history_->horizontalHeader()->setStretchLastSection(true);
    history_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    history_->setSelectionBehavior(QAbstractItemView::SelectRows);
    history_->setAlternatingRowColors(true);
    history_->setShowGrid(false);
    history_->setWordWrap(false);
    history_->setMinimumHeight(105);
    root->addWidget(history_, 1);
    connect(reload, &QPushButton::clicked, this, &ConfigWindow::refreshHistory);
    connect(group_, &QComboBox::currentTextChanged, this, &ConfigWindow::refreshHistory);
    connect(level_, &QComboBox::currentTextChanged, this, &ConfigWindow::refreshHistory);
    connect(keyword_, &QLineEdit::returnPressed, this, &ConfigWindow::refreshHistory);
}

void ConfigWindow::refreshHistory() {
    const auto result = service_.history({group_->currentData().toString().toStdString(),
        keyword_->text().toStdString(), 100, level_->currentIndex() ? level_->currentText().toStdString() : ""});
    history_->setRowCount(0);
    if (result.status != HistoryResult::Status::ok) {
        count_->setText("日志读取失败");
        return;
    }
    count_->setText(QString("最近 %1 条").arg(result.entries.size()));
    count_->setToolTip({});
    if (result.skipped) count_->setToolTip(QString("跳过 %1 条损坏记录").arg(result.skipped));
    for (auto it = result.entries.rbegin(); it != result.entries.rend(); ++it) {
        const int row = history_->rowCount();
        history_->insertRow(row);
        const QString values[] = {
            QDateTime::fromSecsSinceEpoch(it->timestamp).toString("yyyy-MM-dd HH:mm:ss"),
            text(it->level), text(it->group), text(it->message)};
        for (int i = 0; i < 4; ++i) {
            auto cell = new QTableWidgetItem(values[i]);
            cell->setToolTip(values[i]);
            if (i == 1 && it->level == "ERROR") cell->setForeground(QColor("#ac3226"));
            if (i == 1 && it->level == "WARN") cell->setForeground(QColor("#965006"));
            history_->setItem(row, i, cell);
        }
    }
    history_->scrollToTop();
}

void ConfigWindow::notify(QString message, bool error) {
    if (!service_.logOk()) {
        message = "日志不可写，请检查工作目录权限并核对配置。";
        error = true;
    }
    feedback_->setText(message);
    feedback_->setStyleSheet(error ? "color:#b43624;" : "color:#185984;");
    refreshStatus();
    refreshHistory();
}

int runWindow(int argc, char** argv) {
    QStringList raw;
    for (int i = 1; i < argc; ++i) raw << QString::fromLocal8Bit(argv[i]);
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QApplication app(argc, argv);
    LiveLink* live = nullptr;
    for (int i = 0; i + 1 < raw.size(); ++i) {
        if (raw[i] != "--remote") continue;
        const QString target = raw[++i];
        const int colon = target.lastIndexOf(':');
        bool ok = false;
        const quint16 port = colon > 0 ? target.mid(colon + 1).toUShort(&ok) : 0;
        if (!ok || port == 0) continue;
        live = new LiveLink(&app);
        if (!live->bind(0) || !live->setTarget(target.left(colon), port)) {
            delete live;
            live = nullptr;
        }
    }
    ConfigWindow window(live);
    window.show();
    return app.exec();
}
}
