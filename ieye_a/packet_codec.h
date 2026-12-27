// packet_codec.h —— 报文打包/解包 + 校验
// 归属：成员 A。B/C/D 只调用，不自己拼字节。
#ifndef IEYE_PACKET_CODEC_H
#define IEYE_PACKET_CODEC_H

#include "protocol.h"

#include <cstring>
#include <string>
#include <vector>

namespace ieye {

// ---------------- 校验算法 ----------------
// 校验范围（全组统一约定，写进数据字典）：
//   buf[0 .. len-3]  —— 即"整个报文去掉末尾 2 字节校验位"
uint16_t sum16(const uint8_t* buf, std::size_t len);
uint16_t crc16Modbus(const uint8_t* buf, std::size_t len);

// 计算整包应填的校验值（自动读取帧头里的 checksum_type）
uint16_t calcChecksum(const uint8_t* buf, std::size_t len);
// 校验整包；失败时通过 expect/actual 返回定位信息
bool verifyChecksum(const uint8_t* buf, std::size_t len,
                    uint16_t* expect = nullptr, uint16_t* actual = nullptr);

// ---------------- 发送上下文 ----------------
// 每个进程一个实例；负责 seq 循环自增与 msg_count 本地计数。
struct TxContext {
    uint8_t  seq       = 0;
    uint32_t msg_count = 0;
    uint16_t dev_id    = 0;
    // 默认和校验：与协议帧头字段"校验方式"的默认值 1 一致。
    // 两种算法都已实现，按帧头字段切换即可（CRC-16/MODBUS 见 crc16Modbus）。
    ChecksumType checksum_type = kChecksumSum;

    uint8_t  nextSeq();       // 0..255 循环
    uint32_t nextCount();     // 单调自增
};

// 当前 UTC 毫秒
uint64_t nowUtcMs();

// ---------------- 打包 ----------------
namespace detail {
// 所有打包入口的唯一实现；seq / count 由调用方决定，不再内部自增
template <typename Body>
std::vector<uint8_t> build(uint16_t msg_id, const Body& body, uint16_t dev_id,
                           uint8_t seq, uint32_t msg_count, ChecksumType ct) {
    const std::size_t total = packetSize(sizeof(Body));
    std::vector<uint8_t> pkt(total, 0);

    FrameHead head;
    std::memset(&head, 0, sizeof(head));
    for (int i = 0; i < 4; ++i) head.magic[i] = kMagic[i];
    head.total_len     = static_cast<uint16_t>(total);
    head.device_model  = kDeviceModel;
    head.utc_ms        = nowUtcMs();
    head.msg_id        = msg_id;
    head.msg_id_ext    = 0;
    head.dev_id        = dev_id;
    head.dev_id_ext    = 0;
    head.reserved      = 0;
    head.checksum_type = static_cast<uint8_t>(ct);
    head.seq           = seq;
    head.msg_count     = msg_count;

    std::memcpy(pkt.data(), &head, sizeof(head));
    std::memcpy(pkt.data() + kHeadSize, &body, sizeof(Body));

    const uint16_t cs = calcChecksum(pkt.data(), pkt.size());
    pkt[total - 2] = static_cast<uint8_t>(cs & 0xFF);
    pkt[total - 1] = static_cast<uint8_t>((cs >> 8) & 0xFF);
    return pkt;
}
} // namespace detail

// 常规发送：从 ctx 取下一个 seq 与计数
template <typename Body>
std::vector<uint8_t> encodePacket(TxContext& ctx, uint16_t msg_id, const Body& body) {
    return detail::build(msg_id, body, ctx.dev_id, ctx.nextSeq(), ctx.nextCount(),
                         ctx.checksum_type);
}

// 指定 seq 发送：用于"应答必须复制请求 seq"这类需要手工指定序号的场景
template <typename Body>
std::vector<uint8_t> encodePacketExplicit(uint16_t msg_id, const Body& body, uint8_t seq,
                                          uint32_t msg_count, uint16_t dev_id,
                                          ChecksumType ct) {
    return detail::build(msg_id, body, dev_id, seq, msg_count, ct);
}

// 应答助手：把请求帧头里的 seq 原样回填，业务代码没有机会搞错
// 规则（必须写进数据字典）：0xF000 的 seq = 被响应报文的 seq；result 正数成功、负数失败。
inline std::vector<uint8_t> encodeAckFor(const FrameHead& req_head, int8_t result, TxContext& ctx) {
    AckBody ack;
    std::memset(&ack, 0, sizeof(ack));
    ack.cmd_msg_id = req_head.msg_id;
    ack.result     = result;
    return detail::build(kMsgAck, ack, ctx.dev_id, req_head.seq, ctx.nextCount(),
                         ctx.checksum_type);
}

// ---------------- 解包 ----------------
struct DecodeError {
    std::string what;
    bool ok() const { return what.empty(); }
};

// 校验帧头本身是否合法（魔数、长度、型号），并把帧头拷出来
bool decodeHeader(const uint8_t* buf, std::size_t len, FrameHead& out, DecodeError& err);

// 先验帧头 + 长度 + 校验，再把报文体按类型拷到 body
template <typename Body>
bool decodePacket(const uint8_t* buf, std::size_t len, FrameHead& head, Body& body,
                  DecodeError& err) {
    if (!decodeHeader(buf, len, head, err)) return false;

    if (head.total_len != packetSize(sizeof(Body))) {
        err.what = "body size mismatch: expect " + std::to_string(packetSize(sizeof(Body))) +
                   ", got " + std::to_string(head.total_len);
        return false;
    }
    if (!verifyChecksum(buf, len)) {
        err.what = "checksum failed";
        return false;
    }
    std::memcpy(&body, buf + kHeadSize, sizeof(Body));
    err.what.clear();
    return true;
}

// 只解帧头、拿到 msg_id 后再分发（显示端/配置端常用）
inline bool peekMsgId(const uint8_t* buf, std::size_t len, uint16_t& msg_id) {
    if (len < kHeadSize) return false;
    FrameHead h;
    std::memcpy(&h, buf, sizeof(h));
    if (std::memcmp(h.magic, kMagic, sizeof(kMagic)) != 0) return false;
    msg_id = h.msg_id;
    return true;
}

// ---------------- 调试辅助 ----------------
std::string hexDump(const uint8_t* buf, std::size_t len, std::size_t per_line = 16);
std::string msgIdToString(uint16_t msg_id);

} // namespace ieye

#endif // IEYE_PACKET_CODEC_H
