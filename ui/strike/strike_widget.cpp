#include "strike_widget.h"

#include "radar_ppi_widget.h"
#include "strike_confirm_dialog.h"

#include <QAbstractItemView>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTableWidget>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>

namespace radar::ui {

namespace {

QFrame* makeVDivider(QWidget* parent) {
    auto* line = new QFrame(parent);
    line->setObjectName(QStringLiteral("VDivider"));
    line->setFixedHeight(16);
    return line;
}

QFrame* makeHDivider(QWidget* parent) {
    auto* line = new QFrame(parent);
    line->setObjectName(QStringLiteral("HDivider"));
    return line;
}

QLabel* makeStatusDot(const QString& colorHex, QWidget* parent) {
    auto* dot = new QLabel(parent);
    dot->setFixedSize(8, 8);
    dot->setStyleSheet(QStringLiteral("background-color:%1; border-radius:4px;").arg(colorHex));
    return dot;
}

void setDotColor(QLabel* dot, const QString& colorHex) {
    if (dot) {
        dot->setStyleSheet(QStringLiteral("background-color:%1; border-radius:4px;").arg(colorHex));
    }
}

QString formatTrackList(const std::vector<uint16_t>& ids) {
    QStringList parts;
    for (uint16_t id : ids) {
        parts.append(QStringLiteral("#%1").arg(id));
    }
    return parts.join(QStringLiteral(", "));
}

}  // namespace

StrikeWidget::StrikeWidget(std::unique_ptr<IStrikeBackend> backend,
                           const QString& auditLogPath,
                           QWidget* parent)
    : QWidget(parent),
      backend_(std::move(backend)),
      logger_(auditLogPath, this) {
    buildUi();

    connect(&logger_, &AuditLogger::entryAdded, this, &StrikeWidget::onAuditEntryAdded);

    units_   = backend_->loadStrikeUnits();
    targets_ = backend_->loadScenarioTargets();
    for (const auto& u : units_) {
        StrikeAssignment a;
        a.unit_id = u.unit_id;
        assignments_.push_back(a);
    }

    unit_combo_->clear();
    for (const auto& u : units_) {
        unit_combo_->addItem(u.name, static_cast<int>(u.unit_id));
    }

    if (!targets_.empty()) {
        selected_track_id_ = targets_.front().track_id;
    }

    refreshAll();
    logger_.log(AuditLevel::Info, QStringLiteral("系统就绪"), QStringLiteral("-"),
                QStringLiteral("%1 批目标").arg(targets_.size()),
                QStringLiteral("打击控制台已就绪，已加载 %1 个打击单元").arg(units_.size()));
}

void StrikeWidget::setTargets(const std::vector<ThreatScoredTarget>& targets) {
    targets_ = targets;
    std::sort(targets_.begin(), targets_.end(),
              [](const ThreatScoredTarget& a, const ThreatScoredTarget& b) {
                  if (a.score_total != b.score_total) return a.score_total > b.score_total;
                  return a.track_id < b.track_id;
              });

    // 自动清理已消失或老化失效的未下发编组与勾选，防止实时态势下残留幽灵编组与无效待发计数
    std::unordered_map<uint16_t, bool> aliveById;
    aliveById.reserve(targets_.size());
    for (const auto& t : targets_) {
        aliveById[t.track_id] = t.alive;
    }
    for (auto it = checked_tracks_.begin(); it != checked_tracks_.end(); ) {
        auto aliveIt = aliveById.find(it->first);
        if (aliveIt == aliveById.end() || !aliveIt->second) {
            it = checked_tracks_.erase(it);
        } else {
            ++it;
        }
    }
    for (auto& a : assignments_) {
        a.track_ids.erase(
            std::remove_if(a.track_ids.begin(), a.track_ids.end(), [&](uint16_t tid) {
                if (dispatched_tracks_[tid]) return false;
                auto aliveIt = aliveById.find(tid);
                return aliveIt == aliveById.end() || !aliveIt->second;
            }),
            a.track_ids.end());
    }

    refreshAll();
}

void StrikeWidget::setEmbeddedPpiVisible(bool visible) {
    compact_table_ = !visible;
    if (ppiPane_ != nullptr) ppiPane_->setVisible(visible);
    if (ppi_widget_ != nullptr) ppi_widget_->setVisible(visible);
    if (sim_tag_label_ != nullptr) sim_tag_label_->setVisible(visible);
    for (auto* btn : findChildren<QPushButton*>(QStringLiteral("SimToggleBtn"))) {
        btn->setVisible(visible);
    }
    if (target_table_ != nullptr) {
        // 嵌进综合工作台半屏时隐藏“距离/速度”列（左侧态势表与右侧卡片已完整展示），避免挤出批号/勾选列与横向滚动条
        target_table_->setColumnHidden(3, compact_table_);
    }
}

void StrikeWidget::setRadarStateText(const QString& text) {
    if (text.trimmed().isEmpty() || radar_state_text_ == text) return;
    radar_state_text_ = text;
    refreshTopBar();
}

void StrikeWidget::selectTrack(uint16_t trackId) {
    onPpiTargetClicked(trackId);
}

void StrikeWidget::setRadarOnline(bool online) {
    if (radar_online_ == online) return;
    radar_online_ = online;
    if (sim_link_btn_) {
        const QSignalBlocker blocker(sim_link_btn_);
        sim_link_btn_->setChecked(!online);
    }
    if (!online) {
        logger_.log(AuditLevel::Warn, QStringLiteral("链路告警"), QStringLiteral("-"),
                    QStringLiteral("-"), QStringLiteral("雷达数据链路中断（超时未收到状态更新），打击下发已锁定"));
    } else {
        logger_.log(AuditLevel::Info, QStringLiteral("链路恢复"), QStringLiteral("-"),
                    QStringLiteral("-"), QStringLiteral("雷达数据链路恢复正常，解除下发锁定"));
    }
    refreshTopBar();
    refreshPpiScope();
    refreshActionButtons();
}

void StrikeWidget::buildUi() {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    root->addWidget(buildTopStatusBar());

    auto* workspaceContainer = new QWidget(this);
    auto* wsLay = new QVBoxLayout(workspaceContainer);
    wsLay->setContentsMargins(10, 10, 10, 10);
    wsLay->setSpacing(8);

    auto* verticalSplit = new QSplitter(Qt::Vertical, workspaceContainer);
    verticalSplit->setChildrenCollapsible(false);

    auto* topColumns = new QSplitter(Qt::Horizontal, verticalSplit);
    topColumns->setChildrenCollapsible(false);

    // 左列：上方圆形 PPI 态势扫描 + 下方威胁排序目标表
    auto* leftColumnSplit = new QSplitter(Qt::Vertical, topColumns);
    leftColumnSplit->setChildrenCollapsible(false);
    leftColumnSplit->addWidget(buildPpiPane());
    leftColumnSplit->addWidget(buildLeftTargetPane());
    leftColumnSplit->setStretchFactor(0, 56);
    leftColumnSplit->setStretchFactor(1, 44);

    topColumns->addWidget(leftColumnSplit);
    topColumns->addWidget(buildMiddleGroupPane());
    topColumns->addWidget(buildRightDetailPane());
    topColumns->setStretchFactor(0, 38);
    topColumns->setStretchFactor(1, 31);
    topColumns->setStretchFactor(2, 31);

    verticalSplit->addWidget(topColumns);
    verticalSplit->addWidget(buildBottomAuditPane());
    verticalSplit->setStretchFactor(0, 80);
    verticalSplit->setStretchFactor(1, 20);

    wsLay->addWidget(verticalSplit, 1);
    root->addWidget(workspaceContainer, 1);
}

QWidget* StrikeWidget::buildTopStatusBar() {
    auto* bar = new QWidget(this);
    bar->setObjectName(QStringLiteral("TopStatusBar"));
    bar->setFixedHeight(42);

    auto* lay = new QHBoxLayout(bar);
    lay->setContentsMargins(14, 0, 14, 0);
    lay->setSpacing(10);

    radar_state_dot_ = makeStatusDot(QStringLiteral("#2DA46F"), bar);
    auto* kRadar = new QLabel(QStringLiteral("雷达状态"), bar);
    kRadar->setObjectName(QStringLiteral("StatusKey"));
    radar_state_label_ = new QLabel(QStringLiteral("搜索中"), bar);
    radar_state_label_->setObjectName(QStringLiteral("StatusVal"));

    link_dot_ = makeStatusDot(QStringLiteral("#2DA46F"), bar);
    auto* kLink = new QLabel(QStringLiteral("链路"), bar);
    kLink->setObjectName(QStringLiteral("StatusKey"));
    link_label_ = new QLabel(QStringLiteral("数据正常"), bar);
    link_label_->setObjectName(QStringLiteral("StatusVal"));

    auto* kCnt = new QLabel(QStringLiteral("活跃目标"), bar);
    kCnt->setObjectName(QStringLiteral("StatusKey"));
    active_cnt_label_ = new QLabel(QStringLiteral("0 / 0"), bar);
    active_cnt_label_->setObjectName(QStringLiteral("StatusVal"));

    auto* kMode = new QLabel(QStringLiteral("模式"), bar);
    kMode->setObjectName(QStringLiteral("StatusKey"));
    auto* vMode = new QLabel(QStringLiteral("模拟打击"), bar);
    vMode->setObjectName(QStringLiteral("StatusVal"));

    lay->addWidget(radar_state_dot_);
    lay->addWidget(kRadar);
    lay->addWidget(radar_state_label_);
    lay->addWidget(makeVDivider(bar));

    lay->addWidget(link_dot_);
    lay->addWidget(kLink);
    lay->addWidget(link_label_);
    lay->addWidget(makeVDivider(bar));

    lay->addWidget(kCnt);
    lay->addWidget(active_cnt_label_);
    lay->addWidget(makeVDivider(bar));

    lay->addWidget(kMode);
    lay->addWidget(vMode);
    lay->addStretch(1);

    sim_tag_label_ = new QLabel(QStringLiteral("演练注入"), bar);
    sim_tag_label_->setObjectName(QStringLiteral("MutedLabel"));
    lay->addWidget(sim_tag_label_);

    sim_link_btn_ = new QPushButton(QStringLiteral("模拟断链"), bar);
    sim_link_btn_->setObjectName(QStringLiteral("SimToggleBtn"));
    sim_link_btn_->setCheckable(true);
    connect(sim_link_btn_, &QPushButton::toggled, this, &StrikeWidget::onToggleLinkSimulated);

    sim_lost_btn_ = new QPushButton(QStringLiteral("模拟目标丢失"), bar);
    sim_lost_btn_->setObjectName(QStringLiteral("SimToggleBtn"));
    connect(sim_lost_btn_, &QPushButton::clicked, this, &StrikeWidget::onSimulateTargetLost);

    auto* resetBtn = new QPushButton(QStringLiteral("重置想定"), bar);
    resetBtn->setObjectName(QStringLiteral("SimToggleBtn"));
    connect(resetBtn, &QPushButton::clicked, this, &StrikeWidget::onResetScenario);

    lay->addWidget(sim_link_btn_);
    lay->addWidget(sim_lost_btn_);
    lay->addWidget(resetBtn);

    return bar;
}

QWidget* StrikeWidget::buildPpiPane() {
    auto* frame = new QFrame(this);
    frame->setObjectName(QStringLiteral("PaneFrame"));
    ppiPane_ = frame;
    auto* lay = new QVBoxLayout(frame);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);

