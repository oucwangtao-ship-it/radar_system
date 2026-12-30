#pragma once
// ---------------------------------------------------------------------------
// iEye 综合工作台：一个窗口融合显示态势、任务配置与打击指挥。
// 内部封装雷达仿真内核、命令应答与回环态势分发；界面不出现任何端口、报文 ID、
// 重发次数、日志路径或连接按钮，用户只看到业务操作与实时态势。
// ---------------------------------------------------------------------------
#include "display/model/scene.h"
#include "live_strike_backend.h"
#include "radar_sim.h"

#include <QMainWindow>
#include <QUdpSocket>
#include <QVector>

class QTabWidget;

#include <cstdint>

class QCloseEvent;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QThread;
class QTimer;
class QWidget;

namespace radar::cfg {
class LiveLink;
struct LiveEvent;
}  // namespace radar::cfg

namespace radar::display {
class PpiWidget;
class StatusStrip;
class TrackTableModel;
class TargetTableView;
class UdpReceiver;
}  // namespace radar::display

namespace radar::ui {
class StrikeWidget;
}  // namespace radar::ui

class WorkbenchWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit WorkbenchWindow(QWidget* parent = nullptr);
    ~WorkbenchWindow() override;

protected:
    void closeEvent(QCloseEvent* event) override;

private slots:
    void onStatusTick();
    void onTrackTick();
    void onUiTick();
    void onListTick();
    void onCmdReadyRead();
    void onTaskButton();
    void onApplyTrack();
    void onApplyIp();
    void onLiveEvent(const radar::cfg::LiveEvent& ev);
    void onTrackSelected(uint16_t trackId);

private:
    void buildUi();
    QWidget* buildTopBar();
    QWidget* buildSituationPane();
    QWidget* buildControlPane();
    void startEngine();
    void stopEngine();

    template <typename T>
    void broadcast(uint16_t msgId, const T& payload);
    void sendTask(int task);
    void setFeedback(const QString& text, bool error = false);
    void updateBanner(const radar::display::Scene& scene);
    void refreshStateText();

    // 内部仿真与通信（全部对用户不可见）
    radar::sim::RadarSim sim_;
    QUdpSocket           cmdSock_;
    QUdpSocket           reportSock_;
    QThread*             receiverThread_ = nullptr;
    radar::display::UdpReceiver* receiver_ = nullptr;
    radar::cfg::LiveLink*        link_ = nullptr;
    radar::sim::LiveStrikeBackend* strikeBackend_ = nullptr;
    quint32              txCounter_ = 0;
    uint8_t              txSeq_     = 0;

    QTimer* statusTimer_ = nullptr;
    QTimer* trackTimer_  = nullptr;
    QTimer* uiTimer_     = nullptr;
    QTimer* listTimer_   = nullptr;

    // 态势区
    radar::display::PpiWidget*       ppi_   = nullptr;
    radar::display::StatusStrip*     strip_ = nullptr;
    radar::display::TrackTableModel* model_ = nullptr;
    radar::display::TargetTableView* table_ = nullptr;
    QLabel* banner_  = nullptr;
    QLabel* count_   = nullptr;
    radar::display::Scene scene_;

    // 顶栏与业务面板
    QLabel* stateDot_  = nullptr;
    QLabel* stateText_ = nullptr;
    QLabel* clock_     = nullptr;
    QLabel* feedback_  = nullptr;
    QVector<QPushButton*> cmdButtons_;

    QLineEdit* batchEdit_     = nullptr;
    QLineEdit* distanceEdit_  = nullptr;
    QLineEdit* azimuthEdit_   = nullptr;
    QLineEdit* elevationEdit_ = nullptr;
    QLineEdit* courseEdit_    = nullptr;
    QLineEdit* speedEdit_     = nullptr;

    QComboBox* ipModeCombo_ = nullptr;
    QComboBox* dspCombo_    = nullptr;
    QLineEdit* ipEdit_      = nullptr;
    QLineEdit* maskEdit_    = nullptr;
    QLineEdit* gatewayEdit_ = nullptr;
    QLineEdit* ipPortEdit_  = nullptr;

    QTabWidget* tabs_ = nullptr;
    radar::ui::StrikeWidget* strikeWidget_ = nullptr;
    bool lastCommandWasIp_ = false;
};
