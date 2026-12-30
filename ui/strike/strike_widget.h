#pragma once

#include "audit_logger.h"
#include "strike_types.h"

#include <QWidget>
#include <memory>
#include <unordered_map>
#include <vector>

class QComboBox;
class QLabel;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QScrollArea;
class QTableWidget;
class QVBoxLayout;

namespace radar::ui {

class RadarPpiWidget;

// 可独立运行、也可直接嵌入 display/ 主窗口的目标打击交互面板
class StrikeWidget : public QWidget {
    Q_OBJECT

public:
    explicit StrikeWidget(std::unique_ptr<IStrikeBackend> backend,
                          const QString& auditLogPath = QStringLiteral("strike_audit.log"),
                          QWidget* parent = nullptr);

    // 预留给 C/D 联调时外部注入实时目标与链路状态
    void setTargets(const std::vector<ThreatScoredTarget>& targets);
    void setRadarOnline(bool online);
    void setRadarStateText(const QString& text);

    // 综合工作台已有正式 PPI：隐藏内置占位小 PPI，并允许外部 PPI 点击联动选中
    void setEmbeddedPpiVisible(bool visible);
    void selectTrack(uint16_t trackId);

private slots:
    void onFilterChanged();
    void onSelectHighThreat();
    void onAutoGroup();
    void onClearGroups();
    void onAssignSelectedToUnit();
    void onDispatchStrike();
    void onToggleLinkSimulated(bool checked);
    void onSimulateTargetLost();
    void onResetScenario();
    void onTableSelectionChanged();
    void onPpiTargetClicked(uint16_t trackId);
    void onAuditEntryAdded(int level, const QString& formattedLine);

private:
    void buildUi();
    QWidget* buildTopStatusBar();
    QWidget* buildPpiPane();
    QWidget* buildLeftTargetPane();
    QWidget* buildMiddleGroupPane();
    QWidget* buildRightDetailPane();
    QWidget* buildBottomAuditPane();

    void refreshAll();
    void refreshTopBar();
    void refreshPpiScope();
    void refreshTargetTable();
    void refreshUnitCards();
    void refreshDetailPanel();
    void refreshActionButtons();

    const ThreatScoredTarget* findTarget(uint16_t trackId) const;
    ThreatScoredTarget* findTargetMut(uint16_t trackId);
    const StrikeUnit* findUnit(uint16_t unitId) const;
    uint16_t assignedUnitOf(uint16_t trackId) const;
    int unitAssignedCount(uint16_t unitId) const;
    TargetStrikeState stateOf(uint16_t trackId) const;
    void removeTrackFromUnits(uint16_t trackId);
    void showInlineNotice(const QString& text, bool isError);

    std::unique_ptr<IStrikeBackend> backend_;
    AuditLogger                     logger_;

    std::vector<ThreatScoredTarget> targets_;
    std::vector<StrikeUnit>         units_;
    std::vector<StrikeAssignment>   assignments_;
    std::unordered_map<uint16_t, bool> checked_tracks_;
    std::unordered_map<uint16_t, bool> dispatched_tracks_;

    bool     radar_online_      = true;
    bool     only_high_threat_  = false;
    bool     compact_table_     = false;
    uint16_t selected_track_id_ = 0;
    QString  radar_state_text_  = QStringLiteral("搜索中");
    QString  unit_cards_sig_;

    // 顶部状态栏控件
    QLabel*      radar_state_dot_   = nullptr;
    QLabel*      radar_state_label_ = nullptr;
    QLabel*      link_dot_          = nullptr;
    QLabel*      link_label_        = nullptr;
    QLabel*      active_cnt_label_  = nullptr;
    QLabel*      sim_tag_label_     = nullptr;
    QPushButton* sim_link_btn_      = nullptr;
    QPushButton* sim_lost_btn_      = nullptr;

    // 左栏控件（PPI + 目标表）
    QWidget*        ppiPane_        = nullptr;
    RadarPpiWidget* ppi_widget_     = nullptr;
    QComboBox*      range_combo_    = nullptr;
    QPushButton*    filter_all_btn_ = nullptr;
    QPushButton*    filter_high_btn_= nullptr;
    QTableWidget*   target_table_   = nullptr;

    // 中栏控件
    QScrollArea* unit_scroll_area_  = nullptr;
    QVBoxLayout* unit_cards_layout_ = nullptr;
    QLabel*      unassigned_label_  = nullptr;

    // 右栏控件
    QLabel*       detail_title_     = nullptr;
    QLabel*       detail_badge_     = nullptr;
    QLabel*       metric_range_     = nullptr;
    QLabel*       metric_speed_     = nullptr;
    QLabel*       metric_azimuth_   = nullptr;
    QLabel*       metric_alt_       = nullptr;
    QProgressBar* bar_range_        = nullptr;
    QProgressBar* bar_speed_        = nullptr;
    QProgressBar* bar_heading_      = nullptr;
    QProgressBar* bar_alt_          = nullptr;
    QLabel*       val_range_        = nullptr;
    QLabel*       val_speed_        = nullptr;
    QLabel*       val_heading_      = nullptr;
    QLabel*       val_alt_          = nullptr;
    QLabel*       val_total_        = nullptr;
    QComboBox*    unit_combo_       = nullptr;
    QPushButton*  assign_btn_       = nullptr;
    QLabel*       inline_notice_    = nullptr;
    QPushButton*  dispatch_btn_     = nullptr;

    // 底部审计日志
    QPlainTextEdit* audit_view_     = nullptr;
};

}  // namespace radar::ui
