#include "live_link.h"

#include <QDateTime>
#include <cstring>

#include "protocol/messages.h"

namespace radar::cfg {

LiveLink::LiveLink(QObject* parent) : QObject(parent) {
    timer_.setSingleShot(true);
    QObject::connect(&socket_, &QIODevice::readyRead, this, [this] { onReadyRead(); });
    QObject::connect(&timer_, &QTimer::timeout, this, [this] { onTimeout(); });
}

void LiveLink::setRetryParams(int intervalMs, int maxRetries) {
    intervalMs_ = std::max(20, intervalMs);
    maxRetries_ = std::max(0, maxRetries);
}

bool LiveLink::bind(quint16 localPort) {
    stop();
    if (!socket_.bind(QHostAddress::AnyIPv4, localPort)) {
        bound_ = false;
        emitEvent(LiveEvent::Kind::error, "UDP 绑定失败：" + socket_.errorString());
        return false;
    }
    bound_ = true;
    emitEvent(LiveEvent::Kind::connected,
              QString("真链路就绪，本地端口 %1").arg(socket_.localPort()));
    return true;
}

bool LiveLink::setTarget(const QString& host, quint16 port) {
    QHostAddress addr;
    if (!addr.setAddress(host) || port == 0) return false;
    targetHost_ = addr;
    targetPort_ = port;
    return true;
}

QString LiveLink::targetText() const {
    return QString("%1:%2").arg(targetHost_.toString()).arg(targetPort_);
}

void LiveLink::emitEvent(LiveEvent::Kind kind, const QString& detail) {
    if (!cb_) return;
    cb_(LiveEvent{kind, seq_, retries_, elapsedMs_, detail});
}

void LiveLink::transmit() {
    const qint64 sent = socket_.writeDatagram(pendingFrame_, targetHost_, targetPort_);
    if (sent != pendingFrame_.size()) {
        stop();
        emitEvent(LiveEvent::Kind::error,
                  "UDP 发送失败：" + socket_.errorString());
        return;
    }
    timer_.start(intervalMs_);
}

bool LiveLink::sendCommand(uint16_t msgId, const QByteArray& payload, int seq) {
    if (targetPort_ == 0 || !bound_) return false;
    if (seq >= 0) seq_ = static_cast<uint8_t>(seq);
    else          seq_ = static_cast<uint8_t>(seq_ + 1);

    QByteArray frame(proto::kMaxPacket, '\0');
    const std::size_t n = proto::encode(msgId, payload.constData(),
                                        static_cast<std::size_t>(payload.size()),
                                        seq_, counter_++,
                                        reinterpret_cast<uint8_t*>(frame.data()),
                                        static_cast<std::size_t>(frame.size()));
    if (n == 0) return false;
    frame.resize(static_cast<int>(n));

    pendingMsgId_ = msgId;
    pendingFrame_ = frame;
    retries_      = 0;
    elapsedMs_    = 0;
    active_       = true;
    emitEvent(LiveEvent::Kind::sent,
              QString("下发 0x%1（%2 B）到 %3，seq=%4")
                  .arg(msgId, 4, 16, QLatin1Char('0')).arg(n)
                  .arg(targetText()).arg(seq_));
    transmit();
    return true;
}

bool LiveLink::sendSimpleCommand(uint16_t msgId, uint8_t taskType, int seq) {
    proto::CommandPayload p{};
    p.task_type = taskType;
    return sendCommand(msgId, QByteArray(reinterpret_cast<const char*>(&p), sizeof(p)), seq);
}

bool LiveLink::sendTrackCommand(uint8_t taskType, uint32_t batchNo,
                                float distance, float azimuth, float elevation,
                                float course, float speed, int seq) {
    // Issue #18：sim 对 0x1005 严格校验 41 B TrackCmdPayload，不能复用 17 B CommandPayload
    proto::TrackCmdPayload p{};
    p.task_type = taskType;
    p.batch_no  = batchNo;
    p.distance  = distance;
    p.azimuth   = azimuth;
    p.elevation = elevation;
    p.course    = course;
    p.speed     = speed;
    return sendCommand(proto::MSG_CMD_TRACK,
                       QByteArray(reinterpret_cast<const char*>(&p), sizeof(p)), seq);
}

bool LiveLink::sendIpConfig(uint8_t mode, uint8_t dspId, const QString& ip,
                            const QString& mask, const QString& gateway, quint16 port,
                            int seq) {
    const QHostAddress a(ip), m(mask), g(gateway);
    if (a.protocol() != QAbstractSocket::IPv4Protocol ||
        m.protocol() != QAbstractSocket::IPv4Protocol ||
        g.protocol() != QAbstractSocket::IPv4Protocol || port == 0) {
        return false;
    }
    proto::IpConfigPayload p{};
    p.mode            = mode;
    p.dsp_id          = dspId;
    p.dsp_now.ip      = a.toIPv4Address();
    p.dsp_now.mask    = m.toIPv4Address();
    p.dsp_now.gateway = g.toIPv4Address();
    p.dsp_now.port    = port;
    return sendCommand(proto::MSG_IP_CFG,
                       QByteArray(reinterpret_cast<const char*>(&p), sizeof(p)), seq);
}

void LiveLink::onReadyRead() {
    while (socket_.hasPendingDatagrams()) {
        QByteArray datagram;
        datagram.resize(static_cast<int>(socket_.pendingDatagramSize()));
        QHostAddress sender;
        quint16 senderPort = 0;
        socket_.readDatagram(datagram.data(), datagram.size(), &sender, &senderPort);
        if (!active_) continue;

        proto::PacketView view;
        if (!proto::decode(reinterpret_cast<const uint8_t*>(datagram.constData()),
                           static_cast<std::size_t>(datagram.size()), view) ||
            view.head.msg_id != proto::MSG_ACK || view.head.seq != seq_) {
            continue;
        }
        proto::AckPayload ack{};
        if (!proto::asPayload(view, ack) || ack.cmd_msg_id != pendingMsgId_) continue;

        const bool ok = ack.result > 0;
        timer_.stop();
        active_ = false;
        emitEvent(ok ? LiveEvent::Kind::success : LiveEvent::Kind::rejected,
                  QString("收到应答 0xF000：结果=%1，重试 %2 次，耗时 %3 ms")
                      .arg(ack.result).arg(retries_).arg(elapsedMs_));
    }
}

void LiveLink::onTimeout() {
    if (!active_) return;
    elapsedMs_ += intervalMs_;
    // 时间轴与 VirtualSession 一致：1 s 重发 #1，2 s #2，3 s #3，4 s 超时（retries=3）
    if (retries_ >= maxRetries_) {
        active_ = false;
        emitEvent(LiveEvent::Kind::timeout,
                  QString("通信超时/失败：重发 %1 次，耗时 %2 ms")
                      .arg(retries_).arg(elapsedMs_));
        return;
    }
    ++retries_;
    emitEvent(LiveEvent::Kind::retry,
              QString("超时重发 #%1（同 seq=%2），累计 %3 ms")
                  .arg(retries_).arg(seq_).arg(elapsedMs_));
    transmit();
}

void LiveLink::stop() {
    timer_.stop();
    active_ = false;
}

void LiveLink::close() {
    stop();
    socket_.close();
    bound_ = false;
}

}  // namespace radar::cfg
