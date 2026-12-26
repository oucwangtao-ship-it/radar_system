#!/usr/bin/env python3
"""udp_peer.py —— 一个"假对端"，用来验证 C++ 发出来的字节是否真的符合协议。

用途：S1 里程碑 M1「一条 0x3001 端到端跑通」的接收端。
      它只按 protocol.h 的字段偏移硬解一遍，任何偏移/字节序/长度写错，
      这里都会直接报错或打印出离谱的数值 —— 这是最便宜的一致性检查。

用法：
    python3 tools/udp_peer.py 8888            # 监听并打印
    python3 tools/udp_peer.py 8888 --strict   # 校验不过直接非 0 退出（可进 CI）
"""
import socket
import struct
import sys

HEAD_FMT = "<4sHHQHHHHHBB I"          # 32 字节，小端，无填充
HEAD_LEN = struct.calcsize(HEAD_FMT)   # 必须是 32


def crc16_modbus(data: bytes) -> int:
    crc = 0xFFFF
    for byte in data:
        crc ^= byte
        for _ in range(8):
            crc = (crc >> 1) ^ 0xA001 if crc & 1 else crc >> 1
    return crc


def check(buf: bytes) -> bool:
    ok = True
    if len(buf) < HEAD_LEN + 2:
        print(f"  ✗ 太短: {len(buf)}")
        return False

    (magic, total_len, model, utc_ms, msg_id, msg_id_ext,
     dev_id, dev_id_ext, rsv, cs_type, seq, msg_count) = struct.unpack(
        HEAD_FMT, buf[:HEAD_LEN])

    if magic != b"HRGK":
        print(f"  ✗ 魔数错: {magic!r}")
        ok = False
    if total_len != len(buf):
        print(f"  ✗ 长度字段 {total_len} != 实际 {len(buf)}")
        ok = False
    if model != 6000:
        print(f"  ✗ 设备型号 {model} != 6000")
        ok = False

    got = struct.unpack("<H", buf[-2:])[0]
    want = crc16_modbus(buf[:-2]) if cs_type == 2 else (sum(buf[:-2]) & 0xFFFF)
    if cs_type != 0 and got != want:
        print(f"  ✗ 校验失败: 收到 0x{got:04X} 期望 0x{want:04X}")
        ok = False

    print(f"  msg_id=0x{msg_id:04X} len={total_len} seq={seq} "
          f"count={msg_count} dev_id={dev_id} utc_ms={utc_ms} "
          f"checksum={'CRC16' if cs_type == 2 else 'SUM' if cs_type == 1 else 'NONE'}")

    if msg_id == 0x3001:
        # 报文体：uint8 ins_valid + double lon + double lat + float alt  (21B)
        ins_valid, lon, lat, alt = struct.unpack("<Bdd" + "f", buf[HEAD_LEN:HEAD_LEN + 21])
        # 航迹点前 46B：uint16 batch + double lon + double lat + 7×float
        batch, t_lon, t_lat, t_alt, dist, az, el, speed, course, intensity = struct.unpack(
            "<Hdd" + "f" * 7, buf[HEAD_LEN + 21:HEAD_LEN + 21 + 46])
        print(f"  惯导={ins_valid} 雷达=({lon:.4f},{lat:.4f},{alt:.0f}m)")
        print(f"  批号={batch} 目标=({t_lon:.4f},{t_lat:.4f},{t_alt:.0f}m) "
              f"距离={dist:.1f}m 方位={az:.1f}° 俯仰={el:.1f}° 速度={speed:.1f}m/s "
              f"航向={course:.1f}° 强度={intensity:.1f}dB")
    return ok


def main():
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 8888
    strict = "--strict" in sys.argv
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    sock.bind(("0.0.0.0", port))
    print(f"监听 0.0.0.0:{port}，等待报文…（Ctrl-C 退出）")
    while True:
        buf, addr = sock.recvfrom(4096)
        print(f"\n来自 {addr[0]}:{addr[1]}  {len(buf)} 字节")
        ok = check(buf)
        if not ok and strict:
            sys.exit(1)


if __name__ == "__main__":
    main()
