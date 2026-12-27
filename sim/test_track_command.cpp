// 0x1005 跟踪命令参数生效单测：整包经协议内核编解码，状态机不启网络
#include "radar_sim.h"

#include "protocol/codec.h"
#include "protocol/frame.h"
#include "protocol/messages.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace {

namespace proto = radar::proto;
using radar::sim::CommandOutcome;
using radar::sim::RadarSim;

int g_passed = 0;
int g_failed = 0;

void check(bool cond, const char* expr, int line) {
    if (cond) {
        ++g_passed;
    } else {
        ++g_failed;
        std::printf("[FAIL] line %d: %s\n", line, expr);
    }
}

#define CHECK(expr) check((expr), #expr, __LINE__)

bool near(float a, float b, float eps = 0.01f) {
    return std::fabs(a - b) <= eps;
}

proto::TrackCmdPayload makeCmd(uint8_t task, uint32_t batch = 0, float distance = 0.0f,
                               float azimuth = 0.0f, float elevation = 0.0f,
                               float course = 0.0f, float speed = 0.0f) {
    proto::TrackCmdPayload cmd{};
    cmd.task_type = task;
    cmd.batch_no  = batch;
    cmd.distance  = distance;
    cmd.azimuth   = azimuth;
    cmd.elevation = elevation;
    cmd.course    = course;
    cmd.speed     = speed;
    return cmd;
}

CommandOutcome sendCmd(RadarSim& sim, uint8_t seq, const proto::TrackCmdPayload& cmd,
                       std::size_t* frameLen = nullptr) {
    uint8_t buf[256]{};
    const std::size_t n = proto::encodeMsg(proto::MSG_CMD_TRACK, cmd, seq, seq,
                                           buf, sizeof(buf), proto::ChecksumMode::CHECK_SUM,
                                           0x3881, 1700000000000ULL);
    if (frameLen != nullptr) *frameLen = n;
    if (n == 0) return CommandOutcome{};
    proto::PacketView view{};
    if (!proto::decode(buf, n, view)) return CommandOutcome{};
    return sim.onMessage(view.head.device_id, view.head.seq, view.head.msg_id,
                         view.payload, view.payload_len);
}

// 注意：sim.tracks() 返回临时 vector，指针必须绑定到活着的快照，不能直接用临时值取地址
const proto::TrackPayload* findTrack(const std::vector<proto::TrackPayload>& tracks,
                                     uint16_t id) {
    for (const proto::TrackPayload& t : tracks) {
        if (t.track.track_id == id) return &t;
    }
    return nullptr;
}

CommandOutcome sendPlain(RadarSim& sim, uint8_t seq, uint16_t msg_id, uint8_t task = 1) {
    proto::CommandPayload p{};
    p.task_type = task;
    uint8_t buf[256]{};
    const std::size_t n = proto::encodeMsg(msg_id, p, seq, seq, buf, sizeof(buf),
                                           proto::ChecksumMode::CHECK_SUM, 0x3881,
                                           1700000000000ULL);
    proto::PacketView view{};
    if (n == 0 || !proto::decode(buf, n, view)) return CommandOutcome{};
    return sim.onMessage(view.head.device_id, view.head.seq, view.head.msg_id,
                         view.payload, view.payload_len);
}

}  // namespace

