#include "radar_sim.h"

#include <QDateTime>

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

CommandOutcome RadarSim::onMessage(uint8_t seq, uint16_t msg_id,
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

    // 载荷至少要有一个 task_type 字节，否则是畸形包
    if (payload == nullptr || payloadLen < 1) {
        out.result = -1;
        out.note   = "载荷过短";
        return out;
    }

    // ---- 超时重发去重 ----
    // 指挥中心 1 秒没收到应答会重发，最多 3 次。同一条命令重发时 seq 不变，
    // 所以同一个 seq 在时间窗内再来一次，只回上次的结果，绝不重复执行。
    // （否则"撤收"命令被执行 3 次，或者状态机被打回起点。）
    CmdRecord& rec = recent_[seq];
    const qint64 now = nowMs();
    if (rec.at >= 0 && (now - rec.at) < dedupWindowMs_) {
        out.result    = rec.result;
        out.duplicate = true;
        out.note      = "重发，不重复执行";
        return out;
    }

    const char* note = "";
    out.result = applyCommand(msg_id, payload[0], &note);
    out.note   = note;

    rec.at     = now;
    rec.result = out.result;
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
