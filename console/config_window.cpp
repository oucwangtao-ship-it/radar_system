#include "config_window.h"
#include "simulation_window.h"
#include "dashboard.h"
#include <QCheckBox>
#include <QScreen>
#include <QScrollBar>
#include <iostream>
#include <QScrollArea>
#include "live_link.h"
#include <iterator>
#include <QApplication>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QTimer>
#include <QTabWidget>
#include <QTemporaryFile>
#include <QStandardPaths>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace radar::cfg {
namespace {
QString text(const std::string& value) { return QString::fromStdString(value); }
}

ConfigWindow::ConfigWindow(LiveLink* live)
    : service_("manual", live ? ConsoleService::Mode::udp : ConsoleService::Mode::offline), live_(live) {
    setWindowTitle(live_ ? "雷达配置端 · 真链路 UDP" : "雷达配置端 · 离线仿真");
    setObjectName("configWindow");
#ifdef Q_OS_WIN
    setFont(QFont("Microsoft YaHei UI"));
#endif
    setStyleSheet(dashboardStyle());
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    layout->addWidget(scroll);
    auto body = new QWidget;
    body->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    body->setObjectName("body");
    auto root = new QVBoxLayout(body);
    root->setSizeConstraint(QLayout::SetMinimumSize);
    const auto available = screen()->availableGeometry().size();
    const bool compact = available.height() < 840;
    root->setContentsMargins(18, compact ? 7 : 14, 18, compact ? 5 : 10);
    root->setSpacing(compact ? 5 : 9);
    scroll->setWidget(body);
    buildSession(root);
    // 命令行仅指定地址和端口，先同步表单，不写磁盘配置。
    if (live_ && live_->targetPort()) {
        auto net = service_.network();
        net[0] = live_->targetHost().toStdString();
        net[3] = std::to_string(live_->targetPort());
        if (NetworkSpec::validate(net) != ConfigError::none) net[1] = "255.255.255.255";
        service_.setNetwork(net);
    }
    buildParameters(root);
    feedback_ = new QLabel;
    feedback_->setObjectName("feedback");
    feedback_->setTextFormat(Qt::PlainText);
    feedback_->setWordWrap(true);
    root->addWidget(feedback_);
    buildHistory(root);
    auto footer = new QHBoxLayout;
    auto path = new QLabel("工作目录   " + QDir::toNativeSeparators(QDir::currentPath()));
    path->setTextFormat(Qt::PlainText);
    path->setTextInteractionFlags(Qt::TextSelectableByMouse);
    path->setObjectName("path");
    path->setWordWrap(true);
    footer->addWidget(path, 1);
    if (!live_) {
        auto importButton = new QPushButton("导入配置");
        auto exportButton = new QPushButton("导出配置");
        importButton->setObjectName("importProfile");
        exportButton->setObjectName("exportProfile");
        importButton->setToolTip("从 JSON 载入三页草稿，不会自动保存或应用");
        exportButton->setToolTip("将位置、网络、静默区三页草稿导出为 JSON");
        connect(importButton, &QPushButton::clicked, this, [this] { transferProfile(true); });
        connect(exportButton, &QPushButton::clicked, this, [this] { transferProfile(false); });
        footer->addWidget(importButton);
        footer->addWidget(exportButton);
    }
    auto motion = new QCheckBox("扫描动效");
    motion->setObjectName("motion");
    motion->setChecked(true);
    footer->addWidget(motion);
    root->addLayout(footer);
    connect(motion, &QCheckBox::toggled, logo_, &SweepLogo::setMotion);

    service_.started();
    resize(QSize(1190, 870).boundedTo(available - QSize(48, 48)));
    if (live_) {
        live_->setCallback([this](const LiveEvent& ev) {
            const QString line = QString("live kind=%1 seq=%2 retries=%3 elapsed=%4ms %5")
                .arg(static_cast<int>(ev.kind)).arg(ev.seq).arg(ev.retries)
                .arg(ev.elapsedMs).arg(ev.detail);
            service_.logLive(line.toStdString(), ev.logCode());
            notify(line, ev.logCode() == 3);
        });
        notify(live_->isBound() ? "本地 UDP 已绑定，尚未确认对端状态。" : "本地 UDP 尚未绑定。");
    } else {
        notify("仅使用本地样例，不连接设备。点击“模拟连接”后可演示任务反馈。");
    }
}

