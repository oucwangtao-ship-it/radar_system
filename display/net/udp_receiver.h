#pragma once
// ---------------------------------------------------------------------------
// 收包线程对象：在工作线程里持有 QUdpSocket，解码后写入线程安全的航迹表。
// UI 线程只通过 snapshot() 取一次性快照，绘制期间不持锁 —— 满足 TC-NFR-005
// "收包线程与 UI 解耦"。
// ---------------------------------------------------------------------------
#include "model/scene.h"
#include "model/track_store.h"
#include "model/link_monitor.h"

#include <QHostAddress>
#include <QMutex>
#include <QObject>
#include <QUdpSocket>

namespace radar::display {

class UdpReceiver : public QObject {
    Q_OBJECT

public:
    explicit UdpReceiver(QObject* parent = nullptr);
    ~UdpReceiver() override;

    // 必须在目标线程内调用（由 QThread::started 触发）
    bool start(quint16 port, const QHostAddress& addr, QString* error);

    // 线程安全快照：一次性拷出当前航迹、状态与链路统计
    Scene snapshot(qint64 nowMs) const;

signals:
    void startupFailed(const QString& message);

private slots:
    void onReadyRead();

private:
    mutable QMutex       mutex_;
    QUdpSocket*          socket_     = nullptr;
    TrackStore           store_;
    LinkMonitor          link_;
    proto::StatusPayload status_{};
    qint64               statusMs_   = -1;
    bool                 statusValid_ = false;
    qint64               lastExpireMs_ = 0;
};

}  // namespace radar::display
