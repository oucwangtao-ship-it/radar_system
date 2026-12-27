#pragma once
// ---------------------------------------------------------------------------
// 编解码：整个项目唯一允许"碰字节"的地方
// 上层只会看到 encode(结构体) -> 字节流，decode(字节流) -> 结构体 + 帧头
// ---------------------------------------------------------------------------
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

#include "protocol/checksum.h"
#include "protocol/frame.h"

namespace radar::proto {

// 编码结果：整包字节数；容量不足返回 0（永远不越界）
// utc_ms 传 0 表示取当前时间；传固定值可让输出可复现，单元测试靠它做黄金报文
std::size_t encode(uint16_t msg_id,
                   const void* payload,
                   std::size_t payload_len,
                   uint8_t seq,
                   uint32_t counter,
                   uint8_t* out,
                   std::size_t cap,
                   ChecksumMode mode = ChecksumMode::CHECK_SUM,
                   uint16_t device_id = 0,
                   uint64_t utc_ms = 0);

// 解码视图：payload 指向原缓冲区，不做拷贝
struct PacketView {
    FrameHead      head{};
    const uint8_t* payload = nullptr;
    std::size_t    payload_len = 0;
};

// 校验魔数、长度、校验位；任何一项不过都返回 false
bool decode(const uint8_t* buf, std::size_t len, PacketView& out);

// 重发去重用的键：同一条命令重发时 seq 不变，用它判重
inline uint16_t dedupKey(const FrameHead& h) { return h.seq; }

// 调试用：生成 "48 52 47 4B ..." 形式的十六进制串，日志和抓包对照都靠它
std::string hexDump(const uint8_t* data, std::size_t len);

// 把载荷结构体塞进 encode 的便捷封装（结构体必须 packed）
template <typename T>
std::size_t encodeMsg(uint16_t msg_id, const T& payload, uint8_t seq, uint32_t counter,
                      uint8_t* out, std::size_t cap,
                      ChecksumMode mode = ChecksumMode::CHECK_SUM,
                      uint16_t device_id = 0,
                      uint64_t utc_ms = 0) {
    return encode(msg_id, &payload, sizeof(T), seq, counter, out, cap, mode, device_id, utc_ms);
}

// 把原始字节按 packed 结构体 T 解释；长度不符返回 false
// 上层（sim/ 等）只通过这里读字段，不自己写报文级 memcpy。
template <typename T>
bool asBytes(const uint8_t* data, std::size_t len, T& out) {
    if (data == nullptr || len != sizeof(T)) return false;
    std::memcpy(&out, data, sizeof(T));
    return true;
}

// 把载荷按 T 解释；长度不符返回 false
template <typename T>
bool asPayload(const PacketView& p, T& out) {
    return asBytes<T>(p.payload, p.payload_len, out);
}

}  // namespace radar::proto
