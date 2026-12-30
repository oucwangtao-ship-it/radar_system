#include "target_table.h"

#include <QColor>
#include <QFont>
#include <QHeaderView>
#include <QScrollBar>

namespace radar::display {

namespace {

const QColor kHigh(0xFF, 0x4D, 0x5E);
const QColor kMid(0xFF, 0xB0, 0x20);
const QColor kLow(0x35, 0xE0, 0xA1);
const QColor kTextMain(0xD7, 0xE6, 0xF5);
const QColor kTextDim(0x6F, 0x87, 0x9E);

QColor levelColor(int level) {
    if (level >= 2) return kHigh;
    if (level == 1) return kMid;
    return kLow;
}

QString levelText(int level) {
    if (level >= 2) return QStringLiteral("高");
    if (level == 1) return QStringLiteral("中");
    return QStringLiteral("低");
}

QFont monoFont(double pt, bool bold) {
    QFont f(QStringLiteral("Consolas"));
    f.setStyleHint(QFont::Monospace);
    f.setPointSizeF(pt);
    f.setBold(bold);
    return f;
}

}  // namespace

TrackTableModel::TrackTableModel(QObject* parent) : QAbstractTableModel(parent) {}

void TrackTableModel::setScene(const Scene& scene) {
    const int before = rows_.size();
    const int after  = scene.tracks.size();

    // 批数变化走 insert/remove，批数不变走 dataChanged —— 避免每帧重置视图导致选中丢失
    if (before != after) {
        beginResetModel();
        rows_ = scene.tracks;
        endResetModel();
        return;
    }
    if (after == 0) {
        return;
    }
    rows_ = scene.tracks;
    emit dataChanged(index(0, 0), index(after - 1, ColCount - 1));
}

int TrackTableModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : rows_.size();
}

int TrackTableModel::columnCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : ColCount;
}

uint16_t TrackTableModel::trackIdAt(int row) const {
    if (row < 0 || row >= rows_.size()) return 0;
    return rows_.at(row).info.track_id;
}

int TrackTableModel::rowOfTrack(uint16_t id) const {
    for (int i = 0; i < rows_.size(); ++i) {
        if (rows_.at(i).info.track_id == id) return i;
    }
    return -1;
}

QVariant TrackTableModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= rows_.size()) return {};

    const SceneTrack& t = rows_.at(index.row());
    const int col = index.column();

    switch (role) {
    case Qt::DisplayRole:
        switch (col) {
        case ColBatch:    return QString::number(t.info.track_id);
        case ColLevel:    return levelText(t.threat.level);
        case ColScore:    return QString::number(t.threat.total, 'f', 1);
        case ColRange:    return QString::number(t.info.range / 1000.0, 'f', 2);
        case ColAzimuth:  return QString::number(t.info.azimuth, 'f', 1);
        case ColSpeed:    return QString::number(t.info.speed, 'f', 1);
        case ColAltitude: return QString::number(t.info.alt, 'f', 0);
        case ColState:    return t.alive ? QStringLiteral("跟踪中") : QStringLiteral("已丢失");
        default:          return {};
        }

    case Qt::TextAlignmentRole:
        if (col == ColLevel || col == ColState) {
            return static_cast<int>(Qt::AlignCenter);
        }
        return static_cast<int>(Qt::AlignRight | Qt::AlignVCenter);

    case Qt::ForegroundRole:
        if (!t.alive) return QColor(kTextDim.darker(110));
        if (col == ColLevel || col == ColScore) return levelColor(t.threat.level);
        if (col == ColBatch) return kTextMain;
        return QColor(0xC2, 0xD4, 0xE4);

    case Qt::FontRole:
        if (col == ColBatch) return monoFont(9.0, true);
        if (col == ColLevel || col == ColState) return QFont(QStringLiteral("Microsoft YaHei UI"), 9);
        return monoFont(9.0, false);

    case Qt::ToolTipRole:
        return QStringLiteral("批号 %1　威胁分 %2（%3）\n"
                              "分项得分：距离 %4 / 35　速度 %5 / 25　航向 %6 / 25　高度 %7 / 15\n"
                              "量测：距离 %8 km　方位 %9°　高度 %10 m")
            .arg(t.info.track_id)
            .arg(t.threat.total, 0, 'f', 1)
            .arg(levelText(t.threat.level))
            .arg(t.threat.range, 0, 'f', 1)
            .arg(t.threat.speed, 0, 'f', 1)
            .arg(t.threat.heading, 0, 'f', 1)
            .arg(t.threat.alt, 0, 'f', 1)
            .arg(t.info.range / 1000.0, 0, 'f', 2)
            .arg(t.info.azimuth, 0, 'f', 1)
            .arg(t.info.alt, 0, 'f', 0);

    default:
        return {};
    }
}

