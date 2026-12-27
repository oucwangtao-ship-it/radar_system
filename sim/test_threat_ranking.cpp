// 威胁排序 V0.1 + 真态势适配器单测（对齐 E 的 35/25/25/15 口径）
#include "live_strike_backend.h"
#include "threat_ranking.h"

#include "protocol/codec.h"

#include <QDateTime>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {

namespace proto = radar::proto;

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

proto::TrackPayload makeTrack(uint16_t id, float range, float azimuth,
                              float speed, float alt, float course) {
    proto::TrackPayload msg{};
    msg.ins_valid = 1;
    msg.track.track_id = id;
    msg.track.range    = range;
    msg.track.azimuth  = azimuth;
    msg.track.speed    = speed;
    msg.track.alt      = alt;
    msg.track.course   = course;
    msg.track.target_type = radar::ui::kTargetRotor;
    return msg;
}

std::vector<uint8_t> encodeTrack(const proto::TrackPayload& tp, uint8_t seq = 1) {
    std::vector<uint8_t> buf(proto::kMaxPacket);
    const std::size_t n = proto::encodeMsg(proto::MSG_TRACK, tp, seq, seq,
                                           buf.data(), buf.size(),
                                           proto::ChecksumMode::CHECK_SUM, 0,
                                           1700000000000ULL);
    buf.resize(n);
    return buf;
}

}  // namespace

