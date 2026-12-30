#pragma once
// ---------------------------------------------------------------------------
// 配置端真 UDP 链路（可选启用）
// 默认离线模式（VirtualSession / demo.cmake / cfg_* 单测）完全不受影响；
// 只有显式传入 --remote 时才创建套接字，按协议 1 s × 3 次同 seq 重发并等 0xF000。
// 字节编解码只调 libs/protocol，这里不写报文级 memcpy。
// ---------------------------------------------------------------------------
#include <QByteArray>
#include <QElapsedTimer>
#include <QHostAddress>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QUdpSocket>
#include <cstdint>
#include <functional>

#include "protocol/codec.h"

namespace radar::cfg {

struct LiveEvent {
    enum class Kind {
        connected, disconnected, sent, retry, success, rejected, timeout, error, received
    };
    Kind    kind = Kind::error;
    uint8_t seq = 0;
    int     retries = 0;      // 已重发次数，不含首发
    int     elapsedMs = 0;    // 自首发起的毫秒数
    QString detail;

    // 窗口和命令行使用相同的日志等级。
    int logCode() const {
        if (kind == Kind::retry) return 2;
        return kind == Kind::error || kind == Kind::rejected || kind == Kind::timeout ? 3 : 0;
    }
};

class LiveLink : public QObject {
public:
    explicit LiveLink(QObject* parent = nullptr);

    // 单测可调快重试间隔；默认严格按协议 1000 ms × 3 次
    void setRetryParams(int intervalMs, int maxRetries);
    int intervalMs() const { return intervalMs_; }
    int maxRetries() const { return maxRetries_; }

    static bool parseEndpoint(const QString& text, QHostAddress& address, quint16& port);
    bool bindTarget(const QString& endpoint);
    QString targetHost() const { return targetHost_.toString(); }
    quint16 targetPort() const { return targetPort_; }
    bool bind(quint16 localPort = 0);
    bool setTarget(const QString& host, quint16 port);
    bool active() const { return active_; }
    // 套接字绑定就绪（连接态），与 active_（命令在途等待 0xF000）区分
    bool isBound() const { return bound_; }
    void close();
    QString targetText() const;
    uint8_t currentSeq() const { return seq_; }

    bool sendCommand(uint16_t msgId, const QByteArray& payload, int seq = -1);
    bool sendSimpleCommand(uint16_t msgId, uint8_t taskType = 1, int seq = -1);
    // 0x1005 跟踪命令：41 B TrackCmdPayload（整包 75 B），0 表示忽略该参数
    bool sendTrackCommand(uint8_t taskType, uint32_t batchNo,
                          float distance, float azimuth, float elevation,
                          float course, float speed, int seq = -1);
    bool sendIpConfig(uint8_t mode, uint8_t dspId, const QString& ip,
                      const QString& mask, const QString& gateway, quint16 port,
                      int seq = -1);
    void stop();

    using Callback = std::function<void(const LiveEvent&)>;
    void setCallback(Callback cb) { cb_ = std::move(cb); }

private:
    void onReadyRead();
    void onTimeout();
    void emitEvent(LiveEvent::Kind kind, const QString& detail = {});
    bool transmit();
    bool openSocket(quint16 localPort, const QHostAddress& address, quint16 port);

    QUdpSocket socket_;
    QHostAddress targetHost_;
    quint16 targetPort_ = 0;
    QTimer timer_;
    int intervalMs_ = 1000;
    int maxRetries_ = 3;
    int retries_ = 0;
    QElapsedTimer elapsed_;
    uint8_t seq_ = 0;
    uint32_t counter_ = 1;
    uint16_t pendingMsgId_ = 0;
    QByteArray pendingFrame_;
    bool bound_ = false;
    bool active_ = false;
    Callback cb_;
};

}  // namespace radar::cfg
