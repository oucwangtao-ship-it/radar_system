#pragma once
#include "config.h"
#include "comparison.h"
#include "history.h"
#include "status_view.h"
#include "network_config.h"
#include "position_config.h"
#include "virtual_session.h"
#include <fstream>

namespace radar::cfg {
struct Feedback {
    int code;
    std::string message;
    int field = -1;  // 表单错误对应的输入框序号，-1 表示非字段错误。
};

// 每个窗口持有一个实例，配置和虚拟会话在多次操作间保留。
class ConsoleService {
public:
    enum class Mode { offline, udp };
    explicit ConsoleService(std::string scenario = "manual", Mode mode = Mode::offline);
    void started() { record("app", {0, "startup"}); }
    void stopped(int code);
    bool logOk() const { return log_.good(); }
    static HistoryResult history(const HistoryQuery& query = {}) { return readHistory(query); }
    // 真链路事件写入同一份 session 日志，便于全链路按时间戳追溯（AC-06）
    void logLive(std::string_view message, int code = 0) { record("session", {code, std::string(message)}); }

    Feedback setPosition(const PositionConfig::Fields& fields, bool save = false);
    Feedback loadPosition();
    Feedback resetPosition(bool save = false) { return setPosition(PositionSpec::defaults(), save); }
    const PositionConfig::Fields& position() const { return position_.read(); }

    Feedback setNetwork(const NetworkConfig::Fields& fields, bool save = false);
    Feedback loadNetwork();
    Feedback resetNetwork(bool save = false) { return setNetwork(NetworkSpec::defaults(), save); }
    const NetworkConfig::Fields& network() const { return network_.read(); }

    Feedback setZone(std::string_view start, std::string_view end,
                     bool save = false, bool simulateFailure = false);
    Feedback loadZone();
    Feedback resetZone();
    auto zone() const { return zone_.read(); }

    Feedback frequencyNotice();
    void logProfile(bool importing, bool success) {
        record("app", {success ? 0 : 5, std::string(importing ? "profile import" : "profile export")
                                      + (success ? " ok" : " failed")});
    }
    QueryResult inspect(ParameterGroup group, bool fixedExample = false) const;
    QueryResult query(ParameterGroup group);
    StatusView status(StatusExample example = StatusExample::standby) const {
        return sampleStatus(session_.state(), example, reports_);
    }
    Feedback showStatus(StatusExample example);
    using Event = VirtualSession::Event;
    VirtualSession::State state() const { return session_.state(); }
    Event connect();
    std::optional<Event> applyVirtual(ParameterGroup group, std::string_view scenario);
    const NetworkSpec::Fields& virtualNetwork() const { return virtual_.network; }
    bool virtualOnline() const {
        return mode_ == Mode::offline && state() != VirtualSession::State::disconnected;
    }
    // 每次调用代表一次虚拟上报周期。连续缺失三次才断开。
    void tickReport(bool received);
    unsigned reports() const { return reports_; }
    unsigned missed() const { return missed_; }
    Event disconnect() { return record(session_.disconnect()); }
    Event start() { return record(session_.start()); }
    Event respond(std::uint64_t sequence, bool accepted) {
        return record(session_.respond(sequence, accepted));
    }
    std::vector<Event> advance(VirtualSession::Millis delta);
    std::vector<Event> simulate(std::string_view scenario);
    static std::string describeEvent(const Event& event);
    Feedback invalidArguments(std::string_view group);

private:
    std::ofstream log_{logFile, std::ios::app};
    std::string scenario_;
    Mode mode_;
    PositionConfig position_;
    NetworkConfig network_;
    Store zone_;
    VirtualSession session_;
    struct VirtualValues {
        PositionSpec::Fields position{"112.123456", "-34.5", "10"};
        NetworkSpec::Fields network{"192.0.2.10", "255.255.255.0", "192.0.2.1", "6280"};
        unsigned start = 35025, end = 1000;
    };
    VirtualValues virtual_;
    unsigned reports_ = 0, missed_ = 0;

    Feedback record(std::string_view group, Feedback feedback, bool warning = false);
    Event record(Event event);
};
}
