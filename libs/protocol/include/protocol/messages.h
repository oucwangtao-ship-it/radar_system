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

// 指挥中心命令：0x1001 ~ 0x1009 共用这个载荷
struct CommandPayload {
    uint8_t task_type;      // 0x1008 展开/撤收时：0x01 展开，0x00 撤收
    uint8_t reserved[16];
};

// 命令应答：0xF000
struct AckPayload {
    uint16_t cmd_msg_id;    // 被响应的命令报文 ID
    int8_t   result;        // 0 仅收到 / 1 成功 / 负数失败
    uint8_t  reserved[16];
};

// 静默区配置/反馈：0x2091 / 0x2092，单位 0.01 度
struct SilenceZonePayload {
    uint16_t start_001deg;  // [0, 36000]
    uint16_t end_001deg;    // [0, 36000]，从起点顺时针到终点
    uint8_t  reserved[16];
};

// 航迹信息：50 字节，被 0x3001 引用
struct TrackInfo {
    uint16_t track_id;      // 批号
    double   lon;           // 目标经度
    double   lat;           // 目标纬度
    float    alt;           // 目标海拔，米
    float    range;         // 斜距，米
    float    azimuth;       // 方位角，0~360，相对正北顺时针
    float    elevation;     // 俯仰角，-90~90
    float    speed;         // 目标速度，m/s
    float    course;        // 目标航向，0~360
    float    intensity;     // 目标强度，dB
    uint8_t  reserved[4];
};

// 航迹报文：0x3001
// 注意：协议原文只定义了 struct[1]，即一包一条航迹；多目标时按目标数发多包。
struct TrackPayload {
    uint8_t   ins_valid;    // 0x01 惯导有效 / 0x00 无效
    double    radar_lon;
    double    radar_lat;
    float     radar_alt;
    TrackInfo track;
    uint8_t   reserved[16];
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

static_assert(sizeof(CommandPayload)     == 17,  "命令载荷应为 17 字节");
static_assert(sizeof(AckPayload)         == 19,  "应答载荷应为 19 字节");
static_assert(sizeof(SilenceZonePayload) == 20,  "静默区载荷应为 20 字节");
static_assert(sizeof(TrackInfo)          == 50,  "航迹信息应为 50 字节");
static_assert(sizeof(TrackPayload)       == 87,  "航迹载荷应为 87 字节");
static_assert(sizeof(StatusPayload)      == 166, "状态载荷应为 166 字节");

}  // namespace radar::proto
