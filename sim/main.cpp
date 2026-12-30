// ---------------------------------------------------------------------------
// radar_sim —— 雷达仿真器
//   1. 绑定 UDP 端口（默认 127.0.0.1:0x1888 = 6280）
//   2. 收到任何包先交给 libproto 解码，非法包拦截计数并双写日志
//   3. 合法命令交 RadarSim 状态机执行，按 (device_id, msg_id, seq) 3 秒去重，
//      原路返回 0xF000 应答；配置/查询类追加 0x2092 / 0x2012 反馈
//   4. 主动上报：0x3002 状态报文默认 50 Hz（支持 10 Hz），
//      0x3001 航迹报文 10 Hz × ≥10 批目标、静默区过滤，发往 -d/-o 目的
// ---------------------------------------------------------------------------
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDebug>
#include <QHostAddress>
#include <QTimer>
#include <QUdpSocket>

#include <cstdint>
#include <cstdio>

#include "log.h"
#include "protocol/codec.h"
#include "protocol/messages.h"
#include "radar_sim.h"

#ifdef _WIN32
#include <windows.h>
#endif

namespace {

// 协议文档：雷达侧监听端口 0x1888（指挥中心发给雷达的入口）
constexpr quint16 kDefaultPort = 0x1888;
// 主动上报目的端口（文档未规定，本项目自定并登记；命令行 -o 可覆盖）
constexpr quint16 kDefaultDestPort = 0x1889;
constexpr int     kDefaultStatusHz = 50;
constexpr int     kDefaultTargets  = 12;
constexpr int     kTrackStepMs     = 100;  // 目标态势更新 10 Hz

}  // namespace

