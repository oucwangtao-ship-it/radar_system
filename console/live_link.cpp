#include "live_link.h"

#include <algorithm>
#include <limits>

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
    return openSocket(localPort, targetHost_, targetPort_);
}

bool LiveLink::parseEndpoint(const QString& text, QHostAddress& address, quint16& port) {
    const auto colon = text.indexOf(':');
    if (colon <= 0) return false;
    const auto host = text.left(colon);
    const auto digits = text.mid(colon + 1);
    const QHostAddress candidate(host);
    bool ok = false;
    const auto number = digits.toUShort(&ok);
    if (!ok || !number || digits.trimmed() != digits || digits.startsWith('+') ||
        candidate.protocol() != QAbstractSocket::IPv4Protocol || candidate.toString() != host ||
        (candidate.toIPv4Address() >> 24) == 0 || (candidate.toIPv4Address() >> 24) >= 224)
        return false;
    address = candidate;
    port = number;
    return true;
}

bool LiveLink::bindTarget(const QString& endpoint) {
    QHostAddress address;
    quint16 port = 0;
    return parseEndpoint(endpoint, address, port) && openSocket(0, address, port);
}

bool LiveLink::openSocket(quint16 localPort, const QHostAddress& address, quint16 port) {
    if (bound_ || active_) return false;
    if (!socket_.bind(QHostAddress::AnyIPv4, localPort)) {
        bound_ = false;
        emitEvent(LiveEvent::Kind::error, "UDP 绑定失败：" + socket_.errorString());
        return false;
    }
    // 绑定失败时保留上一次有效目标。
    targetHost_ = address;
    targetPort_ = port;
    retries_ = 0;
    elapsed_.invalidate();
    bound_ = true;
    emitEvent(LiveEvent::Kind::connected,
              QString("真链路就绪，本地端口 %1").arg(socket_.localPort()));
    return true;
}

bool LiveLink::setTarget(const QString& host, quint16 port) {
    QHostAddress addr;
    if (active_ || !parseEndpoint(host + ":" + QString::number(port), addr, port)) return false;
    targetHost_ = addr;
    targetPort_ = port;
    return true;
}

QString LiveLink::targetText() const {
    return QString("%1:%2").arg(targetHost_.toString()).arg(targetPort_);
}

void LiveLink::emitEvent(LiveEvent::Kind kind, const QString& detail) {
    if (!cb_) return;
    const auto ms = elapsed_.isValid() ? elapsed_.elapsed() : 0;
    cb_(LiveEvent{kind, seq_, retries_, static_cast<int>(std::min<qint64>(ms, std::numeric_limits<int>::max())), detail});
}

bool LiveLink::transmit() {
    const qint64 sent = socket_.writeDatagram(pendingFrame_, targetHost_, targetPort_);
    if (sent != pendingFrame_.size()) {
        stop();
        emitEvent(LiveEvent::Kind::error,
                  "UDP 发送失败：" + socket_.errorString());
        return false;
    }
    timer_.start(intervalMs_);
    return true;
}

bool LiveLink::sendCommand(uint16_t msgId, const QByteArray& payload, int seq) {
    if (active_ || targetPort_ == 0 || !bound_ || seq < -1 || seq > 255) return false;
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
    elapsed_.start();
    active_ = true;
    if (!transmit()) return false;
    emitEvent(LiveEvent::Kind::sent,
              QString("下发 0x%1（%2 B）到 %3，seq=%4")
                  .arg(msgId, 4, 16, QLatin1Char('0')).arg(n)
                  .arg(targetText()).arg(seq_));
    return true;
}

bool LiveLink::sendSimpleCommand(uint16_t msgId, uint8_t taskType, int seq) {
    proto::CommandPayload p{};
    p.task_type = msgId == proto::MSG_CMD_STANDBY ? 0 : taskType;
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
    while (bound_ && socket_.hasPendingDatagrams()) {
        const auto size = socket_.pendingDatagramSize();
        if (size < 0) break;
        QByteArray datagram(static_cast<int>(size), '\0');
        QHostAddress sender;
        quint16 senderPort = 0;
        const auto n = socket_.readDatagram(datagram.data(), datagram.size(), &sender, &senderPort);
        if (n < 0) break;
        if (n != size || !active_ || sender != targetHost_ || senderPort != targetPort_) continue;

        proto::PacketView view;
        if (!proto::decode(reinterpret_cast<const uint8_t*>(datagram.constData()),
                           static_cast<std::size_t>(datagram.size()), view) ||
            view.head.msg_id != proto::MSG_ACK || view.head.seq != seq_) {
            continue;
        }
        proto::AckPayload ack{};
        if (!proto::asPayload(view, ack) || ack.cmd_msg_id != pendingMsgId_) continue;

        // 0 只表示收到，不能据此断言执行成功。
        using K = LiveEvent::Kind;
        const auto kind = ack.result == 0 ? K::received : ack.result > 0 ? K::success : K::rejected;
        stop();
        emitEvent(kind, QString("收到应答 0xF000：结果=%1%2，重试 %3 次，耗时 %4 ms")
                      .arg(ack.result).arg(ack.result == 0 ? "（仅收到，未确认执行）" : "")
                      .arg(retries_).arg(elapsed_.elapsed()));
    }
}

void LiveLink::onTimeout() {
    if (!active_) return;
    // 时间轴与 VirtualSession 一致：1 s 重发 #1，2 s #2，3 s #3，4 s 超时（retries=3）
    if (retries_ >= maxRetries_) {
        active_ = false;
        emitEvent(LiveEvent::Kind::timeout,
                  QString("通信超时/失败：重发 %1 次，耗时 %2 ms")
                      .arg(retries_).arg(elapsed_.elapsed()));
        return;
    }
    ++retries_;
    if (!transmit()) return;
    emitEvent(LiveEvent::Kind::retry,
              QString("超时重发 #%1（同 seq=%2），累计 %3 ms")
                  .arg(retries_).arg(seq_).arg(elapsed_.elapsed()));
}

void LiveLink::stop() {
    timer_.stop();
    active_ = false;
}

void LiveLink::close() {
    if (!bound_) return;
    stop();
    bound_ = false;
    socket_.close();
    elapsed_.invalidate();
    retries_ = 0;
    emitEvent(LiveEvent::Kind::disconnected, "UDP 已断开");
}

}  // namespace radar::cfg
