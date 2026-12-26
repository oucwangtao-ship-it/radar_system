#include "virtual_session.h"
#include <iostream>

#define CHECK(expr) do { if (!(expr)) { std::cerr << "Line " << __LINE__ << ": " << #expr; return 1; } } while (false)

int main() {
    using namespace std::chrono_literals;
    using Session = radar::cfg::VirtualSession;
    using Kind = Session::Kind;
    using State = Session::State;
    Session s;
    CHECK(s.state() == State::disconnected);
    CHECK(s.start().kind == Kind::offline);
    CHECK(s.connect().kind == Kind::connected);
    CHECK(s.connect().kind == Kind::unchanged);
    const auto first = s.start();
    CHECK(first.kind == Kind::started && first.retries == 0 && first.elapsed == 0ms);
    CHECK(s.start().kind == Kind::busy);
    CHECK(s.advance(999ms).empty());
    CHECK(s.connect().kind == Kind::unchanged);
    CHECK(s.respond(first.sequence + 1, true).kind == Kind::ignored);
    const auto retry = s.advance(1ms);
    CHECK(retry.size() == 1 && retry[0].kind == Kind::retry);
    CHECK(retry[0].elapsed == 1s && retry[0].sequence == first.sequence);
    CHECK(s.advance(250ms).empty());
    const auto reply = s.respond(first.sequence, true);
    CHECK(reply.kind == Kind::success && reply.elapsed == 1250ms);
    CHECK(s.respond(first.sequence, true).kind == Kind::ignored);
    CHECK(s.advance(10s).empty() && s.state() == State::ready);

    // 一次跨越多个时间点也不能漏掉重试。
    const auto second = s.start();
    CHECK(second.sequence != first.sequence);
    CHECK(s.advance(-1ms).empty());
    const auto retries = s.advance(3999ms);
    CHECK(retries.size() == 3);
    for (int i = 0; i < 3; ++i) {
        CHECK(retries[i].sequence == second.sequence && retries[i].kind == Kind::retry);
        CHECK(retries[i].retries == i + 1 && retries[i].elapsed == (i + 1) * 1s);
    }
    const auto timeout = s.advance(1ms);
    CHECK(timeout.size() == 1 && timeout[0].kind == Kind::timeout);
    CHECK(timeout[0].elapsed == 4s && timeout[0].retries == 3);
    CHECK(s.state() == State::ready && s.advance(1s).empty());
    CHECK(s.respond(second.sequence, true).kind == Kind::ignored);

    // 断开后停止计时，重连时不能接受先前的反馈。
    const auto pending = s.start();
    CHECK(s.advance(500ms).empty());
    CHECK(s.disconnect().kind == Kind::cancelled);
    CHECK(s.state() == State::disconnected && s.advance(5s).empty());
    CHECK(s.disconnect().kind == Kind::unchanged);
    CHECK(s.connect().kind == Kind::connected);
    const auto next = s.start();
    CHECK(s.respond(pending.sequence, true).kind == Kind::ignored);
    CHECK(s.state() == State::waiting);
    CHECK(s.respond(next.sequence, false).kind == Kind::rejected);
    CHECK(s.advance(5s).empty() && s.state() == State::ready);

    const auto last = s.start();
    CHECK(s.advance(3999ms).size() == 3);
    CHECK(s.respond(last.sequence, true).kind == Kind::success);
    CHECK(s.advance(1ms).empty());
    CHECK(s.disconnect().kind == Kind::disconnected);
}
