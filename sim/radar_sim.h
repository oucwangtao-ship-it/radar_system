#pragma once
// ---------------------------------------------------------------------------
// 雷达状态机 + 命令应答
// 职责边界：这里只做"收到命令 -> 判断能不能执行 -> 给结果"，不碰 socket。
// 收发留给 main.cpp，这样状态机可以单独测试，不用起网络。
// ---------------------------------------------------------------------------
#include <QtGlobal>

#include <array>
#include <cstddef>
#include <cstdint>

#include "protocol/frame.h"

namespace radar::sim {

using proto::WorkState;

// 一条命令的处理结果，直接决定 0xF000 应答里的 result 字段
struct CommandOutcome {
    bool        isCommand = false;  // 是不是需要应答的命令报文
    int8_t      result    = 0;      // 0 仅收到 / 1 成功 / 负数失败
    bool        duplicate = false;  // 是否被判为超时重发的重复包
    const char* note      = "";     // 给日志用的一句话
};

class RadarSim {
public:
    // dedupWindowMs：多长时间内相同的 (device_id, msg_id, seq) 视为"同一条命令的重发"
    explicit RadarSim(qint64 dedupWindowMs = 3000);

    // 处理一帧报文。payload 指向去掉帧头和校验位后的载荷。
    CommandOutcome onMessage(uint16_t device_id, uint8_t seq, uint16_t msg_id,
                             const uint8_t* payload, std::size_t payloadLen);

    WorkState state() const { return state_; }
    bool deployed() const { return deployed_; }
    const char* stateName() const;

private:
    int8_t applyCommand(uint16_t msg_id, uint8_t taskType, const char** note);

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
};

}  // namespace radar::sim
