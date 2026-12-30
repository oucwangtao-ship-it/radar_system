#include "simulation_ui.h"
#include <QFileDialog>
namespace radar::cfg {
using namespace ui;
QWidget *SimulationWindow::editor(int g) {
    auto page = new QWidget;
    auto l = grid(page);
    auto &a = groups[g];
    auto p = new Panel(pages[g + 2]);
    p->title->addWidget(a.dirty = label());
    p->title->addStretch();
    p->title->addWidget(label(QStringList{"WGS 84", "IPv4", "0° – 360°"}[g]));
    auto form = makeLayout<QGridLayout>(nullptr, 12, 4, 7);
    p->body->addLayout(form, 1);
    for (int i = offsets[g]; i < offsets[g + 1]; ++i) {
        int r = i - offsets[g];
        form->addWidget(label(simulationLabels[i], ink, 13), r, 0);
        auto f = inputs[i] = new QLineEdit;
        f->setObjectName("v" + QString::number(i));
        f->setMaxLength(18);
        form->addWidget(f, r, 1);
        form->addWidget(label(units[i]), r, 2);
        tips[i] = label();
        tips[i]->setWordWrap(true);
        tips[i]->setMinimumWidth(100);
        tips[i]->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        form->addWidget(tips[i], r, 3);
        auto b = undo[i] = button("", "rotate-ccw");
        b->setToolTip("还原已保存值");
        form->addWidget(b, r, 4);
        connect(b, &QPushButton::clicked, this, [this, i] { inputs[i]->setText(model.saved[i]); });
        connect(f, &QLineEdit::textChanged, this, [this, i](QString s) {
            model.draft[i] = s;
            updateParams();
        });
        connect(f, &QLineEdit::returnPressed, this, [this, g] { groups[g].save->click(); });
    }
    form->setColumnStretch(1, 10);
    form->setColumnStretch(3, 12);
    if (g == 2) {
        auto swap = button("交换起止角　 正北为 0°，顺时针，可跨越 0°", "arrow-left-right");
        p->body->addWidget(swap);
        connect(swap, &QPushButton::clicked, this, [this] {
            std::swap(model.draft[7], model.draft[8]);
            updateParams();
        });
    }
    auto actions = makeLayout<QHBoxLayout>(nullptr, 12, 8, 10);
    p->body->addLayout(actions);
    actions->addWidget(label(g == 1 ? "仅模拟，不修改本机设置" : "按 Enter 保存当前组", muted, 12), 1);
    actions->addWidget(a.reset = button("重置", "rotate-ccw", "control"));
    actions->addWidget(a.save = button("保存参数", "save", "primary", "save" + QString::number(g)));
    connect(a.reset, &QPushButton::clicked, this, [this, g] {
        for (int i = offsets[g]; i < offsets[g + 1]; ++i)
            model.draft[i] = model.saved[i];
        updateParams();
    });
    connect(a.save, &QPushButton::clicked, this, [this, g] {
        model.save(g);
        changed();
    });
    auto right = new Panel(QStringList{"坐标定位示意", "虚拟网络拓扑", "静默角度预览"}[g]);
    right->title->addStretch();
    right->title->addWidget(a.hint = label("", cyan, 13));
    right->body->addWidget(a.preview = new Preview(g), 1);
    a.preview->edit = [this](int i, QString v) { inputs[i]->setText(v); };
    a.note = right->note("", "locate-fixed");
    auto bottom = new Panel("参数对比");
    bottom->title->addWidget(a.diff = label());
    bottom->title->addStretch();
    bottom->title->addWidget(a.send = button("应用至虚拟端", "upload", "link", "send" + QString::number(g)));
    bottom->title->addWidget(a.sync = button("模拟回读", "refresh-cw", "link", "sync" + QString::number(g)));
    connect(a.send, &QPushButton::clicked, this, [this, g] {
        model.applyVirtual(g);
        changed();
    });
    connect(a.sync, &QPushButton::clicked, this, [this, g] {
        model.readback(g);
        changed();
    });
    a.table = table({"参数", "当前输入", "已保存值", "模拟回读", "校验状态"}, "compare" + QString::number(g));
    a.table->setRowCount(offsets[g + 1] - offsets[g]);
    a.table->verticalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    bottom->body->addWidget(a.table, 1);
    a.foot = bottom->note("");
    l->addWidget(p, 0, 0);
    l->addWidget(right, 0, 1);
    l->addWidget(bottom, 1, 0, 1, 2);
    l->setColumnStretch(0, 124);
    l->setColumnStretch(1, 100);
    l->setRowStretch(0, 126);
    l->setRowStretch(1, 100);
    return page;
}
void SimulationWindow::updateParams() {
    auto &m = model;
    auto e = m.errors(m.draft);
    using Check = Simulation::Check;
    const auto status = [&](int g) -> QString {
        if (!m.online()) return "离线";
        if (m.checks[g] == Check::Failed) return "失败";
        if (m.checks[g] == Check::Pending) return "待回读";
        return m.mismatches(g) ? "有差异" : "一致";
    };
    int n = m.mismatches();
    bool failed = false, pending = false;
    for (auto check : m.checks) {
        failed |= check == Check::Failed;
        pending |= check == Check::Pending;
    }
    overviewDiff->setText(!m.online() ? "未连接" : failed ? "回读失败" : pending ? "待回读"
                            : n ? QString("%1 项差异").arg(n) : "回读一致");
    labelStyle(overviewDiff, !m.online() ? muted : failed ? red : pending || n ? yellow : green, 13);
    params->setColumnWidth(0, width() < 1100 ? 110 : 150);
    params->setColumnWidth(2, width() < 1100 ? 93 : 125);
    auto &v = m.saved;
    QStringList summary{
        QString::number(qAbs(v[0].toDouble()), 'g', 10) + (v[0].toDouble() < 0 ? "°W  " : "°E  ") +
            QString::number(qAbs(v[1].toDouble()), 'g', 10) + (v[1].toDouble() < 0 ? "°S" : "°N"),
        v[3] + ":" + v[6], v[7] + "° – " + v[8] + "°", "9.410 GHz"};
    for (int g = 0; g < 4; ++g) {
        int d = g == 3 ? 0 : m.mismatches(g);
        cell(params, g, 0, pages[g + 2], ink, false, width() > 1010 ? icons[g + 2] : "");
        cell(params, g, 1, summary[g], ink, true);
        const QString state = g == 3 ? "只读" : status(g);
        const auto color = g == 3 ? blue : !m.online() ? muted : m.checks[g] == Check::Failed ? red
                         : m.checks[g] == Check::Pending || d ? yellow : green;
        cell(params, g, 2, state, color, false, g == 3 ? "database" : color == green ? "circle-check" : "triangle-alert");
        if (g == 3)
            break;
        auto &a = groups[g];
        const bool stale = !m.online() || m.checks[g] != Check::Ready;
        int count = m.differences(m.draft, v, g);
        QStringList bad;
        nav[g + 2]->setText(pages[g + 2] + (count ? " •" : ""));
        for (int i = offsets[g]; i < offsets[g + 1]; ++i) {
            int r = i - offsets[g];
            bool invalid = !e[i].isEmpty(), dirty = m.draft[i] != v[i], diff = !m.matches(i);
            if (invalid)
                bad << simulationLabels[i];
            auto f = inputs[i];
            QSignalBlocker block(f);
            if (f->text() != m.draft[i])
                f->setText(m.draft[i]);
            f->setStyleSheet(invalid ? "color:#ff717d;border-color:#ff717d"
                             : dirty ? "color:#ffbd52;border-color:#ffbd52"
                                     : "");
            tips[i]->setText(invalid ? e[i] : rules[i]);
            labelStyle(tips[i], invalid ? red : muted, 12);
            undo[i]->setEnabled(dirty);
            cell(a.table, r, 0, simulationLabels[i]);
            cell(a.table, r, 1, m.draft[i] + units[i], invalid ? red : dirty ? yellow : ink, true);
            cell(a.table, r, 2, v[i] + units[i], ink, true);
            cell(a.table, r, 3, m.read[i].isEmpty() ? "—" : m.read[i] + units[i],
                 stale ? muted : diff ? yellow : ink, true);
            cell(a.table, r, 4, invalid ? "输入错误" : dirty ? "未保存" : stale ? state
                                 : diff ? "回读差异" : "一致",
                 invalid ? red : dirty ? yellow : stale ? color : diff ? yellow : green,
                 false, invalid || dirty || stale || diff ? "triangle-alert" : "circle-check");
        }
        a.preview->values = m.draft;
        a.preview->error = bad.join("、");
        a.preview->update();
        a.save->setEnabled(count && bad.isEmpty());
        a.reset->setEnabled(count);
        a.send->setEnabled(m.online() && !count);
        a.send->setToolTip(count ? "请先保存或重置本组输入" : "只更新本机虚拟副本");
        a.sync->setEnabled(m.online());
        a.sync->setText(m.online() ? "模拟回读" : "未连接");
        a.dirty->setText(!bad.isEmpty() ? QString("%1 项错误").arg(bad.size())
                         : count        ? QString("%1 项未保存").arg(count)
                                        : "已保存");
        labelStyle(a.dirty, !bad.isEmpty() ? red : count ? yellow : green, 13);
        a.diff->setText(stale ? state : d ? QString("%1 项回读差异").arg(d) : "回读一致");
        labelStyle(a.diff, color, 13);
        a.hint->setText(bad.isEmpty() ? "当前输入" : "等待有效输入");
        a.note->setText(g == 0 ? "视图跟随经度旋转，海拔 " + (bad.isEmpty() ? m.draft[2] + " m" : "—")
                        : g == 1 ? "根据当前地址与掩码计算网段"
                                 : "拖动蓝色起点或黄色终点调整角度");
        const QString hint = !m.online() ? "未连接，显示上次回读值。"
                             : m.checks[g] == Check::Failed ? "回读失败，保留上次回读值。"
                             : "保存仅更新本地。应用至虚拟端后，请重新回读核对。";
        a.foot->setText(hint + (m.reply == Simulation::Reply::Normal ? QString() :
                        m.reply == Simulation::Reply::Timeout ? " 当前模拟超时，可在虚拟会话页切换。"
                                                             : " 当前模拟差异，可在虚拟会话页切换。"));
    }
}
QWidget *SimulationWindow::filePage() {
    auto page = new QWidget;
    auto l = grid(page);
    auto p = new Panel("配置文件");
    p->title->addStretch();
    auto load = button("导入 JSON", "upload");
    p->title->addWidget(load);
    historyCount = p->note("", "history");
    files = list("files");
    p->body->addWidget(files, 1);
    auto box = makeLayout<QVBoxLayout>(nullptr, 14, 14, 10);
    p->body->addLayout(box);
    snapshotName = new QLineEdit;
    snapshotName->setPlaceholderText("快照名称（可选）");
    snapshotName->setMaxLength(36);
    box->addWidget(snapshotName);
    auto snap = button("保存当前快照", "save", "control", "snapshot");
    box->addWidget(snap);
    auto right = new Panel("配置对比");
    right->title->addWidget(fileDiff = label());
    right->title->addStretch();
    auto output = button("导出所选", "download");
    right->title->addWidget(output);
    fileError = label("", red);
    right->body->addWidget(fileError);
    fileError->hide();
    compare = table({"参数", "当前配置", "所选文件", "对比结果"}, "filesCompare");
    compare->setRowCount(9);
    compare->verticalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    right->body->addWidget(compare, 1);
    auto row = makeLayout<QHBoxLayout>(nullptr, 12, 12, 10);
    right->body->addLayout(row);
    row->addWidget(fileHint = label(), 1);
    fileHint->setWordWrap(true);
    row->addWidget(apply = button("应用所选配置", "", "primary", "apply"));
    connect(files, &QListWidget::currentRowChanged, this, &SimulationWindow::updateFiles);
    connect(snap, &QPushButton::clicked, this, [this] {
        auto name = snapshotName->text().trimmed();
        model.snapshot(name.isEmpty() ? QString("快照 %1").arg(model.history.size() + 1) : name, model.saved);
        snapshotName->clear();
        updateHistory(0);
        model.log("已保存当前配置快照", "信息", "配置文件");
        changed();
    });
    connect(load, &QPushButton::clicked, this, [this] {
        auto path = QFileDialog::getOpenFileName(this, "导入 JSON", {}, "JSON (*.json)");
        if (path.isEmpty())
            return;
        auto msg = model.importFile(path);
        fileError->setText(msg);
        fileError->setVisible(!msg.isEmpty());
        if (msg.isEmpty())
            updateHistory(0);
        model.log(msg.isEmpty() ? "配置文件已通过校验，请核对差异" : msg, msg.isEmpty() ? "信息" : "错误",
                  "配置文件");
        changed();
    });
    connect(output, &QPushButton::clicked, this, [this] {
        int i = files->currentRow() - 1;
        auto path = QFileDialog::getSaveFileName(
            this, "导出所选", (i < 0 ? QString("offline") : model.history[i].name) + ".json",
            "JSON (*.json)");
        if (path.isEmpty())
            return;
        auto msg = model.exportFile(path, i);
        model.log(msg.isEmpty() ? "配置文件已导出" : msg, msg.isEmpty() ? "信息" : "错误", "配置文件");
        changed();
    });
    connect(apply, &QPushButton::clicked, this, [this] {
        if (model.apply(files->currentRow() - 1))
            updateHistory(-1);
        changed();
    });
    l->addWidget(p, 0, 0);
    l->addWidget(right, 0, 1);
    p->setMinimumWidth(245);
    l->setColumnStretch(0, 10);
    l->setColumnStretch(1, 24);
    return page;
}
void SimulationWindow::updateHistory(int i) {
    QSignalBlocker guard(files);
    files->clear();
    auto icon = QIcon(glyph("file-json", blue));
    files->addItem(new QListWidgetItem(icon, "offline.json\n当前已保存参数"));
    files->item(0)->setToolTip(model.storage);
    for (auto &s : model.history)
        files->addItem(new QListWidgetItem(icon, s.name + ".json\n" + s.time));
    files->setCurrentRow(i + 1);
    historyCount->setText(QString("本次运行历史　%1").arg(model.history.size()));
    updateFiles();
}
void SimulationWindow::updateFiles() {
    int j = files->currentRow() - 1;
    auto &v = j < 0 ? model.saved : model.history[j].values;
    int n = model.differences(v, model.saved);
    bool dirty = model.saved != model.draft;
    apply->setEnabled(n && !dirty);
    const bool restoring = j == model.history.size() - 1;
    apply->setText(restoring ? "恢复默认配置" : "应用所选配置");
    fileHint->setText(dirty ? "请先保存或重置未提交的参数" : "应用前自动备份。历史仅在本次运行有效。");
    labelStyle(fileHint, dirty ? yellow : muted, 13);
    fileDiff->setText(n ? QString("%1 项差异").arg(n) : "参数一致");
    labelStyle(fileDiff, n ? yellow : green, 13);
    for (int i = 0; i < 9; ++i) {
        bool same = v[i] == model.saved[i];
        cell(compare, i, 0, simulationLabels[i]);
        cell(compare, i, 1, model.saved[i] + units[i], ink, true);
        cell(compare, i, 2, v[i] + units[i], ink, true);
        cell(compare, i, 3, same ? "一致" : "有差异", same ? green : yellow, false,
             same ? "circle-check" : "triangle-alert");
    }
}
} // namespace radar::cfg
