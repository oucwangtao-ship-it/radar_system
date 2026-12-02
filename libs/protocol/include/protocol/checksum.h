#pragma once
// ---------------------------------------------------------------------------
// 校验算法
// 协议里出现两种：
//   1 = 和校验（按字节累加，取低 16 位）
//   2 = CRC-16，协议在"杂波抑制配置"表里点名 CRC16MODBUS
// 两种都必须实现，用帧头的 checksum_mode 字段切换——因为文档自己前后不一致，
// 联调时对方用哪种我们控制不了。
// ---------------------------------------------------------------------------
#include <cstddef>
#include <cstdint>

#include "protocol/frame.h"

namespace radar::proto {

// 和校验：所有字节累加后取低 16 位
uint16_t sum16(const uint8_t* data, std::size_t len);

// CRC-16/MODBUS：多项式 0xA001（反射），初值 0xFFFF，无最终异或
uint16_t crc16Modbus(const uint8_t* data, std::size_t len);

// 按模式统一入口
uint16_t checksumOf(ChecksumMode mode, const uint8_t* data, std::size_t len);

}  // namespace radar::proto
