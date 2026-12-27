#include "radar_sim.h"

#include <QDateTime>

#include "protocol/messages.h"

namespace radar::sim {

using proto::MSG_CMD_DEPLOY;
using proto::MSG_CMD_SEARCH;
using proto::MSG_CMD_STANDBY;
using proto::MSG_CMD_TRACK;

namespace {

qint64 nowMs() { return QDateTime::currentMSecsSinceEpoch(); }

}  // namespace

RadarSim::RadarSim(qint64 dedupWindowMs) : dedupWindowMs_(dedupWindowMs) {}

const char* RadarSim::stateName() const {
    switch (state_) {
        case WorkState::STATE_INIT:    return "初始化";
        case WorkState::STATE_CALIB:   return "自校准";
        case WorkState::STATE_STANDBY: return "待机";
        case WorkState::STATE_SEARCH:  return "搜索";
        case WorkState::STATE_TRACK:   return "跟踪";
    }
    return "未知";
}

CommandOutcome RadarSim::onMessage(uint16_t device_id, uint8_t seq, uint16_t msg_id,
                                   const uint8_t* payload, std::size_t payloadLen) {
    CommandOutcome out;

    // 只认 0x1001-0x1008 这几条指挥中心命令；其余交给后续步骤处理
    switch (msg_id) {
        case MSG_CMD_STANDBY:  // 0x1003
        case MSG_CMD_SEARCH:   // 0x1004
        case MSG_CMD_TRACK:    // 0x1005
        case MSG_CMD_DEPLOY:   // 0x1008
            break;
        default:
            out.isCommand = false;
            return out;
    }
    out.isCommand = true;

    // DEF-003：按 CommandPayload 完整长度校验（协议内核是当前唯一真源）。
    // 等 A 完成 ieye_a 与 libs/protocol 统一后，0x1005 将变为 41 B 载荷（整包 75 B），
    // 届时改按 msg_id 分支取期望长度即可，这里先守住 17 B 不越界读。
    if (payload == nullptr || payloadLen != sizeof(proto::CommandPayload)) {
        out.result = -1;
        out.note   = "载荷长度不符";
        return out;
    }

    // ---- 超时重发去重 ----
    // 指挥中心 1 秒没收到应答会重发，最多 3 次。同一条命令重发时
    // (device_id, msg_id, seq) 三元组不变，时间窗内只回上次结果，绝不重复执行。
    // DEF-002：仅按 seq 索引会把 3 秒内同 seq 的不同命令误判为重复（TC-E2E-006 已复现）。
    const qint64 now = nowMs();
    for (const CmdRecord& rec : recent_) {
        if (rec.at >= 0 && rec.seq == seq && rec.msg_id == msg_id &&
            rec.device_id == device_id && (now - rec.at) < dedupWindowMs_) {
            out.result    = rec.result;
            out.duplicate = true;
            out.note      = "重发，不重复执行";
            return out;
        }
    }

    const char* note = "";
    out.result = applyCommand(msg_id, payload[0], &note);
    out.note   = note;

    CmdRecord& slot = recent_[nextSlot_];
    nextSlot_       = (nextSlot_ + 1) % recent_.size();
    slot.at         = now;
    slot.result     = out.result;
    slot.seq        = seq;
    slot.msg_id     = msg_id;
    slot.device_id  = device_id;
    return out;
}

int8_t RadarSim::applyCommand(uint16_t msg_id, uint8_t taskType, const char** note) {
    switch (msg_id) {
        case MSG_CMD_STANDBY:
            if (state_ == WorkState::STATE_STANDBY) {
                *note = "已处于待机";
                return 1;
            }
            state_ = WorkState::STATE_STANDBY;
            *note  = "转入待机";
            return 1;

        case MSG_CMD_SEARCH:
            if (!deployed_) {
                *note = "未展开，拒绝搜索";
                return -1;
            }
            if (state_ == WorkState::STATE_SEARCH) {
                *note = "已在搜索";
                return 1;
            }
            state_ = WorkState::STATE_SEARCH;
            *note  = "转入搜索";
            return 1;

        case MSG_CMD_TRACK: {
            const bool startTrack = (taskType == 0x01);
            if (!startTrack) {  // 取消跟踪：机扫雷达自动回搜索
                if (state_ != WorkState::STATE_TRACK) {
                    *note = "当前不在跟踪，取消失败";
                    return -1;
                }
                state_ = WorkState::STATE_SEARCH;
                *note  = "取消跟踪，回到搜索";
                return 1;
            }
            if (!deployed_) {
                *note = "未展开，拒绝跟踪";
                return -1;
            }
            if (state_ != WorkState::STATE_SEARCH && state_ != WorkState::STATE_TRACK) {
                *note = "需先进入搜索才能跟踪";
                return -1;
            }
            state_ = WorkState::STATE_TRACK;
            *note  = "转入跟踪";
            return 1;
        }

        case MSG_CMD_DEPLOY:
            if (taskType == 0x01) {
                deployed_ = true;
                *note     = "展开完成";
                return 1;
            }
            // 撤收：转台回 0 位，必然回到待机
            deployed_ = false;
            state_    = WorkState::STATE_STANDBY;
            *note     = "撤收完成，回到待机";
            return 1;

        default:
            *note = "仿真器未实现该命令";
            return -1;
    }
}

}  // namespace radar::sim
