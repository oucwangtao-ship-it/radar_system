#!/usr/bin/env python3
"""协议探针：不经 Qt，直接用 Python 构造报文，用来验证仿真器/配置端。

为什么要有它：
  组里 C 和 D 的界面还没写出来的时候，总得有人能"发包"。
  这个脚本就是那个发包的人，而且它和 C++ 实现是两套独立代码——
  两边算出来的字节一致，才说明协议实现是对的。

用法：
  python tools/probe.py cmd 0x1004            # 发"搜索"
  python tools/probe.py cmd 0x1005 -t 1       # 发"开始跟踪"
  python tools/probe.py cmd 0x1008 -t 0       # 发"撤收"
  python tools/probe.py raw 0x1004 --hex      # 只打印字节，不发
"""
from __future__ import annotations

import argparse
import socket
import struct
import sys
import time

MAGIC = b"HRGK"
DEVICE_MODEL = 6000
CHECKSUM_SUM = 1  # 0 不校验 / 1 和校验 / 2 CRC16

MSG_ACK = 0xF000
MSG_CMD = {
    0x1001: "初始化任务",
    0x1002: "自校准任务",
    0x1003: "雷达待机",
    0x1004: "雷达搜索",
    0x1005: "雷达跟踪",
    0x1008: "展开/撤收",
}


def build_frame(msg_id: int, payload: bytes, seq: int = 1, counter: int = 1,
                utc_ms: int | None = None) -> bytes:
    """按 V1.00.07 拼一帧：32 字节帧头 + 载荷 + 2 字节校验位。"""
    total = 32 + len(payload) + 2
    head = struct.pack(
        "<4sHHQHHHHHBBI",
        MAGIC,          # magic[4]
        total,          # total_len
        DEVICE_MODEL,   # device_model
        utc_ms if utc_ms is not None else int(time.time() * 1000),
        msg_id,         # msg_id
        0,              # ext_msg_id
        0,              # device_id
        0,              # ext_device_id
        0,              # reserved
        CHECKSUM_SUM,   # checksum_mode
        seq & 0xFF,     # seq
        counter,        # counter
    )
    assert len(head) == 32, f"帧头拼错：{len(head)} 字节"
    body = head + payload
    return body + struct.pack("<H", sum(body) & 0xFFFF)


def cmd_payload(task_type: int) -> bytes:
    return struct.pack("<B", task_type & 0xFF) + b"\x00" * 16


def hexdump(data: bytes) -> str:
    return " ".join(f"{b:02X}" for b in data)


def parse_ack(data: bytes) -> None:
    """收到应答时把关键字段打出来，不依赖别的东西。"""
    if len(data) < 32 + 2:
        print(f"  回包只有 {len(data)} 字节，太短")
        return
    msg_id, = struct.unpack_from("<H", data, 16)
    if msg_id != MSG_ACK:
        print(f"  收到非应答报文 0x{msg_id:04X}")
        return
    cmd_id, = struct.unpack_from("<H", data, 32)
    result, = struct.unpack_from("<b", data, 34)
    print(f"  应答：被响应命令=0x{cmd_id:04X} 结果={result}")


def main() -> int:
    ap = argparse.ArgumentParser(description="iEye 协议探针")
    ap.add_argument("mode", choices=["cmd", "raw"])
    ap.add_argument("msg_id", type=lambda s: int(s, 0), help="报文 ID，如 0x1004")
    ap.add_argument("-t", "--task", type=lambda s: int(s, 0), default=1, help="任务类型")
    ap.add_argument("-s", "--seq", type=lambda s: int(s, 0), default=1, help="报文序号 0-255")
    ap.add_argument("--hex", action="store_true", help="只打印字节，不发送")
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--port", type=lambda s: int(s, 0), default=0x1888)
    ap.add_argument("--wait", type=float, default=1.5, help="等应答的秒数")
    args = ap.parse_args()

    payload = cmd_payload(args.task)
    frame = build_frame(args.msg_id, payload, seq=args.seq,
                        counter=args.seq, utc_ms=1700000000000)

    print(f"报文 0x{args.msg_id:04X}（{MSG_CMD.get(args.msg_id, '?')}）"
          f" 任务类型={args.task} seq={args.seq} 长度={len(frame)}")
    print(f"  {hexdump(frame)}")

    if args.hex:
        return 0

    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.settimeout(args.wait)
    s.sendto(frame, (args.host, args.port))
    print(f"  已发送到 {args.host}:{args.port}")

    try:
        data, _ = s.recvfrom(2048)
        print(f"  收到 {len(data)} 字节")
        parse_ack(data)
    except socket.timeout:
        print(f"  {args.wait}s 内没有应答（仿真器没起？端口不对？）")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
