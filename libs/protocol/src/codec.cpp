#include "protocol/codec.h"

#include <chrono>

namespace radar::proto {
namespace {

uint64_t nowMs() {
    using namespace std::chrono;
    return static_cast<uint64_t>(
        duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count());
}

}  // namespace

std::size_t encode(uint16_t msg_id,
                   const void* payload,
                   std::size_t payload_len,
                   uint8_t seq,
                   uint32_t counter,
                   uint8_t* out,
                   std::size_t cap,
                   ChecksumMode mode,
                   uint16_t device_id,
                   uint64_t utc_ms) {
    if (out == nullptr) return 0;
    if (payload == nullptr && payload_len != 0) return 0;

    const std::size_t total = kHeadSize + payload_len + kTailSize;
    if (total > kMaxPacket) return 0;
    if (total > 0xFFFFu) return 0;          // total_len 是 uint16，装不下就拒绝
    if (cap < total) return 0;

    FrameHead h{};
    std::memcpy(h.magic, kMagic, sizeof(kMagic));
    h.total_len     = static_cast<uint16_t>(total);
    h.device_model  = kDeviceModel;
    h.utc_ms        = (utc_ms != 0) ? utc_ms : nowMs();
    h.msg_id        = msg_id;
    h.ext_msg_id    = 0;
    h.device_id     = device_id;
    h.ext_device_id = 0;
    h.reserved      = 0;
    h.checksum_mode = static_cast<uint8_t>(mode);
    h.seq           = seq;
    h.counter       = counter;

    std::memcpy(out, &h, kHeadSize);
    if (payload_len != 0) {
        std::memcpy(out + kHeadSize, payload, payload_len);
    }

    // 校验覆盖范围：帧头 + 载荷，不含校验位自身
    const uint16_t cs = checksumOf(mode, out, total - kTailSize);
    out[total - 2] = static_cast<uint8_t>(cs & 0xFFu);
    out[total - 1] = static_cast<uint8_t>((cs >> 8) & 0xFFu);
    return total;
}

bool decode(const uint8_t* buf, std::size_t len, PacketView& out) {
    if (buf == nullptr) return false;
    if (len < kHeadSize + kTailSize) return false;
    if (len > kMaxPacket) return false;

    FrameHead h{};
    std::memcpy(&h, buf, kHeadSize);

    if (std::memcmp(h.magic, kMagic, sizeof(kMagic)) != 0) return false;
    if (h.total_len != len) return false;

    const auto mode = static_cast<ChecksumMode>(h.checksum_mode);
    if (mode != ChecksumMode::CHECK_NONE) {
        const uint16_t expect =
            static_cast<uint16_t>(buf[len - 2]) |
            static_cast<uint16_t>(static_cast<uint16_t>(buf[len - 1]) << 8);
        const uint16_t actual = checksumOf(mode, buf, len - kTailSize);
        if (expect != actual) return false;
    }

    out.head        = h;
    out.payload     = buf + kHeadSize;
    out.payload_len = len - kHeadSize - kTailSize;
    return true;
}

std::string hexDump(const uint8_t* data, std::size_t len) {
    static const char kHex[] = "0123456789ABCDEF";
    std::string s;
    s.reserve(len * 3);
    for (std::size_t i = 0; i < len; ++i) {
        if (i != 0) s.push_back(' ');
        s.push_back(kHex[(data[i] >> 4) & 0x0F]);
        s.push_back(kHex[data[i] & 0x0F]);
    }
    return s;
}

const char* msgName(uint16_t id) {
    switch (id) {
        case MSG_ACK:          return "ACK(0xF000)";
        case MSG_QUERY_STATUS: return "QUERY_STATUS(0xF001)";
        case MSG_CMD_STANDBY:  return "CMD_STANDBY(0x1003)";
        case MSG_CMD_SEARCH:   return "CMD_SEARCH(0x1004)";
        case MSG_CMD_TRACK:    return "CMD_TRACK(0x1005)";
        case MSG_CMD_DEPLOY:   return "CMD_DEPLOY(0x1008)";
        case MSG_POS_CFG:      return "POS_CFG(0x2011)";
        case MSG_POS_FB:       return "POS_FB(0x2012)";
        case MSG_IP_CFG:       return "IP_CFG(0x2081)";
        case MSG_IP_FB:        return "IP_FB(0x2082)";
        case MSG_SILENCE_CFG:  return "SILENCE_CFG(0x2091)";
        case MSG_SILENCE_FB:   return "SILENCE_FB(0x2092)";
        case MSG_TRACK:        return "TRACK(0x3001)";
        case MSG_STATUS:       return "STATUS(0x3002)";
        default:               return "UNKNOWN";
    }
}

}  // namespace radar::proto
