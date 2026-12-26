// protocol.h —— iEye 雷达/指挥中心通信协议（教学版 V1.00.07）
// 归属：成员 A（common/ 目录，其他角色只读引用）
// 规则：强制 1 字节对齐、小端字节序、帧头固定 32 字节
//
// 注意：所有 *Body 结构体 **不包含** 末尾的 uint16 校验位，
//       校验位由 PacketCodec 统一在打包时追加，避免业务代码各写一遍。
#ifndef IEYE_PROTOCOL_H
#define IEYE_PROTOCOL_H

#include <cstddef>
#include <cstdint>

namespace ieye {

// ============================ 常量 ============================
constexpr std::size_t kHeadSize     = 32;   // 协议帧头字节数
constexpr std::size_t kChecksumSize = 2;    // 校验位字节数
constexpr std::size_t kReserveSize  = 16;   // 报文体通用预留区
constexpr uint16_t    kDeviceModel  = 6000; // iEye 教育系列设备型号

constexpr uint8_t kMagic[4] = {0x48, 0x52, 0x47, 0x4B}; // "HRGK"

// 【协议差异 #3】brief 系统概述写"雷达设备ID：80001"，但帧头 dev_id 定义为 uint16，
// 80001 > 65535 装不下。当前约定：按低 16 位 0x3881 填写并在数据字典登记，
// 站会上确认后如改为 uint32 需升版本号 +0.0.1。
constexpr uint16_t kRadarDevId16 = static_cast<uint16_t>(80001 & 0xFFFF); // 0x3881

// ============================ 枚举 ============================
enum ChecksumType : uint8_t {
    kChecksumNone = 0,
    kChecksumSum  = 1,   // 和校验
    kChecksumCrc16 = 2,  // CRC-16/MODBUS
};

// 报文类型标识（帧头 msg_id 字段）
enum MsgId : uint16_t {
    // 通用报文
    kMsgAck        = 0xF000, // 指挥中心命令应答（雷达 -> 指挥中心）
    kMsgQuery      = 0xF001, // 雷达参数查询（指挥中心 -> 雷达）
    // 指挥中心命令
    kMsgCmdInit    = 0x1001,
    kMsgCmdCalib   = 0x1002, // iEye100 不支持
    kMsgCmdStandby = 0x1003,
    kMsgCmdSearch  = 0x1004,
    kMsgCmdTrack   = 0x1005,
    kMsgCmdSim     = 0x1006,
    kMsgCmdPower   = 0x1007,
    kMsgCmdDeploy  = 0x1008,
    kMsgCmdServo   = 0x1009,
    // 工作参数配置 / 反馈
    kMsgPosCfg     = 0x2011,
    kMsgPosFb      = 0x2012,
    kMsgIpCfg      = 0x2081,
    kMsgIpFb       = 0x2082,
    kMsgSilentCfg  = 0x2091,
    kMsgSilentFb   = 0x2092,
    // 工作数据
    kMsgTrack      = 0x3001,
    kMsgStatus     = 0x3002,
};

// 雷达工作状态
enum RadarState : uint8_t {
    kStateInit    = 0x11,
    kStateCalib   = 0x12, // iEye100 不支持
    kStateStandby = 0x13,
    kStateSearch  = 0x14,
    kStateTrack   = 0x15,
};

// 目标类型
enum TargetType : uint8_t {
    kTargetUnknown = 0x00,
    kTargetRotor   = 0x01,
    kTargetFixed   = 0x02,
    kTargetHeli    = 0x03,
    kTargetCivil   = 0x04,
    kTargetCar     = 0x05,
};

// 航迹类型
enum TrackType : uint8_t { kTrackSim = 0, kTrackSearch = 1, kTrackFollow = 2 };

// ============================ 结构体 ============================
#pragma pack(push, 1)

// 标准协议帧头：32 字节
struct FrameHead {
    uint8_t  magic[4];       // +0   固定 "HRGK"
    uint16_t total_len;      // +4   整个数据包字节数（含帧头、报文体、校验位）
    uint16_t device_model;   // +6   设备型号，默认 6000
    uint64_t utc_ms;         // +8   UTC 毫秒时间戳
    uint16_t msg_id;         // +16  报文类型标识
    uint16_t msg_id_ext;     // +18  兼容对端协议 ID，一般填 0
    uint16_t dev_id;         // +20  雷达设备 ID，0 表示忽略
    uint16_t dev_id_ext;     // +22  外部设备 ID，0 表示忽略
    uint16_t reserved;       // +24  保留
    uint8_t  checksum_type;  // +26  0 不校验 / 1 和校验 / 2 CRC-16
    uint8_t  seq;            // +27  报文序号 0-255 循环自增
    uint32_t msg_count;      // +28  本地发送计数
};

// ---- 0xF000 指挥中心命令应答报文 ----
struct AckBody {
    uint16_t cmd_msg_id;  // 被响应的命令报文 ID
    int8_t   result;      // 0 仅收到 / 正数成功 / 负数失败
    uint8_t  reserved[16];
};

// ---- 0xF001 雷达参数查询报文 ----
struct QueryBody {
    uint16_t query_msg_id; // 待查询的报文 ID，雷达用该 ID 的报文响应
    uint8_t  reserved[16];
};

// ---- 0x1003 待机 / 0x1004 搜索 / 0x1001 初始化 / 0x1008 展开撤收 ----
// 这四个报文体在 brief 里都是"任务类型 uint8 + 预留 16B"，故复用同一结构：
//   0x1001 初始化：task_type 未定义，填 0
//   0x1003 待机  ：task_type 填 0
//   0x1004 搜索  ：task_type 填 1（仅任务模式 1 有效）
//   0x1008 展开/撤收：0x01 展开 / 0x00 撤收
// 【差异 #9】0x1007 上下电、0x1009 伺服转停两份报文体在 brief 中缺失结构表，本组不实现。
struct TaskBody {
    uint8_t task_type;    // 待机填 0；搜索填 1（任务模式 1）
    uint8_t reserved[16];
};

// ---- 0x1005 跟踪任务 ----
struct TrackCmdBody {
    uint8_t  task_type;   // 1 跟踪目标 / 0 取消跟踪
    uint32_t batch_no;    // 目标批号
    float    distance;    // 0 忽略
    float    azimuth;     // 0 忽略
    float    elevation;   // 0 忽略
    float    course;      // 0 忽略
    float    speed;       // 0 忽略
    uint8_t  reserved[16];
};

// ---- 0x2091/0x2092 静默区配置/反馈 ----
struct SilentZoneBody {
    uint16_t start;  // [0,36000]，单位 0.01 度，起点顺时针到终点
    uint16_t end;
    uint8_t  reserved[16];
};

// ---- 0x2081/0x2082 雷达 IP 配置/反馈 ----
// 共 8 组四元组：DSP(now/fb)、TCP now/fb、UDP now/fb、客户端 UDP now/fb
struct Ip4Tuple {
    uint32_t ip;      // 例：192.168.1.255 -> 0xC0A801FF
    uint32_t mask;    // 例：255.255.255.0 -> 0xFFFFFF00
    uint32_t gateway;
    uint16_t port;
};

struct IpCfgBody {
    uint8_t  mode;       // 0x00 批量模式 / 0x01 指定模式
    uint8_t  dsp_id;     // DSP 编号，批量模式下雷达忽略
    Ip4Tuple dsp_now;    // 当前 DSP 四元组
    Ip4Tuple dsp_fb;     // 反馈用 DSP 四元组（下发时忽略）
    Ip4Tuple tcp_now;
    Ip4Tuple tcp_fb;
    Ip4Tuple udp_now;
    Ip4Tuple udp_fb;
    Ip4Tuple cli_udp_now; // 客户端 UDP
    Ip4Tuple cli_udp_fb;
    uint8_t  reserved[16];
};

// ---- 0x2011/0x2012 雷达位置配置/反馈 ----
// 【待确认】brief 第 5 章只列了报文 ID，未给出结构表，此处按误差补偿报文中的经纬高定义，
//           需在 S1 站会上作为差异项裁决（见 docs/协议解读与数据字典.md 第 5 节）。
struct PositionBody {
    double   lon;   // 度，-180~180，东正
    double   lat;   // 度，-90~90，北正
    float    alt;   // 米
    uint8_t  reserved[16];
};

// ---- 0x3001 单个航迹信息 ----
struct TrackPoint {
    uint16_t batch_no;      // 航迹批号
    double   lon;
    double   lat;
    float    alt;
    float    distance;      // 雷达与目标直线距离
    float    azimuth;       // 相对正北，顺时针，0~360
    float    elevation;     // 相对水平面，-90~90
    float    speed;         // m/s
    float    course;        // 相对正北，顺时针，0~360
    float    intensity;     // dB
    uint8_t  reserved4[4];
    uint8_t  target_type;   // 见 TargetType
    uint8_t  target_size;   // 0 小 / 1 中 / 2 大 / 3 特大
    uint8_t  point_type;    // 0 检测点 / 1 外推点
    uint8_t  track_type;    // 见 TrackType
    uint8_t  lost_count;    // 连续丢失次数
    uint8_t  quality;       // 航迹质量 0~100
    float    raw_distance;
    float    raw_azimuth;
    float    raw_elevation;
    uint8_t  reserved3[3];
};

// ---- 0x3001 雷达航迹报文（一帧仅 1 个航迹点）----
struct TrackReportBody {
    uint8_t    ins_valid;   // 1 惯导有效 / 0 无效
    double     lon;         // 雷达经度
    double     lat;
    float      alt;
    TrackPoint track;       // struct[1]
    uint8_t    reserved[16];
};

// ---- 0x3002 雷达状态报文 ----
struct StatusReportBody {
    uint8_t  fault[4];        // [0] 硬件故障位；[1:3] 软件故障位
    uint8_t  state;           // 见 RadarState
    uint8_t  reserved0;
    uint16_t detect_range;    // 探测范围，米
    uint8_t  ins_valid;
    uint8_t  sim_on;          // 1 模拟已开启
    uint8_t  retracted;       // 1 已撤收
    uint8_t  driving;         // 1 动态行车
    double   lon;
    double   lat;
    float    alt;
    float    yaw;             // 0~360
    float    pitch;           // -90~90
    float    roll;            // -90~90
    uint8_t  reserved8[8];
    uint8_t  ver_reserved[21];
    uint8_t  sp_reserved[32]; // 信处预留
    float    freq_ghz;        // 默认 15.80
    uint8_t  ant_power;       // 0 待机 / 1 只收 / 2 只发 / 3 收发
    uint8_t  ant_reserved[16];
    uint8_t  ch_reserved[8];
    uint8_t  servo_reserved[16];
    uint16_t silent_start;    // [0,36000]，单位 0.01 度
    uint16_t silent_end;
    uint8_t  reserved12[12];
};

#pragma pack(pop)

// ============================ 偏移/尺寸静态校验 ============================
// 一旦有人改结构体导致布局错位，编译期直接失败 —— 这是 A 保护协议契约的第一道闸门。
static_assert(sizeof(FrameHead) == 32, "FrameHead must be 32 bytes");
static_assert(offsetof(FrameHead, total_len)     == 4,  "head.total_len offset");
static_assert(offsetof(FrameHead, device_model)  == 6,  "head.device_model offset");
static_assert(offsetof(FrameHead, utc_ms)        == 8,  "head.utc_ms offset");
static_assert(offsetof(FrameHead, msg_id)        == 16, "head.msg_id offset");
static_assert(offsetof(FrameHead, checksum_type) == 26, "head.checksum_type offset");
static_assert(offsetof(FrameHead, seq)           == 27, "head.seq offset");
static_assert(offsetof(FrameHead, msg_count)     == 28, "head.msg_count offset");

static_assert(sizeof(AckBody)          == 19,  "AckBody");
static_assert(sizeof(QueryBody)        == 18,  "QueryBody");
static_assert(sizeof(TaskBody)         == 17,  "TaskBody");
static_assert(sizeof(TrackCmdBody)     == 41,  "TrackCmdBody");
static_assert(sizeof(SilentZoneBody)   == 20,  "SilentZoneBody");
static_assert(sizeof(Ip4Tuple)         == 14,  "Ip4Tuple");
static_assert(sizeof(IpCfgBody)        == 130, "IpCfgBody");
static_assert(sizeof(PositionBody)     == 36,  "PositionBody");
static_assert(sizeof(TrackPoint)       == 71,  "TrackPoint");
static_assert(sizeof(TrackReportBody)  == 108, "TrackReportBody");
static_assert(sizeof(StatusReportBody) == 166, "StatusReportBody");

// 整包长度（帧头 + 报文体 + 校验位），供对端做长度自检
constexpr std::size_t packetSize(std::size_t body) { return kHeadSize + body + kChecksumSize; }

} // namespace ieye

#endif // IEYE_PROTOCOL_H