int main() {
    // 1. 协议布局与整包长度：0x1005 必须是 75 B（载荷 41 B）
    {
        RadarSim sim(3000, 12);
        std::size_t len = 0;
        const auto out = sendCmd(sim, 1, makeCmd(0x01), &len);
        CHECK(len == 75);
        CHECK(out.isCommand && out.result == -1);  // 待机直接跟踪仍须拒绝
        CHECK(sim.state() == proto::WorkState::STATE_STANDBY);

        // 载荷长度不是 41 B 时按 DEF-003 拒绝
        const std::vector<uint8_t> shortPayload(40, 0);
        const auto bad = sim.onMessage(0x3881, 2, proto::MSG_CMD_TRACK,
                                       shortPayload.data(), shortPayload.size());
        CHECK(bad.isCommand && bad.result == -1);
    }

    // 2. 无可选参数（batch_no=0、5 个 float 全 0）：兼容既有状态机行为
    {
        RadarSim sim(3000, 12);
        CHECK(sendPlain(sim, 1, proto::MSG_CMD_SEARCH).result == 1);
        const auto out = sendCmd(sim, 2, makeCmd(0x01));
        CHECK(out.result == 1);
        CHECK(sim.state() == proto::WorkState::STATE_TRACK);
        CHECK(sim.trackedBatch() == 0);
    }

    // 3. 指定批号 + 全部 5 个目标参数：0x3001 中必须真正生效
    {
        RadarSim sim(3000, 12);
        CHECK(sendPlain(sim, 1, proto::MSG_CMD_SEARCH).result == 1);
        const auto beforeTracks = sim.tracks();
        const auto before = findTrack(beforeTracks, 1002);
        CHECK(before != nullptr);
        const float oldRange = before->track.range;

        // 批号 1002 初始方位由想定决定；给 course=225° 与 azimuth=45° 形成正对逼近
        const auto out = sendCmd(sim, 2, makeCmd(0x01, 1002, 2000.0f, 45.0f,
                                                 5.0f, 225.0f, 30.0f));
        CHECK(out.result == 1);
        CHECK(sim.state() == proto::WorkState::STATE_TRACK);
        CHECK(sim.trackedBatch() == 1002);

        const auto afterTracks = sim.tracks();
        const auto t = findTrack(afterTracks, 1002);
        CHECK(t != nullptr);
        if (t != nullptr) {
            CHECK(near(t->track.range, 2000.0f));
            CHECK(near(t->track.azimuth, 45.0f));
            CHECK(near(t->track.elevation, 5.0f));
            CHECK(near(t->track.course, 225.0f));
            CHECK(near(t->track.speed, 30.0f));       // 方位锁定后 tangential=0，速度精确等于命令值
            CHECK(t->track.track_type == 2);          // 跟踪态航迹类型
        }
        // 其他批号不受影响
        const auto other = findTrack(afterTracks, 1003);
        CHECK(other != nullptr && near(other->track.range,
                                       1500.0f + static_cast<float>((2 * 1200) % 12000)));
        CHECK(!near(findTrack(afterTracks, 1002)->track.range, oldRange));

        // 命令锁定后 step 不漂移方位，距离按径向速度逼近（225° 正对 45° 方位）
        sim.step(100);
        const auto movedTracks = sim.tracks();
        const auto moved = findTrack(movedTracks, 1002);
        CHECK(near(moved->track.azimuth, 45.0f));
        CHECK(near(moved->track.range, 1997.0f));     // 30 m/s × 0.1 s
    }

    // 4. course 决定逼近/远离符号
    {
        RadarSim sim(3000, 12);
        CHECK(sendPlain(sim, 1, proto::MSG_CMD_SEARCH).result == 1);
        // azimuth=90° -> toRadar=270°；course=270° 正对逼近，course=90° 背离
        CHECK(sendCmd(sim, 2, makeCmd(0x01, 1001, 0.0f, 90.0f, 0.0f, 270.0f, 20.0f)).result == 1);
        CHECK(near(findTrack(sim.tracks(), 1001)->track.range, 1500.0f));
        sim.step(100);
        CHECK(near(findTrack(sim.tracks(), 1001)->track.range, 1498.0f));

        CHECK(sendCmd(sim, 3, makeCmd(0x01, 1001, 0.0f, 0.0f, 0.0f, 90.0f, 20.0f)).result == 1);
        const auto tracks1 = sim.tracks();
        CHECK(near(findTrack(tracks1, 1001)->track.course, 90.0f));
        sim.step(100);
        CHECK(near(findTrack(sim.tracks(), 1001)->track.range, 1500.0f));
    }

    // 5. 非法参数原子拒绝：状态机与目标都不被改动
    {
        RadarSim sim(3000, 12);
        CHECK(sendPlain(sim, 1, proto::MSG_CMD_SEARCH).result == 1);
        const float baseRange = findTrack(sim.tracks(), 1001)->track.range;

        CHECK(sendCmd(sim, 2, makeCmd(0x01, 9999)).result == -1);  // 批号不存在
        CHECK(sim.state() == proto::WorkState::STATE_SEARCH);
        CHECK(sendCmd(sim, 3, makeCmd(0x01, 1001, 100.0f)).result == -1);   // 距离越界
        CHECK(sendCmd(sim, 4, makeCmd(0x01, 1001, 0.0f, 360.0f)).result == -1);  // 方位越界
        CHECK(sendCmd(sim, 5, makeCmd(0x01, 1001, 0.0f, 0.0f, -91.0f)).result == -1);  // 俯仰越界
        CHECK(sendCmd(sim, 6, makeCmd(0x01, 1001, 0.0f, 0.0f, 0.0f, 400.0f)).result == -1);  // 航向越界
        CHECK(sendCmd(sim, 7, makeCmd(0x01, 1001, 0.0f, 0.0f, 0.0f, 0.0f, -1.0f)).result == -1);  // 负速度
        CHECK(sim.state() == proto::WorkState::STATE_SEARCH);
        CHECK(sim.trackedBatch() == 0);
        CHECK(near(findTrack(sim.tracks(), 1001)->track.range, baseRange));
    }

    // 6. 取消跟踪：回搜索并解除命令锁定，恢复自主运动
    {
        RadarSim sim(3000, 12);
        CHECK(sendPlain(sim, 1, proto::MSG_CMD_SEARCH).result == 1);
        CHECK(sendCmd(sim, 2, makeCmd(0x01, 1002, 2000.0f, 45.0f,
                                      5.0f, 225.0f, 30.0f)).result == 1);
        CHECK(sim.trackedBatch() == 1002);
        const auto cancel = sendCmd(sim, 3, makeCmd(0x00));
        CHECK(cancel.result == 1);
        CHECK(sim.state() == proto::WorkState::STATE_SEARCH);
        CHECK(sim.trackedBatch() == 0);
        sim.step(100);
        CHECK(findTrack(sim.tracks(), 1002)->track.azimuth > 45.0f);  // 恢复方位漂移
        CHECK(sendCmd(sim, 4, makeCmd(0x00)).result == -1);     // 重复取消应失败
    }

    // 7. 三元组去重仍然生效：同 (device_id, msg_id, seq) 3 秒内不重复执行
    {
        RadarSim sim(3000, 12);
        CHECK(sendPlain(sim, 1, proto::MSG_CMD_SEARCH).result == 1);
        const auto first = sendCmd(sim, 20, makeCmd(0x01, 1001, 3000.0f));
        CHECK(first.result == 1 && !first.duplicate);
        const auto dup = sendCmd(sim, 20, makeCmd(0x01, 1001, 9000.0f));
        CHECK(dup.result == 1 && dup.duplicate);
        CHECK(near(findTrack(sim.tracks(), 1001)->track.range, 3000.0f));  // 第二次参数未生效
    }

    std::printf("----------------------------------------\n");
    std::printf("通过 %d 项，失败 %d 项\n", g_passed, g_failed);
    if (g_failed == 0) {
        std::printf("0x1005 跟踪命令参数自测：全部通过\n");
        return 0;
    }
    return 1;
}
