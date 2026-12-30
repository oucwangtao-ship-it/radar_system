#include "radar_sim.h"

#include <QDateTime>

#include <algorithm>
#include <cmath>

#include "protocol/codec.h"
#include "protocol/messages.h"

namespace radar::sim {

using proto::MSG_CMD_DEPLOY;
using proto::MSG_CMD_SEARCH;
using proto::MSG_CMD_STANDBY;
using proto::MSG_CMD_TRACK;
using proto::MSG_IP_CFG;
using proto::MSG_POS_CFG;
using proto::MSG_POS_FB;
using proto::MSG_QUERY_STATUS;
using proto::MSG_SILENCE_CFG;
using proto::MSG_SILENCE_FB;
using proto::MSG_STATUS;
using proto::MSG_TRACK;

namespace {

qint64 nowMs() { return QDateTime::currentMSecsSinceEpoch(); }
constexpr double kPi = 3.14159265358979323846;
constexpr double kMetersPerDegLat = 111320.0;
constexpr float  kDetectRangeM    = 15000.0f;
constexpr float  kMinRangeM       = 500.0f;

float wrapDeg(float v) {
    v = std::fmod(v, 360.0f);
    return (v < 0.0f) ? (v + 360.0f) : v;
}

float defaultAngularSpeed(uint16_t id) {
    // 与确定性想定保持一致：id = 1001 + i 时角速度为 0.5 + (i % 4) * 0.3
    return 0.5f + static_cast<float>((static_cast<int>(id) - 1001) % 4) * 0.3f;
}

// 连续子网掩码：前面全是 1、后面全是 0（0 与 0xFFFFFFFF 亦合法）
bool validMask(uint32_t m) {
    const uint32_t inv = ~m;
    return (inv & (inv + 1u)) == 0u;
}

bool validIp4Tuple(const proto::Ip4Tuple& t) {
    return validMask(t.mask) &&
           (t.gateway == 0 || (t.ip & t.mask) == (t.gateway & t.mask)) &&
           t.port >= 1 && t.port <= 65535;
}

}  // namespace

RadarSim::RadarSim(qint64 dedupWindowMs, int targetCount)
    : dedupWindowMs_(dedupWindowMs) {
    // 确定性目标想定（固定初值、无随机数），便于 3-run 复现与 5 分钟连续统计。
    // 初距 [1500, 13500] m，初方位覆盖 0~360 且含穿过 30°–60° 静默区的目标。
    const int n = std::clamp(targetCount, 1, 64);
    targets_.reserve(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) {
        Target t{};
        t.id            = static_cast<uint16_t>(1001 + i);
        t.range         = 1500.0f + static_cast<float>((i * 1200) % 12000);
        t.azimuth       = wrapDeg(15.0f + static_cast<float>(i) * 29.0f);
        t.elevation     = 2.0f + static_cast<float>(i % 7) * 1.5f;
        // 前 3 批为逼近目标（径向速度为负，course = azimuth+180 正对我方），
        // 其余为远离目标：让威胁排序三档（高/中/低）在真态势下有可解释的分布。
        t.radialSpeed   = (i < 3)
                              ? -(8.0f + static_cast<float>(i) * 3.0f)
                              :  (8.0f + static_cast<float>(i % 5) * 3.0f);
        t.angularSpeed  = defaultAngularSpeed(t.id);
        t.alt           = 80.0f + static_cast<float>(i) * 25.0f;
        t.intensity     = -10.0f - static_cast<float>(i) * 0.5f;
        t.targetType    = static_cast<uint8_t>(i % 6);
        t.targetSize    = static_cast<uint8_t>(i % 4);
        targets_.push_back(t);
    }
}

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

    // 只认本仿真器实现的命令与查询；其余报文不产生应答
    switch (msg_id) {
        case MSG_CMD_STANDBY:  // 0x1003
        case MSG_CMD_SEARCH:   // 0x1004
        case MSG_CMD_TRACK:    // 0x1005
        case MSG_CMD_DEPLOY:   // 0x1008
        case MSG_QUERY_STATUS: // 0xF001
        case MSG_POS_CFG:      // 0x2011
        case MSG_IP_CFG:       // 0x2081
        case MSG_SILENCE_CFG:  // 0x2091
            break;
        default:
            out.isCommand = false;
            return out;
    }
    out.isCommand = true;