ConfigWindow::~ConfigWindow() {
    if (live_) {
        live_->setCallback({});
        live_->stop();
    }
    if (service_.state() != VirtualSession::State::disconnected) service_.disconnect();
    service_.stopped(service_.logOk() ? 0 : 4);
}

void ConfigWindow::buildSession(QVBoxLayout* root) {
    auto header = new QFrame;
    header->setObjectName("header");
    root->addWidget(header);
    auto bar = new QHBoxLayout(header);
    bar->setContentsMargins(14, 8, 18, 8);
    bar->setSpacing(15);
    logo_ = new SweepLogo;
    logo_->setObjectName("sweep");
    bar->addWidget(logo_);
    auto brand = new QVBoxLayout;
    brand->setSpacing(0);
    auto name = new QLabel("雷达配置端");
    name->setObjectName("brand");
    brand->addWidget(name);
    auto caption = new QLabel("iEye  /  RADAR CONFIGURATION");
    caption->setObjectName("subbrand");
    brand->addWidget(caption);
    bar->addLayout(brand);
    auto badge = new QLabel(live_ ? "UDP 模式" : "离线仿真");
    badge->setObjectName("badge");
    bar->addWidget(badge, 0, Qt::AlignVCenter);
    bar->addStretch();
    endpoint_ = new QLabel;
    endpoint_->setObjectName("endpoint");
    link_ = new QLabel;
    link_->setObjectName("link");
    toggle_ = new QPushButton;
    toggle_->setObjectName("toggle");
    toggle_->setProperty("primary", true);
    bar->addWidget(endpoint_);
    bar->addSpacing(10);
    bar->addWidget(link_);
    bar->addWidget(toggle_);
    auto session = panel(root);
    auto indicators = new QHBoxLayout;
    const QStringList labels{"工作状态", "探测范围", "工作频点", "展开状态", "故障状态"};
    for (int i = 0; i < labels.size(); ++i) {
        if (i > 0) {
            auto separator = new QFrame;
            separator->setObjectName("divider");
            separator->setFixedWidth(1);
            indicators->addWidget(separator);
        }
        auto block = new QHBoxLayout;
        block->setContentsMargins(i ? 10 : 0, 0, 0, 0);
        block->setSpacing(11);
        block->addWidget(metricIcon(i));
        auto metric = new QVBoxLayout;
        metric->setSpacing(2);
        auto label = new QLabel(labels[i]);
        label->setObjectName("muted");
        metric->addWidget(label);
        auto value = new QLabel;
        value->setAccessibleName(labels[i]);
        value->setObjectName(i == 0 ? "status" : QString("metric%1").arg(i));
        metrics_[i] = value;
        metric->addWidget(value);
        block->addLayout(metric, 1);
        indicators->addLayout(block, 1);
    }
    session->addLayout(indicators);
    auto row = new QHBoxLayout;
    row->setSpacing(10);
    row->addWidget(heading(live_ ? "任务" : "任务演示"));
    task_ = new Selector;
    task_->setObjectName("task");
    task_->addItems({"待机", "搜索", "跟踪", "展开（待机）", "撤收", "故障样例"});
    // 真链路下“故障样例”仅是离线演示项，隐藏以免越界下发（Issue #19）
    if (live_) task_->removeItem(5);
    scenario_ = new Selector;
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
    pause_ = new QPushButton("暂停上报");
    pause_->setObjectName("pauseReports");
    pause_->setCheckable(true);
    pause_->setVisible(!live_);
    pause_->setToolTip("连续缺失 3 次模拟上报后断开，可提前恢复");
    row->addWidget(pause_);
    reports_ = new QTimer(this);
    reports_->setInterval(1000);
    reports_->setTimerType(Qt::PreciseTimer);
    reports_->setObjectName("reportTimer");
    connect(reports_, &QTimer::timeout, this, &ConfigWindow::refreshReport);
    connect(pause_, &QPushButton::clicked, this, [this](bool paused) {
        if (!paused) service_.tickReport(true);
        notify(paused ? "已暂停模拟上报，连续缺失 3 次将断开。"
                      : "模拟上报已恢复。", paused);
    });
    row->addStretch();
    modeNote_ = new QLabel;
    modeNote_->setObjectName("muted");
    row->addWidget(modeNote_);
    session->addLayout(row);
    connect(toggle_, &QPushButton::clicked, this, &ConfigWindow::toggleLink);
    connect(play_, &QPushButton::clicked, this, &ConfigWindow::play);
}

