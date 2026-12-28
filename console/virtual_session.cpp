#include "virtual_session.h"

namespace radar::cfg {
using Kind = VirtualSession::Kind;

VirtualSession::Event VirtualSession::connect() {
    if (state_ != State::disconnected) return event(Kind::unchanged);
    state_ = State::ready;
    return {Kind::connected, 0, 0, Millis{0}};
}

VirtualSession::Event VirtualSession::disconnect() {
    if (state_ == State::disconnected) return event(Kind::unchanged);
    const bool pending = state_ == State::waiting;
    state_ = State::disconnected;
    if (pending) return event(Kind::cancelled);
    return {Kind::disconnected, 0, 0, Millis{0}};
}

VirtualSession::Event VirtualSession::start() {
    if (state_ == State::disconnected) return {Kind::offline, 0, 0, Millis{0}};
    if (state_ == State::waiting) return event(Kind::busy);
    state_ = State::waiting;
    ++sequence_;
    retries_ = 0;
    elapsed_ = Millis{0};
    return event(Kind::started);
}

VirtualSession::Event VirtualSession::respond(std::uint64_t sequence, bool accepted) {
    // 迟到、重复或序号不匹配的反馈不能结束新请求。
    if (state_ != State::waiting || sequence != sequence_)
        return {Kind::ignored, sequence, 0, Millis{0}};
    state_ = State::ready;
    return event(accepted ? Kind::success : Kind::rejected);
}

std::vector<VirtualSession::Event> VirtualSession::advance(Millis delta) {
    std::vector<Event> events;
    while (state_ == State::waiting && delta > Millis{0}) {
        const auto remaining = interval * (retries_ + 1) - elapsed_;
        if (delta < remaining) {
            elapsed_ += delta;
            break;
        }
        elapsed_ += remaining;
        delta -= remaining;
        // 第 3 次重试后仍保留完整的 1 秒反馈窗口。
        if (retries_ == maxRetries) {
            state_ = State::ready;
            events.push_back(event(Kind::timeout));
        } else {
            ++retries_;
            events.push_back(event(Kind::retry));
        }
    }
    return events;
}
}