    // DEF-003 / DEF-005：按 msg_id 取期望载荷长度，与 ieye_a 结构体逐字节一致
    std::size_t expectLen = sizeof(proto::CommandPayload);
    switch (msg_id) {
        case MSG_CMD_TRACK:    expectLen = sizeof(proto::TrackCmdPayload);    break;
        case MSG_QUERY_STATUS: expectLen = sizeof(proto::QueryPayload);       break;
        case MSG_POS_CFG:      expectLen = sizeof(proto::PositionPayload);    break;
        case MSG_IP_CFG:       expectLen = sizeof(proto::IpConfigPayload);    break;
        case MSG_SILENCE_CFG:  expectLen = sizeof(proto::SilenceZonePayload); break;
        default:               break;
    }
    if (payload == nullptr || payloadLen != expectLen) {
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
    switch (msg_id) {
        case MSG_QUERY_STATUS: {
            proto::QueryPayload q{};
            if (!proto::asBytes(payload, payloadLen, q) ||
                (q.query_msg_id != MSG_SILENCE_FB && q.query_msg_id != MSG_POS_FB)) {
                out.result = -1;
                note       = "不支持的查询项";
            } else {
                out.result        = 1;
                out.feedbackMsgId = q.query_msg_id;
                note              = "查询回读";
            }
            break;
        }
        case MSG_IP_CFG: {
            proto::IpConfigPayload p{};
            // 0x2082 按 CR-004 待教师确认，暂不实现反馈报文；应答统一走 0xF000。
            // 配置仅保存在仿真器内存态并提示"需下电重启生效"，绝不修改本机网卡。
            if (!proto::asBytes(payload, payloadLen, p) ||
                (p.mode != 0x00 && p.mode != 0x01) ||
                p.dsp_id > 7 || !validIp4Tuple(p.dsp_now)) {
                out.result = -1;
                note       = "IP 配置非法（模式/DSP/掩码/网关/端口）";
            } else {
                ipConfig_ = p;
                out.result = 1;
                note       = "IP 配置已接收，需下电重启生效";
            }
            break;
        }
        case MSG_SILENCE_CFG: {
            proto::SilenceZonePayload z{};
            if (!proto::asBytes(payload, payloadLen, z) ||
                z.start_001deg > 36000 || z.end_001deg > 36000) {
                out.result = -1;
                note       = "静默区角度越界";
            } else {
                silenceStart_     = z.start_001deg;
                silenceEnd_       = z.end_001deg;
                out.result        = 1;
                out.feedbackMsgId = MSG_SILENCE_FB;
                note              = "静默区已更新";
            }
            break;
        }
        case MSG_POS_CFG: {
            proto::PositionPayload p{};
            if (!proto::asBytes(payload, payloadLen, p) ||
                p.lon < -180.0 || p.lon > 180.0 || p.lat < -90.0 || p.lat > 90.0) {
                out.result = -1;
                note       = "雷达位置越界";
            } else {
                lon_              = p.lon;
                lat_              = p.lat;
                alt_              = p.alt;
                out.result        = 1;
                out.feedbackMsgId = MSG_POS_FB;
                note              = "雷达位置已更新";
            }
            break;
        }
        default:
            if (msg_id == MSG_CMD_TRACK) {
                // 0x1005 是 41 B 的独立字段表（含批号与 5 个目标参数），
                // 不能像普通 17 B 命令那样只取 payload[0]。
                proto::TrackCmdPayload cmd{};
                if (!proto::asBytes(payload, payloadLen, cmd)) {
                    out.result = -1;
                    note       = "跟踪命令解析失败";
                } else {
                    out.result = applyTrackCommand(cmd, &note);
                }
            } else {
                out.result = applyCommand(msg_id, payload[0], &note);
            }
            break;
    }
    out.note = note;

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

        // MSG_CMD_TRACK 走 applyTrackCommand（41 B 独立字段表），不在此分支处理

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

int8_t RadarSim::applyTrackCommand(const proto::TrackCmdPayload& cmd, const char** note) {
    const bool startTrack = (cmd.task_type == 0x01);
    if (!startTrack) {  // 取消跟踪：机扫雷达自动回搜索，并解除命令锁定
        if (state_ != WorkState::STATE_TRACK) {
            *note = "当前不在跟踪，取消失败";
            return -1;
        }
        for (Target& t : targets_) {
            if (t.id == trackedBatch_) {
                t.commandedCourse = -1.0f;
                t.angularSpeed    = defaultAngularSpeed(t.id);
            }
        }
        trackedBatch_ = 0;
        state_        = WorkState::STATE_SEARCH;
        *note         = "取消跟踪，回到搜索";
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

    // 协议字段表：distance/azimuth/elevation/course/speed 为 0 表示忽略；
    // batch_no 非 0 指定被跟踪批号，若想定中没有该批号则拒绝，不静默吞参数。
    Target* target = nullptr;
    if (cmd.batch_no != 0) {
        for (Target& t : targets_) {
            if (t.id == cmd.batch_no) {
                target = &t;
                break;
            }
        }
        if (target == nullptr) {
            *note = "目标批号不存在";
            return -1;
        }
    }

    // 全部参数先校验，通过后才改状态机与目标，保证失败时原子回滚
    if (cmd.distance != 0.0f && (cmd.distance < kMinRangeM || cmd.distance > kDetectRangeM)) {
        *note = "跟踪距离越界";
        return -1;
    }
    if (cmd.azimuth != 0.0f && (cmd.azimuth < 0.0f || cmd.azimuth >= 360.0f)) {
        *note = "跟踪方位越界";
        return -1;
    }
    if (cmd.elevation != 0.0f && (cmd.elevation < -90.0f || cmd.elevation > 90.0f)) {
        *note = "跟踪俯仰越界";
        return -1;
    }
    if (cmd.course != 0.0f && (cmd.course < 0.0f || cmd.course >= 360.0f)) {
        *note = "跟踪航向越界";
        return -1;
    }
    if (cmd.speed < 0.0f || cmd.speed > 1000.0f) {
        *note = "跟踪速度越界";
        return -1;
    }

    // 航向相对"目标->雷达"连线的夹角 <90° 判为逼近，径向速度取负
    const auto radialSign = [](float courseDeg, float azDeg) -> float {
        const double toRadar = wrapDeg(azDeg + 180.0f) * kPi / 180.0;
        const double course  = courseDeg * kPi / 180.0;
        return std::cos(course - toRadar) > 0.0 ? -1.0f : 1.0f;
    };

    if (target != nullptr) {
        if (cmd.distance != 0.0f)  target->range     = cmd.distance;
        if (cmd.azimuth != 0.0f)   target->azimuth   = wrapDeg(cmd.azimuth);
        if (cmd.elevation != 0.0f) target->elevation = cmd.elevation;

        const bool hasCourse = (cmd.course != 0.0f);
        const bool hasSpeed  = (cmd.speed  != 0.0f);
        if (hasCourse) {
            target->commandedCourse = cmd.course;
            target->radialSpeed = radialSign(cmd.course, target->azimuth) *
                                  std::fabs(target->radialSpeed);
        }
        if (hasSpeed) {
            const float course = hasCourse
                                     ? cmd.course
                                     : wrapDeg(target->azimuth +
                                               (target->radialSpeed >= 0.0f ? 0.0f : 180.0f));
            target->radialSpeed = radialSign(course, target->azimuth) * cmd.speed;
        }
        // 一旦命令给出位置/运动覆盖，锁定该批号方位不再自行漂移，保证 0x3001 可复现
        if (hasCourse || hasSpeed || cmd.distance != 0.0f ||
            cmd.azimuth != 0.0f || cmd.elevation != 0.0f) {
            target->angularSpeed = 0.0f;
        }
        trackedBatch_ = target->id;
    } else {
        trackedBatch_ = 0;
    }

    state_ = WorkState::STATE_TRACK;
    *note  = trackedBatch_ ? "转入跟踪（已应用目标参数）" : "转入跟踪";
    return 1;
}

bool RadarSim::inSilenceZone(float azimuthDeg) const {
    if (silenceStart_ == 0 && silenceEnd_ == 0) return false;
    const int a = static_cast<int>(azimuthDeg * 100.0f + 0.5f) % 36000;
    if (silenceStart_ <= silenceEnd_) {
        return a >= silenceStart_ && a <= silenceEnd_;
    }
    // 跨 0° 的环形静默区
    return a >= silenceStart_ || a <= silenceEnd_;
}

void RadarSim::step(qint64 dtMs) {
    if (dtMs <= 0 || !deployed_) return;
    elapsedMs_ += dtMs;
    const double dt = static_cast<double>(dtMs) / 1000.0;
    for (Target& t : targets_) {
        t.range = t.range + static_cast<float>(t.radialSpeed * dt);
        if (t.range > kDetectRangeM) {
            t.range       = kDetectRangeM;
            t.radialSpeed = -std::fabs(t.radialSpeed);
        } else if (t.range < kMinRangeM) {
            t.range       = kMinRangeM;
            t.radialSpeed = std::fabs(t.radialSpeed);
        }
        t.azimuth = wrapDeg(t.azimuth + static_cast<float>(t.angularSpeed * dt));
    }
}

void RadarSim::fillStatus(proto::StatusPayload& out) const {
    out = proto::StatusPayload{};
    out.work_state        = state_;
    out.detect_range_m    = static_cast<uint16_t>(kDetectRangeM);
    out.ins_valid         = 1;
    out.sim_enabled       = 1;
    out.retracted         = deployed_ ? 0 : 1;
    out.driving           = 0;
    out.radar_lon         = lon_;
    out.radar_lat         = lat_;
    out.radar_alt         = alt_;
    out.yaw               = 0.0f;
    out.pitch             = 0.0f;
    out.roll              = 0.0f;
    out.freq_ghz          = 15.80f;
    out.antenna_power     = deployed_ ? 3 : 0;
    out.silence_start_001deg = silenceStart_;
    out.silence_end_001deg   = silenceEnd_;
}

std::vector<proto::TrackPayload> RadarSim::tracks() const {
    std::vector<proto::TrackPayload> out;
    if (!deployed_ || state_ == WorkState::STATE_STANDBY ||
        state_ == WorkState::STATE_INIT || state_ == WorkState::STATE_CALIB) {
        return out;
    }
    const double metersPerDegLon = kMetersPerDegLat *
                                  std::cos(lat_ * kPi / 180.0);
    out.reserve(targets_.size());
    for (const Target& t : targets_) {
        if (inSilenceZone(t.azimuth)) continue;

        const double horiz = t.range * std::cos(t.elevation * static_cast<float>(kPi / 180.0));
        const double azRad = t.azimuth * kPi / 180.0;
        // 相对正北顺时针：北向分量 cos(az)，东向分量 sin(az)
        const double dLat = horiz * std::cos(azRad) / kMetersPerDegLat;
        const double dLon = (metersPerDegLon > 1.0)
                                ? (horiz * std::sin(azRad) / metersPerDegLon)
                                : 0.0;

        proto::TrackPayload msg{};
        msg.ins_valid   = 1;
        msg.radar_lon   = lon_;
        msg.radar_lat   = lat_;
        msg.radar_alt   = alt_;

        proto::TrackInfo& p     = msg.track;
        p.track_id              = t.id;
        p.lon                   = lon_ + dLon;
        p.lat                   = lat_ + dLat;
        p.alt                   = t.alt;
        p.range                 = t.range;
        p.azimuth               = t.azimuth;
        p.elevation             = t.elevation;
        const double tangential = t.range * kPi / 180.0 * t.angularSpeed;
        p.speed                 = static_cast<float>(
            std::hypot(static_cast<double>(t.radialSpeed), tangential));
        p.course                = (t.commandedCourse >= 0.0f)
                                      ? t.commandedCourse
                                      : wrapDeg(t.azimuth +
                                                (t.radialSpeed >= 0.0f ? 0.0f : 180.0f));
        p.intensity             = t.intensity;
        p.target_type           = t.targetType;
        p.target_size           = t.targetSize;
        p.point_type            = 0;  // 检测点
        p.track_type            = (state_ == WorkState::STATE_TRACK) ? 2 : 1;
        p.lost_count            = 0;
        p.quality               = 90;
        p.raw_distance          = t.range;
        p.raw_azimuth           = t.azimuth;
        p.raw_elevation         = t.elevation;
        out.push_back(msg);
    }
    return out;
}

}  // namespace radar::sim