void ConfigWindow::refreshReport() {
    if (live_ || !service_.virtualOnline()) return;
    service_.tickReport(!pause_->isChecked());
    if (!service_.virtualOnline()) {
        previewParameters();
        notify("模拟断链：连续 3 次未收到上报，状态已清空。点击“模拟连接”可恢复。", true);
    } else if (service_.missed()) {
        notify(QString("模拟上报中断 %1 / 3，显示上次状态。点击“恢复上报”可继续。")
               .arg(service_.missed()), true);
    } else {
        // 正常心跳只更新状态，不清除输入提示，也不反复读取日志。
        refreshStatus();
    }
}

void ConfigWindow::toggleLink() {
    if (live_) {
        if (live_->isBound()) {
            live_->close();
        } else {
            const auto& net = service_.network();
            const QString target = text(net[0]) + ":" + text(net[3]);
            if (!live_->bindTarget(target)) {
                notify("UDP 绑定失败，请检查本地端口与目标地址。", true);
                return;
            }
            notify(QString("本地 UDP 已绑定，目标地址：%1").arg(live_->targetText()));
        }
        return;
    }
    if (service_.state() == VirtualSession::State::disconnected) {
        service_.connect();
        previewParameters();
        sample_ = StatusExample::standby;
        service_.showStatus(sample_);
        notify("已连接本地虚拟会话，当前为待机样例。");
    } else {
        service_.disconnect();
        previewParameters();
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
        const uint8_t tasks[] = {0, 1, 1, 1, 0};
        if (idx < 0 || idx >= 5) {
            notify("真链路任务项无效。", true);
            return;
        }
        // Issue #18：0x1005 必须走 41 B TrackCmdPayload（整包 75 B）
        const bool ok = (idx == 2)
            ? live_->sendTrackCommand(1, 0, 0, 0, 0, 0, 0)
            : live_->sendSimpleCommand(ids[idx], tasks[idx]);
        if (!ok && !live_->isBound()) notify("本地 UDP 尚未绑定。", true);
        return;
    }
    // 先检查选择，避免空索引触发模拟事件或越界访问。
    constexpr StatusExample examples[] = {StatusExample::standby, StatusExample::search,
        StatusExample::track, StatusExample::standby, StatusExample::retracted, StatusExample::fault};
    const int index = task_->currentIndex();
    if (index < 0 || index >= static_cast<int>(std::size(examples)))
        return notify("请先选择有效的演示任务。", true);
    const auto events = service_.simulate(scenario_->currentData().toString().toStdString());
    if (events.empty()) return notify("无法识别演示场景。", true);
    const auto& last = events.back();
    if (!service_.virtualOnline()) previewParameters();
    const bool ok = last.kind == VirtualSession::Kind::success;
    // 仅成功时替换只读样例。拒绝和超时保留原状态。
    if (ok) {
        sample_ = examples[index];
        service_.showStatus(sample_);
    }
    const QString hint = !service_.virtualOnline() ? "   已断开，请重新模拟连接。" :
        !ok ? "   已保留上次状态。" : sample_ == StatusExample::fault ? "   模拟硬件异常。" : "";
    notify(QString("%1 · %2    序号 %3    重试 %4 次    虚拟耗时 %5 ms")
           .arg(task_->currentText(), scenario_->currentText())
           .arg(last.sequence).arg(last.retries).arg(last.elapsed.count()) + hint, !ok || sample_ == StatusExample::fault);
}