int main() {
    using namespace radar::sim;
    using radar::ui::threatLevelLabel;

    // 1. 四维满分与总分上限：正对逼近（course = azimuth + 180）
    {
        auto t = scoreTrack(makeTrack(1001, 0.0f, 30.0f, 60.0f, 0.0f, 210.0f));
        CHECK(std::abs(t.score_range   - 35.0) < 1e-9);
        CHECK(std::abs(t.score_speed   - 25.0) < 1e-9);
        CHECK(std::abs(t.score_heading - 25.0) < 1e-9);
        CHECK(std::abs(t.score_alt     - 15.0) < 1e-9);
        CHECK(std::abs(t.score_total   - 100.0) < 1e-9);
        CHECK(threatLevelLabel(t.score_total) == QStringLiteral("高"));
        CHECK(t.alive);
    }

    // 2. 背离目标（course = azimuth）航向分为 0，与逼近形成语义差异
    {
        const auto approach = scoreTrack(makeTrack(1001, 3000.0f, 45.0f, 30.0f, 200.0f, 225.0f));
        const auto receding = scoreTrack(makeTrack(1001, 3000.0f, 45.0f, 30.0f, 200.0f,  45.0f));
        CHECK(approach.score_heading == 25.0);
        CHECK(receding.score_heading == 0.0);
        CHECK(approach.score_total > receding.score_total);
    }

    // 3. 单调性：距离越近、速度越快、高度越低，对应分项越高
    {
        CHECK(scoreTrack(makeTrack(1, 1000.0f, 0.0f, 30.0f, 100.0f, 180.0f)).score_range >
              scoreTrack(makeTrack(2, 9000.0f, 0.0f, 30.0f, 100.0f, 180.0f)).score_range);
        CHECK(scoreTrack(makeTrack(1, 1000.0f, 0.0f, 45.0f, 100.0f, 180.0f)).score_speed >
              scoreTrack(makeTrack(2, 1000.0f, 0.0f, 10.0f, 100.0f, 180.0f)).score_speed);
        CHECK(scoreTrack(makeTrack(1, 1000.0f, 0.0f, 30.0f,  50.0f, 180.0f)).score_alt >
              scoreTrack(makeTrack(2, 1000.0f, 0.0f, 30.0f, 800.0f, 180.0f)).score_alt);
    }

    // 4. 三档分级覆盖与降序排序（同分按 track_id 升序）
    {
        const std::vector<proto::TrackPayload> raw = {
            makeTrack(1003, 12000.0f, 200.0f, 10.0f, 850.0f, 200.0f),  // 低
            makeTrack(1002,  4500.0f, 120.0f, 35.0f, 200.0f, 210.0f),  // 中（侧向）
            makeTrack(1001,  1200.0f,  38.0f, 35.0f, 110.0f, 218.0f),  // 高（逼近）
        };
        const auto ranked = rankTracks(raw, {1001, 1002, 1003});
        CHECK(ranked.size() == 3);
        CHECK(ranked[0].track_id == 1001 && threatLevelLabel(ranked[0].score_total) == QStringLiteral("高"));
        CHECK(ranked[1].track_id == 1002 && threatLevelLabel(ranked[1].score_total) == QStringLiteral("中"));
        CHECK(ranked[2].track_id == 1003 && threatLevelLabel(ranked[2].score_total) == QStringLiteral("低"));
        for (std::size_t i = 1; i < ranked.size(); ++i) {
            CHECK(ranked[i - 1].score_total >= ranked[i].score_total);
        }
        // alive 传递
        const auto partial = rankTracks(raw, {1001});
        CHECK(partial[0].track_id == 1001 && partial[0].alive);
        CHECK(!partial[1].alive && !partial[2].alive);
        // 同分 tie-break
        const auto tie = rankTracks({makeTrack(1009, 5000, 0, 20, 100, 0),
                                     makeTrack(1004, 5000, 0, 20, 100, 0)}, {1009, 1004});
        CHECK(tie[0].track_id == 1004 && tie[1].track_id == 1009);
    }

    // 5. 真态势适配器：编码真包 -> feedPacket -> 排序/老化/断链/分组/下发
    {
        LiveStrikeBackend backend(0);
        const qint64 base = QDateTime::currentMSecsSinceEpoch();

        proto::StatusPayload st{};
        std::vector<uint8_t> statusBuf(proto::kMaxPacket);
        const std::size_t stLen = proto::encodeMsg(proto::MSG_STATUS, st, 1, 1,
                                                   statusBuf.data(), statusBuf.size(),
                                                   proto::ChecksumMode::CHECK_SUM, 0,
                                                   1700000000000ULL);
        CHECK(stLen == 200);
        CHECK(!backend.radarOnline(base));
        backend.feedPacket(statusBuf.data(), stLen, base);
        CHECK(backend.radarOnline(base + 1000));
        CHECK(!backend.radarOnline(base + LiveStrikeBackend::kLinkTimeoutMs + 1));

        const auto tHigh = makeTrack(1001, 1200.0f, 38.0f, 35.0f, 110.0f, 218.0f);
        const auto tLow  = makeTrack(1002, 12000.0f, 200.0f, 10.0f, 850.0f, 200.0f);
        const auto pHigh = encodeTrack(tHigh, 2);
        const auto pLow  = encodeTrack(tLow, 3);
        CHECK(pHigh.size() == 142 && pLow.size() == 142);
        backend.feedPacket(pHigh.data(), pHigh.size(), base + 100);
        backend.feedPacket(pLow.data(),  pLow.size(),  base + 200);

        // 篡改包不得进入态势
        auto bad = pHigh;
        bad.back() ^= 0x01;
        backend.feedPacket(bad.data(), bad.size(), base + 250);

        const auto targets = backend.loadScenarioTargets();
        CHECK(targets.size() == 2);
        CHECK(targets[0].track_id == 1001);
        CHECK(targets[1].track_id == 1002);
        CHECK(targets[0].alive && targets[1].alive);

        // 超过 3 秒未更新 -> alive=false 触发目标丢失拦截（+200 覆盖最晚一帧的注入时刻）
        const auto aged = backend.currentTargets(base + 200 + LiveStrikeBackend::kTrackAliveMs + 1);
        CHECK(aged.size() == 2);
        CHECK(!aged[0].alive && !aged[1].alive);
        // 超过 10 秒 -> 从航迹表移除
        CHECK(backend.currentTargets(base + 200 + LiveStrikeBackend::kTrackKeepMs + 1).empty());

        // 委托 E 的分组与下发逻辑
        const auto units  = backend.loadStrikeUnits();
        const auto groups = backend.computeGroups(targets, units);
        CHECK(groups.size() == units.size());
        int assigned = 0;
        for (std::size_t i = 0; i < groups.size(); ++i) {
            CHECK(static_cast<int>(groups[i].track_ids.size()) <= units[i].max_capacity);
            assigned += static_cast<int>(groups[i].track_ids.size());
        }
        CHECK(assigned == 2);

        radar::ui::StrikeAssignment a;
        a.unit_id   = units[0].unit_id;
        a.track_ids = {1001};
        // 注入一条 4 秒前的心跳，真实时钟下已超过 3 秒断链阈值
        backend.feedPacket(statusBuf.data(), stLen, base - 4000);
        CHECK(!backend.radarOnline());
        const auto resOffline = backend.dispatchStrike(a, true, targets);
        CHECK(resOffline.size() == 1 && resOffline[0].result < 0);
        backend.feedPacket(statusBuf.data(), stLen, base);                 // 恢复链路
        backend.feedPacket(pHigh.data(), pHigh.size(), base);              // 刷新目标
        const auto latest = backend.loadScenarioTargets();
        const auto resOk = backend.dispatchStrike(a, true, latest);
        CHECK(resOk.size() == 1 && resOk[0].result == 1);
    }

    std::printf("----------------------------------------\n");
    std::printf("通过 %d 项，失败 %d 项\n", g_passed, g_failed);
    if (g_failed == 0) {
        std::printf("威胁排序与真态势联调自测：全部通过\n");
        return 0;
    }
    return 1;
}
