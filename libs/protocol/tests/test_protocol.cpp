// ---------------------------------------------------------------------------
// 协议内核自测
// 这是整个项目的"裁判所"：后面三端联调出问题，先回来跑它。
// 不依赖任何测试框架，直接一个 main，方便在课程机器上零配置编译。
// ---------------------------------------------------------------------------
#include <cstdio>
#include <cstring>
#include <string>

#include "protocol/checksum.h"
#include "protocol/codec.h"
#include "protocol/messages.h"

// 根 CMake 接入 ieye_a 后打开交叉校验：编译期锁死两套实现的尺寸与关键偏移，
// 防止再次出现 DEF-005 / CR-009 那种字节分叉。libs/protocol 本身仍可独立构建。
#ifdef IEYE_A_CROSS_CHECK
#include "protocol.h"  // ieye_a/protocol.h
static_assert(sizeof(radar::proto::FrameHead)        == sizeof(ieye::FrameHead));
static_assert(sizeof(radar::proto::CommandPayload)   == sizeof(ieye::TaskBody));
static_assert(sizeof(radar::proto::TrackCmdPayload)  == sizeof(ieye::TrackCmdBody));
static_assert(sizeof(radar::proto::AckPayload)       == sizeof(ieye::AckBody));
static_assert(sizeof(radar::proto::QueryPayload)     == sizeof(ieye::QueryBody));
static_assert(sizeof(radar::proto::SilenceZonePayload) == sizeof(ieye::SilentZoneBody));
static_assert(sizeof(radar::proto::PositionPayload)  == sizeof(ieye::PositionBody));
static_assert(sizeof(radar::proto::Ip4Tuple)         == sizeof(ieye::Ip4Tuple));
static_assert(sizeof(radar::proto::IpConfigPayload)  == sizeof(ieye::IpCfgBody));
static_assert(sizeof(radar::proto::TrackInfo)        == sizeof(ieye::TrackPoint));
static_assert(sizeof(radar::proto::TrackPayload)     == sizeof(ieye::TrackReportBody));
static_assert(sizeof(radar::proto::StatusPayload)    == sizeof(ieye::StatusReportBody));
static_assert(offsetof(radar::proto::TrackCmdPayload, batch_no) == offsetof(ieye::TrackCmdBody, batch_no));
static_assert(offsetof(radar::proto::TrackInfo, target_type)    == offsetof(ieye::TrackPoint, target_type));
static_assert(offsetof(radar::proto::TrackInfo, raw_distance)   == offsetof(ieye::TrackPoint, raw_distance));
static_assert(offsetof(radar::proto::TrackPayload, track)       == offsetof(ieye::TrackReportBody, track));
#endif

using namespace radar::proto;

static int g_fail = 0;
static int g_pass = 0;