void ConfigWindow::refreshStatus() {
    const auto view = service_.status(sample_);
    const bool online = live_ ? live_->isBound() : view.radar.has_value();
    const auto& network = service_.virtualNetwork();
    if (!live_) {
        if (online && !reports_->isActive()) reports_->start();
        if (!online) {
            reports_->stop();
            pause_->setChecked(false);
        }
        pause_->setEnabled(online);
        pause_->setText(pause_->isChecked() ? "恢复上报" : "暂停上报");
    }
    updateVirtualControls();
    endpoint_->setText(live_ ? "目标地址   " + live_->targetText()
                             : "虚拟地址   " + text(network[0]) + ":" + text(network[3]));
    link_->setText(!online ? "● 未连接" : live_ ? "● 本地已绑定" : "● 已连接");
    link_->setStyleSheet(online ? "color:#45e0ac;" : "color:#a3b4ca;");
    toggle_->setText(online ? "断开连接" : live_ ? "绑定 UDP" : "模拟连接");
    play_->setEnabled(online && (live_ ? !live_->active() : !pause_->isChecked()));
    QStringList values{"—", "—", "—", "—", "—"};
    if (live_) {
        // 绑定成功不代表收到设备状态，不能用虚拟读数填充。
        modeNote_->setText(live_->active() ? "等待应答" : "未接入状态回显");
    } else if (view.radar) {
        const auto& snapshot = *view.radar;
        const auto work = snapshot.work == proto::STATE_SEARCH ? "搜索" :
                          snapshot.work == proto::STATE_TRACK ? "跟踪" : "待机";
        values = QStringList{work, QString("%1 m").arg(snapshot.rangeMeters),
            QString("%1 GHz").arg(snapshot.frequencyGHz, 0, 'f', 2),
            snapshot.deployed ? "已展开" : "已撤收", snapshot.faults[0] ? "硬件异常 01" : "正常"};
        modeNote_->setText(pause_->isChecked() ? QString("缺失 %1 / 3").arg(service_.missed()) :
            QString("模拟上报  #%1").arg(service_.reports()));
        if (pause_->isChecked()) {
            link_->setText("● 等待上报");
            link_->setStyleSheet("color:#ffc070;");
        }
    } else {
        modeNote_->setText("等待模拟连接");
    }
    for (int i = 0; i < values.size(); ++i) {
        const char* color = !view.radar || live_ ? "#758da7" :
            i == 4 ? (view.radar->faults[0] ? "#ff8389" : "#4be1ab") :
            i == 0 ? "#5ce6ff" : "#eef6ff";
        metrics_[i]->setStyleSheet(QString("font-size:18px;font-weight:600;color:%1;").arg(color));
        metrics_[i]->setText(values[i]);
    }
}

void ConfigWindow::buildHistory(QVBoxLayout* root) {
    auto logs = panel(root, 1);
    auto row = new QHBoxLayout;
    row->addWidget(heading("操作日志"));
    count_ = new QLabel;
    count_->setObjectName("count");
    row->addWidget(count_);
    row->addStretch();
    group_ = new Selector;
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
    level_ = new Selector;
    level_->setObjectName("level");
    level_->addItems({"全部等级", "INFO", "WARN", "ERROR", "UNKNOWN"});
    keyword_ = new QLineEdit;
    keyword_->setObjectName("keyword");
    keyword_->setPlaceholderText("输入关键词，回车查询");
    keyword_->setClearButtonEnabled(true);
    auto reload = new QPushButton("刷新");
    row->addWidget(group_);
    row->addWidget(level_);
    row->addWidget(keyword_);
    row->addWidget(reload);
    auto clear = new QPushButton("重置筛选");
    clear->setObjectName("clearFilters");
    row->addWidget(clear);
    exportLog_ = new QPushButton("导出 CSV");
    exportLog_->setObjectName("exportLog");
    exportLog_->setToolTip("导出表内记录至工作目录，不覆盖已有文件");
    row->addWidget(exportLog_);
    connect(clear, &QPushButton::clicked, this, [this] {
        const QSignalBlocker groupBlock(group_), levelBlock(level_), keywordBlock(keyword_);
        group_->setCurrentIndex(0);
        level_->setCurrentIndex(0);
        keyword_->clear();
        refreshHistory();
    });
    connect(exportLog_, &QPushButton::clicked, this, &ConfigWindow::exportHistory);
    logs->addLayout(row);
    history_ = new QTableWidget(0, 4);
    history_->setObjectName("history");
    history_->setHorizontalHeaderLabels({"本地时间", "等级", "类别", "记录内容"});
    history_->verticalHeader()->hide();
    history_->verticalHeader()->setDefaultSectionSize(29);
    history_->setColumnWidth(0, 186);
    history_->setColumnWidth(1, 87);
    history_->setColumnWidth(2, 92);
    history_->horizontalHeader()->setStretchLastSection(true);
    history_->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    history_->horizontalHeader()->setFixedHeight(32);
    history_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    history_->setSelectionBehavior(QAbstractItemView::SelectRows);
    history_->setAlternatingRowColors(true);
    history_->setShowGrid(false);
    history_->setWordWrap(false);
    history_->setMinimumHeight(32 + 3 * 29 + 2);
    history_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
    logs->addWidget(history_, 1);
    connect(reload, &QPushButton::clicked, this, &ConfigWindow::refreshHistory);
    connect(group_, &QComboBox::currentTextChanged, this, &ConfigWindow::refreshHistory);
    connect(level_, &QComboBox::currentTextChanged, this, &ConfigWindow::refreshHistory);
    connect(keyword_, &QLineEdit::returnPressed, this, &ConfigWindow::refreshHistory);
    connect(keyword_, &QLineEdit::textChanged, this, [this](const QString& value) {
        if (value.isEmpty()) refreshHistory();
    });
}

