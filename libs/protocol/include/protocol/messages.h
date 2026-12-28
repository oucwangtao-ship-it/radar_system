#pragma once
// ---------------------------------------------------------------------------
// 各类报文的载荷结构
// 约定：结构体里 **不包含** 末尾 2 字节校验位，校验由 codec 统一追加。
// 这样"校验位"只有一处实现，不会出现某个报文忘了算校验。
// 每个结构体都配 static_assert，尺寸错了直接编译失败。
// ---------------------------------------------------------------------------
#include <cstdint>

#include "protocol/frame.h"

namespace radar::proto {

#pragma pack(push, 1)

// 普通指挥中心命令：0x1001 ~ 0x1004、0x1006 ~ 0x1009 共用这个载荷（17 B，整包 51 B）
struct CommandPayload {
    uint8_t task_type;      // 0x1008 展开/撤收时：0x01 展开，0x00 撤收
    uint8_t reserved[16];
};

// 0x1005 跟踪命令专用载荷（41 B，整包 75 B）
// 依据：A 在 Issue #5 对协议原文「跟踪任务控制命令」字段表的裁决（DEF-005 / CR-009），
// 与 ieye_a::TrackCmdBody 逐字节一致；套用 17 B 的 CommandPayload 会截掉批号和 5 个目标参数。
struct TrackCmdPayload {
    uint8_t  task_type;   // @0   1 跟踪目标 / 0 取消跟踪
    uint32_t batch_no;    // @1   目标批号
    float    distance;    // @5   0 忽略
    float    azimuth;     // @9   0 忽略
    float    elevation;   // @13  0 忽略
    float    course;      // @17  0 忽略
    float    speed;       // @21  0 忽略
    uint8_t  reserved[16];// @25
};

// 命令应答：0xF000
struct AckPayload {
    uint16_t cmd_msg_id;    // 被响应的命令报文 ID
    int8_t   result;        // 0 仅收到 / 1 成功 / 负数失败
    uint8_t  reserved[16];
};

// 查询报文：0xF001，按 query_msg_id 请求对端用对应反馈报文应答（与 ieye_a::QueryBody 一致）
struct QueryPayload {
    uint16_t query_msg_id;  // 如 0x2092 / 0x2012
    uint8_t  reserved[16];
};

// 静默区配置/反馈：0x2091 / 0x2092，单位 0.01 度
struct SilenceZonePayload {
    uint16_t start_001deg;  // [0, 36000]
    uint16_t end_001deg;    // [0, 36000]，从起点顺时针到终点
    uint8_t  reserved[16];
};

// 雷达位置配置/反馈：0x2011 / 0x2012（与 ieye_a::PositionBody 一致）
struct PositionPayload {
    double  lon;            // 度，-180~180，东正
    double  lat;            // 度，-90~90，北正
    float   alt;            // 米
    uint8_t reserved[16];
};

// 雷达 IP 配置/反馈：0x2081 / 0x2082
// 依据：A 的 ieye_a::IpCfgBody（Issue #5 裁决以 ieye_a 为准），共 8 组四元组、130 B（整包 164 B）。
// 下发时仅前两组（mode/dsp_id + dsp_now）生效，其余字段按协议原文由雷达忽略。
struct Ip4Tuple {
    uint32_t ip;            // 小端存储，例 192.168.1.255 -> 0xC0A801FF
    uint32_t mask;          // 连续子网掩码
    uint32_t gateway;
    uint16_t port;
};

struct IpConfigPayload {
    uint8_t   mode;          // @0  0x00 批量模式（忽略 dsp_id）/ 0x01 指定模式
    uint8_t   dsp_id;        // @1  DSP 编号，批量模式忽略
    Ip4Tuple  dsp_now;       // @2  当前 DSP 四元组
    Ip4Tuple  dsp_fb;        // @16 反馈用（下发时忽略）
    Ip4Tuple  tcp_now;       // @30
    Ip4Tuple  tcp_fb;        // @44
    Ip4Tuple  udp_now;       // @58
    Ip4Tuple  udp_fb;        // @72
    Ip4Tuple  cli_udp_now;   // @86
    Ip4Tuple  cli_udp_fb;    // @100
    uint8_t   reserved[16];  // @114
};

// 航迹信息：71 字节，被 0x3001 引用
// 依据：A 在 Issue #5 对协议原文「航迹信息结构体」表的裁决（DEF-005 / CR-009），
// 与 ieye_a::TrackPoint 逐字节一致；旧的 50 B 版本缺目标类型/尺寸/航迹质量/原始极坐标等 21 B。
struct TrackInfo {
    uint16_t track_id;      // @0  批号
    double   lon;           // @2  目标经度
    double   lat;           // @10 目标纬度
    float    alt;           // @18 目标海拔，米
    float    range;         // @22 斜距，米
    float    azimuth;       // @26 方位角，0~360，相对正北顺时针
    float    elevation;     // @30 俯仰角，-90~90
    float    speed;         // @34 目标速度，m/s
    float    course;        // @38 目标航向，0~360
    float    intensity;     // @42 目标强度，dB
    uint8_t  reserved[4];   // @46
    uint8_t  target_type;   // @50 0 未知 / 1 旋翼 / 2 固定翼 / 3 直升机 / 4 民航 / 5 车辆
    uint8_t  target_size;   // @51 0 小 / 1 中 / 2 大 / 3 特大
    uint8_t  point_type;    // @52 0 检测点 / 1 外推点
    uint8_t  track_type;    // @53 0 模拟 / 1 搜索 / 2 跟踪
    uint8_t  lost_count;    // @54 连续丢失次数
    uint8_t  quality;       // @55 航迹质量 0~100
    float    raw_distance;  // @56 原始斜距
    float    raw_azimuth;   // @60 原始方位角
    float    raw_elevation; // @64 原始俯仰角
    uint8_t  reserved3[3];  // @68
};

// 航迹报文：0x3001，载荷 108 B，整包 142 B
// 注意：协议原文只定义了 struct[1]，即一包一条航迹；多目标时按目标数发多包。
struct TrackPayload {
    uint8_t   ins_valid;    // @0   0x01 惯导有效 / 0x00 无效
    double    radar_lon;    // @1
    double    radar_lat;    // @9
    float     radar_alt;    // @17
    TrackInfo track;        // @21  (71 B)
    uint8_t   reserved[16]; // @92
};

// 状态报文：0x3002，周期上报（文档一处 50Hz、一处 10Hz，做成配置项）
struct StatusPayload {
    uint8_t  anomaly[4];        // [0] 硬件故障位，[1..3] 软件故障位
    uint8_t  work_state;        // WorkState
    uint8_t  reserved0;
    uint16_t detect_range_m;    // 探测范围，米
    uint8_t  ins_valid;
    uint8_t  sim_enabled;
    uint8_t  retracted;
    uint8_t  driving;
    double   radar_lon;
    double   radar_lat;
    float    radar_alt;
    float    yaw;               // 偏航角
    float    pitch;
    float    roll;
    uint8_t  reserved1[8];
    uint8_t  version_reserved[21];
    uint8_t  sp_reserved[32];
    float    freq_ghz;          // 默认 15.80 GHz
    uint8_t  antenna_power;     // 0 待机 / 1 只收 / 2 只发 / 3 收发
    uint8_t  antenna_reserved[16];
    uint8_t  channel_reserved[8];
    uint8_t  servo_reserved[16];
    uint16_t silence_start_001deg;
    uint16_t silence_end_001deg;
    uint8_t  reserved2[12];
};

#pragma pack(pop)

static_assert(sizeof(CommandPayload)     == 17,  "普通命令载荷应为 17 字节");
static_assert(sizeof(TrackCmdPayload)    == 41,  "0x1005 跟踪命令载荷应为 41 字节（整包 75 B）");
static_assert(sizeof(AckPayload)         == 19,  "应答载荷应为 19 字节");
static_assert(sizeof(QueryPayload)       == 18,  "查询载荷应为 18 字节");
static_assert(sizeof(SilenceZonePayload) == 20,  "静默区载荷应为 20 字节");
static_assert(sizeof(PositionPayload)    == 36,  "位置载荷应为 36 字节");
static_assert(sizeof(Ip4Tuple)           == 14,  "IP 四元组应为 14 字节（与 ieye_a::Ip4Tuple 一致）");
static_assert(sizeof(IpConfigPayload)    == 130, "0x2081 IP 配置载荷应为 130 字节（整包 164 B）");
static_assert(sizeof(TrackInfo)          == 71,  "航迹信息应为 71 字节（与 ieye_a::TrackPoint 一致）");
static_assert(sizeof(TrackPayload)       == 108, "0x3001 航迹载荷应为 108 字节（整包 142 B）");
static_assert(sizeof(StatusPayload)      == 166, "状态载荷应为 166 字节");

// 关键字段偏移与 ieye_a::TrackCmdBody / TrackPoint / TrackReportBody 逐字节对齐
static_assert(offsetof(TrackCmdPayload, batch_no)    == 1,  "TrackCmdPayload.batch_no 偏移");
static_assert(offsetof(TrackCmdPayload, reserved)    == 25, "TrackCmdPayload.reserved 偏移");
static_assert(offsetof(IpConfigPayload, dsp_now)     == 2,  "IpConfigPayload.dsp_now 偏移");
static_assert(offsetof(IpConfigPayload, reserved)    == 114,"IpConfigPayload.reserved 偏移");
static_assert(offsetof(TrackInfo, target_type)       == 50, "TrackInfo.target_type 偏移");
static_assert(offsetof(TrackInfo, quality)           == 55, "TrackInfo.quality 偏移");
static_assert(offsetof(TrackInfo, raw_distance)      == 56, "TrackInfo.raw_distance 偏移");
static_assert(offsetof(TrackInfo, reserved3)         == 68, "TrackInfo.reserved3 偏移");
static_assert(offsetof(TrackPayload, track)          == 21, "TrackPayload.track 偏移");
static_assert(offsetof(TrackPayload, reserved)       == 92, "TrackPayload.reserved 偏移");

}  // namespace radar::proto
