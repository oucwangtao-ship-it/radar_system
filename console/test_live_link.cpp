// 真 UDP 链路单测：用回环假雷达验证命令往返、1s×3 同 seq 重发与 0x2081 下发。
#include "live_link.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QTimer>
#include <QProcess>
#include <QTemporaryDir>
#include <QUdpSocket>
#include <cstdio>
#include <vector>

#include "protocol/codec.h"
#include "protocol/messages.h"

using namespace radar::cfg;
using namespace radar::proto;

namespace {
int g_fail = 0;
void check(bool cond, const char* what) {
    if (!cond) {
        std::printf("FAIL: %s\n", what);
        ++g_fail;
    }
}
struct Harness {
    QUdpSocket radar;
    LiveLink link;
    std::vector<LiveEvent> events;
    QEventLoop loop;
    std::vector<QByteArray> received;
    int ackResult = 1;  // 1 成功 / -1 拒绝 / 999 不回包
    bool ackEnabled = true;
    QUdpSocket other;
    bool wrongSource = false;
    int delayMs = 0;

    Harness() {
        radar.bind(QHostAddress(QHostAddress::LocalHost), quint16(0));
        QObject::connect(&radar, &QIODevice::readyRead, &radar, [this] {
            while (radar.hasPendingDatagrams()) {
                QByteArray d;
                d.resize(static_cast<int>(radar.pendingDatagramSize()));
                QHostAddress from;
                quint16 port = 0;
                radar.readDatagram(d.data(), d.size(), &from, &port);
                received.push_back(d);
                if (ackEnabled && ackResult != 999) {
                    PacketView v;
                    if (!decode(reinterpret_cast<const uint8_t*>(d.constData()),
                                static_cast<std::size_t>(d.size()), v)) continue;
                    AckPayload ack{};
                    ack.cmd_msg_id = v.head.msg_id;
                    ack.result = static_cast<int8_t>(ackResult);
                    QByteArray reply(kMaxPacket, '\0');
                    const std::size_t n = encodeMsg(MSG_ACK, ack, v.head.seq, 1,
                        reinterpret_cast<uint8_t*>(reply.data()), reply.size(),
                        CHECK_SUM, v.head.device_id);
                    reply.resize(static_cast<int>(n));
                    if (wrongSource) {
                        other.writeDatagram(reply, from, port);
                    } else if (delayMs) {
                        QTimer::singleShot(delayMs, &radar, [this, reply, from, port] {
                            radar.writeDatagram(reply, from, port);
                        });
                    } else {
                        radar.writeDatagram(reply, from, port);
                    }
                }
            }
        });
        link.setCallback([this](const LiveEvent& ev) {
            events.push_back(ev);
            using K = LiveEvent::Kind;
            if (ev.kind == K::success || ev.kind == K::received || ev.kind == K::rejected ||
                ev.kind == K::timeout || ev.kind == K::error) loop.quit();
        });
        link.setRetryParams(60, 3);
        check(link.bind(0), "LiveLink bind");
        check(link.isBound() && !link.active(), "bound idle state");
        check(link.setTarget("127.0.0.1", radar.localPort()), "LiveLink setTarget");
    }
    void run(int timeoutMs) {
        QTimer::singleShot(timeoutMs, &loop, &QEventLoop::quit);
        loop.exec();
    }
};
}  // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    // 1) 正常往返：0x1004 51 B -> 0xF000(result=1)，无重发
    {
        Harness h;
        h.ackResult = 1;
        check(h.link.sendSimpleCommand(MSG_CMD_SEARCH, 1, 7), "send 0x1004");
        h.run(1500);
        check(h.received.size() == 1, "one command frame");
        if (!h.received.empty()) {
            PacketView v;
            check(decode(reinterpret_cast<const uint8_t*>(h.received[0].constData()),
                         static_cast<std::size_t>(h.received[0].size()), v), "decode 0x1004");
            check(v.head.msg_id == MSG_CMD_SEARCH && v.head.seq == 7 &&
                  v.payload_len == sizeof(CommandPayload), "0x1004 fields");
        }
        check(!h.events.empty() && h.events.back().kind == LiveEvent::Kind::success,
              "success event");
        check(h.events.back().retries == 0, "no retry on success");
    }

    // 2) 超时重发：无应答时应发 4 帧（首发 + 3 次重发），seq 全一致
    {
        Harness h;
        h.ackEnabled = false;
        check(h.link.sendSimpleCommand(MSG_CMD_SEARCH, 1, 8), "send timeout case");
        h.run(1000);
        check(h.received.size() == 4, "initial + 3 retries");
        for (const auto& f : h.received) {
            PacketView v;
            check(decode(reinterpret_cast<const uint8_t*>(f.constData()),
                         static_cast<std::size_t>(f.size()), v), "decode retry frame");
            check(v.head.msg_id == MSG_CMD_SEARCH && v.head.seq == 8, "same seq on retry");
        }
        check(!h.events.empty() && h.events.back().kind == LiveEvent::Kind::timeout,
              "timeout event");
        check(h.events.back().retries == 3, "3 retries counted");
    }

    // 3) 拒绝应答：result=-1 得到 rejected 事件
    {
        Harness h;
        h.ackResult = -1;
        check(h.link.sendSimpleCommand(MSG_CMD_SEARCH, 1, 9), "send reject case");
        h.run(1000);
        check(!h.events.empty() && h.events.back().kind == LiveEvent::Kind::rejected,
              "rejected event");
    }

    // 4) 0x2081 IP 配置：164 B，批量模式与 IP/端口字段逐项对齐
    {
        Harness h;
        h.ackResult = 1;
        check(h.link.sendIpConfig(0, 0, "192.0.2.10", "255.255.255.0",
                                  "192.0.2.1", 6280, 10), "send 0x2081");
        h.run(1000);
        check(h.received.size() == 1, "one 0x2081 frame");
        if (!h.received.empty()) {
            PacketView v;
            check(decode(reinterpret_cast<const uint8_t*>(h.received[0].constData()),
                         static_cast<std::size_t>(h.received[0].size()), v), "decode 0x2081");
            check(v.head.msg_id == MSG_IP_CFG && v.head.seq == 10 &&
                  v.payload_len == sizeof(IpConfigPayload), "0x2081 length 164 B");
            IpConfigPayload p{};
            check(asPayload(v, p), "asPayload IpConfigPayload");
            check(p.mode == 0 && p.dsp_now.ip == 0xC000020Au &&
                  p.dsp_now.mask == 0xFFFFFF00u && p.dsp_now.gateway == 0xC0000201u &&
                  p.dsp_now.port == 6280, "0x2081 IP fields");
        }
        check(!h.events.empty() && h.events.back().kind == LiveEvent::Kind::success,
              "0x2081 success event");
    }

    // 5) 0x1005 跟踪命令：整包 75 B / 41 B TrackCmdPayload，与 sim 统一口径（Issue #18）
    {
        Harness h;
        h.ackResult = 1;
        check(h.link.sendTrackCommand(1, 1005, 12000.0f, 45.0f, 0.0f, 90.0f, 60.0f, 11),
              "send 0x1005");
        h.run(1000);
        check(h.received.size() == 1, "one 0x1005 frame");
        if (!h.received.empty()) {
            PacketView v;
            check(decode(reinterpret_cast<const uint8_t*>(h.received[0].constData()),
                         static_cast<std::size_t>(h.received[0].size()), v), "decode 0x1005");
            check(v.head.msg_id == MSG_CMD_TRACK && v.head.seq == 11 &&
                  v.payload_len == sizeof(TrackCmdPayload) &&
                  h.received[0].size() == 75, "0x1005 length 75 B");
            TrackCmdPayload p{};
            check(asPayload(v, p), "asPayload TrackCmdPayload");
            check(p.task_type == 1 && p.batch_no == 1005 &&
                  p.distance == 12000.0f && p.azimuth == 45.0f &&
                  p.course == 90.0f && p.speed == 60.0f, "0x1005 fields");
        }
        check(!h.events.empty() && h.events.back().kind == LiveEvent::Kind::success,
              "0x1005 success event");
    }

    // 6) 断开后 isBound 归零（Issue #19）
    {
        Harness h;
        h.link.close();
        check(!h.link.isBound(), "close clears bound state");
    }

    // #34：延迟的仅收到应答不等于执行成功，也不应判拒绝。
    {
        Harness h;
        h.ackResult = 0;
        h.delayMs = 30;
        h.link.setRetryParams(500, 1);
        check(h.link.sendSimpleCommand(MSG_CMD_STANDBY, 1, 12), "standby");
        check(!h.link.sendSimpleCommand(MSG_CMD_SEARCH, 1, 13), "busy rejects next command");
        check(!h.link.setTarget("127.0.0.1", 1) && h.link.currentSeq() == 12, "preserve pending target and seq");
        h.run(1500);
        check(h.events.back().kind == LiveEvent::Kind::received && !h.link.active(), "receipt only");
        check(h.events.back().elapsedMs >= 10 && h.events.back().retries == 0, "measure first RTT");
        check(h.received.size() == 1, "no extra send");
        if (!h.received.empty()) {
            PacketView v;
            CommandPayload payload{};
            const auto& bytes = h.received.front();
            check(decode(reinterpret_cast<const uint8_t*>(bytes.constData()), bytes.size(), v) &&
                  asPayload(v, payload) && payload.task_type == 0, "standby task_type=0");
        }
    }
    {
        Harness h;
        h.wrongSource = true;
        h.link.setRetryParams(50, 1);
        check(h.link.sendSimpleCommand(MSG_CMD_STANDBY), "source check");
        h.run(1000);
        check(h.events.back().kind == LiveEvent::Kind::timeout, "ignore reply from other port");
        const auto target = h.link.targetText();
        check(!h.link.bindTarget("127.0.0.1:1") && h.link.targetText() == target, "failed rebind preserves target");
        const auto before = h.events.size();
        h.link.close();
        h.link.close();
        check(h.events.size() == before + 1 && h.events.back().kind == LiveEvent::Kind::disconnected,
              "one disconnect event");
        check(!h.link.sendSimpleCommand(MSG_CMD_STANDBY), "closed send fails");
    }
    // CLI 测试仅以本机临时端口为对端。
    {
        Harness h;
        QTemporaryDir dir;
        if (!dir.isValid()) return 1;
        QProcess process;
        process.setWorkingDirectory(dir.path());
        process.setProgram(QCoreApplication::applicationDirPath() + "/radar_cfg"
#ifdef Q_OS_WIN
                           ".exe"
#endif
        );
        const QString target = h.link.targetText();
        const auto invalid = [&](QStringList args) {
            process.setArguments(args);
            process.start();
            if (!process.waitForFinished(2000)) {
                process.kill();
                process.waitForFinished();
                return false;
            }
            return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 2;
        };
        check(invalid({"--gui", "--remote"}), "GUI missing target");
        check(invalid({"--gui", "--remote", "bad:123"}), "GUI malformed target");
        check(invalid({"--gui", "--remote", target, "--remote", target}), "GUI duplicate target");
        check(invalid({"--remote", target, "--cmd", "standby", "--seq"}), "CLI missing value");
        check(invalid({"--remote", "127.0.0.1:65536", "--cmd", "standby"}), "port overflow");
        check(invalid({"--remote", target, "--cmd", "ip", "--ip-port", "-1"}), "IP port underflow");
        check(invalid({"--remote", target, "--cmd", "ip", "--ip-port", "65537"}), "IP port overflow");
        check(invalid({"--remote", target, "--cmd", "standby", "--seq", "256"}), "seq overflow");
        QObject::connect(&process, qOverload<int,QProcess::ExitStatus>(&QProcess::finished),
                         &h.loop, &QEventLoop::quit);
        process.setArguments({"--cmd", "standby", "--remote", target});
        process.start();
        h.run(3000);
        check(process.state() == QProcess::NotRunning && process.exitCode() == 0 &&
              h.received.size() == 1, "CLI option order and response");
    }

    std::printf("live_link unit: %s (failed=%d)\n", g_fail == 0 ? "PASS" : "FAIL", g_fail);
    return g_fail == 0 ? 0 : 1;
}