void ConfigWindow::refreshHistory() {
    const auto result = service_.history({group_->currentData().toString().toStdString(),
        keyword_->text().toStdString(), 100, level_->currentIndex() ? level_->currentText().toStdString() : ""});
    auto* scroll = history_->verticalScrollBar();
    const int offset = scroll->value();
    const int column = history_->currentColumn();
    const int selected = history_->currentRow();
    // 浏览旧记录时以原首行为锚点，新增日志不抢走滚动位置。
    const auto rowText = [this](int row) {
        QStringList fields;
        for (int i = 0; i < 4; ++i) fields << history_->item(row, i)->text();
        return fields;
    };
    const auto anchor = offset > 0 && offset < history_->rowCount() ? rowText(offset) : QStringList{};
    const auto selection = selected >= 0 ? rowText(selected) : QStringList{};
    history_->setRowCount(static_cast<int>(result.entries.size()));
    exportLog_->setEnabled(!result.entries.empty() && result.status == HistoryResult::Status::ok);
    if (result.status != HistoryResult::Status::ok) {
        history_->setRowCount(0);
        count_->setText("日志读取失败");
        return;
    }
    count_->setText(result.entries.empty() ? "无匹配记录" : QString("最近 %1 条").arg(result.entries.size()));
    count_->setToolTip({});
    if (result.skipped) count_->setToolTip(QString("跳过 %1 条损坏记录").arg(result.skipped));
    int row = 0;
    int nextOffset = -1, nextSelected = -1;
    for (auto it = result.entries.rbegin(); it != result.entries.rend(); ++it, ++row) {
        const QString values[] = {
            QDateTime::fromSecsSinceEpoch(it->timestamp).toString("yyyy-MM-dd HH:mm:ss"),
            text(it->level), text(it->group), (it->udp ? "[UDP] " : "") + text(it->message)};
        for (int i = 0; i < 4; ++i) {
            auto cell = history_->item(row, i);
            if (!cell) {
                cell = new QTableWidgetItem;
                history_->setItem(row, i, cell);
            }
            if (cell->text() == values[i]) continue;
            cell->setText(values[i]);
            cell->setData(Qt::ForegroundRole, QVariant());
            cell->setToolTip(values[i]);
            if (i == 1 && it->level == "ERROR") cell->setForeground(QColor("#ff808b"));
            if (i == 1 && it->level == "WARN") cell->setForeground(QColor("#ffbf65"));
            if (i == 1 && it->level == "INFO") cell->setForeground(QColor("#50d3ed"));
        }
        // 逐列匹配，避免 Qt 5.15 的 QStringList 比较依赖旧版 MSVC 迭代器。
        const auto matches = [&values](const QStringList& fields) {
            if (fields.size() != 4) return false;
            for (int i = 0; i < 4; ++i)
                if (fields.at(i) != values[i]) return false;
            return true;
        };
        if (matches(anchor) &&
            (nextOffset < 0 || qAbs(row - offset) < qAbs(nextOffset - offset))) nextOffset = row;
        if (matches(selection) &&
            (nextSelected < 0 || qAbs(row - selected) < qAbs(nextSelected - selected))) nextSelected = row;
    }
    if (selected >= 0 && nextSelected != selected)
        history_->setCurrentCell(nextSelected, column);
    scroll->setValue(nextOffset < 0 ? offset : nextOffset);
}

