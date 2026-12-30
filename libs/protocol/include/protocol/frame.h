#pragma once
// ---------------------------------------------------------------------------
// 协议帧头定义
// 依据：iEye 系列雷达与指挥中心的通信协议 V1.00.07
//   - 帧头固定 32 字节
//   - 强制 1 字节对齐（协议原文："协议强制 1 字节对齐"）
//   - 字节顺序：小端（低字节在前）
// 这一层只放"线上长什么样"，不放任何业务逻辑。
// ---------------------------------------------------------------------------
#include <cstddef>
#include <cstdint>

namespace radar::proto {

inline constexpr std::size_t kHeadSize  = 32;    // 帧头字节数
inline constexpr std::size_t kTailSize  = 2;     // 末尾校验位
inline constexpr std::size_t kMaxPacket = 2048;  // 单包上限，超出即判为脏数据
inline constexpr uint16_t    kDeviceModel = 6000;

// 协议帧头魔数 "HRGK"
inline constexpr char kMagic[4] = {'H', 'R', 'G', 'K'};

// 报文 ID（本课程实现范围）
enum MsgId : uint16_t {
    MSG_ACK           = 0xF000,  // 指挥中心命令应答（雷达 -> 指挥中心）
    MSG_QUERY_STATUS  = 0xF001,  // 查询雷达状态（指挥中心 -> 雷达）
    MSG_CMD_STANDBY   = 0x1003,  // 雷达待机任务
    MSG_CMD_SEARCH    = 0x1004,  // 雷达搜索任务
    MSG_CMD_TRACK     = 0x1005,  // 雷达跟踪任务
    MSG_CMD_DEPLOY    = 0x1008,  // 雷达展开/撤收任务
    MSG_POS_CFG       = 0x2011,  // 雷达位置配置
    MSG_POS_FB        = 0x2012,  // 雷达位置反馈
    MSG_IP_CFG        = 0x2081,  // 雷达 IP 批量/指定模式配置
    MSG_IP_FB         = 0x2082,  // 雷达 IP 反馈（重复定义，CR-004 待教师确认，暂不实现）
    MSG_SILENCE_CFG   = 0x2091,  // 静默区配置
    MSG_SILENCE_FB    = 0x2092,  // 静默区反馈
    MSG_TRACK         = 0x3001,  // 航迹报文（发现即上报）
    MSG_STATUS        = 0x3002,  // 状态报文（周期上报）
};

// 雷达工作状态，对应文档"雷达工作状态表"
enum WorkState : uint8_t {
    STATE_INIT      = 0x11,
    STATE_CALIB     = 0x12,
    STATE_STANDBY   = 0x13,
    STATE_SEARCH    = 0x14,
    STATE_TRACK     = 0x15,
};

// 校验方式：0 不校验 / 1 和校验 / 2 CRC-16(MODBUS)
enum ChecksumMode : uint8_t {
    CHECK_NONE = 0,
    CHECK_SUM  = 1,
    CHECK_CRC16 = 2,
};

#pragma pack(push, 1)
struct FrameHead {
    char     magic[4];        // 偏移  0，4 字节，"HRGK"
    uint16_t total_len;       // 偏移  4，整包字节数（含帧头与校验位）
    uint16_t device_model;    // 偏移  6，设备型号，默认 6000
    uint64_t utc_ms;          // 偏移  8，1970 起的毫秒数
    uint16_t msg_id;          // 偏移 16，报文 ID
    uint16_t ext_msg_id;      // 偏移 18，外部协议 ID，一般填 0
    uint16_t device_id;       // 偏移 20，设备 ID，0 表示忽略
    uint16_t ext_device_id;   // 偏移 22，外部设备 ID，一般填 0
    uint16_t reserved;        // 偏移 24
    uint8_t  checksum_mode;   // 偏移 26
    uint8_t  seq;             // 偏移 27，0-255 循环自增，用于超时重发去重
    uint32_t counter;         // 偏移 28，本地执行计数
};
#pragma pack(pop)

// 编译期就把"布局错了"这件事拦住，而不是等联调时字段错位
static_assert(sizeof(FrameHead) == kHeadSize, "帧头必须是 32 字节，检查 pack(1)");
static_assert(offsetof(FrameHead, total_len)      == 4,  "total_len 偏移错");
static_assert(offsetof(FrameHead, device_model)   == 6,  "device_model 偏移错");
static_assert(offsetof(FrameHead, utc_ms)         == 8,  "utc_ms 偏移错");
static_assert(offsetof(FrameHead, msg_id)         == 16, "msg_id 偏移错");
static_assert(offsetof(FrameHead, ext_msg_id)     == 18, "ext_msg_id 偏移错");
static_assert(offsetof(FrameHead, device_id)      == 20, "device_id 偏移错");
static_assert(offsetof(FrameHead, ext_device_id)  == 22, "ext_device_id 偏移错");
static_assert(offsetof(FrameHead, reserved)       == 24, "reserved 偏移错");
static_assert(offsetof(FrameHead, checksum_mode)  == 26, "checksum_mode 偏移错");
static_assert(offsetof(FrameHead, seq)            == 27, "seq 偏移错");
static_assert(offsetof(FrameHead, counter)        == 28, "counter 偏移错");

// 报文 ID 转可读名字，日志和抓包对照都用它
const char* msgName(uint16_t id);

}  // namespace radar::proto