    auto* header = new QWidget(frame);
    header->setObjectName(QStringLiteral("PaneHeader"));
    header->setFixedHeight(36);
    auto* hLay = new QHBoxLayout(header);
    hLay->setContentsMargins(12, 0, 10, 0);
    hLay->setSpacing(8);

    auto* title = new QLabel(QStringLiteral("PPI 态势扫描"), header);
    title->setObjectName(QStringLiteral("PaneTitle"));
    auto* hint = new QLabel(QStringLiteral("单击目标点同步选中"), header);
    hint->setObjectName(QStringLiteral("MutedLabel"));

    auto* rangeLbl = new QLabel(QStringLiteral("量程"), header);
    rangeLbl->setObjectName(QStringLiteral("MutedLabel"));
    range_combo_ = new QComboBox(header);
    range_combo_->addItem(QStringLiteral("6 km"),  6000);
    range_combo_->addItem(QStringLiteral("10 km"), 10000);
    range_combo_->addItem(QStringLiteral("15 km"), 15000);
    range_combo_->setCurrentIndex(1);
    range_combo_->setFixedWidth(78);

    connect(range_combo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) {
                if (!ppi_widget_ || !range_combo_) return;
                ppi_widget_->setMaxRangeMeters(static_cast<float>(range_combo_->currentData().toInt()));
            });

    hLay->addWidget(title);
    hLay->addWidget(makeVDivider(header));
    hLay->addWidget(hint);
    hLay->addStretch(1);
    hLay->addWidget(rangeLbl);
    hLay->addWidget(range_combo_);
    lay->addWidget(header);

    ppi_widget_ = new RadarPpiWidget(frame);
    connect(ppi_widget_, &RadarPpiWidget::targetClicked,
            this, &StrikeWidget::onPpiTargetClicked);
    lay->addWidget(ppi_widget_, 1);

    return frame;
}

QWidget* StrikeWidget::buildLeftTargetPane() {
    auto* frame = new QFrame(this);
    frame->setObjectName(QStringLiteral("PaneFrame"));
    auto* lay = new QVBoxLayout(frame);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);

    // 标题栏
    auto* header = new QWidget(frame);
    header->setObjectName(QStringLiteral("PaneHeader"));
    header->setFixedHeight(36);
    auto* hLay = new QHBoxLayout(header);
    hLay->setContentsMargins(10, 0, 8, 0);
    hLay->setSpacing(4);

    auto* title = new QLabel(QStringLiteral("威胁目标表"), header);
    title->setObjectName(QStringLiteral("PaneTitle"));
    hLay->addWidget(title);
    hLay->addStretch(1);

    filter_all_btn_ = new QPushButton(QStringLiteral("全部"), header);
    filter_all_btn_->setObjectName(QStringLiteral("SegmentedBtn"));
    filter_all_btn_->setStyleSheet(QStringLiteral("padding: 2px 7px; font-size: 12px;"));
    filter_all_btn_->setCheckable(true);
    filter_all_btn_->setChecked(true);

    filter_high_btn_ = new QPushButton(QStringLiteral("高威胁"), header);
    filter_high_btn_->setObjectName(QStringLiteral("SegmentedBtn"));
    filter_high_btn_->setStyleSheet(QStringLiteral("padding: 2px 7px; font-size: 12px;"));
    filter_high_btn_->setCheckable(true);

    auto* selectHighBtn = new QPushButton(QStringLiteral("选高威胁"), header);
    selectHighBtn->setStyleSheet(QStringLiteral("padding: 2px 7px; font-size: 12px;"));

    connect(filter_all_btn_, &QPushButton::clicked, this, [this]() {
        only_high_threat_ = false;
        onFilterChanged();
    });
    connect(filter_high_btn_, &QPushButton::clicked, this, [this]() {
        only_high_threat_ = true;
        onFilterChanged();
    });
    connect(selectHighBtn, &QPushButton::clicked, this, &StrikeWidget::onSelectHighThreat);

    hLay->addWidget(filter_all_btn_);
    hLay->addWidget(filter_high_btn_);
    hLay->addWidget(selectHighBtn);
    lay->addWidget(header);

    // 目标列表
    target_table_ = new QTableWidget(0, 6, frame);
    target_table_->setHorizontalHeaderLabels({
        QStringLiteral("选"),
        QStringLiteral("批号"),
        QStringLiteral("类型"),
        QStringLiteral("距离 / 速度"),
        QStringLiteral("威胁分"),
        QStringLiteral("状态"),
    });
    target_table_->verticalHeader()->setVisible(false);
    target_table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    target_table_->setSelectionMode(QAbstractItemView::SingleSelection);
    target_table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    target_table_->setShowGrid(false);
    target_table_->setAlternatingRowColors(true);
    target_table_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    target_table_->setWordWrap(false);
    target_table_->setTextElideMode(Qt::ElideRight);
    target_table_->horizontalHeader()->setMinimumSectionSize(24);
    target_table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
    target_table_->setColumnWidth(0, 26);
    target_table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    target_table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    target_table_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    target_table_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    target_table_->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);

    connect(target_table_, &QTableWidget::itemSelectionChanged,
            this, &StrikeWidget::onTableSelectionChanged);

    lay->addWidget(target_table_, 1);
    return frame;
}