void ConfigWindow::exportHistory() {
    // 始终导出屏幕上的结果，随机后缀避免覆盖同名文件。
    const auto stamp = QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss");
    QTemporaryFile file(QDir::current().filePath("radar_cfg-" + stamp + "-XXXXXX.csv"));
    if (!file.open()) return notify("无法创建 CSV，请检查工作目录权限。", true);
    QByteArray csv("\xef\xbb\xbf"); // Excel 识别中文列名
    for (int row = -1; row < history_->rowCount(); ++row) {
        for (int col = 0; col < history_->columnCount(); ++col) {
            auto value = row < 0 ? history_->horizontalHeaderItem(col)->text()
                                 : history_->item(row, col)->text();
            // 日志内容当作文本，避免表格软件将其解释为公式。
            const auto plain = value.trimmed();
            if (!plain.isEmpty() && QString("=+-@").contains(plain.front())) value.prepend('\'');
            value.replace("\"", "\"\"");
            if (col) csv += ',';
            csv += '"' + value.toUtf8() + '"';
        }
        csv += "\r\n";
    }
    if (file.write(csv) != csv.size() || !file.flush())
        return notify("导出失败，请检查磁盘空间。", true);
    file.setAutoRemove(false);
    file.close();
    notify(QString("已导出 %1 条记录到工作目录   %2").arg(history_->rowCount())
           .arg(QFileInfo(file.fileName()).fileName()));
}

void ConfigWindow::notify(QString message, bool error) {
    if (!service_.logOk()) {
        message = "日志不可写，请检查工作目录权限并核对配置。";
        error = true;
    }
    feedback_->setText(message);
    feedback_->setStyleSheet(error
        ? "color:#ffadb2;background:#301f2b;border-left:3px solid #f37681;padding:7px 12px;"
        : "color:#a6e1fa;background:#10293b;border-left:3px solid #3cc7ed;padding:7px 12px;");
    refreshStatus();
    refreshHistory();
}

// 某些启动器继承只读目录。已有配置或日志时保留原路径，避免隐藏用户数据。
static void selectWorkingDirectory() {
    for (const auto file : {logFile, PositionSpec::filename, NetworkSpec::filename, Store::filename})
        if (QFileInfo::exists(QString::fromLatin1(file))) return;
    QTemporaryFile probe(QDir::current().filePath(".cfg-write-XXXXXX"));
    if (probe.open()) return;
    const QString path = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (!path.isEmpty() && QDir().mkpath(path)) QDir::setCurrent(path);
}

int runWindow(int argc, char** argv) {
    QStringList raw;
    for (int i = 1; i < argc; ++i) raw << QString::fromLocal8Bit(argv[i]);
    const int index = raw.indexOf("--remote");
    QString target;
    if (index >= 0) {
        QHostAddress address;
        quint16 port = 0;
        target = raw.value(index + 1);
        if (raw.count("--remote") != 1 || raw.contains("--classic") ||
            !LiveLink::parseEndpoint(target, address, port)) {
            std::cerr << "Expected one --remote IPv4:PORT (1..65535)\n";
            return 2;
        }
    }
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QApplication::setAttribute(Qt::AA_DisableWindowContextHelpButton);
    QApplication app(argc, argv);
    selectWorkingDirectory();
    if (index >= 0) {
        LiveLink live;
        if (!live.bindTarget(target)) {
            std::cerr << "UDP bind failed\n";
            return 4;
        }
        ConfigWindow window(&live);
        window.show();
        return app.exec();
    }
    if (!raw.contains("--classic")) {
        SimulationWindow simulation;
        simulation.show();
        return app.exec();
    }
    ConfigWindow window;
    window.show();
    return app.exec();
}
}