QVariant TrackTableModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (orientation != Qt::Horizontal) return {};

    if (role == Qt::TextAlignmentRole) {
        if (section == ColBatch) return static_cast<int>(Qt::AlignLeft | Qt::AlignVCenter);
        if (section == ColLevel || section == ColState) return static_cast<int>(Qt::AlignCenter);
        return static_cast<int>(Qt::AlignRight | Qt::AlignVCenter);
    }
    if (role != Qt::DisplayRole) return {};

    switch (section) {
    case ColBatch:    return QStringLiteral("批号");
    case ColLevel:    return QStringLiteral("等级");
    case ColScore:    return QStringLiteral("威胁");
    case ColRange:    return QStringLiteral("距离");
    case ColAzimuth:  return QStringLiteral("方位");
    case ColSpeed:    return QStringLiteral("速度");
    case ColAltitude: return QStringLiteral("高度");
    case ColState:    return QStringLiteral("状态");
    default:          return {};
    }
}

TargetTableView::TargetTableView(QWidget* parent) : QTableView(parent) {
    setShowGrid(false);
    setAlternatingRowColors(true);
    setSelectionBehavior(QAbstractItemView::SelectRows);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setFocusPolicy(Qt::NoFocus);
    setWordWrap(false);
    setSortingEnabled(false);
    // 面板宽度固定，列宽必须一次算准；否则会多出一条白色横向滚动条
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    verticalHeader()->setVisible(false);
    verticalHeader()->setDefaultSectionSize(28);

    horizontalHeader()->setHighlightSections(false);
    // 列宽合计小于视口，最后一列拉伸填满；否则表头右侧会露出白色空白区
    horizontalHeader()->setStretchLastSection(true);
    horizontalHeader()->setMinimumSectionSize(40);
    horizontalHeader()->setDefaultAlignment(Qt::AlignRight | Qt::AlignVCenter);

    setStyleSheet(QStringLiteral(
        "QTableView {"
        "  background-color: #0A1119;"
        "  alternate-background-color: #0C141D;"
        "  color: #C2D4E4;"
        "  border: 1px solid #16222F;"
        "  border-radius: 6px;"
        "  selection-background-color: #12293A;"
        "  selection-color: #EAF6FF;"
        "  outline: 0;"
        "}"
        "QTableView::item { padding: 2px 4px; border: 0px; }"
        "QTableView::item:hover { background-color: #10202C; }"
        "QHeaderView::section {"
        "  background-color: #0D1721;"
        "  color: #6F879E;"
        "  border: 0px;"
        "  border-bottom: 1px solid #16222F;"
        "  padding: 6px 4px;"
        "  font-size: 11px;"
        "}"
        "QHeaderView { background-color: #0D1721; }"
        "QScrollBar:vertical {"
        "  background: transparent; width: 8px; margin: 0px;"
        "}"
        "QScrollBar::handle:vertical {"
        "  background: #1E3040; border-radius: 4px; min-height: 24px;"
        "}"
        "QScrollBar::handle:vertical:hover { background: #2A4459; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }"
        "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }"));

    connect(this, &QTableView::clicked, this, &TargetTableView::onClicked);
}

void TargetTableView::setTrackModel(TrackTableModel* model) {
    setModel(model);
    // 438 px 面板减去边框，列宽合计控制在 400 以内，余量留给最后一列拉伸
    static const int kWidths[TrackTableModel::ColCount] = {48, 34, 46, 50, 56, 54, 44, 62};
    for (int i = 0; i < TrackTableModel::ColCount; ++i) {
        horizontalHeader()->resizeSection(i, kWidths[i]);
    }
}

void TargetTableView::onClicked(const QModelIndex& index) {
    if (!index.isValid()) return;
    const auto* model = qobject_cast<TrackTableModel*>(this->model());
    if (model == nullptr) return;
    emit trackActivated(model->trackIdAt(index.row()));
}

}  // namespace radar::display