QWidget* StrikeWidget::buildMiddleGroupPane() {
    auto* frame = new QFrame(this);
    frame->setObjectName(QStringLiteral("PaneFrame"));
    auto* lay = new QVBoxLayout(frame);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);

    auto* header = new QWidget(frame);
    header->setObjectName(QStringLiteral("PaneHeader"));
    header->setFixedHeight(36);
    auto* hLay = new QHBoxLayout(header);
    hLay->setContentsMargins(10, 0, 8, 0);
    hLay->setSpacing(4);

    auto* title = new QLabel(QStringLiteral("打击编组"), header);
    title->setObjectName(QStringLiteral("PaneTitle"));
    hLay->addWidget(title);
    hLay->addStretch(1);

    auto* autoBtn = new QPushButton(QStringLiteral("自动分组"), header);
    autoBtn->setObjectName(QStringLiteral("PrimaryButton"));
    autoBtn->setStyleSheet(QStringLiteral("padding: 3px 8px; font-size: 12px;"));
    auto* clearBtn = new QPushButton(QStringLiteral("清空未发"), header);
    clearBtn->setStyleSheet(QStringLiteral("padding: 3px 8px; font-size: 12px;"));

    connect(autoBtn, &QPushButton::clicked, this, &StrikeWidget::onAutoGroup);
    connect(clearBtn, &QPushButton::clicked, this, &StrikeWidget::onClearGroups);

    hLay->addWidget(autoBtn);
    hLay->addWidget(clearBtn);
    lay->addWidget(header);

    unit_scroll_area_ = new QScrollArea(frame);
    unit_scroll_area_->setWidgetResizable(true);
    unit_scroll_area_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* body = new QWidget(unit_scroll_area_);
    unit_cards_layout_ = new QVBoxLayout(body);
    unit_cards_layout_->setContentsMargins(8, 8, 8, 8);
    unit_cards_layout_->setSpacing(8);
    unit_cards_layout_->addStretch(1);
    unit_scroll_area_->setWidget(body);

    lay->addWidget(unit_scroll_area_, 1);

    lay->addWidget(makeHDivider(frame));
    auto* footer = new QWidget(frame);
    auto* fLay = new QHBoxLayout(footer);
    fLay->setContentsMargins(12, 8, 12, 8);
    unassigned_label_ = new QLabel(QStringLiteral("未分配目标：无"), footer);
    unassigned_label_->setObjectName(QStringLiteral("MutedLabel"));
    unassigned_label_->setWordWrap(true);
    fLay->addWidget(unassigned_label_);
    lay->addWidget(footer);

    return frame;
}

QWidget* StrikeWidget::buildRightDetailPane() {
    auto* frame = new QFrame(this);
    frame->setObjectName(QStringLiteral("PaneFrame"));
    auto* lay = new QVBoxLayout(frame);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);

    auto* header = new QWidget(frame);
    header->setObjectName(QStringLiteral("PaneHeader"));
    header->setFixedHeight(38);
    auto* hLay = new QHBoxLayout(header);
    hLay->setContentsMargins(12, 0, 12, 0);
    auto* title = new QLabel(QStringLiteral("目标评估与指令控制"), header);
    title->setObjectName(QStringLiteral("PaneTitle"));
    hLay->addWidget(title);
    lay->addWidget(header);

    auto* scroll = new QScrollArea(frame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* body = new QWidget(scroll);
    auto* bLay = new QVBoxLayout(body);
    bLay->setContentsMargins(10, 8, 10, 8);
    bLay->setSpacing(6);

    // 选中目标抬头
    auto* topRow = new QHBoxLayout();
    topRow->setSpacing(6);
    detail_title_ = new QLabel(QStringLiteral("未选中目标"), body);
    detail_title_->setObjectName(QStringLiteral("DetailTitle"));
    detail_title_->setMinimumWidth(0);
    detail_badge_ = new QLabel(QStringLiteral("-"), body);
    detail_badge_->setAlignment(Qt::AlignCenter);
    detail_badge_->setMinimumWidth(52);
    topRow->addWidget(detail_title_, 1);
    topRow->addWidget(detail_badge_);
    bLay->addLayout(topRow);

    // 2x2 物理态势指标卡片
    auto* grid = new QGridLayout();
    grid->setSpacing(6);

    auto makeMetricBox = [body](const QString& key, QLabel** outVal) {
        auto* box = new QFrame(body);
        box->setObjectName(QStringLiteral("MetricBox"));
        auto* v = new QVBoxLayout(box);
        v->setContentsMargins(8, 5, 8, 5);
        v->setSpacing(1);
        auto* k = new QLabel(key, box);
        k->setObjectName(QStringLiteral("MutedLabel"));
        auto* val = new QLabel(QStringLiteral("-"), box);
        val->setObjectName(QStringLiteral("MetricValue"));
        v->addWidget(k);
        v->addWidget(val);
        *outVal = val;
        return box;
    };

    grid->addWidget(makeMetricBox(QStringLiteral("直线距离"), &metric_range_), 0, 0);
    grid->addWidget(makeMetricBox(QStringLiteral("目标速度"), &metric_speed_), 0, 1);
    grid->addWidget(makeMetricBox(QStringLiteral("方位角（正北）"), &metric_azimuth_), 1, 0);
    grid->addWidget(makeMetricBox(QStringLiteral("目标海拔"), &metric_alt_), 1, 1);
    bLay->addLayout(grid);

    // 四维威胁分项
    auto* scoreHeader = new QHBoxLayout();
    scoreHeader->setSpacing(4);
    auto* scoreTitle = new QLabel(QStringLiteral("威胁分项依据"), body);
    scoreTitle->setObjectName(QStringLiteral("StatusVal"));
    scoreTitle->setMinimumWidth(0);
    val_total_ = new QLabel(QStringLiteral("0.0 / 100"), body);
    val_total_->setObjectName(QStringLiteral("MonoLabel"));
    scoreHeader->addWidget(scoreTitle, 1);
    scoreHeader->addWidget(val_total_);
    bLay->addLayout(scoreHeader);

    auto addScoreRow = [body, bLay](const QString& name, int maxVal,
                                    QProgressBar** outBar, QLabel** outLbl) {
        auto* row = new QVBoxLayout();
        row->setSpacing(3);
        auto* top = new QHBoxLayout();
        auto* n = new QLabel(name, body);
        n->setObjectName(QStringLiteral("MutedLabel"));
        auto* v = new QLabel(QStringLiteral("0 / %1").arg(maxVal), body);
        v->setObjectName(QStringLiteral("MonoLabel"));
        top->addWidget(n);
        top->addStretch(1);
        top->addWidget(v);

        auto* bar = new QProgressBar(body);
        bar->setRange(0, maxVal * 10);
        bar->setValue(0);
        bar->setTextVisible(false);

        row->addLayout(top);
        row->addWidget(bar);
        bLay->addLayout(row);
        *outBar = bar;
        *outLbl = v;
    };

    addScoreRow(QStringLiteral("距离威胁"), 35, &bar_range_, &val_range_);
    addScoreRow(QStringLiteral("速度威胁"), 25, &bar_speed_, &val_speed_);
    addScoreRow(QStringLiteral("航向接近度"), 25, &bar_heading_, &val_heading_);
    addScoreRow(QStringLiteral("低空突防权重"), 15, &bar_alt_, &val_alt_);

    bLay->addWidget(makeHDivider(body));

    // 手动指派单元
    auto* assignLabel = new QLabel(QStringLiteral("手动调配打击单元"), body);
    assignLabel->setObjectName(QStringLiteral("MutedLabel"));
    bLay->addWidget(assignLabel);

    auto* assignRow = new QHBoxLayout();
    assignRow->setSpacing(6);
    unit_combo_ = new QComboBox(body);
    unit_combo_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    unit_combo_->setMinimumContentsLength(6);
    unit_combo_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    if (auto* view = unit_combo_->view()) {
        view->setTextElideMode(Qt::ElideNone);
        view->setMinimumWidth(140);
    }
    assign_btn_ = new QPushButton(QStringLiteral("加入单元"), body);
    assign_btn_->setStyleSheet(QStringLiteral("padding: 4px 8px;"));
    connect(assign_btn_, &QPushButton::clicked, this, &StrikeWidget::onAssignSelectedToUnit);
    assignRow->addWidget(unit_combo_, 1);
    assignRow->addWidget(assign_btn_);
    bLay->addLayout(assignRow);

    inline_notice_ = new QLabel(body);
    inline_notice_->setWordWrap(true);
    inline_notice_->setVisible(false);
    bLay->addWidget(inline_notice_);

    bLay->addStretch(1);

    scroll->setWidget(body);
    lay->addWidget(scroll, 1);

    // 底部固定主打击按钮（始终可见，不随滚动隐藏）
    lay->addWidget(makeHDivider(frame));
    auto* bottomBar = new QWidget(frame);
    auto* bottomLay = new QVBoxLayout(bottomBar);
    bottomLay->setContentsMargins(10, 8, 10, 8);
    dispatch_btn_ = new QPushButton(QStringLiteral("下发模拟打击指令"), bottomBar);
    dispatch_btn_->setObjectName(QStringLiteral("DangerButton"));
    dispatch_btn_->setMinimumHeight(34);
    connect(dispatch_btn_, &QPushButton::clicked, this, &StrikeWidget::onDispatchStrike);
    bottomLay->addWidget(dispatch_btn_);
    lay->addWidget(bottomBar);

    return frame;
}

