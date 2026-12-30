// packet_codec.cpp —— 校验算法、帧头解析、调试打印
#include "packet_codec.h"

#include <chrono>
#include <cstdio>

namespace ieye {

uint16_t sum16(const uint8_t* buf, std::size_t len) {
    uint32_t s = 0;
    for (std::size_t i = 0; i < len; ++i) s += buf[i];
    return static_cast<uint16_t>(s & 0xFFFF);
}

uint16_t crc16Modbus(const uint8_t* buf, std::size_t len) {
    uint16_t crc = 0xFFFF;
    for (std::size_t i = 0; i < len; ++i) {
        crc ^= buf[i];
        for (int b = 0; b < 8; ++b) {
            if (crc & 0x0001) {
                crc >>= 1;
                crc ^= 0xA001;
            } else {
                crc >>= 1;
            }
        }
    }
    return crc;
}

uint16_t calcChecksum(const uint8_t* buf, std::size_t len) {
    if (buf == nullptr || len < kHeadSize + kChecksumSize) return 0;
    const std::size_t range = len - kChecksumSize; // 去掉末尾 2 字节校验位
    switch (buf[26]) {                             // FrameHead.checksum_type 偏移 26
        case kChecksumNone:  return 0;
        case kChecksumSum:   return sum16(buf, range);
        case kChecksumCrc16: return crc16Modbus(buf, range);
        default:             return crc16Modbus(buf, range); // 未知模式由 verifyChecksum 拒绝
    }
}

bool verifyChecksum(const uint8_t* buf, std::size_t len,
                    uint16_t* expect, uint16_t* actual) {
    if (buf == nullptr || len < kHeadSize + kChecksumSize) return false;
    const uint16_t got = static_cast<uint16_t>(buf[len - 2]) |
                         (static_cast<uint16_t>(buf[len - 1]) << 8);
    const uint16_t want = calcChecksum(buf, len);
    if (expect) *expect = want;
    if (actual) *actual = got;
    const uint8_t mode = buf[26];
    if (mode == kChecksumNone) return true;
    if (mode != kChecksumSum && mode != kChecksumCrc16) return false; // 未知校验模式不予通过
    return got == want;
}

uint8_t TxContext::nextSeq() { return seq++; }          // 自然溢出即 0..255 循环
uint32_t TxContext::nextCount() { return ++msg_count; }

uint64_t nowUtcMs() {
    using namespace std::chrono;
    return static_cast<uint64_t>(
        duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count());
}

bool decodeHeader(const uint8_t* buf, std::size_t len, FrameHead& out, DecodeError& err) {
    if (buf == nullptr || len < kHeadSize + kChecksumSize) {
        err.what = "null or packet too short: " + std::to_string(len);
        return false;
    }
    std::memcpy(&out, buf, sizeof(out));
    for (int i = 0; i < 4; ++i) {
        if (out.magic[i] != kMagic[i]) {
            err.what = "bad magic";
            return false;
        }
    }
    if (out.total_len != len) {
        err.what = "len mismatch: head=" + std::to_string(out.total_len) +
                   " udp=" + std::to_string(len);
        return false;
    }
    if (out.device_model != kDeviceModel) {
        err.what = "device_model mismatch: " + std::to_string(out.device_model);
        return false;
    }
    return true;
}

std::string hexDump(const uint8_t* buf, std::size_t len, std::size_t per_line) {
    if (buf == nullptr || len == 0) return std::string();
    std::string s;
    char line[8];
    for (std::size_t i = 0; i < len; i += per_line) {
        std::snprintf(line, sizeof(line), "%04zx  ", i);
        s += line;
        for (std::size_t j = 0; j < per_line; ++j) {
            if (i + j < len) {
                std::snprintf(line, sizeof(line), "%02X ", buf[i + j]);
                s += line;
            } else {
                s += "   ";
            }
        }
        s += " |";
        for (std::size_t j = 0; j < per_line && i + j < len; ++j) {
            const uint8_t c = buf[i + j];
            s += (c >= 0x20 && c < 0x7F) ? static_cast<char>(c) : '.';
        }
        s += "|\n";
    }
    return s;
}

std::string msgIdToString(uint16_t id) {
    switch (id) {
        case kMsgAck:        return "0xF000 ACK";
        case kMsgQuery:      return "0xF001 QUERY";
        case kMsgCmdInit:    return "0x1001 INIT";
        case kMsgCmdCalib:   return "0x1002 CALIB";
        case kMsgCmdStandby: return "0x1003 STANDBY";
        case kMsgCmdSearch:  return "0x1004 SEARCH";
        case kMsgCmdTrack:   return "0x1005 TRACK";
        case kMsgCmdSim:     return "0x1006 SIM";
        case kMsgCmdPower:   return "0x1007 POWER";
        case kMsgCmdDeploy:  return "0x1008 DEPLOY";
        case kMsgCmdServo:   return "0x1009 SERVO";
        case kMsgPosCfg:     return "0x2011 POS_CFG";
        case kMsgPosFb:      return "0x2012 POS_FB";
        case kMsgIpCfg:      return "0x2081 IP_CFG";
        case kMsgIpFb:       return "0x2082 IP_FB";
        case kMsgSilentCfg:  return "0x2091 SILENT_CFG";
        case kMsgSilentFb:   return "0x2092 SILENT_FB";
        case kMsgTrack:      return "0x3001 TRACK_REPORT";
        case kMsgStatus:     return "0x3002 STATUS_REPORT";
        default:             return "UNKNOWN";
    }
}

} // namespace ieye
