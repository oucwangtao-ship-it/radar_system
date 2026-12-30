#pragma once
// ---------------------------------------------------------------------------
// 显示端主窗口：顶部标题条 + PPI + 威胁排序列表 + 状态条 + 告警横幅。
// 数据流：UdpReceiver（工作线程）→ 每 33 ms 取快照 → 三个视图各自刷新。
// ---------------------------------------------------------------------------
#include "model/scene.h"

#include <QHostAddress>
#include <QMainWindow>

class QLabel;
class QComboBox;
class QFrame;
class QThread;
class QTimer;

namespace radar::display {

class PpiWidget;
class StatusStrip;
class TargetTableView;
class TrackTableModel;
class ThreatDetail;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    // 异步启动收包线程；绑定结果通过 startupFailed 回传
    void startReceiver(quint16 port, const QHostAddress& addr);

    // 1 Hz 追加一行渲染性能记录（答辩"渲染性能记录"用，格式：时刻 fps 单帧ms 批数）
    void startPerfLog(const QString& path);

signals:
    void startupFailed(const QString& message);

protected:
    void closeEvent(QCloseEvent* event) override;

private slots:
    void onTick();
    void onRangeChanged(int index);
    void onTrackClicked(uint16_t trackId);
    void onStartupFailed(const QString& message);

private:
    void     buildUi();
    QWidget* buildHeader();
    QWidget* buildCenter();
    QWidget* buildRightPanel();
    void     applyTheme();
    void     updateBanner(const Scene& scene);

    QThread*   thread_    = nullptr;
    class UdpReceiver* receiver_ = nullptr;

    PpiWidget*      ppi_       = nullptr;
    TrackTableModel* model_    = nullptr;
    TargetTableView* table_    = nullptr;
    StatusStrip*    strip_     = nullptr;
    ThreatDetail*   detail_    = nullptr;
    QFrame*         banner_    = nullptr;
    QLabel*         bannerText_ = nullptr;
    QLabel*         clock_     = nullptr;
    QLabel*         source_    = nullptr;
    QLabel*         count_     = nullptr;
    QComboBox*      range_     = nullptr;
    QTimer*         tick_      = nullptr;

    Scene   scene_;
    quint16 port_ = 6281;
    int     tickCount_ = 0;
};

}  // namespace radar::display
