#include "simulation_ui.h"
#include <QFileDialog>

namespace radar::cfg {
using namespace ui;
namespace {
const QStringList logHeaders{"时间", "等级", "来源模块", "日志内容"};
void logRow(QTableWidget *t, int i, const Entry &e) {
    cell(t, i, 0, e.time, "#a1b7cf", true);
    cell(t, i, 1, "●  " + e.level, severity(e.level));
    cell(t, i, 2, e.source, "#a1b7cf");
    cell(t, i, 3, e.message);
}
void logColumns(QTableWidget *t, bool compact) {
    auto head = t->horizontalHeader();
    for (int i = 0; i < 3; ++i)
        head->setSectionResizeMode(i, QHeaderView::Fixed);
    t->setColumnWidth(0, compact ? 103 : 165);
    t->setColumnWidth(1, compact ? 85 : 141);
    t->setColumnWidth(2, compact ? 104 : 205);
}
} // namespace
QWidget *SimulationWindow::dashboard(bool detailPage) {
    auto page = new QWidget;
    auto g = grid(page);
    auto &s = session[detailPage ? 1 : 0];
    auto box = new Panel("虚拟会话");
    auto h = box->title;
    s.id = label("", "#9ab3cd", 14, false, true);
    h->addWidget(s.id);
    h->addStretch();
    s.caption = label("演示场景");
    h->addWidget(s.caption);
    auto suffix = detailPage ? "Detail" : "";
    s.scene = combo(scenes, QString("scene") + suffix, 155);
    h->addWidget(s.scene);
    s.toggle = button("", "plug", "control", QString("connect") + suffix);
    h->addWidget(s.toggle);
    s.pause = button("", "pause", "primary", QString("pause") + suffix);
    h->addWidget(s.pause);
    connect(s.scene, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int i) {
        model.select(i);
        changed();
    });
    connect(s.toggle, &QPushButton::clicked, this, [this] {
        model.toggle();
        if (model.state == Simulation::Retry)
            retry.start(1800);
        restartPulse();
        changed();
    });
    connect(s.pause, &QPushButton::clicked, this, [this] {
        model.pause();
        restartPulse();
        changed();
    });
    auto metrics = makeLayout<QHBoxLayout>(nullptr);
    box->body->addLayout(metrics, 1);
    QStringList titles{"连接状态", "模拟状态", "运行时长", "数据更新", "异常状态"};
    for (int j = 0; j < 5; ++j) {
        auto pair = makeLayout<QHBoxLayout>(nullptr, 0, 0, 10);
        pair->addStretch();
        auto icon = s.icon[j] = new QLabel;
        icon->setAlignment(Qt::AlignCenter);
        pair->addWidget(icon);
        auto values = makeLayout<QVBoxLayout>(nullptr, 0, 0, 4);
        values->addStretch();
        values->addWidget(label(titles[j], muted, 13));
        s.metric[j] = label();
        values->addWidget(s.metric[j]);
        values->addStretch();
        pair->addLayout(values);
        pair->addStretch();
        metrics->addLayout(pair, 1);
        if (j < 4) {
            auto line = new QWidget;
            line->setFixedSize(1, 46);
            line->setStyleSheet("background:#29394b");
            metrics->addWidget(line);
        }
    }
    auto traffic = new Panel("模拟通信监测");
    traffic->title->addStretch();
    auto range = combo({"最近 30 秒", "最近 60 秒", "最近 120 秒"}, QString("range") + suffix, 111);
    range->setCurrentIndex(1);
    traffic->title->addWidget(range);
    s.traffic = new Traffic;
    traffic->body->addWidget(s.traffic, 1);
    connect(range, qOverload<int>(&QComboBox::currentIndexChanged), this, [chart = s.traffic](int i) {
        chart->range = 30 << i;
        chart->update();
    });
    if (detailPage) {
        sessions = g;
        auto scenePanel = new Panel("演示场景");
        scenePanel->title->addWidget(label("选择后重新连接", muted, 12));
        scenePanel->title->addStretch();
        QStringList description{"模拟连接成功并开始运行", "首次失败，1.8 秒后自动重试",
                                "模拟请求超时，保持离线", "模拟连接被虚拟端拒绝", "连接成功后 6 秒模拟断开"};
        for (int i = 0; i < 5; ++i) {
            auto b = scenarios[i] = button("◉    " + scenes[i], "", "scene", "scenario" + QString::number(i));
            b->setCheckable(true);
            b->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
            auto col = makeLayout<QVBoxLayout>(b, 0, 0);
            col->setContentsMargins(40, 29, 6, 0);
            auto desc = label(description[i], muted, 12);
            desc->setWordWrap(true);
            desc->setAttribute(Qt::WA_TransparentForMouseEvents);
            col->addWidget(desc);
            scenePanel->body->addWidget(b, 1);
            connect(b, &QPushButton::clicked, this, [this, i] {
                if (model.scene == i) {
                    scenarios[i]->setChecked(true);
                    return;
                }
                model.select(i);
                changed();
            });
        }
        auto response = combo({"正常回读", "模拟差异", "模拟超时"}, "replyMode", 108);
        auto choices = makeLayout<QHBoxLayout>(nullptr, 10, 8, 6);
        choices->addWidget(label("参数回读", muted, 12));
        choices->addStretch();
        choices->addWidget(response);
        scenePanel->body->addLayout(choices);
        connect(response, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, response](int i) {
            model.reply = static_cast<Simulation::Reply>(i);
            model.log("回读场景切换为" + response->currentText(), "信息", "参数配置");
            changed();
        });
        scenePanel->note("所有场景均在本地模拟，不发起真实连接。")->setWordWrap(true);
        auto strip = new QWidget;
        strip->setObjectName("strip");
        auto steps = makeLayout<QHBoxLayout>(strip, 20, 12, 12);
        QStringList names{"选择场景", "模拟连接", "建立会话", "数据更新"};
        for (int i = 0; i < 4; ++i) {
            chain[i] = label("●  " + names[i]);
            steps->addWidget(chain[i]);
            if (i < 3) {
                auto line = new QWidget;
                line->setFixedHeight(1);
                line->setStyleSheet("background:#385268");
                steps->addWidget(line, 1);
            }
        }
        box->body->addWidget(strip);
        auto events = new Panel("会话事件");
        events->title->addStretch();
        auto all = button("全部日志 →");
        events->title->addWidget(all);
        connect(all, &QPushButton::clicked, this, [this] { go(6); });
        timeline = list("timeline");
        timeline->setWordWrap(true);
        timeline->setSelectionMode(QAbstractItemView::NoSelection);
        events->body->addWidget(timeline, 1);
        g->addWidget(scenePanel, 0, 0, 2, 1);
        g->addWidget(box, 0, 1, 1, 2);
        g->addWidget(traffic, 1, 1);
        g->addWidget(events, 1, 2);
        g->setColumnStretch(0, 67);
        g->setColumnStretch(1, 125);
        g->setColumnStretch(2, 100);
        g->setRowStretch(0, 36);
        g->setRowStretch(1, 64);
    } else {
        overview = g;
        auto info = new Panel("参数概览");
        overviewDiff = label();
        info->title->addWidget(overviewDiff);
        info->title->addStretch();
        readAll = button(" 全部回读", "refresh-cw", "link", "readAll");
        info->title->addWidget(readAll);
        connect(readAll, &QPushButton::clicked, this, [this] {
            model.readback();
            changed();
        });
        params = table({"配置项", "当前保存值", "回读状态"}, "overview", true);
        params->setRowCount(4);
        params->verticalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        params->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
        params->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Fixed);
        info->body->addWidget(params, 1);
        connect(params, &QTableWidget::cellClicked, this, [this](int r, int) { go(2 + r); });
        auto recentPanel = new Panel("操作日志");
        recentPanel->title->addStretch();
        level[0] = combo({"全部等级", "信息", "警告", "错误"}, "overviewLevel", 99);
        recentPanel->title->addWidget(level[0]);
        auto more = button("查看全部 →");
        recentPanel->title->addWidget(more);
        connect(more, &QPushButton::clicked, this, [this] { go(6); });
        recent = table(logHeaders, "recent");
        logColumns(recent, false);
        recent->verticalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        recentPanel->body->addWidget(recent, 1);
        g->addWidget(box, 0, 0, 1, 2);
        g->addWidget(traffic, 1, 0);
        g->addWidget(info, 1, 1);
        g->addWidget(recentPanel, 2, 0, 1, 2);
        g->setRowStretch(1, 1);
    }
    return page;
}
QWidget *SimulationWindow::logPage() {
    auto page = new QWidget;
    auto g = grid(page);
    auto p = new Panel("操作日志");
    logCount = label();
    p->title->addWidget(logCount);
    p->title->addStretch();
    csv = button(" 导出筛选结果", "download", "link", "exportFiltered");
    p->title->addWidget(csv);
    connect(csv, &QPushButton::clicked, this, [this] {
        auto path = QFileDialog::getSaveFileName(this, "导出筛选结果", "操作日志.csv", "CSV (*.csv)");
        if (path.isEmpty())
            return;
        bool ok = Simulation::exportCsv(path, visible);
        model.log(ok ? "筛选日志已导出" : "日志导出失败", ok ? "信息" : "错误", "配置文件");
        changed();
    });
    auto barRow = makeLayout<QHBoxLayout>(nullptr, 14, 12, 10);
    source = combo({"全部模块", "虚拟会话", "模拟通信", "参数配置", "配置文件"}, "source", 108);
    level[1] = combo({"全部等级", "信息", "警告", "错误"}, "logLevel", 106);
    search = new QLineEdit;
    search->setPlaceholderText("搜索日志内容");
    search->setObjectName("search");
    search->setMaximumWidth(320);
    search->setClearButtonEnabled(true);
    barRow->addWidget(source);
    barRow->addWidget(level[1]);
    barRow->addStretch();
    barRow->addWidget(search, 2);
    p->body->addLayout(barRow);
    logs = table(logHeaders, "events", true);
    logColumns(logs, true);
    p->body->addWidget(logs, 1);
    auto d = new Panel("日志详情");
    logDetail = detail();
    d->body->addWidget(logDetail, 1);
    g->addWidget(p, 0, 0);
    g->addWidget(d, 0, 1);
    g->setColumnStretch(0, 24);
    g->setColumnStretch(1, 10);
    d->setMinimumWidth(250);
    for (int i = 0; i < 2; ++i)
        connect(level[i], qOverload<int>(&QComboBox::currentIndexChanged), this, [this, i](int j) {
            QSignalBlocker guard(level[1 - i]);
            level[1 - i]->setCurrentIndex(j);
            updateLogs();
        });
    connect(source, &QComboBox::currentTextChanged, this, &SimulationWindow::updateLogs);
    connect(search, &QLineEdit::textChanged, this, &SimulationWindow::updateLogs);
    connect(logs, &QTableWidget::currentCellChanged, this, &SimulationWindow::updateDetail);
    return page;
}
void SimulationWindow::updateLogs() {
    QSignalBlocker block(logs);
    auto selected = logs->currentRow();
    auto last = visible.value(selected);
    int choice = 0;
    visible.clear();
    timeline->clear();
    recent->setRowCount(0);
    for (auto &e : model.events) {
        if (e.demo != model.demo)
            continue;
        if (e.source == "虚拟会话" && e.session == model.sessionId()) {
            auto item = new QListWidgetItem("●   " + e.time + "    " + e.message, timeline);
            item->setForeground(QColor(e.level == "信息" ? cyan : severity(e.level)));
        }
        if (level[0]->currentIndex() && level[0]->currentText() != e.level)
            continue;
        if (recent->rowCount() < 5) {
            int row = recent->rowCount();
            recent->insertRow(row);
            logRow(recent, row, e);
        }
        if (source->currentIndex() && source->currentText() != e.source)
            continue;
        if (!e.message.contains(search->text().trimmed(), Qt::CaseInsensitive))
            continue;
        if (e.session == last.session && e.time == last.time && e.message == last.message)
            choice = visible.size();
        visible << e;
    }
    logs->setRowCount(visible.size());
    for (int i = 0; i < visible.size(); ++i)
        logRow(logs, i, visible[i]);
    csv->setEnabled(!visible.isEmpty());
    logCount->setText(QString("%1 条").arg(visible.size()));
    if (!visible.isEmpty())
        logs->setCurrentCell(choice, 0);
    if (!recent->rowCount()) {
        recent->setRowCount(1);
        cell(recent, 0, 3, "暂无匹配日志", muted);
    }
    updateDetail();
}
void SimulationWindow::updateDetail() {
    int i = logs->currentRow();
    if (i < 0 || i >= visible.size()) {
        logDetail->setText("暂无匹配日志");
        return;
    }
    auto e = visible[i];
    auto result =
        rich(e.level, severity(e.level), 20) + "<br><br>" +
        info({"发生时间", e.time, "来源模块", e.source, "会话编号", e.session,
              "运行环境", e.demo ? "演示模式" : "普通离线"}) +
        "<br>" + rich("事件内容", ink, 16) + "<br><br>" + rich(e.message, "#aabfd5");
    if (e.level == "错误")
        result += "<br><br>" + rich(e.source == "配置文件"
                                        ? "请按照导出的 JSON 格式核对文件内容和参数范围，再重新导入。"
                                        : "请在虚拟会话中检查演示场景，切换至正常成功后重新连接。",
                                    yellow);
    logDetail->setText(result);
}
QWidget *SimulationWindow::frequency() {
    auto page = new QWidget;
    auto g = grid(page);
    auto p = new Panel("频点分布");
    p->title->addWidget(label("虚拟频点表 · 只读", muted, 13));
    p->title->addStretch();
    unit = combo({"GHz", "MHz"}, "unit", 82);
    p->title->addWidget(unit);
    auto h = makeLayout<QHBoxLayout>(nullptr, 25, 28, 12);
    h->addWidget(image("radio", blue, 23));
    h->addWidget(label("当前工作频点"));
    freqValue = label("", ink, 32, false, true);
    freqUnit = label();
    freqStatus = label();
    h->addWidget(freqValue);
    h->addWidget(freqUnit);
    h->addStretch();
    h->addWidget(freqStatus);
    p->body->addLayout(h);
    spectrum = new Spectrum;
    spectrum->setObjectName("spectrum");
    auto frame = makeLayout<QHBoxLayout>(nullptr, 24, 36);
    frame->addWidget(spectrum);
    p->body->addLayout(frame, 1);
    p->note("选择频点查看报文，不会更改当前工作频点。");
    auto d = new Panel("频点详情");
    freqFocus = label();
    d->title->addWidget(freqFocus);
    d->title->addStretch();
    freqDetail = detail();
    d->body->addWidget(freqDetail, 1);
    d->setMinimumWidth(260);
    spectrum->changed = [this] { updateFrequency(); };
    connect(unit, &QComboBox::currentTextChanged, this, &SimulationWindow::updateFrequency);
    g->addWidget(p, 0, 0);
    g->addWidget(d, 0, 1);
    g->setColumnStretch(0, 24);
    g->setColumnStretch(1, 10);
    return page;
}
void SimulationWindow::updateFrequency() {
    auto u = unit->currentText();
    const bool run = model.state == Simulation::Running;
    spectrum->ghz = u == "GHz";
    int i = spectrum->selected;
    spectrum->update();
    freqValue->setText(spectrum->value(4));
    freqUnit->setText(u);
    freqFocus->setText("F0" + QString::number(i + 1));
    freqStatus->setText(run ? "模拟更新" : "更新停止");
    freqDetail->setText(info({"频点值", spectrum->value(i) + " " + u, "使用状态", i == 4 ? "工作中" : "备用",
                              "协议原值", QString::number(9390 + 5 * i) + " MHz", "频点间隔", "5 MHz",
                              "模拟会话", model.sessionId(), "更新时间", run ? clockLabel->text() : "已停止"}) +
                        "<br>" + rich("模拟协议 V1.0", ink, 16) +
                        "<br><br>离线会话按 MHz 上报整数频点。切换为 GHz 时，显示值除以 "
                        "1000，保留三位小数。<br><br>本页不提供频点写入操作。");
}
} // namespace radar::cfg
