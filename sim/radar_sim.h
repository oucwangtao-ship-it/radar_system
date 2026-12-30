#pragma once
// ---------------------------------------------------------------------------
// 雷达状态机 + 命令应答 + 主动态势上报
// 职责边界：这里只做"收到命令 -> 判断能不能执行 -> 给结果"和目标运动模型，不碰 socket。
// 收发留给 main.cpp，这样状态机可以单独测试，不用起网络。
// ---------------------------------------------------------------------------
#include <QtGlobal>

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "protocol/frame.h"
#include "protocol/messages.h"

namespace radar::sim {

using proto::WorkState;

// 一条命令的处理结果，直接决定 0xF000 应答里的 result 字段
struct CommandOutcome {
    bool        isCommand = false;  // 是不是需要应答的命令/查询报文
    int8_t      result    = 0;      // 0 仅收到 / 1 成功 / 负数失败
    bool        duplicate = false;  // 是否被判为超时重发的重复包
    uint16_t    feedbackMsgId = 0;  // 追加反馈报文 ID（0x2092 / 0x2012），0 表示无
    const char* note      = "";     // 给日志用的一句话
};

class RadarSim {
public:
    // dedupWindowMs：多长时间内相同的 (device_id, msg_id, seq) 视为"同一条命令的重发"
    // targetCount：加载的目标批数，默认 12（≥10，满足 TC-E2E-013）
    explicit RadarSim(qint64 dedupWindowMs = 3000, int targetCount = 12);

    // 处理一帧报文。payload 指向去掉帧头和校验位后的载荷。
    CommandOutcome onMessage(uint16_t device_id, uint8_t seq, uint16_t msg_id,
                             const uint8_t* payload, std::size_t payloadLen);

    WorkState state() const { return state_; }
    bool deployed() const { return deployed_; }
    const char* stateName() const;

    // 主动上报：每 100 ms（10 Hz）推进一步目标运动，返回本拍应上报的 0x3001 载荷
    void step(qint64 dtMs);
    void fillStatus(proto::StatusPayload& out) const;
    std::vector<proto::TrackPayload> tracks() const;

    // 配置回读（0x2092 / 0x2012）
    uint16_t silenceStart() const { return silenceStart_; }
    uint16_t silenceEnd() const { return silenceEnd_; }
    double radarLon() const { return lon_; }
    double radarLat() const { return lat_; }
    float radarAlt() const { return alt_; }
    int targetCount() const { return static_cast<int>(targets_.size()); }
    uint16_t trackedBatch() const { return trackedBatch_; }
    const proto::IpConfigPayload& ipConfig() const { return ipConfig_; }

private:
    struct Target {
        uint16_t id;            // 航迹批号
        float    range;         // 斜距，米
        float    azimuth;       // 方位角，0~360，相对正北顺时针
        float    elevation;     // 俯仰角，度
        float    radialSpeed;   // 径向速度，m/s
        float    angularSpeed;  // 方位角变化率，度/秒
        float    alt;           // 目标海拔，米
        float    intensity;     // 强度，dB
        uint8_t  targetType;
        uint8_t  targetSize;
        float    commandedCourse = -1.0f;  // <0 表示按径向速度推导；≥0 为 0x1005 指定的航向
    };

    int8_t applyCommand(uint16_t msg_id, uint8_t taskType, const char** note);
    int8_t applyTrackCommand(const proto::TrackCmdPayload& cmd, const char** note);
    bool inSilenceZone(float azimuthDeg) const;

    struct CmdRecord {
        qint64   at        = -1;  // 上次执行的时刻，-1 表示没执行过
        int8_t   result    = 0;
        uint8_t  seq       = 0;   // 以下三项共同构成去重键
        uint16_t msg_id    = 0;   // 3 秒内同 seq 不同 msg_id 不能互相吞掉（DEF-002）
        uint16_t device_id = 0;   // 不同设备来源互不影响
    };

    // 环形表按三元组查找，避免单槽位在"同 seq 不同命令交错"时互相覆盖
    static constexpr std::size_t kDedupSlots = 64;
    std::array<CmdRecord, kDedupSlots> recent_{};
    std::size_t nextSlot_ = 0;

    WorkState state_    = WorkState::STATE_STANDBY;  // 上电初始化完默认待机
    bool      deployed_ = true;                      // 仿真器默认已展开
    qint64    dedupWindowMs_ = 3000;

    std::vector<Target> targets_;
    double   lon_          = 117.123456;  // 雷达经度（内存态，命令行/配置可改）
    double   lat_          = 31.123456;   // 雷达纬度
    float    alt_          = 50.0f;       // 雷达海拔，米
    uint16_t silenceStart_ = 0;           // [0,36000]，单位 0.01 度，0/0 表示无静默区
    uint16_t silenceEnd_   = 0;
    uint16_t trackedBatch_ = 0;           // 0x1005 指定的被跟踪批号，0 表示未指定
    proto::IpConfigPayload ipConfig_{};   // 0x2081 接收的 IP 配置（内存态，不下发真实网卡）
    qint64   elapsedMs_    = 0;
};

}  // namespace radar::sim
