#include "simulation_style.h"
#include "simulation_ui.h"
#include <QApplication>
#include <QDialog>
#include <QMessageBox>
#include <QCloseEvent>
#include <QMouseEvent>
#include <QScreen>
#include <QShortcut>
#include <QSizeGrip>
#include <QStyle>
#include <QWindow>
#include <QTime>

namespace radar::cfg {
using namespace ui;
SimulationWindow::SimulationWindow(QString path) : model(path) {
    setObjectName("simulation");
    setWindowTitle("雷达仿真配置系统");
    setWindowIcon(glyph("radio", cyan, 32));
    setWindowFlag(Qt::FramelessWindowHint);
    setMinimumSize(860, 700);
    setStyleSheet(simulationStyle);
    auto root = makeLayout<QVBoxLayout>(this);
    top = new QWidget;
    auto h = makeLayout<QHBoxLayout>(top, 12, 0, 4);
    h->addSpacing(8);
    auto title = label("雷达仿真配置系统", "#e2edf9", 21, true);
    title->setStyleSheet(
        "font:bold 21px 'Microsoft YaHei';border-left:4px solid #34d5ff;padding-left:13px;color:#e2edf9;");
    title->setFixedHeight(27);
    h->addWidget(title);
    h->addSpacing(13);
    auto mode = combo({"普通离线", "演示模式"}, "runMode", 116);
    mode->setToolTip("切换会重新开始虚拟会话，保留参数。演示模式包含示例时长、曲线和日志。");
    h->addWidget(mode);
    connect(mode, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int i) {
        model.setDemo(i == 1);
        auto response = findChild<QComboBox *>("replyMode");
        QSignalBlocker guard(response);
        response->setCurrentIndex(0);
        restartPulse();
        changed();
    });
    h->addStretch();
    fileButton = button(" offline.json", "folder-open");
    fileButton->setToolTip(model.storage);
    h->addWidget(fileButton);
    connect(fileButton, &QPushButton::clicked, this, [this] { go(7); });
    clockLabel = label("", ink, 16, true, true);
    h->addSpacing(14);
    h->addWidget(clockLabel);
    h->addSpacing(16);
    auto windowButton = [&](QString tip, QString icon) {
        auto b = button("", icon);
        b->setToolTip(tip);
        b->setAccessibleName(tip);
        b->setFixedSize(36, 32);
        h->addWidget(b);
        return b;
    };
    connect(windowButton("使用说明", "circle-question-mark"), &QPushButton::clicked, this,
            &SimulationWindow::showHelp);
    connect(windowButton("最小化", "minus"), &QPushButton::clicked, this, &QWidget::showMinimized);
    connect(windowButton("切换窗口", "square"), &QPushButton::clicked, this,
            [this] { isMaximized() ? showNormal() : showMaximized(); });
    auto closeButton = windowButton("关闭", "x");
    closeButton->setObjectName("closeWindow");
    connect(closeButton, &QPushButton::clicked, this, &QWidget::close);
    root->addWidget(top);
    bar = new QWidget;
    bar->setObjectName("bar");
    auto row = makeLayout<QHBoxLayout>(bar);
    row->addSpacing(12);
    for (int i = 0; i < 8; ++i) {
        auto b = nav[i] = button(pages[i], "", "nav", "page" + QString::number(i));
        b->setCheckable(true);
        b->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
        b->setIconSize({18, 18});
        connect(b, &QPushButton::clicked, this, [this, i] { go(i); });
        row->addWidget(b);
    }
    row->addStretch();
    root->addWidget(bar);
    root->addWidget(stack, 1);
    stack->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    stack->addWidget(dashboard(false));
    stack->addWidget(dashboard(true));
    for (int g = 0; g < 3; ++g)
        stack->addWidget(editor(g));
    stack->addWidget(frequency());
    stack->addWidget(logPage());
    stack->addWidget(filePage());
    auto foot = new QWidget;
    foot->setFixedHeight(30);
    foot->setObjectName("footer");
    auto bottom = makeLayout<QHBoxLayout>(foot, 12, 0, 10);
    bottom->addWidget(image("monitor", cyan, 14));
    bottom->addWidget(label("离线仿真模式　│", muted, 12));
    link = label();
    bottom->addWidget(link);
    bottom->addWidget(label("│　协议版本 V1.0", muted, 12));
    bottom->addStretch();
    updated = label("", muted, 12);
    bottom->addWidget(updated);
    bottom->addWidget(label("│　软件版本 v1.0.0", muted, 12));
    bottom->addWidget(new QSizeGrip(this));
    root->addWidget(foot);
    toast = new QLabel(this);
    toast->setObjectName("toast");
    toast->setAttribute(Qt::WA_TransparentForMouseEvents);
    toast->hide();
    dismiss.setSingleShot(true);
    connect(&dismiss, &QTimer::timeout, toast, &QLabel::hide);
    connect(new QShortcut(Qt::Key_Escape, this), &QShortcut::activated, this, [this] { go(0); });
    connect(new QShortcut(Qt::Key_F1, this), &QShortcut::activated, this, &SimulationWindow::showHelp);
    retry.setSingleShot(true);
    connect(&retry, &QTimer::timeout, this, [this] {
        model.recover();
        restartPulse();
        changed();
    });
    connect(&pulse, &QTimer::timeout, this, [this] {
        auto old = model.state;
        model.tick(measurement.restart());
        if (old != model.state)
            changed();
        else
            updateClock();
    });
    pulse.setTimerType(Qt::PreciseTimer);
    restartPulse();
    updateHistory(-1);
    updateSession();
    updateLogs();
    updateFrequency();
    go(0);
    resize(QSize(1280, 860).boundedTo(QApplication::primaryScreen()->availableSize()));
    if (!model.startupWarning.isEmpty())
        changed();
}
void SimulationWindow::restartPulse() {
    measurement.start();
    pulse.start(1000);
}
void SimulationWindow::closeEvent(QCloseEvent *event) {
    if (model.draft == model.saved)
        return QWidget::closeEvent(event);
    QMessageBox box(QMessageBox::NoIcon, "未保存的参数",
                    "还有未保存的参数。是否保存所有修改后退出？", QMessageBox::NoButton, this);
    box.setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    auto save = box.addButton("保存并退出", QMessageBox::AcceptRole);
    auto discard = box.addButton("放弃修改", QMessageBox::DestructiveRole);
    auto cancel = box.addButton("取消", QMessageBox::RejectRole);
    box.setDefaultButton(cancel);
    box.setEscapeButton(cancel);
    box.exec();
    if (box.clickedButton() == discard || (box.clickedButton() == save && model.save()))
        return QWidget::closeEvent(event);
    event->ignore();
    if (box.clickedButton() != save)
        return;
    const auto issues = Simulation::errors(model.draft);
    for (int i = 0; i < 9; ++i) {
        if (!issues[i].isEmpty()) {
            go(i < 3 ? 2 : i < 7 ? 3 : 4);
            inputs[i]->setFocus();
            inputs[i]->selectAll();
            break;
        }
    }
    changed();
}
void SimulationWindow::go(int index) {
    stack->setCurrentIndex(index);
    toast->hide();
    for (int i = 0; i < 8; ++i) {
        nav[i]->setChecked(index == i);
        nav[i]->setIcon(glyph(icons[i], i == index ? "#50dfff" : "#afc2d8"));
    }
    updateParams();
    if (index == 6)
        updateLogs();
    if (index == 7)
        updateFiles();
}
void SimulationWindow::changed() {
    updateSession();
    updateParams();
    updateLogs();
    updateFiles();
    const auto &e = model.events.first();
    toast->setText(rich(e.level == "信息" ? "✓　" : "⚠　", e.level == "信息" ? green : severity(e.level)) +
                   rich(e.message, ink));
    toast->adjustSize();
    toast->move((width() - toast->width()) / 2, height() - 48 - toast->height());
    toast->raise();
    toast->show();
    dismiss.start(2800);
}
void SimulationWindow::updateClock() {
    auto clock = QTime::currentTime().toString("HH:mm:ss");
    clockLabel->setText(clock);
    const bool run = model.state == Simulation::Running;
    updated->setText("最近更新　" + (run ? clock : "已停止"));
    for (auto &s : session) {
        s.metric[2]->setText(QString("%1:%2").arg(model.seconds / 3600, 2, 10, QChar('0'))
                             .arg(QTime(0, 0).addSecs(model.seconds).toString("mm:ss")));
        const double hz = model.demo ? 10.0 : model.reportHz;
        s.metric[3]->setText(QString::number(run ? hz : 0.0, 'f', 1) + " Hz");
        s.traffic->demo = model.demo;
        s.traffic->rates = model.rates;
        s.traffic->seconds = model.seconds;
        s.traffic->running = run;
        s.traffic->update();
    }
    updateFrequency();
}
void SimulationWindow::updateSession() {
    bool on = model.online(), run = model.state == Simulation::Running,
         busy = model.state == Simulation::Retry;
    bool error = !on && !busy && model.state != Simulation::Idle;
    if (!busy)
        retry.stop();
    link->setText("●  " + (on ? QString("虚拟链路正常") : model.status()));
    labelStyle(link, on ? green : yellow, 12);
    readAll->setEnabled(on);
    const QStringList colors{on      ? green
                             : error ? red
                                     : yellow,
                             run ? cyan : yellow, blue, cyan, error ? red : green};
    const QStringList symbols{"cable", "activity", "clock-3", "radio", "shield-check"};
    for (auto &s : session) {
        QSignalBlocker guard(s.scene);
        s.scene->setCurrentIndex(model.scene);
        s.toggle->setEnabled(!busy);
        s.toggle->setText(on ? " 断开连接" : " 模拟连接");
        s.toggle->setIcon(glyph(on ? "unplug" : "plug", ink, 16));
        s.pause->setText(run ? " 暂停运行" : " 恢复运行");
        s.pause->setIcon(glyph(run ? "pause" : "play", "white", 14));
        s.pause->setEnabled(on);
        s.metric[0]->setText(model.status());
        s.metric[1]->setText(on ? (run ? "运行中" : "已暂停") : "未运行");
        s.id->setText("  " + model.sessionId());
        s.metric[3]->setToolTip(model.demo ? "演示频率" : "最近一次本地模拟上报频率");
        s.metric[4]->setText(error ? "连接异常" : "无异常");
        bool detailPage = &s == &session[1];
        bool small = width() < 1010;
        s.id->setVisible(!detailPage || width() > 1190);
        s.caption->setVisible(!detailPage || width() > 1190);
        s.scene->setFixedWidth(small ? 119 : 155);
        for (int j = 0; j < 5; ++j) {
            auto icon = s.icon[j];
            icon->setVisible(!detailPage || width() > 1190);
            icon->setFixedSize(small ? 32 : 44, small ? 32 : 44);
            icon->setPixmap(glyph(symbols[j], colors[j], small ? 20 : 24));
            icon->setStyleSheet("border-radius:6px;border:1px solid #30" + colors[j].mid(1) +
                                ";background:#15" + colors[j].mid(1) + ";");
            bool mono = j == 2 || j == 3;
            labelStyle(s.metric[j], mono ? "#ebf5ff" : colors[j],
                  small        ? 16
                  : detailPage ? 18
                               : qBound(18, qRound(width() * .0144), 23),
                  true, mono);
        }
    }
    for (int j = 0; j < 5; ++j)
        scenarios[j]->setChecked(model.scene == j);
    for (int j = 0; j < 4; ++j)
        labelStyle(chain[j],
              j == 0 || (on && (j < 3 || run)) ? green
              : j == 1 && error                ? red
              : j == 1 && busy                 ? yellow
                                               : muted,
              13);
    updateClock();
}
void SimulationWindow::resizeEvent(QResizeEvent *) {
    top->setFixedHeight(qBound(50, qRound(height() * .069), 68));
    bar->setFixedHeight(qBound(44, qRound(height() * .0545), 56));
    fileButton->setVisible(width() > 1010);
    for (auto b : nav) {
        b->setFixedWidth(width() <= 1180 ? (width() - 14) / 8 : qMin(155, width() / 10));
        b->setProperty("compact", width() <= 1010);
        b->style()->unpolish(b);
        b->style()->polish(b);
    }
    int gap = qBound(10, qRound(height() * .0155), 16);
    for (int i = 0; i < 8; ++i) {
        auto l = stack->widget(i)->layout();
        int x = qBound(12, qRound(width() * .013), 24);
        l->setContentsMargins(x, gap, x, gap);
        l->setSpacing(gap);
    }
    overview->setColumnStretch(0, width() <= 1010 ? 76 : width() <= 1180 ? 87 : 100);
    overview->setColumnStretch(1, width() <= 1180 ? 100 : 105);
    overview->itemAtPosition(0, 0)->widget()->setFixedHeight(qBound(126, qRound(height() * .176), 174));
    overview->itemAtPosition(2, 0)->widget()->setFixedHeight(qBound(210, qRound(height() * .304), 355));
    overviewDiff->setVisible(width() > 1010);
    for (auto head : findChildren<QWidget *>("head"))
        head->setFixedHeight(qBound(42, qRound(height() * .054), 54));
    for (auto s : session)
        s.scene->parentWidget()->setFixedHeight(qBound(48, qRound(height() * .062), 60));
    updateSession();
    updateParams();
}
void SimulationWindow::mousePressEvent(QMouseEvent *e) {
    if (e->button() != Qt::LeftButton)
        return;
    if (e->pos().y() < top->height()) {
        moving = !windowHandle()->startSystemMove();
        drag = e->globalPos() - frameGeometry().topLeft();
        return;
    }
    Qt::Edges edges;
    if (e->x() < 6)
        edges |= Qt::LeftEdge;
    if (e->x() > width() - 6)
        edges |= Qt::RightEdge;
    if (e->y() > height() - 6)
        edges |= Qt::BottomEdge;
    if (edges)
        windowHandle()->startSystemResize(edges);
}
void SimulationWindow::mouseMoveEvent(QMouseEvent *e) {
    if (moving && !isMaximized() && (e->buttons() & Qt::LeftButton))
        move(e->globalPos() - drag);
}
void SimulationWindow::mouseDoubleClickEvent(QMouseEvent *e) {
    if (e->pos().y() < top->height())
        isMaximized() ? showNormal() : showMaximized();
}
void SimulationWindow::showHelp() {
    QDialog dlg(this, Qt::Dialog | Qt::FramelessWindowHint);
    auto box = makeLayout<QVBoxLayout>(&dlg);
    auto panel = new Panel("使用说明");
    panel->title->addStretch();
    auto close = button("", "x");
    panel->title->addWidget(close);
    connect(close, &QPushButton::clicked, &dlg, &QDialog::reject);
    auto content = label("普通离线从零计时，按本地仿真消息统计收发次数。演示模式使用示例时长、曲线和带标记的日志。"
                         "切换模式重启虚拟会话，保留参数。\n\n保存后下次启动自动恢复。点击「应用至虚拟端」后"
                         "再「模拟回读」核对。虚拟会话页可模拟差异或超时。\n\n配置文件页可恢复内置默认配置。"
                         "快照仅本次运行有效。日志见 radar_cfg.log。按 Esc 返回概览。",
                         "#a1bbd5");
    content->setMargin(24);
    content->setWordWrap(true);
    panel->body->addWidget(content);
    box->addWidget(panel);
    dlg.resize(qMin(820, width() - 40), 245);
    dlg.exec();
}
} // namespace radar::cfg
