#pragma once
#include <chrono>
#include <cstdint>
#include <vector>

namespace radar::cfg {
// 仅模拟本地请求的生命周期，不持有套接字或设备地址。
class VirtualSession {
public:
    using Millis = std::chrono::milliseconds;
    enum class State { disconnected, ready, waiting };
    enum class Kind {
        connected, disconnected, started, retry, success, rejected, timeout,
        cancelled, offline, busy, ignored, unchanged
    };
    struct Event {
        Kind kind;
        std::uint64_t sequence;
        int retries;
        Millis elapsed;
    };

    State state() const { return state_; }
    Event connect();
    Event disconnect();
    Event start();
    Event respond(std::uint64_t sequence, bool accepted);
    // 按调用者给出的增量推进虚拟时间，返回期间所有重试和超时事件。
    std::vector<Event> advance(Millis delta);

private:
    static constexpr Millis interval{1000};
    static constexpr int maxRetries = 3;
    State state_ = State::disconnected;
    std::uint64_t sequence_ = 0;
    int retries_ = 0;
    Millis elapsed_{0};
    Event event(Kind kind) const { return {kind, sequence_, retries_, elapsed_}; }
};
}