QWidget* StrikeWidget::buildBottomAuditPane() {
    auto* frame = new QFrame(this);
    frame->setObjectName(QStringLiteral("PaneFrame"));
    auto* lay = new QVBoxLayout(frame);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);

    auto* header = new QWidget(frame);
    header->setObjectName(QStringLiteral("PaneHeader"));
    header->setFixedHeight(34);
    auto* hLay = new QHBoxLayout(header);
    hLay->setContentsMargins(12, 0, 10, 0);
    hLay->setSpacing(8);

    auto* title = new QLabel(QStringLiteral("操作审计日志"), header);
    title->setObjectName(QStringLiteral("PaneTitle"));
    auto* fileBadge = new QLabel(QStringLiteral("操作自动留痕"), header);
    fileBadge->setObjectName(QStringLiteral("MutedLabel"));

    auto* clearViewBtn = new QPushButton(QStringLiteral("清空视图"), header);
    clearViewBtn->setToolTip(QStringLiteral("仅清空界面显示，不删除已保存的操作审计记录"));
    connect(clearViewBtn, &QPushButton::clicked, this, [this]() {
        if (audit_view_) audit_view_->clear();
    });

    hLay->addWidget(title);
    hLay->addWidget(makeVDivider(header));
    hLay->addWidget(fileBadge);
    hLay->addStretch(1);
    hLay->addWidget(clearViewBtn);
    lay->addWidget(header);

    audit_view_ = new QPlainTextEdit(frame);
    audit_view_->setObjectName(QStringLiteral("AuditView"));
    audit_view_->setReadOnly(true);
    audit_view_->setMaximumBlockCount(500);
    lay->addWidget(audit_view_, 1);

    return frame;
}

void StrikeWidget::refreshAll() {
    refreshTopBar();
    refreshTargetTable();
    refreshPpiScope();
    refreshUnitCards();
    refreshDetailPanel();
    refreshActionButtons();
}

void StrikeWidget::refreshPpiScope() {
    if (!ppi_widget_) return;
    std::unordered_map<uint16_t, TargetStrikeState> stateMap;
    for (const auto& t : targets_) {
        stateMap[t.track_id] = stateOf(t.track_id);
    }
    ppi_widget_->setRadarOnline(radar_online_);
    ppi_widget_->setTargets(targets_, stateMap);
    ppi_widget_->setSelectedTrack(selected_track_id_);
}

void StrikeWidget::refreshTopBar() {
    int aliveCount = 0;
    for (const auto& t : targets_) {
        if (t.alive) ++aliveCount;
    }
    active_cnt_label_->setText(QStringLiteral("%1 / %2 批").arg(aliveCount).arg(targets_.size()));

    if (radar_online_) {
        setDotColor(radar_state_dot_, QStringLiteral("#2DA46F"));
        radar_state_label_->setText(radar_state_text_);
        setDotColor(link_dot_, QStringLiteral("#2DA46F"));
        link_label_->setText(QStringLiteral("数据正常"));
        link_label_->setStyleSheet(QStringLiteral("color:#6FD4A4; font-weight:600; font-size:12px;"));
    } else {
        setDotColor(radar_state_dot_, QStringLiteral("#D14B4B"));
        radar_state_label_->setText(QStringLiteral("离线"));
        setDotColor(link_dot_, QStringLiteral("#D14B4B"));
        link_label_->setText(QStringLiteral("数据中断"));
        link_label_->setStyleSheet(QStringLiteral("color:#F28B82; font-weight:600; font-size:12px;"));
    }
}

