#include "protocol/checksum.h"

namespace radar::proto {

uint16_t sum16(const uint8_t* data, std::size_t len) {
    uint32_t acc = 0;
    for (std::size_t i = 0; i < len; ++i) {
        acc += data[i];
    }
    return static_cast<uint16_t>(acc & 0xFFFFu);
}

uint16_t crc16Modbus(const uint8_t* data, std::size_t len) {
    uint16_t crc = 0xFFFF;
    for (std::size_t i = 0; i < len; ++i) {
        crc ^= static_cast<uint16_t>(data[i]);
        for (int bit = 0; bit < 8; ++bit) {
            if (crc & 0x0001u) {
                crc = static_cast<uint16_t>((crc >> 1) ^ 0xA001u);
            } else {
                crc = static_cast<uint16_t>(crc >> 1);
            }
        }
    }
    return crc;
}

uint16_t checksumOf(ChecksumMode mode, const uint8_t* data, std::size_t len) {
    switch (mode) {
        case ChecksumMode::CHECK_SUM:   return sum16(data, len);
        case ChecksumMode::CHECK_CRC16: return crc16Modbus(data, len);
        default:                        return 0;
    }
}

}  // namespace radar::proto
