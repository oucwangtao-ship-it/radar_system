#pragma once
// ---------------------------------------------------------------------------
// 目标列表：模型里的行序就是威胁排序结果（由 Scene 决定），视图不做二次排序，
// 保证"列表第一行 = PPI 上最该打的目标"这一演示口径唯一。
// ---------------------------------------------------------------------------
#include "model/scene.h"

#include <QAbstractTableModel>
#include <QTableView>

namespace radar::display {

class TrackTableModel : public QAbstractTableModel {
    Q_OBJECT

public:
    enum Column {
        ColBatch = 0,
        ColLevel,
        ColScore,
        ColRange,
        ColAzimuth,
        ColSpeed,
        ColAltitude,
        ColState,
        ColCount
    };

    explicit TrackTableModel(QObject* parent = nullptr);

    void setScene(const Scene& scene);
    uint16_t trackIdAt(int row) const;
    int rowOfTrack(uint16_t id) const;

    int      rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int      columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

private:
    QVector<SceneTrack> rows_;
};

// 深色样式 + 单击选中即联动 PPI
class TargetTableView : public QTableView {
    Q_OBJECT

public:
    explicit TargetTableView(QWidget* parent = nullptr);
    void setTrackModel(TrackTableModel* model);

signals:
    void trackActivated(uint16_t trackId);

private slots:
    void onClicked(const QModelIndex& index);
};

}  // namespace radar::display
