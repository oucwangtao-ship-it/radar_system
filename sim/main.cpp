// ---------------------------------------------------------------------------
// radar_sim —— 雷达仿真器
// 当前完成到第 2 步：起得来、收得到、看得懂、能应答命令。
//   1. 绑定 UDP 端口（默认 127.0.0.1:0x1888 = 6280）
//   2. 收到任何包先交给 libproto 解码，非法包拦截计数并双写日志
//   3. 合法命令交 RadarSim 状态机执行，按 (device_id, msg_id, seq) 3 秒去重，
//      原路返回 0xF000 应答
// 后续：0x3002 状态报文（50 Hz / 10 Hz 可配）、0x3001 航迹报文与威胁排序。
// ---------------------------------------------------------------------------
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDebug>
#include <QHostAddress>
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

// 协议文档：雷达侧端口 0x1888（指挥中心发给雷达的入口）
constexpr quint16 kDefaultPort = 0x1888;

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
    parser.addOption(portOpt);
    parser.addOption(addrOpt);
    parser.process(app);

    bool portOk = false;
    // toUShort 的第二个参数 0 表示自动识别 0x 前缀，所以可以写 0x1888
    const quint16 port = parser.value(portOpt).toUShort(&portOk, 0);
    if (!portOk) {
        qCritical().noquote() << "端口参数不合法：" << parser.value(portOpt);
        radar::log::shutdown();
        return 2;
    }
    const QHostAddress addr(parser.value(addrOpt));

    QUdpSocket sock;
    if (!sock.bind(addr, port)) {
        qCritical().noquote() << "绑定失败：" << sock.errorString()
                              << "（端口被别人占用？先查 netstat -ano | findstr 6280）";
        radar::log::shutdown();
        return 1;
    }
    qInfo().noquote() << QString("radar_sim 启动｜监听 %1:%2（0x%3）")
                             .arg(addr.toString())
                             .arg(sock.localPort())
                             .arg(QString::number(sock.localPort(), 16).toUpper());

    quint64 goodCount = 0;
    quint64 badCount = 0;

    radar::sim::RadarSim sim;
    quint32 txCounter = 0;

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

            uint8_t ackBuf[64];
            const std::size_t ackLen = radar::proto::encodeMsg(
                radar::proto::MSG_ACK, ack, v.head.seq, ++txCounter, ackBuf, sizeof(ackBuf));
            if (ackLen > 0) {
                // 回给谁：直接回发送方地址与端口，单机回环和跨机都能用
                sock.writeDatagram(reinterpret_cast<const char*>(ackBuf),
                                   static_cast<qint64>(ackLen), peer, peerPort);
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

    const int exitCode = app.exec();
    // DEF-003：退出前显式释放日志文件句柄，保证最后一条日志落盘
    radar::log::shutdown();
    return exitCode;
}
