// test_protocol.cpp —— A 的编解码单测（不依赖 gtest，直接 main 返回非 0 即失败）
// 覆盖：结构体尺寸、偏移、打包、解包、校验、篡改检测、seq/计数、各报文整包长度
#include "packet_codec.h"

#include <cstdio>
#include <cstring>
#include <vector>

using namespace ieye;

static int g_fail = 0;
static int g_pass = 0;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (cond) {                                                          \
            ++g_pass;                                                        \
        } else {                                                             \
            ++g_fail;                                                        \
            std::printf("  [FAIL] %s:%d  %s\n", __FILE__, __LINE__, #cond);  \
        }                                                                    \
    } while (0)

#define CHECK_EQ(a, b)                                                       \
    do {                                                                     \
        auto _a = (a);                                                       \
        auto _b = (b);                                                       \
        if (_a == _b) {                                                      \
            ++g_pass;                                                        \
        } else {                                                             \
            ++g_fail;                                                        \
            std::printf("  [FAIL] %s:%d  %s(%lld) != %s(%lld)\n", __FILE__,  \
                        __LINE__, #a, (long long)_a, #b, (long long)_b);     \
        }                                                                    \
    } while (0)

// ---------- 1. 尺寸与整包长度 ----------
static void test_sizes() {
    std::printf("[1] 结构体尺寸 / 整包长度\n");
    CHECK_EQ(sizeof(FrameHead), 32u);
    CHECK_EQ(packetSize(sizeof(AckBody)), 53u);
    CHECK_EQ(packetSize(sizeof(QueryBody)), 52u);
    CHECK_EQ(packetSize(sizeof(TaskBody)), 51u);
    CHECK_EQ(packetSize(sizeof(TrackCmdBody)), 75u);
    CHECK_EQ(packetSize(sizeof(SilentZoneBody)), 54u);
    CHECK_EQ(packetSize(sizeof(PositionBody)), 70u);
    CHECK_EQ(packetSize(sizeof(IpCfgBody)), 164u);
    CHECK_EQ(packetSize(sizeof(TrackReportBody)), 142u);
    CHECK_EQ(packetSize(sizeof(StatusReportBody)), 200u);
}

// ---------- 2. 0x3001 打包：字节级检查 ----------
static void test_track_pack() {
    std::printf("[2] 0x3001 航迹报文打包\n");
    TxContext ctx;
    ctx.dev_id = kRadarDevId16;

    TrackReportBody body;
    std::memset(&body, 0, sizeof(body));
    body.ins_valid = 0x01;
    body.lon = 120.3158;   // 青岛
    body.lat = 36.0652;
    body.alt = 15.0f;
    body.track.batch_no = 101;
    body.track.lon = 120.3250;
    body.track.lat = 36.0700;
    body.track.alt = 260.0f;
    body.track.distance = 3200.5f;
    body.track.azimuth = 45.0f;
    body.track.elevation = 4.6f;
    body.track.speed = 22.5f;
    body.track.course = 270.0f;
    body.track.intensity = -35.5f;
    body.track.target_type = kTargetRotor;
    body.track.target_size = 0;
    body.track.point_type = 0;
    body.track.track_type = kTrackFollow;
    body.track.quality = 92;
    body.track.raw_distance = 3201.0f;
    body.track.raw_azimuth = 45.2f;
    body.track.raw_elevation = 4.5f;

    std::vector<uint8_t> pkt = encodePacket(ctx, kMsgTrack, body);

    CHECK_EQ(pkt.size(), 142u);
    CHECK_EQ(pkt[0], 0x48);
    CHECK_EQ(pkt[1], 0x52);
    CHECK_EQ(pkt[2], 0x47);
    CHECK_EQ(pkt[3], 0x4B);
    // total_len 小端 = 142 (0x8E)
    CHECK_EQ(pkt[4], 0x8E);
    CHECK_EQ(pkt[5], 0x00);
    // device_model = 6000 = 0x1770
    CHECK_EQ(pkt[6], 0x70);
    CHECK_EQ(pkt[7], 0x17);
    // msg_id = 0x3001
    CHECK_EQ(pkt[16], 0x01);
    CHECK_EQ(pkt[17], 0x30);
    // checksum_type = 1 (和校验)，取协议帧头字段的默认值
    CHECK_EQ(ctx.checksum_type, kChecksumSum);
    CHECK_EQ(pkt[26], 0x01);
    // seq 首包为 0，msg_count 首包为 1
    CHECK_EQ(pkt[27], 0x00);
    CHECK_EQ(pkt[28], 0x01);
    // 校验通过
    uint16_t expect = 0, actual = 0;
    CHECK(verifyChecksum(pkt.data(), pkt.size(), &expect, &actual));
    CHECK_EQ(expect, actual);

    std::printf("  hex dump (%zu bytes):\n%s", pkt.size(), hexDump(pkt.data(), pkt.size()).c_str());
}

// ---------- 3. 解包往返 ----------
static void test_roundtrip() {
    std::printf("[3] 解包往返一致性\n");
    TxContext ctx;
    ctx.dev_id = kRadarDevId16;

    TrackReportBody out_body;
    std::memset(&out_body, 0, sizeof(out_body));
    out_body.track.batch_no = 7;
    out_body.track.distance = 1234.5f;
    out_body.track.azimuth = 359.9f;
    out_body.track.target_type = kTargetFixed;
    out_body.ins_valid = 1;

    std::vector<uint8_t> pkt = encodePacket(ctx, kMsgTrack, out_body);

    FrameHead head;
    TrackReportBody in_body;
    DecodeError err;
    CHECK(decodePacket(pkt.data(), pkt.size(), head, in_body, err));
    if (!err.ok()) std::printf("  err=%s\n", err.what.c_str());

    CHECK_EQ(head.msg_id, kMsgTrack);
    CHECK_EQ(head.total_len, 142u);
    CHECK_EQ(head.dev_id, kRadarDevId16);
    CHECK_EQ(in_body.ins_valid, 1);
    CHECK_EQ(in_body.track.batch_no, 7);
    CHECK_EQ(in_body.track.distance, 1234.5f);
    CHECK_EQ(in_body.track.target_type, (uint8_t)kTargetFixed);
}

// ---------- 4. 篡改检测：改 1 个 bit 必须被发现 ----------
static void test_tamper() {
    std::printf("[4] 篡改检测\n");
    TxContext ctx;
    TaskBody body;
    std::memset(&body, 0, sizeof(body));
    body.task_type = 1;

    std::vector<uint8_t> pkt = encodePacket(ctx, kMsgCmdSearch, body);
    CHECK_EQ(pkt.size(), 51u);
    CHECK(verifyChecksum(pkt.data(), pkt.size()));

    pkt[40] ^= 0x01; // 篡改报文体里的一个 bit
    CHECK(!verifyChecksum(pkt.data(), pkt.size()));

    // 改帧头 seq 也必须被发现
    pkt[40] ^= 0x01;
    pkt[27] += 1;
    CHECK(!verifyChecksum(pkt.data(), pkt.size()));
}

// ---------- 5. 和校验 / CRC 双模式 ----------
static void test_checksum_modes() {
    std::printf("[5] 校验模式切换\n");
    QueryBody q;
    std::memset(&q, 0, sizeof(q));
    q.query_msg_id = kMsgStatus;

    { // CRC16
        TxContext ctx;
        ctx.checksum_type = kChecksumCrc16;
        auto pkt = encodePacket(ctx, kMsgQuery, q);
        CHECK_EQ(pkt[26], 0x02);
        CHECK(verifyChecksum(pkt.data(), pkt.size()));
    }
    { // 和校验
        TxContext ctx;
        ctx.checksum_type = kChecksumSum;
        auto pkt = encodePacket(ctx, kMsgQuery, q);
        CHECK_EQ(pkt[26], 0x01);
        CHECK_EQ(pkt.size(), 52u);
        uint16_t want = 0, got = 0;
        CHECK(verifyChecksum(pkt.data(), pkt.size(), &want, &got));
        CHECK_EQ(want, sum16(pkt.data(), pkt.size() - 2));
    }
    { // 不校验
        TxContext ctx;
        ctx.checksum_type = kChecksumNone;
        auto pkt = encodePacket(ctx, kMsgQuery, q);
        CHECK_EQ(pkt[26], 0x00);
        CHECK(verifyChecksum(pkt.data(), pkt.size()));
    }
}

// ---------- 6. seq 循环 / msg_count 单调 ----------
static void test_seq_and_count() {
    std::printf("[6] 序号与计数\n");
    TxContext ctx;
    TaskBody b;
    std::memset(&b, 0, sizeof(b));

    auto p0 = encodePacket(ctx, kMsgCmdStandby, b);
    CHECK_EQ(p0[27], 0);
    CHECK_EQ(p0[28], 1);

    // 再发 255 包，seq 依次为 1..255
    for (int i = 1; i <= 255; ++i) {
        auto p = encodePacket(ctx, kMsgCmdStandby, b);
        CHECK_EQ(p[27], i & 0xFF);
    }
    CHECK_EQ(ctx.msg_count, 256u);

    auto p256 = encodePacket(ctx, kMsgCmdStandby, b); // 第 257 包，seq 回绕到 0
    CHECK_EQ(p256[27], 0);
    CHECK_EQ(p256[28], 1);                            // 257 & 0xFF = 1
    CHECK_EQ(ctx.msg_count, 257u);
}

// ---------- 7. 典型报文长度横表 ----------
static void test_all_lengths() {
    std::printf("[7] 全报文整包长度\n");
    struct Row { const char* name; std::size_t size; };
    TxContext ctx;
    std::vector<Row> rows;

    { AckBody b{};        rows.push_back({"0xF000 ACK",       encodePacket(ctx, kMsgAck, b).size()}); }
    { QueryBody b{};      rows.push_back({"0xF001 QUERY",     encodePacket(ctx, kMsgQuery, b).size()}); }
    { TaskBody b{};       rows.push_back({"0x1003 STANDBY",   encodePacket(ctx, kMsgCmdStandby, b).size()}); }
    { TaskBody b{};       rows.push_back({"0x1004 SEARCH",    encodePacket(ctx, kMsgCmdSearch, b).size()}); }
    { TrackCmdBody b{};   rows.push_back({"0x1005 TRACK",     encodePacket(ctx, kMsgCmdTrack, b).size()}); }
    { PositionBody b{};   rows.push_back({"0x2011 POS_CFG",   encodePacket(ctx, kMsgPosCfg, b).size()}); }
    { SilentZoneBody b{}; rows.push_back({"0x2091 SILENT_CFG",encodePacket(ctx, kMsgSilentCfg, b).size()}); }
    { IpCfgBody b{};      rows.push_back({"0x2081 IP_CFG",    encodePacket(ctx, kMsgIpCfg, b).size()}); }
    { TrackReportBody b{};rows.push_back({"0x3001 TRACK",     encodePacket(ctx, kMsgTrack, b).size()}); }
    { StatusReportBody b{};rows.push_back({"0x3002 STATUS",   encodePacket(ctx, kMsgStatus, b).size()}); }

    for (auto& r : rows) std::printf("  %-18s %3zu bytes\n", r.name, r.size);
}

// 边界输入：空指针 / 短包 / 未知校验模式必须被拒绝
static void test_input_guards() {
    std::printf("[guard] 空指针 / 短包 / 未知校验模式\n");
    CHECK(!verifyChecksum(nullptr, 10));
    uint8_t buf33[33] = {};
    CHECK(!verifyChecksum(buf33, sizeof(buf33)));

    TxContext ctx;
    ctx.dev_id = kRadarDevId16;
    auto pkt = encodePacket(ctx, kMsgStatus, StatusReportBody{});
    CHECK(verifyChecksum(pkt.data(), pkt.size()));
    pkt[26] = 3;                                  // 未知校验模式
    CHECK(!verifyChecksum(pkt.data(), pkt.size()));
}

int main() {
    std::printf("=== iEye protocol unit tests ===\n");
    test_sizes();
    test_track_pack();
    test_roundtrip();
    test_tamper();
    test_checksum_modes();
    test_seq_and_count();
    test_all_lengths();
    test_input_guards();

    std::printf("\n=== result: %d passed, %d failed ===\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