void StrikeWidget::refreshTargetTable() {
    const QSignalBlocker blocker(target_table_);
    const int savedScroll = target_table_->verticalScrollBar()->value();

    std::vector<const ThreatScoredTarget*> visibleTargets;
    visibleTargets.reserve(targets_.size());
    for (const auto& t : targets_) {
        if (only_high_threat_ && t.score_total < 75.0) continue;
        visibleTargets.push_back(&t);
    }

    target_table_->setUpdatesEnabled(false);

    const int newCount = static_cast<int>(visibleTargets.size());
    const int oldCount = target_table_->rowCount();
    if (oldCount != newCount) {
        target_table_->setRowCount(newCount);
    }

    int rowToSelect = -1;
    const QFont monoFont(QStringLiteral("Consolas"), 9);

    for (int row = 0; row < newCount; ++row) {
        const auto& t = *visibleTargets[static_cast<std::size_t>(row)];
        if (target_table_->rowHeight(row) != 32) {
            target_table_->setRowHeight(row, 32);
        }

        const TargetStrikeState st = stateOf(t.track_id);
        const bool canCheck = (st == TargetStrikeState::Idle || st == TargetStrikeState::Grouped);
        const uint16_t tid = t.track_id;

        // 0: 勾选框（原位复用，避免高频刷新销毁控件导致滚动与点击抖动）
        QWidget* chkContainer = target_table_->cellWidget(row, 0);
        QCheckBox* chk = chkContainer ? chkContainer->findChild<QCheckBox*>() : nullptr;
        if (!chk) {
            chkContainer = new QWidget(target_table_);
            auto* chkLay = new QHBoxLayout(chkContainer);
            chkLay->setContentsMargins(0, 0, 0, 0);
            chkLay->setAlignment(Qt::AlignCenter);
            chk = new QCheckBox(chkContainer);
            connect(chk, &QCheckBox::toggled, this, [this, chk](bool on) {
                const uint16_t boundId = static_cast<uint16_t>(chk->property("trackId").toUInt());
                if (boundId != 0) checked_tracks_[boundId] = on;
            });
            chkLay->addWidget(chk);
            target_table_->setCellWidget(row, 0, chkContainer);
        }
        {
            const QSignalBlocker cbBlocker(chk);
            chk->setProperty("trackId", static_cast<unsigned int>(tid));
            chk->setEnabled(canCheck);
            chk->setChecked(canCheck && checked_tracks_[tid]);
        }

        auto ensureItem = [this, row](int col) {
            QTableWidgetItem* it = target_table_->item(row, col);
            if (!it) {
                it = new QTableWidgetItem();
                target_table_->setItem(row, col, it);
            }
            return it;
        };

        // 1: 批号
        auto* idItem = ensureItem(1);
        idItem->setText(QStringLiteral("#%1").arg(tid));
        idItem->setData(Qt::UserRole, static_cast<int>(tid));
        idItem->setFont(monoFont);
        idItem->setTextAlignment(Qt::AlignVCenter | Qt::AlignCenter);

        // 2: 类型
        auto* typeItem = ensureItem(2);
        typeItem->setText(targetTypeName(t.target_type));

        // 3: 距离/速度
        auto* kinItem = ensureItem(3);
        kinItem->setText(QStringLiteral("%1 km / %2 m/s")
                             .arg(t.range_m / 1000.0, 0, 'f', 2)
                             .arg(t.speed_mps, 0, 'f', 1));
        kinItem->setFont(monoFont);
        kinItem->setTextAlignment(Qt::AlignVCenter | Qt::AlignRight);

        // 4: 威胁分
        auto* scoreItem = ensureItem(4);
        scoreItem->setText(
            QStringLiteral("%1[%2]").arg(t.score_total, 0, 'f', 1).arg(threatLevelLabel(t.score_total)));
        scoreItem->setFont(monoFont);
        scoreItem->setTextAlignment(Qt::AlignVCenter | Qt::AlignCenter);
        if (!t.alive) {
            scoreItem->setForeground(QColor(QStringLiteral("#64748B")));
        } else if (t.score_total >= 75.0) {
            scoreItem->setForeground(QColor(QStringLiteral("#F28B82")));
        } else if (t.score_total >= 45.0) {
            scoreItem->setForeground(QColor(QStringLiteral("#F0C36D")));
        } else {
            scoreItem->setForeground(QColor(QStringLiteral("#8FA0B5")));
        }

        // 5: 打击状态
        QString stateText;
        QColor stateColor(QStringLiteral("#8FA0B5"));
        switch (st) {
        case TargetStrikeState::Idle:
            stateText = QStringLiteral("待编组");
            break;
        case TargetStrikeState::Grouped: {
            const auto* u = findUnit(assignedUnitOf(tid));
            stateText  = u ? u->name : QStringLiteral("已编组");
            if (compact_table_) {
                stateText.replace(QStringLiteral("打击单元 "), QStringLiteral("单元"));
            }
            stateColor = QColor(QStringLiteral("#60A5FA"));
            break;
        }
        case TargetStrikeState::Dispatched:
            stateText  = QStringLiteral("已下发");
            stateColor = QColor(QStringLiteral("#6FD4A4"));
            break;
        case TargetStrikeState::Lost:
            stateText  = QStringLiteral("已丢失");
            stateColor = QColor(QStringLiteral("#64748B"));
            break;
        }
        auto* stateItem = ensureItem(5);
        stateItem->setText(stateText);
        stateItem->setForeground(stateColor);
        stateItem->setTextAlignment(Qt::AlignVCenter | Qt::AlignCenter);

        QFont typeFont = target_table_->font();
        typeFont.setStrikeOut(!t.alive);
        typeItem->setFont(typeFont);
        if (!t.alive) {
            idItem->setForeground(QColor(QStringLiteral("#64748B")));
            typeItem->setForeground(QColor(QStringLiteral("#64748B")));
            kinItem->setForeground(QColor(QStringLiteral("#64748B")));
        } else {
            idItem->setForeground(QColor(QStringLiteral("#E2E8F0")));
            typeItem->setForeground(QColor(QStringLiteral("#E2E8F0")));
            kinItem->setForeground(QColor(QStringLiteral("#E2E8F0")));
        }

        if (tid == selected_track_id_) {
            rowToSelect = row;
        }
    }

    // 仅更新高亮选中行，不触发自动 scrollTo，防止高频刷新把用户滚动条拉回顶部
    if (auto* selModel = target_table_->selectionModel()) {
        if (rowToSelect >= 0) {
            selModel->select(target_table_->model()->index(rowToSelect, 0),
                             QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        } else if (newCount > 0) {
            selModel->select(target_table_->model()->index(0, 0),
                             QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
            selected_track_id_ = static_cast<uint16_t>(target_table_->item(0, 1)->data(Qt::UserRole).toInt());
        } else {
            selModel->clearSelection();
        }
    }

    target_table_->setUpdatesEnabled(true);
    target_table_->verticalScrollBar()->setValue(savedScroll);
}

void StrikeWidget::refreshUnitCards() {
    // 统计未分配目标（仅文案变化时更新）
    std::vector<uint16_t> unassigned;
    for (const auto& t : targets_) {
        if (t.alive && stateOf(t.track_id) == TargetStrikeState::Idle) {
            unassigned.push_back(t.track_id);
        }
    }
    const QString unassignedText = unassigned.empty()
        ? QStringLiteral("未分配活跃目标：无")
        : QStringLiteral("未分配活跃目标（%1）：%2")
              .arg(unassigned.size())
              .arg(formatTrackList(unassigned));
    if (unassigned_label_->text() != unassignedText) {
        unassigned_label_->setText(unassignedText);
    }

    // 计算卡片内容指纹：未变化时跳过重建，彻底消除高频刷新导致的滚动条上下闪烁跳动
    QString sig;
    for (std::size_t idx = 0; idx < units_.size(); ++idx) {
        const auto& u = units_[idx];
        const auto& a = assignments_[idx];
        sig += QStringLiteral("|U%1:%2:").arg(u.unit_id).arg(a.track_ids.size());
        for (uint16_t tid : a.track_ids) {
            const auto* t = findTarget(tid);
            const int score10 = t ? static_cast<int>(t->score_total * 10.0 + 0.5) : -1;
            const int typeVal = t ? static_cast<int>(t->target_type) : -1;
            sig += QStringLiteral("%1/%2/%3/%4,")
                       .arg(tid)
                       .arg(typeVal)
                       .arg(score10)
                       .arg(dispatched_tracks_[tid] ? 1 : 0);
        }
    }
    if (sig == unit_cards_sig_) {
        return;
    }
    unit_cards_sig_ = sig;

    const int savedScroll = unit_scroll_area_ ? unit_scroll_area_->verticalScrollBar()->value() : 0;
    QWidget* container = unit_scroll_area_ ? unit_scroll_area_->widget() : nullptr;
    if (container) container->setUpdatesEnabled(false);

    // 清除旧卡片（保留末尾 stretch）
    while (unit_cards_layout_->count() > 1) {
        QLayoutItem* item = unit_cards_layout_->takeAt(0);
        if (item->widget()) {
            item->widget()->deleteLater();
        }
        delete item;
    }

    for (std::size_t idx = 0; idx < units_.size(); ++idx) {
        const auto& u = units_[idx];
        const auto& a = assignments_[idx];
        const int used = static_cast<int>(a.track_ids.size());

        auto* card = new QFrame(container ? container : this);
        card->setObjectName(QStringLiteral("UnitCard"));
        auto* cLay = new QVBoxLayout(card);
        cLay->setContentsMargins(10, 8, 10, 8);
        cLay->setSpacing(6);

        // 抬头行
        auto* headRow = new QHBoxLayout();
        headRow->setSpacing(6);
        auto* nameLbl = new QLabel(u.name, card);
        nameLbl->setObjectName(QStringLiteral("PaneTitle"));
        auto* chanLbl = new QLabel(u.channel_type, card);
        chanLbl->setObjectName(QStringLiteral("MutedLabel"));
        chanLbl->setMinimumWidth(0);
        auto* capLbl = new QLabel(QStringLiteral("%1 / %2").arg(used).arg(u.max_capacity), card);
        capLbl->setObjectName(QStringLiteral("MonoLabel"));
        if (used >= u.max_capacity) {
            capLbl->setStyleSheet(QStringLiteral("color:#F28B82; font-weight:600;"));
        }

        headRow->addWidget(nameLbl);
        headRow->addWidget(chanLbl, 1);
        headRow->addWidget(capLbl);
        cLay->addLayout(headRow);

        // 容量条
        auto* capBar = new QProgressBar(card);
        capBar->setRange(0, u.max_capacity);
        capBar->setValue(used);
        capBar->setTextVisible(false);
        capBar->setFixedHeight(5);
        if (used >= u.max_capacity) {
            capBar->setObjectName(QStringLiteral("CapBarFull"));
        } else if (used > 0 && used == u.max_capacity - 1) {
            capBar->setObjectName(QStringLiteral("CapBarWarn"));
        } else {
            capBar->setObjectName(QStringLiteral("CapBarNormal"));
        }
        cLay->addWidget(capBar);

        // 目标条目
        if (a.track_ids.empty()) {
            auto* emptyLbl = new QLabel(QStringLiteral("暂无分配目标"), card);
            emptyLbl->setObjectName(QStringLiteral("MutedLabel"));
            cLay->addWidget(emptyLbl);
        } else {
            for (uint16_t tid : a.track_ids) {
                const auto* t = findTarget(tid);
                auto* row = new QHBoxLayout();
                row->setSpacing(6);

                auto* tidLbl = new QLabel(QStringLiteral("#%1").arg(tid), card);
                tidLbl->setObjectName(QStringLiteral("MonoLabel"));
                tidLbl->setMinimumWidth(42);

                auto* descLbl = new QLabel(
                    t ? QStringLiteral("%1 (%2)")
                            .arg(targetTypeName(t->target_type))
                            .arg(t->score_total, 0, 'f', 1)
                      : QStringLiteral("未知目标"),
                    card);
                descLbl->setObjectName(QStringLiteral("MutedLabel"));
                descLbl->setMinimumWidth(0);

                row->addWidget(tidLbl);
                row->addWidget(descLbl, 1);

                if (dispatched_tracks_[tid]) {
                    auto* lockLbl = new QLabel(QStringLiteral("已下发"), card);
                    lockLbl->setStyleSheet(
                        QStringLiteral("color:#6FD4A4; background:#172E25; border-radius:2px; "
                                       "padding:1px 6px; font-size:11px;"));
                    row->addWidget(lockLbl);
                } else {
                    auto* rmBtn = new QPushButton(QStringLiteral("移除"), card);
                    rmBtn->setObjectName(QStringLiteral("MiniRemoveBtn"));
                    const QString unitName = u.name;
                    connect(rmBtn, &QPushButton::clicked, this, [this, tid, unitName]() {
                        removeTrackFromUnits(tid);
                        logger_.log(AuditLevel::Info, QStringLiteral("移除编组"), unitName,
                                    QStringLiteral("#%1").arg(tid), QStringLiteral("手动移出打击单元"));
                        refreshAll();
                    });
                    row->addWidget(rmBtn);
                }

                cLay->addLayout(row);
            }
        }

        unit_cards_layout_->insertWidget(static_cast<int>(idx), card);
    }

    if (container) container->setUpdatesEnabled(true);
    if (unit_scroll_area_) {
        QTimer::singleShot(0, unit_scroll_area_, [this, savedScroll]() {
            if (unit_scroll_area_) {
                unit_scroll_area_->verticalScrollBar()->setValue(savedScroll);
            }
        });
    }
}

void StrikeWidget::refreshDetailPanel() {
    const auto* t = findTarget(selected_track_id_);
    if (!t) {
        detail_title_->setText(QStringLiteral("未选中目标"));
        detail_badge_->setText(QStringLiteral("-"));
        detail_badge_->setStyleSheet(QString());
        metric_range_->setText(QStringLiteral("-"));
        metric_speed_->setText(QStringLiteral("-"));
        metric_azimuth_->setText(QStringLiteral("-"));
        metric_alt_->setText(QStringLiteral("-"));
        val_total_->setText(QStringLiteral("0.0 / 100"));
        bar_range_->setValue(0);
        bar_speed_->setValue(0);
        bar_heading_->setValue(0);
        bar_alt_->setValue(0);
        val_range_->setText(QStringLiteral("0.0 / 35"));
        val_speed_->setText(QStringLiteral("0.0 / 25"));
        val_heading_->setText(QStringLiteral("0.0 / 25"));
        val_alt_->setText(QStringLiteral("0.0 / 15"));
        return;
    }

    detail_title_->setText(QStringLiteral("#%1  %2").arg(t->track_id).arg(targetTypeName(t->target_type)));
    if (!t->alive) {
        detail_badge_->setText(QStringLiteral("已丢失"));
        detail_badge_->setStyleSheet(
            QStringLiteral("color:#94A3B8; background:#1E293B; border-radius:3px; padding:2px 8px; font-size:11px;"));
    } else if (t->score_total >= 75.0) {
        detail_badge_->setText(QStringLiteral("高威胁"));
        detail_badge_->setStyleSheet(
            QStringLiteral("color:#F28B82; background:#3A1E24; border-radius:3px; padding:2px 8px; font-size:11px; font-weight:600;"));
    } else if (t->score_total >= 45.0) {
        detail_badge_->setText(QStringLiteral("中威胁"));
        detail_badge_->setStyleSheet(
            QStringLiteral("color:#F0C36D; background:#332917; border-radius:3px; padding:2px 8px; font-size:11px; font-weight:600;"));
    } else {
        detail_badge_->setText(QStringLiteral("低威胁"));
        detail_badge_->setStyleSheet(
            QStringLiteral("color:#93A5BA; background:#1F2A37; border-radius:3px; padding:2px 8px; font-size:11px;"));
    }

    metric_range_->setText(QStringLiteral("%1 km").arg(t->range_m / 1000.0, 0, 'f', 2));
    metric_speed_->setText(QStringLiteral("%1 m/s").arg(t->speed_mps, 0, 'f', 1));
    metric_azimuth_->setText(QStringLiteral("%1°").arg(t->azimuth_deg, 0, 'f', 1));
    metric_alt_->setText(QStringLiteral("%1 m").arg(t->alt_m, 0, 'f', 0));

    val_total_->setText(QStringLiteral("%1 / 100").arg(t->score_total, 0, 'f', 1));
    bar_range_->setValue(static_cast<int>(t->score_range * 10.0));
    bar_speed_->setValue(static_cast<int>(t->score_speed * 10.0));
    bar_heading_->setValue(static_cast<int>(t->score_heading * 10.0));
    bar_alt_->setValue(static_cast<int>(t->score_alt * 10.0));

    val_range_->setText(QStringLiteral("%1 / 35").arg(t->score_range, 0, 'f', 1));
    val_speed_->setText(QStringLiteral("%1 / 25").arg(t->score_speed, 0, 'f', 1));
    val_heading_->setText(QStringLiteral("%1 / 25").arg(t->score_heading, 0, 'f', 1));
    val_alt_->setText(QStringLiteral("%1 / 15").arg(t->score_alt, 0, 'f', 1));
}

void StrikeWidget::refreshActionButtons() {
    int pendingCount = 0;
    for (const auto& a : assignments_) {
        for (uint16_t tid : a.track_ids) {
            if (!dispatched_tracks_[tid]) ++pendingCount;
        }
    }

    const auto* sel = findTarget(selected_track_id_);
    const bool canAssign = sel && sel->alive && !dispatched_tracks_[sel->track_id];
    assign_btn_->setEnabled(canAssign);

    const bool canDispatch = radar_online_ && pendingCount > 0;
    dispatch_btn_->setEnabled(canDispatch);
    if (!radar_online_) {
        dispatch_btn_->setText(QStringLiteral("雷达断链 — 已锁定"));
    } else if (pendingCount == 0) {
        dispatch_btn_->setText(QStringLiteral("下发打击指令（请先编组）"));
    } else {
        dispatch_btn_->setText(QStringLiteral("下发打击指令（%1 批待发）").arg(pendingCount));
    }
}

void StrikeWidget::onFilterChanged() {
    filter_all_btn_->setChecked(!only_high_threat_);
    filter_high_btn_->setChecked(only_high_threat_);
    refreshTargetTable();
    refreshDetailPanel();
    refreshActionButtons();
}

void StrikeWidget::onSelectHighThreat() {
    int cnt = 0;
    for (const auto& t : targets_) {
        if (t.alive && !dispatched_tracks_[t.track_id] && t.score_total >= 75.0) {
            checked_tracks_[t.track_id] = true;
            ++cnt;
        } else {
            checked_tracks_[t.track_id] = false;
        }
    }
    refreshTargetTable();
    showInlineNotice(QStringLiteral("已勾选 %1 批高威胁目标，可点击“自动分组”。").arg(cnt), false);
}

void StrikeWidget::onAutoGroup() {
    // 若用户有勾选目标则只分组勾选集，否则分组全部活跃未下发目标
    std::vector<ThreatScoredTarget> pool;
    bool hasChecked = false;
    for (const auto& t : targets_) {
        if (t.alive && !dispatched_tracks_[t.track_id] && checked_tracks_[t.track_id]) {
            hasChecked = true;
            pool.push_back(t);
        }
    }
    if (!hasChecked) {
        for (const auto& t : targets_) {
            if (t.alive && !dispatched_tracks_[t.track_id]) {
                pool.push_back(t);
            }
        }
    }

    // 保留已下发锁定的目标容量，仅用剩余容量跑贪心分组
    std::vector<StrikeUnit> remainingUnits = units_;
    for (std::size_t i = 0; i < assignments_.size(); ++i) {
        std::vector<uint16_t> kept;
        for (uint16_t tid : assignments_[i].track_ids) {
            if (dispatched_tracks_[tid]) kept.push_back(tid);
        }
        assignments_[i].track_ids = kept;
        remainingUnits[i].max_capacity =
            std::max(0, units_[i].max_capacity - static_cast<int>(kept.size()));
    }

    auto computed = backend_->computeGroups(pool, remainingUnits);
    int newlyAssigned = 0;
    for (std::size_t i = 0; i < computed.size() && i < assignments_.size(); ++i) {
        for (uint16_t tid : computed[i].track_ids) {
            assignments_[i].track_ids.push_back(tid);
            ++newlyAssigned;
        }
    }

    logger_.log(AuditLevel::Info, QStringLiteral("自动分组"), QStringLiteral("全部单元"),
                QStringLiteral("%1 批").arg(newlyAssigned),
                QStringLiteral("策略：容量约束贪心均衡（范围：%1）")
                    .arg(hasChecked ? QStringLiteral("勾选目标") : QStringLiteral("全部活跃目标")));

    showInlineNotice(QStringLiteral("自动分组完成，已分配 %1 批待下发目标。").arg(newlyAssigned), false);
    refreshAll();
}

void StrikeWidget::onClearGroups() {
    int removed = 0;
    for (auto& a : assignments_) {
        std::vector<uint16_t> kept;
        for (uint16_t tid : a.track_ids) {
            if (dispatched_tracks_[tid]) {
                kept.push_back(tid);
            } else {
                ++removed;
            }
        }
        a.track_ids = kept;
    }
    if (removed > 0) {
        logger_.log(AuditLevel::Info, QStringLiteral("清空分组"), QStringLiteral("全部单元"),
                    QStringLiteral("%1 批").arg(removed), QStringLiteral("已清空所有未下发编组"));
    }
    inline_notice_->setVisible(false);
    refreshAll();
}

void StrikeWidget::onAssignSelectedToUnit() {
    const auto* t = findTarget(selected_track_id_);
    if (!t || !t->alive) {
        showInlineNotice(QStringLiteral("目标无效或已丢失，无法分配。"), true);
        return;
    }
    if (dispatched_tracks_[t->track_id]) {
        showInlineNotice(QStringLiteral("目标 #%1 已下发锁定，不允许改组。").arg(t->track_id), true);
        return;
    }

    const uint16_t targetUnitId = static_cast<uint16_t>(unit_combo_->currentData().toInt());
    const auto* u = findUnit(targetUnitId);
    if (!u) return;

    if (assignedUnitOf(t->track_id) == targetUnitId) {
        showInlineNotice(QStringLiteral("目标 #%1 已在 %2 中。").arg(t->track_id).arg(u->name), false);
        return;
    }

    if (unitAssignedCount(targetUnitId) >= u->max_capacity) {
        const QString msg = QStringLiteral("%1 已达容量上限（%2/%2），拦截超额分配。")
                                .arg(u->name)
                                .arg(u->max_capacity);
        showInlineNotice(msg, true);
        logger_.log(AuditLevel::Warn, QStringLiteral("容量拦截"), u->name,
                    QStringLiteral("#%1").arg(t->track_id), msg);
        return;
    }

    removeTrackFromUnits(t->track_id);
    for (auto& a : assignments_) {
        if (a.unit_id == targetUnitId) {
            a.track_ids.push_back(t->track_id);
            break;
        }
    }

    logger_.log(AuditLevel::Info, QStringLiteral("手动编组"), u->name,
                QStringLiteral("#%1").arg(t->track_id),
                QStringLiteral("当前负载 %1/%2").arg(unitAssignedCount(targetUnitId)).arg(u->max_capacity));
    showInlineNotice(QStringLiteral("已将 #%1 加入 %2。").arg(t->track_id).arg(u->name), false);
    refreshAll();
}

void StrikeWidget::onDispatchStrike() {
    if (!radar_online_) {
        showInlineNotice(QStringLiteral("雷达链路已断开，禁止下发打击指令。"), true);
        return;
    }

    // 收集所有待下发的已编组目标
    std::vector<ConfirmEntry> entries;
    std::vector<StrikeAssignment> pendingAssigns;
    for (std::size_t i = 0; i < assignments_.size(); ++i) {
        StrikeAssignment pa;
        pa.unit_id = assignments_[i].unit_id;
        for (uint16_t tid : assignments_[i].track_ids) {
            if (dispatched_tracks_[tid]) continue;
            const auto* t = findTarget(tid);
            if (!t) continue;
            pa.track_ids.push_back(tid);
            entries.push_back({units_[i].name, *t});
        }
        if (!pa.track_ids.empty()) {
            pendingAssigns.push_back(pa);
        }
    }

    if (entries.empty()) {
        showInlineNotice(QStringLiteral("请先选择目标并分配打击单元。"), true);
        return;
    }

    std::vector<uint16_t> allIds;
    for (const auto& e : entries) allIds.push_back(e.target.track_id);

    logger_.log(AuditLevel::Warn, QStringLiteral("触发下发"), QStringLiteral("%1 个单元").arg(pendingAssigns.size()),
                formatTrackList(allIds), QStringLiteral("进入二次确认弹窗，等待人工确认"));

    StrikeConfirmDialog dlg(entries, this);
    if (dlg.exec() != QDialog::Accepted) {
        logger_.log(AuditLevel::Info, QStringLiteral("确认取消"), QStringLiteral("-"),
                    formatTrackList(allIds), QStringLiteral("操作员取消二次确认，未下发指令"));
        showInlineNotice(QStringLiteral("已取消下发，本次操作已记录至审计日志。"), false);
        return;
    }

    // 确认后逐单元执行并二次校验存活与链路
    int okCount = 0;
    int failCount = 0;
    for (const auto& pa : pendingAssigns) {
        const auto* u = findUnit(pa.unit_id);
        const QString uName = u ? u->name : QStringLiteral("单元 %1").arg(pa.unit_id);
        const auto results = backend_->dispatchStrike(pa, radar_online_, targets_);
        for (const auto& r : results) {
            if (r.result > 0) {
                dispatched_tracks_[r.track_id] = true;
                checked_tracks_[r.track_id]    = false;
                ++okCount;
                logger_.log(AuditLevel::Info, QStringLiteral("打击下发"), uName,
                            QStringLiteral("#%1").arg(r.track_id),
                            QStringLiteral("seq=%1 | result=%2 | %3").arg(r.seq).arg(r.result).arg(r.message));
            } else {
                ++failCount;
                logger_.log(AuditLevel::Warn, QStringLiteral("下发拦截"), uName,
                            QStringLiteral("#%1").arg(r.track_id),
                            QStringLiteral("seq=%1 | result=%2 | %3").arg(r.seq).arg(r.result).arg(r.message));
            }
        }
    }

    if (failCount == 0) {
        showInlineNotice(QStringLiteral("模拟打击指令已下发（成功 %1 批），已锁定防重复下发。").arg(okCount), false);
    } else {
        showInlineNotice(QStringLiteral("下发完成：成功 %1 批，拦截 %2 批（详见审计日志）。").arg(okCount).arg(failCount), true);
    }
    refreshAll();
}

void StrikeWidget::onToggleLinkSimulated(bool checked) {
    setRadarOnline(!checked);
}

void StrikeWidget::onSimulateTargetLost() {
    // 优先让当前选中且存活的目标丢失；否则选第一批存活目标
    ThreatScoredTarget* victim = findTargetMut(selected_track_id_);
    if (!victim || !victim->alive) {
        victim = nullptr;
        for (auto& t : targets_) {
            if (t.alive) {
                victim = &t;
                break;
            }
        }
    }
    if (!victim) {
        showInlineNotice(QStringLiteral("当前已无存活目标可模拟丢失。"), true);
        return;
    }

    victim->alive = false;
    checked_tracks_[victim->track_id] = false;
    if (!dispatched_tracks_[victim->track_id]) {
        removeTrackFromUnits(victim->track_id);
    }
    logger_.log(AuditLevel::Warn, QStringLiteral("目标丢失"), QStringLiteral("-"),
                QStringLiteral("#%1").arg(victim->track_id),
                QStringLiteral("航迹老化消失，已移出待下发编组并禁止下发"));
    showInlineNotice(QStringLiteral("目标 #%1 已模拟丢失（验证 TC-UI-007 异常拦截）。").arg(victim->track_id), true);
    refreshAll();
}

void StrikeWidget::onResetScenario() {
    radar_online_ = true;
    only_high_threat_ = false;
    unit_cards_sig_.clear();
    {
        const QSignalBlocker blocker(sim_link_btn_);
        sim_link_btn_->setChecked(false);
    }
    if (filter_all_btn_) filter_all_btn_->setChecked(true);
    if (filter_high_btn_) filter_high_btn_->setChecked(false);
    targets_ = backend_->loadScenarioTargets();
    checked_tracks_.clear();
    dispatched_tracks_.clear();
    for (auto& a : assignments_) {
        a.track_ids.clear();
    }
    selected_track_id_ = targets_.empty() ? 0 : targets_.front().track_id;
    inline_notice_->setVisible(false);
    logger_.log(AuditLevel::Info, QStringLiteral("重置想定"), QStringLiteral("-"),
                QStringLiteral("%1 批目标").arg(targets_.size()),
                QStringLiteral("恢复初始模拟目标与全部打击单元状态"));
    refreshAll();
}

void StrikeWidget::onTableSelectionChanged() {
    const auto items = target_table_->selectedItems();
    if (items.isEmpty()) return;
    const int row = items.first()->row();
    auto* idItem = target_table_->item(row, 1);
    if (!idItem) return;
    selected_track_id_ = static_cast<uint16_t>(idItem->data(Qt::UserRole).toInt());
    if (ppi_widget_) {
        ppi_widget_->setSelectedTrack(selected_track_id_);
    }
    refreshDetailPanel();
    refreshActionButtons();
}

void StrikeWidget::onPpiTargetClicked(uint16_t trackId) {
    selected_track_id_ = trackId;
    if (ppi_widget_) {
        ppi_widget_->setSelectedTrack(trackId);
    }
    // 若当前在“仅高威胁”筛选下点了非高威胁目标，切回“全部”以便表格高亮同步
    const auto* t = findTarget(trackId);
    if (only_high_threat_ && t && t->score_total < 75.0) {
        only_high_threat_ = false;
        filter_all_btn_->setChecked(true);
        filter_high_btn_->setChecked(false);
    }
    refreshTargetTable();
    for (int r = 0; r < target_table_->rowCount(); ++r) {
        if (auto* idItem = target_table_->item(r, 1);
            idItem && static_cast<uint16_t>(idItem->data(Qt::UserRole).toInt()) == trackId) {
            target_table_->scrollToItem(idItem, QAbstractItemView::EnsureVisible);
            break;
        }
    }
    refreshDetailPanel();
    refreshActionButtons();
}

void StrikeWidget::onAuditEntryAdded(int level, const QString& formattedLine) {
    if (!audit_view_) return;
    auto* vbar = audit_view_->verticalScrollBar();
    const bool wasAtBottom = !vbar || vbar->value() >= vbar->maximum() - 4;
    const int savedScroll  = vbar ? vbar->value() : 0;

    QTextCursor cursor(audit_view_->document());
    cursor.movePosition(QTextCursor::End);
    QTextCharFormat fmt;
    if (level == static_cast<int>(AuditLevel::Warn)) {
        fmt.setForeground(QColor(QStringLiteral("#F0C36D")));
    } else if (level == static_cast<int>(AuditLevel::Error)) {
        fmt.setForeground(QColor(QStringLiteral("#F28B82")));
    } else {
        fmt.setForeground(QColor(QStringLiteral("#CBD5E1")));
    }
    cursor.setCharFormat(fmt);
    if (!audit_view_->document()->isEmpty()) {
        cursor.insertText(QStringLiteral("\n"));
    }
    cursor.insertText(formattedLine);

    if (wasAtBottom) {
        if (vbar) vbar->setValue(vbar->maximum());
    } else if (vbar) {
        vbar->setValue(savedScroll);
    }
}

const ThreatScoredTarget* StrikeWidget::findTarget(uint16_t trackId) const {
    for (const auto& t : targets_) {
        if (t.track_id == trackId) return &t;
    }
    return nullptr;
}

ThreatScoredTarget* StrikeWidget::findTargetMut(uint16_t trackId) {
    for (auto& t : targets_) {
        if (t.track_id == trackId) return &t;
    }
    return nullptr;
}

const StrikeUnit* StrikeWidget::findUnit(uint16_t unitId) const {
    for (const auto& u : units_) {
        if (u.unit_id == unitId) return &u;
    }
    return nullptr;
}

uint16_t StrikeWidget::assignedUnitOf(uint16_t trackId) const {
    for (const auto& a : assignments_) {
        if (std::find(a.track_ids.begin(), a.track_ids.end(), trackId) != a.track_ids.end()) {
            return a.unit_id;
        }
    }
    return 0;
}

int StrikeWidget::unitAssignedCount(uint16_t unitId) const {
    for (const auto& a : assignments_) {
        if (a.unit_id == unitId) return static_cast<int>(a.track_ids.size());
    }
    return 0;
}

TargetStrikeState StrikeWidget::stateOf(uint16_t trackId) const {
    const auto* t = findTarget(trackId);
    if (!t || !t->alive) return TargetStrikeState::Lost;
    auto it = dispatched_tracks_.find(trackId);
    if (it != dispatched_tracks_.end() && it->second) return TargetStrikeState::Dispatched;
    if (assignedUnitOf(trackId) != 0) return TargetStrikeState::Grouped;
    return TargetStrikeState::Idle;
}

void StrikeWidget::removeTrackFromUnits(uint16_t trackId) {
    for (auto& a : assignments_) {
        a.track_ids.erase(std::remove(a.track_ids.begin(), a.track_ids.end(), trackId),
                          a.track_ids.end());
    }
}

void StrikeWidget::showInlineNotice(const QString& text, bool isError) {
    inline_notice_->setText(text);
    inline_notice_->setStyleSheet(
        isError ? QStringLiteral("color:#F28B82; font-size:12px;")
                : QStringLiteral("color:#6FD4A4; font-size:12px;"));
    inline_notice_->setVisible(true);
}

}  // namespace radar::ui
