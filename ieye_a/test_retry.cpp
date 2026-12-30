// test_retry.cpp —— 协议时序单测：ACK 的 seq 回填 + 1s/3次 超时重发
#include "packet_codec.h"
#include "retry_channel.h"

#include <cstdio>
#include <cstring>

using namespace ieye;

static int g_fail = 0;
static int g_pass = 0;
#define CHECK_EQ(a, b)                                                        \
    do {                                                                      \
        auto _a = (a); auto _b = (b);                                         \
        if (_a == (decltype(_a))(_b)) { ++g_pass; }                           \
        else { ++g_fail; std::printf("  [FAIL] %s:%d %s(%lld) != %s(%lld)\n",  \
               __FILE__, __LINE__, #a, (long long)_a, #b, (long long)_b); }    \
    } while (0)

#define CHECK(c)                                                              \
    do {                                                                      \
        if (c) { ++g_pass; }                                                  \
        else { ++g_fail; std::printf("  [FAIL] %s:%d %s\n", __FILE__, __LINE__, #c); } \
    } while (0)

// 1. 应答必须复制请求的 seq，并把被响应的报文 ID 填进 cmd_msg_id
static void test_ack_seq() {
    std::printf("[1] 0xF000 应答 seq 回填\n");
    TxContext console_ctx;   // 指挥中心侧
    console_ctx.dev_id = 0;

    TaskBody cmd;
    std::memset(&cmd, 0, sizeof(cmd));
    cmd.task_type = 1;
    auto req = encodePacket(console_ctx, kMsgCmdSearch, cmd);
    CHECK_EQ(req[27], 0); // seq 首发为 0

    FrameHead req_head;
    TaskBody tmp;
    DecodeError err;
    CHECK(decodePacket(req.data(), req.size(), req_head, tmp, err));

    TxContext radar_ctx;     // 雷达侧，序号体系完全独立
    radar_ctx.dev_id = kRadarDevId16;
    radar_ctx.seq = 200;     // 故意错开，证明靠复制而不是碰巧相等
    auto ack = encodeAckFor(req_head, 1, radar_ctx);

    CHECK_EQ(ack.size(), 53u);   // 32 + 19 + 2
    CHECK_EQ(ack[16], 0x00);     // msg_id = 0xF000 小端
    CHECK_EQ(ack[17], 0xF0);
    CHECK_EQ(ack[27], req_head.seq); // 关键：seq 被复制
    CHECK_EQ(ack[27], 0);

    FrameHead ack_head;
    AckBody ack_body;
    CHECK(decodePacket(ack.data(), ack.size(), ack_head, ack_body, err));
    CHECK_EQ(ack_body.cmd_msg_id, kMsgCmdSearch);
    CHECK_EQ(ack_body.result, 1);
}

// 2. 超时重发时间轴：t=0 发, 1000/2000/3000 各重发一次, 4000 判失败
static void test_retry_timeline() {
    std::printf("[2] 超时重发 1s × 3 次\n");
    CommandChannel ch;           // 默认 ack_timeout=1000, max_resend=3
    TaskBody cmd;
    std::memset(&cmd, 0, sizeof(cmd));
    cmd.task_type = 0;

    TxContext ctx;
    auto pkt = encodePacket(ctx, kMsgCmdStandby, cmd);
    ch.send(pkt, pkt[27], 0);

    CHECK(ch.state() == CommandChannel::State::Waiting);
    CHECK(!ch.tick(999).should_send);          // 未超时

    auto s1 = ch.tick(1000);
    CHECK(s1.should_send);                     // 第 1 次重发
    CHECK_EQ(s1.resend_count, 1);

    CHECK(ch.tick(1500).should_send == false); // 重发后重新计时
    CHECK(ch.tick(2000).should_send);          // 第 2 次
    CHECK_EQ(ch.resendCount(), 2);
    CHECK(ch.tick(3000).should_send);          // 第 3 次
    CHECK_EQ(ch.resendCount(), 3);

    auto s = ch.tick(4000);                    // 重发用完，判定通信错误
    CHECK(s.state == CommandChannel::State::Failed);
    CHECK(ch.tick(9000).state == CommandChannel::State::Failed); // 不再重发
    CHECK(!ch.busy());
}

// 3. ACK 匹配：seq 不符要丢弃，result<0 要区分"通信成功但执行失败"
static void test_ack_match() {
    std::printf("[3] ACK 匹配与执行结果\n");
    CommandChannel ch;
    TaskBody cmd;
    std::memset(&cmd, 0, sizeof(cmd));
    TxContext ctx;
    auto pkt = encodePacket(ctx, kMsgCmdSearch, cmd); // seq = 0
    ch.send(pkt, 0, 0);

    // 迟到的上一条应答（seq=99）不能误判成功
    CHECK(ch.onAck(99, 1, 100) == CommandChannel::AckResult::NoMatch);
    CHECK(ch.state() == CommandChannel::State::Waiting);

    CHECK(ch.onAck(0, 1, 300) == CommandChannel::AckResult::Ok);
    CHECK(ch.state() == CommandChannel::State::Done);
    CHECK_EQ(ch.rttMs(), 300u);

    // 执行失败路径
    CommandChannel ch2;
    auto pkt2 = encodePacket(ctx, kMsgCmdSearch, cmd);
    ch2.send(pkt2, pkt2[27], 0);
    CHECK(ch2.onAck(pkt2[27], -1, 500) == CommandChannel::AckResult::Rejected);
    CHECK(ch2.state() == CommandChannel::State::Done);
}

// 5. 时钟回拨：不应误判超时，RTT 不应下溢成超大值
static void test_clock_rollback() {
    std::printf("[5] 时钟回拨保护\n");
    TxContext ctx;
    ctx.dev_id = kRadarDevId16;
    auto pkt = encodePacket(ctx, kMsgCmdSearch, TaskBody{});
    FrameHead h;
    std::memcpy(&h, pkt.data(), sizeof h);

    CommandChannel ch;
    ch.send(pkt, h.seq, 1000);
    CHECK(ch.tick(500).should_send == false);        // 回拨到 500，不应触发重发
    CHECK(ch.onAck(h.seq, 1, 500) == CommandChannel::AckResult::Ok);
    CHECK_EQ(ch.rttMs(), 0u);                        // 回拨时刻 RTT 记 0
}

int main() {
    std::printf("=== iEye timing tests ===\n");
    test_ack_seq();
    test_retry_timeline();
    test_ack_match();
    test_clock_rollback();
    std::printf("\n=== result: %d passed, %d failed ===\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
