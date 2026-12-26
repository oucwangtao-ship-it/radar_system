// retry_channel.h —— 命令下发超时重发状态机（协议 2.3 节）
// 归属：成员 A（协议时序属于报文契约的一部分，D 直接拿去用，不要自己写一版）
//
// brief 规定：ACK_TIME_OUT 缺省 1 s，RESEND_NUM 缺省 3 次；3 次重发后仍无响应判定"通信错误"。
// 时间轴（默认参数）：
//   t=0    首发
//   t=1000 重发 #1
//   t=2000 重发 #2
//   t=3000 重发 #3
//   t=4000 判定 Failed（共发送 4 次）
#ifndef IEYE_RETRY_CHANNEL_H
#define IEYE_RETRY_CHANNEL_H

#include "packet_codec.h"

namespace ieye {

struct RetryPolicy {
    uint32_t ack_timeout_ms = 1000; // ACK_TIME_OUT
    uint8_t  max_resend     = 3;    // RESEND_NUM
};

// 指挥中心侧：同一时刻只跟踪一条待确认命令（协议里命令是串行下发的）
class CommandChannel {
public:
    enum class State {
        Idle,     // 无待确认命令
        Waiting,  // 已发出，等应答
        Failed,   // 重发耗尽，通信错误
        Done,     // 收到 ACK
    };

    enum class AckResult {
        NoMatch,  // seq 对不上，丢弃（可能是上一条的迟到应答）
        Ok,       // 对上了且 result >= 0
        Rejected, // 对上了但 result < 0，雷达执行失败
    };

    explicit CommandChannel(RetryPolicy policy = RetryPolicy{}) : policy_(policy) {}

    // 下发命令：pkt 是已经 encode 好的完整报文，seq 必须与报文帧头里的一致
    void send(const std::vector<uint8_t>& pkt, uint8_t seq, uint64_t now_ms);

    struct Step {
        State state;
        bool  should_send;   // true 表示"现在要把 last_packet() 再发一次"
        uint8_t resend_count;
    };

    // 由上层定时器驱动（例如 10~20 ms 调一次），到期自动推进状态
    Step tick(uint64_t now_ms);

    // 收到 0xF000 时调用
    AckResult onAck(uint8_t seq, int8_t result, uint64_t now_ms);

    State    state()       const { return state_; }
    uint8_t  resendCount() const { return resend_; }
    bool     busy()        const { return state_ == State::Waiting; }
    uint64_t rttMs()       const { return rtt_ms_; }        // 成功时的往返耗时
    const std::vector<uint8_t>& lastPacket() const { return pkt_; }

    void reset() {
        state_ = State::Idle;
        resend_ = 0;
        pkt_.clear();
        seq_ = 0;
        first_send_ms_ = 0;
        last_send_ms_ = 0;
        rtt_ms_ = 0;
    }

private:
    RetryPolicy policy_;
    State state_ = State::Idle;
    std::vector<uint8_t> pkt_;
    uint8_t  seq_ = 0;
    uint8_t  resend_ = 0;
    uint64_t first_send_ms_ = 0;  // 首发时刻，用于算真实 RTT
    uint64_t last_send_ms_ = 0;   // 最近一次（重）发时刻，用于判断超时
    uint64_t rtt_ms_ = 0;
};

} // namespace ieye

#endif // IEYE_RETRY_CHANNEL_H
