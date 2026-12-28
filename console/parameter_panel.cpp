#include "config_window.h"
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QTabWidget>
#include <QVBoxLayout>

namespace radar::cfg {
namespace {
enum Page { Position, Network, Zone, Frequency };
const QStringList names[] = {
    {"经度 (°)", "纬度 (°)", "海拔 (m)"},
    {"IP 地址", "子网掩码", "网关", "端口"},
    {"起点 (°)", "终点 (°)"}
};
const QStringList hints[] = {
    {"经度须在 −180 到 180 度之间", "纬度须在 −90 到 90 度之间", "请输入有效海拔数值，单位为米"},
    {"请输入有效的 IPv4 主机地址", "请输入连续的子网掩码", "请使用同网段的其他主机或 0.0.0.0", "端口须为 1 到 65535 的整数"},
    {"起点须在 0 到 360 度之间，最多两位小数", "终点须在 0 到 360 度之间，最多两位小数"}
};

QString displayValue(const std::string& raw, bool angle) {
    if (raw.empty()) return "—";
    const auto value = QString::fromStdString(raw);
    return angle ? QString::number(value.toInt() / 100.0, 'f', 2) : value;
}
}

void ConfigWindow::buildParameters(QVBoxLayout* root) {
    auto area = new QHBoxLayout;
    area->setSpacing(16);
    auto editor = new QVBoxLayout;
    tabs_ = new QTabWidget;
    tabs_->setObjectName("pages");
    const QStringList titles{"位置", "网络", "静默区", "频点"};
    for (int i = Position; i <= Zone; ++i) {
        auto page = new QWidget;
        auto form = new QFormLayout(page);
        form->setVerticalSpacing(5);
        for (int j = 0; j < names[i].size(); ++j) {
            auto field = new QLineEdit;
            field->setObjectName(QString("field%1_%2").arg(i).arg(j));
            field->setToolTip(hints[i][j]);
            field->setPlaceholderText(hints[i][j]);
            form->addRow(names[i][j], field);
            fields_[i].push_back(field);
            connect(field, &QLineEdit::textChanged, this, &ConfigWindow::clearComparison);
            connect(field, &QLineEdit::textEdited, this, [this] {
                if (!service_.logOk()) return;
                feedback_->setStyleSheet("color:#526980;");
                feedback_->setText("表单已修改，尚未保存。");
            });
        }
        tabs_->addTab(page, titles[i]);
    }
    auto notice = new QLabel("该版本协议未定义频点参数\n\n此页仅作提示，状态栏中的频点为只读样例。");
    notice->setAlignment(Qt::AlignCenter);
    tabs_->addTab(notice, titles[Frequency]);
    editor->addWidget(tabs_);
    auto actions = new QHBoxLayout;
    save_ = new QPushButton("保存配置");
    save_->setObjectName("save");
    save_->setProperty("primary", true);
    load_ = new QPushButton("读取");
    load_->setObjectName("load");
    reset_ = new QPushButton("重置");
    reset_->setObjectName("reset");
    compare_ = new QPushButton("校验并对比");
    compare_->setObjectName("compare");
    for (auto button : {save_, load_, reset_, compare_}) actions->addWidget(button);
    editor->addLayout(actions);
    area->addLayout(editor, 4);

    auto results = new QVBoxLayout;
    auto heading = new QLabel("参数对比");
    heading->setStyleSheet("font-size:16px;font-weight:600;");
    results->addWidget(heading);
    comparison_ = new QTableWidget(0, 4);
    comparison_->setObjectName("comparison");
    comparison_->setHorizontalHeaderLabels({"参数", "当前输入", "已保存", "虚拟反馈"});
    comparison_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    comparison_->verticalHeader()->hide();
    comparison_->setMinimumHeight(153);
    comparison_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    comparison_->setSelectionMode(QAbstractItemView::NoSelection);
    comparison_->setAlternatingRowColors(true);
    comparison_->setShowGrid(false);
    results->addWidget(comparison_, 1);
    compareNote_ = new QLabel;
    compareNote_->setWordWrap(true);
    results->addWidget(compareNote_);
    hint_ = new QLabel;
    hint_->setStyleSheet("color:#526980;");
    hint_->setWordWrap(true);
    results->addWidget(hint_);
    area->addLayout(results, 6);
    root->addLayout(area);

    connect(tabs_, &QTabWidget::currentChanged, this, &ConfigWindow::updateTab);
    connect(save_, &QPushButton::clicked, this, [this] { changeParameters(FormAction::save); });
    connect(load_, &QPushButton::clicked, this, [this] { changeParameters(FormAction::load); });
    connect(reset_, &QPushButton::clicked, this, [this] { changeParameters(FormAction::reset); });
    connect(compare_, &QPushButton::clicked, this, [this] { changeParameters(FormAction::compare); });
    for (size_t i = 0; i < service_.network().size(); ++i)
        fields_[Network][i]->setText(QString::fromStdString(service_.network()[i]));
    fillFields();
    clearComparison();
    hint_->setText("经纬度使用十进制度，海拔单位为米。");
}

void ConfigWindow::fillFields() {
    const auto fill = [this](int page, const auto& values) {
        for (size_t i = 0; i < values.size(); ++i)
            fields_[page][i]->setText(QString::fromStdString(values[i]));
    };
    // 只回填本页，其他页尚未提交的输入不受影响。
    switch (tabs_->currentIndex()) {
    case Position: fill(Position, service_.position()); break;
    case Network: fill(Network, service_.network()); break;
    case Zone: {
        auto saved = service_.zone();
        fields_[Zone][0]->setText(saved ? QString::number(saved->start_001deg / 100.0, 'f', 2) : "");
        fields_[Zone][1]->setText(saved ? QString::number(saved->end_001deg / 100.0, 'f', 2) : "");
        break;
    }
    }
}

void ConfigWindow::updateTab() {
    const int page = tabs_->currentIndex();
    for (auto button : {save_, load_, reset_, compare_}) button->setEnabled(page != Frequency);
    reset_->setText(page == Zone ? "清空" : "重置");
    clearComparison();
    const QStringList notes{"经纬度使用十进制度，海拔单位为米。", "仅保存本地样例。协议说明：IP 配置需下电重启生效。",
                            "顺时针跨零有效。表单与对比结果均以度为单位。", "频点不可编辑。"};
    hint_->setText(notes[page]);
    if (page == Frequency) {
        service_.frequencyNotice();
        notify("该版本协议未定义频点参数");
    } else {
        notify("可先校验并对比。只有“保存配置”会替换本页配置文件。");
    }
}

void ConfigWindow::clearComparison() {
    const int page = tabs_->currentIndex();
    comparison_->setRowCount(0);
    if (page == Frequency) {
        compareNote_->setText("当前页没有可对比的字段。");
        return;
    }
    comparison_->setRowCount(names[page].size());
    for (int r = 0; r < names[page].size(); ++r) {
        comparison_->setItem(r, 0, new QTableWidgetItem(names[page][r]));
        for (int c = 1; c < 4; ++c) comparison_->setItem(r, c, new QTableWidgetItem("—"));
    }
    compareNote_->setText("点击“校验并对比”查看本页输入、磁盘值与固定样例。");
}

void ConfigWindow::changeParameters(FormAction action) {
    const bool load = action == FormAction::load;
    const bool reset = action == FormAction::reset;
    const bool save = action == FormAction::save;
    clearComparison();
    const int page = tabs_->currentIndex();
    if (page == Frequency) return;
    auto value = [&](int i) { return fields_[page][i]->text().toStdString(); };
    Feedback result;
    if (page == Position)
        result = load ? service_.loadPosition() : reset ? service_.resetPosition()
            : service_.setPosition({value(0), value(1), value(2)}, save);
    else if (page == Network)
        result = load ? service_.loadNetwork() : reset ? service_.resetNetwork()
            : service_.setNetwork({value(0), value(1), value(2), value(3)}, save);
    else
        result = load ? service_.loadZone() : reset ? service_.resetZone()
            : service_.setZone(value(0), value(1), save);

    if (result.code != 0) {
        if (result.field >= 0) {
            auto field = fields_[page][result.field];
            field->setFocus();
            field->selectAll();
            return notify(hints[page][result.field] + "，未更改配置。", true);
        }
        return notify(load ? "读取失败，请确认本页配置已保存、文件完整且可读。" : "保存失败，请检查工作目录权限。", true);
    }
    if (load || reset) fillFields();
    if (reset) return notify("已重置本页输入，磁盘文件保持不变。");
    if (!load && !save) return showComparison();
    notify(load ? "已从当前工作目录读取本页配置。" : "已保存本页配置。");
}

void ConfigWindow::showComparison() {
    const int page = tabs_->currentIndex();
    const auto group = page == Position ? ParameterGroup::position :
                       page == Network ? ParameterGroup::network : ParameterGroup::zone;
    const auto result = service_.query(group);
    int differences = 0;
    bool missing = false;
    int row = 0;
    for (const auto& field : result.fields) {
        auto cell = [&](int column, const std::string& raw, std::optional<bool> match) {
            auto item = new QTableWidgetItem(displayValue(raw, page == Zone));
            item->setToolTip(item->text());
            if (match == false) {
                item->setBackground(QColor("#ffebcc"));
                item->setForeground(QColor("#8c4800"));
                item->setToolTip(item->text() + " · 与虚拟反馈不同");
            }
            comparison_->setItem(row, column, item);
        };
        cell(1, field.current, field.currentMatches);
        cell(2, field.saved, field.savedMatches);
        cell(3, field.sample, std::nullopt);
        if (field.currentMatches == false || field.savedMatches == false) ++differences;
        if (!field.savedMatches.has_value()) missing = true;
        ++row;
    }
    compareNote_->setText(QString("%1 个字段与虚拟反馈不同。橙色标出差异，— 表示缺少数据。").arg(differences));
    if (result.code != 0) return notify("本地文件损坏或不可读，已保留当前输入。", true);
    notify(missing ? "校验通过。本页尚未保存，已显示当前值与虚拟反馈。" : "校验通过，已更新对比结果，未改写文件。");
}
}