int main(int argc, char* argv[]) {
    // 关掉 stderr 缓冲：日志重定向到文件时也能逐行实时可见。
    // 不关的话，联调时会误以为"没收到包"，其实只是还没刷盘。
    std::setvbuf(stderr, nullptr, _IONBF, 0);

#ifdef _WIN32
    // 不设成 UTF-8 的话，中文日志在 Windows 控制台会变乱码
    SetConsoleOutputCP(CP_UTF8);
#endif

    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName("radar_sim");

    // 日志：stderr + radar_sim.log（当前目录），逐行 flush
    radar::log::init();

    QCommandLineParser parser;
    parser.setApplicationDescription("iEye 雷达仿真器");
    parser.addHelpOption();
    const QCommandLineOption portOpt({"p", "port"},
                                     "监听端口，默认 0x1888（6280）",
                                     "port",
                                     QString::number(kDefaultPort));
    const QCommandLineOption addrOpt({"a", "addr"},
                                     "监听地址，默认 127.0.0.1",
                                     "addr",
                                     QStringLiteral("127.0.0.1"));
    const QCommandLineOption destAddrOpt({"d", "dest-addr"},
                                         "主动上报目的地址，默认 127.0.0.1",
                                         "dest-addr",
                                         QStringLiteral("127.0.0.1"));
    const QCommandLineOption destPortOpt({"o", "dest-port"},
                                         "主动上报目的端口，默认 0x1889（6281）",
                                         "dest-port",
                                         QString::number(kDefaultDestPort));
    // Issue #20：显示端与真态势打击端同时在线时，把同一份 0x3001/0x3002 再发一路
    const QCommandLineOption destPort2Opt({"o2", "dest-port2"},
                                          "第二上报目的端口（可选，默认关闭）",
                                          "dest-port2",
                                          QString());
    const QCommandLineOption statusHzOpt({"r", "status-hz"},
                                         "0x3002 状态报文频率，50 或 10 Hz，默认 50",
                                         "hz",
                                         QString::number(kDefaultStatusHz));
    const QCommandLineOption targetsOpt({"n", "targets"},
                                        "目标批数（≥10），默认 12",
                                        "targets",
                                        QString::number(kDefaultTargets));
    parser.addOption(portOpt);
    parser.addOption(addrOpt);
    parser.addOption(destAddrOpt);
    parser.addOption(destPortOpt);
    parser.addOption(destPort2Opt);
    parser.addOption(statusHzOpt);
    parser.addOption(targetsOpt);
    parser.process(app);

    bool portOk = false;
    // toUShort 的第二个参数 0 表示自动识别 0x 前缀，所以可以写 0x1888
    const quint16 port = parser.value(portOpt).toUShort(&portOk, 0);
    if (!portOk) {
        qCritical().noquote() << "端口参数不合法：" << parser.value(portOpt);
        radar::log::shutdown();
        return 2;
    }
    bool destPortOk = false;
    const quint16 destPort = parser.value(destPortOpt).toUShort(&destPortOk, 0);
    bool destPort2Ok = true;
    quint16 destPort2 = 0;
    if (parser.isSet(destPort2Opt)) {
        destPort2 = parser.value(destPort2Opt).toUShort(&destPort2Ok, 0);
    }
    bool hzOk = false;
    const int statusHz = parser.value(statusHzOpt).toInt(&hzOk);
    bool targetsOk = false;
    const int targets = parser.value(targetsOpt).toInt(&targetsOk);
    if (!destPortOk || !destPort2Ok || !hzOk || (statusHz != 50 && statusHz != 10) ||
        !targetsOk || targets < 1 || targets > 64) {
        qCritical().noquote() << "参数不合法：-o/--dest-port2 需为端口，-r 只能是 50 或 10，-n 范围 1~64";
        radar::log::shutdown();
        return 2;
    }
    const QHostAddress addr(parser.value(addrOpt));
    const QHostAddress destAddr(parser.value(destAddrOpt));
    QList<quint16> destPorts{destPort};
    if (destPort2 != 0 && destPort2 != destPort) destPorts << destPort2;

    QUdpSocket sock;
    if (!sock.bind(addr, port)) {
        qCritical().noquote() << "绑定失败：" << sock.errorString()
                              << "（端口被别人占用？先查 netstat -ano | findstr 6280）";
        radar::log::shutdown();
        return 1;
    }
    QStringList destPortText;
    for (quint16 p : destPorts) destPortText << QString::number(p);
    qInfo().noquote() << QString("radar_sim 启动｜监听 %1:%2（0x%3）｜上报至 %4:%5｜状态 %6Hz｜目标 %7 批")
                             .arg(addr.toString())
                             .arg(sock.localPort())
                             .arg(QString::number(sock.localPort(), 16).toUpper())
                             .arg(destAddr.toString())
                             .arg(destPortText.join("/"))
                             .arg(statusHz)
                             .arg(targets);

    quint64 goodCount = 0;
    quint64 badCount = 0;
    quint64 statusSent = 0;
    quint64 trackSent = 0;

    radar::sim::RadarSim sim(3000, targets);
    quint32 txCounter = 0;
    uint8_t txSeq = 0;

    // 所有字节编码都走 libs/protocol::encodeMsg，main.cpp 不碰报文级 memcpy
    auto sendMsg = [&](uint16_t msgId, const auto& payload,
                       const QHostAddress& to, const QList<quint16>& toPorts) {
        uint8_t buf[256];
        const std::size_t n = radar::proto::encodeMsg(
            msgId, payload, txSeq, ++txCounter, buf, sizeof(buf));
        if (n > 0) {
            txSeq = static_cast<uint8_t>(txSeq + 1);
            for (quint16 toPort : toPorts) {
                sock.writeDatagram(reinterpret_cast<const char*>(buf),
                                   static_cast<qint64>(n), to, toPort);
            }
        }
        return n;
    };

    auto emitFeedback = [&](uint16_t id, const QHostAddress& peer, quint16 peerPort) {
        if (id == radar::proto::MSG_SILENCE_FB) {
            radar::proto::SilenceZonePayload p{};
            p.start_001deg = sim.silenceStart();
            p.end_001deg   = sim.silenceEnd();
            sendMsg(id, p, peer, QList<quint16>{peerPort});
        } else if (id == radar::proto::MSG_POS_FB) {
            radar::proto::PositionPayload p{};
            p.lon = sim.radarLon();
            p.lat = sim.radarLat();
            p.alt = sim.radarAlt();
            sendMsg(id, p, peer, QList<quint16>{peerPort});
        }
    };

    QObject::connect(&sock, &QUdpSocket::readyRead, [&] {
        while (sock.hasPendingDatagrams()) {
            QByteArray buf;
            buf.resize(static_cast<int>(sock.pendingDatagramSize()));
            QHostAddress peer;
            quint16 peerPort = 0;
            const qint64 n = sock.readDatagram(buf.data(), buf.size(), &peer, &peerPort);
            if (n <= 0) {
                continue;
            }

            radar::proto::PacketView v{};
            if (!radar::proto::decode(reinterpret_cast<const uint8_t*>(buf.constData()),
                                      static_cast<size_t>(n), v)) {
                ++badCount;
                qWarning().noquote() << QString("非法包 %1 字节，来自 %2:%3（累计非法 %4）")
                                            .arg(n)
                                            .arg(peer.toString())
                                            .arg(peerPort)
                                            .arg(badCount);
                continue;
            }

            ++goodCount;
            const radar::sim::CommandOutcome outcome = sim.onMessage(
                v.head.device_id, v.head.seq, v.head.msg_id, v.payload, v.payload_len);

            if (!outcome.isCommand) {
                qInfo().noquote() << QString("[#%1] %2 seq=%3 载荷=%4B（非命令，暂不处理）")
                                         .arg(goodCount)
                                         .arg(radar::proto::msgName(v.head.msg_id))
                                         .arg(static_cast<int>(v.head.seq))
                                         .arg(static_cast<qulonglong>(v.payload_len));
                continue;
            }

            // 应答：0xF000，result 由状态机给出，seq 沿用命令的 seq 以便对端配对
            radar::proto::AckPayload ack{};
            ack.cmd_msg_id = v.head.msg_id;
            ack.result     = outcome.result;

            std::size_t ackLen = 0;
            {
                uint8_t ackBuf[64];
                ackLen = radar::proto::encodeMsg(
                    radar::proto::MSG_ACK, ack, v.head.seq, ++txCounter,
                    ackBuf, sizeof(ackBuf));
                if (ackLen > 0) {
                    sock.writeDatagram(reinterpret_cast<const char*>(ackBuf),
                                       static_cast<qint64>(ackLen), peer, peerPort);
                }
            }

            if (outcome.feedbackMsgId != 0 && outcome.result == 1) {
                emitFeedback(outcome.feedbackMsgId, peer, peerPort);
            }

            qInfo().noquote() << QString("[#%1] %2 seq=%3 → 结果=%4 状态=%5 %6%7")
                                     .arg(goodCount)
                                     .arg(radar::proto::msgName(v.head.msg_id))
                                     .arg(static_cast<int>(v.head.seq))
                                     .arg(static_cast<int>(outcome.result))
                                     .arg(QString::fromUtf8(sim.stateName()))
                                     .arg(outcome.duplicate ? QStringLiteral("（重复包，未重复执行） ")
                                                            : QString())
                                     .arg(QString::fromUtf8(outcome.note));
        }
    });

    // 0x3002 状态报文：默认 50 Hz，-r 10 可配
    QTimer statusTimer;
    statusTimer.setTimerType(Qt::PreciseTimer);
    statusTimer.setInterval(1000 / statusHz);
    QObject::connect(&statusTimer, &QTimer::timeout, [&] {
        radar::proto::StatusPayload st{};
        sim.fillStatus(st);
        if (sendMsg(radar::proto::MSG_STATUS, st, destAddr, destPorts) > 0) {
            ++statusSent;
        }
    });
    statusTimer.start();

    // 0x3001 航迹报文：目标模型 10 Hz 更新，有目标即发一包（一包一条 TrackPayload）
    QTimer trackTimer;
    trackTimer.setTimerType(Qt::PreciseTimer);
    trackTimer.setInterval(kTrackStepMs);
    QObject::connect(&trackTimer, &QTimer::timeout, [&] {
        sim.step(kTrackStepMs);
        for (const auto& tr : sim.tracks()) {
            if (sendMsg(radar::proto::MSG_TRACK, tr, destAddr, destPorts) > 0) {
                ++trackSent;
            }
        }
    });
    trackTimer.start();

    // 每 10 秒一行汇总，避免 50 Hz 上报把日志刷爆
    QTimer statTimer;
    statTimer.setInterval(10000);
    QObject::connect(&statTimer, &QTimer::timeout, [&] {
        qInfo().noquote() << QString("上报统计｜0x3002=%1 0x3001=%2 状态=%3 目标=%4")
                                 .arg(statusSent)
                                 .arg(trackSent)
                                 .arg(QString::fromUtf8(sim.stateName()))
                                 .arg(sim.targetCount());
    });
    statTimer.start();

    const int exitCode = app.exec();
    // DEF-003：退出前显式释放日志文件句柄，保证最后一条日志落盘
    radar::log::shutdown();
    return exitCode;
}