#define CHECK(cond)                                                       \
    do {                                                                  \
        if (cond) {                                                       \
            ++g_pass;                                                     \
        } else {                                                          \
            ++g_fail;                                                     \
            std::printf("  [FAIL] %s:%d  %s\n", __FILE__, __LINE__, #cond); \
        }                                                                 \
    } while (0)

static void section(const char* name) { std::printf("\n== %s ==\n", name); }

// 打印字段偏移，人工对一遍文档表格
static void dumpLayout() {
    std::printf("  frame_head_t = %zu 字节\n", sizeof(FrameHead));
    std::printf("  magic        @ 0   size 4\n");
    std::printf("  total_len    @ %zu\n", offsetof(FrameHead, total_len));
    std::printf("  device_model @ %zu\n", offsetof(FrameHead, device_model));
    std::printf("  utc_ms       @ %zu\n", offsetof(FrameHead, utc_ms));
    std::printf("  msg_id       @ %zu\n", offsetof(FrameHead, msg_id));
    std::printf("  ext_msg_id   @ %zu\n", offsetof(FrameHead, ext_msg_id));
    std::printf("  device_id    @ %zu\n", offsetof(FrameHead, device_id));
    std::printf("  ext_device   @ %zu\n", offsetof(FrameHead, ext_device_id));
    std::printf("  reserved     @ %zu\n", offsetof(FrameHead, reserved));
    std::printf("  cks_mode     @ %zu\n", offsetof(FrameHead, checksum_mode));
    std::printf("  seq          @ %zu\n", offsetof(FrameHead, seq));
    std::printf("  counter      @ %zu\n", offsetof(FrameHead, counter));
}

int main() {
    // ---- 1. 布局 ----
    section("1. 帧头与载荷布局");
    dumpLayout();
    CHECK(sizeof(FrameHead) == 32);
    CHECK(sizeof(CommandPayload) == 17);
    CHECK(sizeof(TrackCmdPayload) == 41);
    CHECK(sizeof(AckPayload) == 19);
    CHECK(sizeof(QueryPayload) == 18);
    CHECK(sizeof(SilenceZonePayload) == 20);
    CHECK(sizeof(PositionPayload) == 36);
    CHECK(sizeof(TrackInfo) == 71);
    CHECK(sizeof(TrackPayload) == 108);
    CHECK(sizeof(StatusPayload) == 166);

    // ---- 2. 校验 ----
    section("2. 校验算法");
    const uint8_t sample[] = {0x01, 0x02, 0x03};
    CHECK(sum16(sample, 3) == 0x0006);

    const char* digits = "123456789";
    const uint16_t crc = crc16Modbus(reinterpret_cast<const uint8_t*>(digits), 9);
    std::printf("  CRC16/MODBUS(\"123456789\") = 0x%04X（标准值 0x4B37）\n", crc);
    CHECK(crc == 0x4B37);

    // ---- 3. 命令报文编解码 ----
    section("3. 命令报文 0x1004 往返");
    CommandPayload cmd{};
    cmd.task_type = 0x01;

    uint8_t buf[128];
    const std::size_t n = encodeMsg(MSG_CMD_SEARCH, cmd, /*seq=*/7, /*counter=*/100,
                                    buf, sizeof(buf), ChecksumMode::CHECK_SUM,
                                    /*device_id=*/0, /*utc_ms=*/1700000000000ULL);
    std::printf("  整包 %zu 字节（期望 51 = 32 + 17 + 2）\n", n);
    CHECK(n == 51);
    std::printf("  HEX: %s\n", hexDump(buf, n).c_str());

    PacketView v{};
    CHECK(decode(buf, n, v));
    CHECK(v.head.msg_id == MSG_CMD_SEARCH);
    CHECK(v.head.total_len == n);
    CHECK(v.head.seq == 7);
    CHECK(v.head.counter == 100);
    CHECK(v.head.checksum_mode == static_cast<uint8_t>(ChecksumMode::CHECK_SUM));
    CHECK(v.payload_len == sizeof(CommandPayload));

    CommandPayload back{};
    CHECK(asPayload(v, back));
    CHECK(back.task_type == 0x01);

    // ---- 3b. 0x1005 跟踪命令（A 在 Issue #5 裁决：41 B 载荷 / 75 B 整包） ----
    section("3b. 跟踪命令 0x1005 往返");
    TrackCmdPayload tcmd{};
    tcmd.task_type = 0x01;
    tcmd.batch_no  = 2026;
    tcmd.distance  = 8500.0f;
    tcmd.azimuth   = 45.5f;
    tcmd.elevation = 12.0f;
    tcmd.course    = 210.0f;
    tcmd.speed     = 25.0f;
    uint8_t tbuf[128];
    const std::size_t tn = encodeMsg(MSG_CMD_TRACK, tcmd, 12, 104, tbuf, sizeof(tbuf),
                                     ChecksumMode::CHECK_SUM, 0, 1700000000000ULL);
    std::printf("  整包 %zu 字节（期望 75 = 32 + 41 + 2）\n", tn);
    CHECK(tn == 75);
    CHECK(decode(tbuf, tn, v));
    CHECK(v.head.msg_id == MSG_CMD_TRACK);
    CHECK(v.payload_len == sizeof(TrackCmdPayload));
    TrackCmdPayload tcmdBack{};
    CHECK(asPayload(v, tcmdBack));
    CHECK(tcmdBack.task_type == 0x01);
    CHECK(tcmdBack.batch_no == 2026);
    CHECK(tcmdBack.distance == 8500.0f);
    CHECK(tcmdBack.azimuth == 45.5f);
    CHECK(tcmdBack.elevation == 12.0f);
    CHECK(tcmdBack.course == 210.0f);
    CHECK(tcmdBack.speed == 25.0f);

    // ---- 4. 篡改必须被发现 ----
    section("4. 篡改与截断检测");
    uint8_t bad[128];
    std::memcpy(bad, buf, n);
    bad[40] ^= 0x01;              // 翻载荷里的一个 bit
    PacketView tmp{};
    CHECK(!decode(bad, n, tmp));

    std::memcpy(bad, buf, n);
    bad[4] ^= 0x01;               // 翻帧头长度字段
    CHECK(!decode(bad, n, tmp));

    CHECK(!decode(buf, n - 1, tmp));   // 截断

    std::memcpy(bad, buf, n);
    bad[0] = 'X';                      // 魔数错
    CHECK(!decode(bad, n, tmp));

    // ---- 5. CRC16 模式同样能往返 ----
    section("5. CRC16 模式往返");
    uint8_t buf2[128];
    const std::size_t n2 = encodeMsg(MSG_CMD_SEARCH, cmd, 8, 101, buf2, sizeof(buf2),
                                     ChecksumMode::CHECK_CRC16, 0, 1700000000000ULL);
    CHECK(n2 == 51);
    CHECK(decode(buf2, n2, v));
    CHECK(v.head.checksum_mode == static_cast<uint8_t>(ChecksumMode::CHECK_CRC16));
    std::printf("  HEX: %s\n", hexDump(buf2, n2).c_str());

    // ---- 6. 应答报文 ----
    section("6. 应答报文 0xF000");
    AckPayload ack{};
    ack.cmd_msg_id = MSG_CMD_SEARCH;
    ack.result = 1;
    uint8_t buf3[128];
    const std::size_t n3 = encodeMsg(MSG_ACK, ack, 7, 100, buf3, sizeof(buf3),
                                     ChecksumMode::CHECK_SUM, 0, 1700000000000ULL);
    CHECK(n3 == 32 + 19 + 2);
    CHECK(decode(buf3, n3, v));
    CHECK(v.head.msg_id == MSG_ACK);
    AckPayload ackBack{};
    CHECK(asPayload(v, ackBack));
    CHECK(ackBack.cmd_msg_id == MSG_CMD_SEARCH);
    CHECK(ackBack.result == 1);

    // ---- 7. 航迹报文 ----
    section("7. 航迹报文 0x3001");
    TrackPayload tr{};
    tr.ins_valid = 1;
    tr.radar_lon = 117.123456;
    tr.radar_lat = 31.123456;
    tr.radar_alt = 50.0f;
    tr.track.track_id = 1001;
    tr.track.range = 8500.0f;
    tr.track.azimuth = 45.5f;
    tr.track.elevation = 12.0f;
    tr.track.speed = 25.0f;
    tr.track.course = 210.0f;
    tr.track.intensity = -12.5f;
    // A 裁决补齐的 21 B 字段（与 ieye_a::TrackPoint 一致）
    tr.track.target_type = 0x01;
    tr.track.target_size = 0x02;
    tr.track.point_type = 0x01;
    tr.track.track_type = 0x02;
    tr.track.lost_count = 1;
    tr.track.quality = 92;
    tr.track.raw_distance = 8490.0f;
    tr.track.raw_azimuth = 45.2f;
    tr.track.raw_elevation = 11.8f;
    uint8_t buf4[256];
    const std::size_t n4 = encodeMsg(MSG_TRACK, tr, 9, 102, buf4, sizeof(buf4),
                                     ChecksumMode::CHECK_SUM, 0, 1700000000000ULL);
    std::printf("  整包 %zu 字节（期望 142 = 32 + 108 + 2）\n", n4);
    CHECK(n4 == 142);
    CHECK(decode(buf4, n4, v));
    TrackPayload trBack{};
    CHECK(asPayload(v, trBack));
    CHECK(trBack.track.track_id == 1001);
    CHECK(trBack.track.azimuth == 45.5f);
    CHECK(trBack.track.target_type == 0x01);
    CHECK(trBack.track.target_size == 0x02);
    CHECK(trBack.track.quality == 92);
    CHECK(trBack.track.raw_distance == 8490.0f);
    CHECK(trBack.track.raw_azimuth == 45.2f);
    CHECK(trBack.track.raw_elevation == 11.8f);

    // ---- 8. 状态报文 ----
    section("8. 状态报文 0x3002");
    StatusPayload st{};
    st.work_state = STATE_SEARCH;
    st.detect_range_m = 15000;
    st.freq_ghz = 15.80f;
    uint8_t buf5[512];
    const std::size_t n5 = encodeMsg(MSG_STATUS, st, 10, 103, buf5, sizeof(buf5),
                                     ChecksumMode::CHECK_SUM, 0, 1700000000000ULL);
    std::printf("  整包 %zu 字节（期望 200 = 32 + 166 + 2）\n", n5);
    CHECK(n5 == 200);
    CHECK(decode(buf5, n5, v));
    StatusPayload stBack{};
    CHECK(asPayload(v, stBack));
    CHECK(stBack.work_state == STATE_SEARCH);
    CHECK(stBack.detect_range_m == 15000);

    // ---- 9. 黄金报文（回归基线） ----
    // 固定 utc_ms / seq / counter 后，整包字节必须一字不差。
    // 任何人改动了帧头布局、字段顺序、校验范围，这里会立刻红。
    section("9. 黄金报文");
    const char* kGoldenSum =
        "48 52 47 4B 33 00 70 17 00 68 E5 CF 8B 01 00 00 04 10 00 00 00 00 00 "
        "00 00 00 01 07 64 00 00 00 01 00 00 00 00 00 00 00 00 00 00 00 00 00 "
        "00 00 00 0F 05";
    const std::string gotSum = hexDump(buf, n);
    if (gotSum != kGoldenSum) {
        std::printf("  期望: %s\n  实际: %s\n", kGoldenSum, gotSum.c_str());
    }
    CHECK(gotSum == kGoldenSum);

    const char* kGoldenCrc =
        "48 52 47 4B 33 00 70 17 00 68 E5 CF 8B 01 00 00 04 10 00 00 00 00 00 "
        "00 00 00 02 08 65 00 00 00 01 00 00 00 00 00 00 00 00 00 00 00 00 00 "
        "00 00 00 45 AE";
    CHECK(hexDump(buf2, n2) == kGoldenCrc);

    // ---- 汇总 ----
    std::printf("\n----------------------------------------\n");
    std::printf("通过 %d 项，失败 %d 项\n", g_pass, g_fail);
    if (g_fail == 0) {
        std::printf("协议内核自测：全部通过\n");
    }
    return g_fail == 0 ? 0 : 1;
}
