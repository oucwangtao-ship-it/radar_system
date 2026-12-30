#pragma once

#include "strike_types.h"

#include <QPointF>
#include <QWidget>
#include <unordered_map>
#include <vector>

class QTimer;

namespace radar::ui {

// 联调占位用模拟 PPI 雷达扫描预览控件（非任务 4 正式显示端；待 display/ 合入后由真实 PPI 对接）
// 正北 0° 顺时针，支持点击目标与 StrikeWidget 双向联动
class RadarPpiWidget : public QWidget {
    Q_OBJECT

public:
    explicit RadarPpiWidget(QWidget* parent = nullptr);

    void setTargets(const std::vector<ThreatScoredTarget>& targets,
                    const std::unordered_map<uint16_t, TargetStrikeState>& states);
    void setSelectedTrack(uint16_t trackId);
    void setMaxRangeMeters(float rangeM);
    void setRadarOnline(bool online);

    float maxRangeMeters() const { return max_range_m_; }

signals:
    void targetClicked(uint16_t trackId);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    struct ScreenHit {
        uint16_t track_id = 0;
        QPointF  pos;
    };

    QPointF polarToScreen(float rangeM, float azimuthDeg, const QPointF& center, double radius) const;
    void    advanceSweep();

    std::vector<ThreatScoredTarget>                 targets_;
    std::unordered_map<uint16_t, TargetStrikeState> states_;
    std::vector<ScreenHit>                          hit_cache_;

    uint16_t selected_track_id_ = 0;
    float    max_range_m_       = 10000.0f;
    bool     radar_online_      = true;
    double   sweep_deg_         = 0.0;
    QTimer*  sweep_timer_       = nullptr;
};

}  // namespace radar::ui
