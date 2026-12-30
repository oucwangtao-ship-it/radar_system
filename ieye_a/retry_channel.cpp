// retry_channel.cpp
#include "retry_channel.h"

namespace ieye {

void CommandChannel::send(const std::vector<uint8_t>& pkt, uint8_t seq, uint64_t now_ms) {
    pkt_ = pkt;
    seq_ = seq;
    resend_ = 0;
    first_send_ms_ = now_ms;
    last_send_ms_ = now_ms;
    rtt_ms_ = 0;
    state_ = State::Waiting;
}

CommandChannel::Step CommandChannel::tick(uint64_t now_ms) {
    Step step{state_, false, resend_};
    if (state_ != State::Waiting) return step;

    if (now_ms < last_send_ms_) last_send_ms_ = now_ms; // 时钟回拨：以当前时刻为基线，避免无符号下溢
    if (now_ms - last_send_ms_ >= policy_.ack_timeout_ms) {
        if (resend_ < policy_.max_resend) {
            ++resend_;
            last_send_ms_ = now_ms;
            step.should_send = true;
        } else {
            // 重发次数用尽仍无响应 —— 判定通信错误
            state_ = State::Failed;
        }
    }
    step.state = state_;
    step.resend_count = resend_;
    return step;
}

CommandChannel::AckResult CommandChannel::onAck(uint8_t seq, int8_t result, uint64_t now_ms) {
    if (state_ != State::Waiting || seq != seq_) return AckResult::NoMatch;

    state_ = State::Done;
    rtt_ms_ = (now_ms >= first_send_ms_) ? now_ms - first_send_ms_ : 0; // 时钟回拨时记 0，不下溢
    return result >= 0 ? AckResult::Ok : AckResult::Rejected;
}

} // namespace ieye
