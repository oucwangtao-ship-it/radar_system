#!/usr/bin/env python3
"""协议探针：不经 Qt，直接用 Python 构造/接收报文，用来验证仿真器/配置端。

为什么要有它：
  组里 C 和 D 的界面还没写出来的时候，总得有人能"发包"和"抓包"。
  这个脚本就是那个发包/抓包的人，而且它和 C++ 实现是两套独立代码——
  两边算出来的字节一致，才说明协议实现是对的。

用法：
  python tools/probe.py cmd 0x1004                    # 发"搜索"
  python tools/probe.py cmd 0x1005 -t 1 -b 1001       # 发"开始跟踪"（75 B）
  python tools/probe.py cmd 0x1008 -t 0               # 发"撤收"
  python tools/probe.py cmd 0x2091 --start 3000 --end 6000   # 配静默区
  python tools/probe.py cmd 0xF001 --query 0x2092     # 查询静默区反馈
  python tools/probe.py cmd 0x2011 --lon 117.5 --lat 31.2 --alt 60
  python tools/probe.py listen --seconds 10           # 抓 10 秒主动上报并统计
  python tools/probe.py raw 0x1004 --hex              # 只打印字节，不发
"""
from __future__ import annotations

import argparse
import json
import socket
import struct
import sys
import time

MAGIC = b"HRGK"
DEVICE_MODEL = 6000
CHECKSUM_SUM = 1  # 0 不校验 / 1 和校验 / 2 CRC16

MSG_ACK = 0xF000
MSG_QUERY = 0xF001
MSG_POS_CFG = 0x2011
MSG_POS_FB = 0x2012
MSG_IP_CFG = 0x2081
MSG_IP_FB = 0x2082
MSG_SILENCE_CFG = 0x2091
MSG_SILENCE_FB = 0x2092
MSG_TRACK = 0x3001
MSG_STATUS = 0x3002

MSG_CMD = {
    0x1001: "初始化任务",
    0x1002: "自校准任务",
    0x1003: "雷达待机",
    0x1004: "雷达搜索",
    0x1005: "雷达跟踪",
    0x1008: "展开/撤收",
    MSG_QUERY: "雷达参数查询",
    MSG_POS_CFG: "雷达位置配置",
    MSG_IP_CFG: "雷达IP配置",
    MSG_SILENCE_CFG: "静默区配置",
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
    """普通命令载荷：17 B（整包 51 B），与 ieye_a::TaskBody 一致。"""
    return struct.pack("<B", task_type & 0xFF) + b"\x00" * 16


def track_cmd_payload(task_type: int, batch_no: int = 0, distance: float = 0.0,
                      azimuth: float = 0.0, elevation: float = 0.0,
                      course: float = 0.0, speed: float = 0.0) -> bytes:
    """0x1005 跟踪命令载荷：41 B（整包 75 B），与 ieye_a::TrackCmdBody 逐字节一致。"""
    return struct.pack("<BI5f16s", task_type & 0xFF, batch_no,
                       distance, azimuth, elevation, course, speed, b"\x00" * 16)


def query_payload(query_msg_id: int) -> bytes:
    """0xF001 查询载荷：18 B，与 ieye_a::QueryBody 一致。"""
    return struct.pack("<H16s", query_msg_id, b"\x00" * 16)


def silence_payload(start: int, end: int) -> bytes:
    """0x2091/0x2092 静默区载荷：20 B，单位 0.01 度。"""
    return struct.pack("<HH16s", start, end, b"\x00" * 16)


def position_payload(lon: float, lat: float, alt: float) -> bytes:
    """0x2011/0x2012 雷达位置载荷：36 B，与 ieye_a::PositionBody 一致。"""
    return struct.pack("<ddf16s", lon, lat, alt, b"\x00" * 16)


def ipv4_to_u32(text: str) -> int:
    """192.168.1.255 -> 0xC0A801FF，与 ieye_a::Ip4Tuple 的小端 uint32 存储一致。"""
    return struct.unpack(">I", socket.inet_aton(text))[0]


def ip_cfg_payload(mode: int, dsp_id: int, ip: str, mask: str,
                   gateway: str, ip_port: int) -> bytes:
    """0x2081 IP 配置载荷：130 B（整包 164 B），与 ieye_a::IpCfgBody 逐字节一致。"""
    tuple_fmt = "<IIIH"
    empty = struct.pack(tuple_fmt, 0, 0, 0, 0)
    dsp_now = struct.pack(tuple_fmt, ipv4_to_u32(ip), ipv4_to_u32(mask),
                          ipv4_to_u32(gateway), ip_port)
    return (struct.pack("<BB", mode & 0xFF, dsp_id & 0xFF) + dsp_now +
            empty * 7 + b"\x00" * 16)


def build_command(args) -> bytes:
    mid = args.msg_id
    if mid == 0x1005:
        payload = track_cmd_payload(args.task, args.batch, args.distance,
                                    args.azimuth, args.elevation, args.course, args.speed)
    elif mid == MSG_QUERY:
        payload = query_payload(args.query)
    elif mid == MSG_SILENCE_CFG:
        payload = silence_payload(args.start, args.end)
    elif mid == MSG_POS_CFG:
        payload = position_payload(args.lon, args.lat, args.alt)
    elif mid == MSG_IP_CFG:
        payload = ip_cfg_payload(args.ip_mode, args.dsp, args.ip,
                                 args.mask, args.gateway, args.ip_port)
    else:
        payload = cmd_payload(args.task)
    return build_frame(mid, payload, seq=args.seq,
                       counter=args.seq, utc_ms=1700000000000)


def hexdump(data: bytes) -> str:
    return " ".join(f"{b:02X}" for b in data)


def parse_ack(data: bytes) -> None:
    """收到应答时把关键字段打出来，不依赖别的东西。"""
    if len(data) < 32 + 2:
        print(f"  回包只有 {len(data)} 字节，太短")
        return
    msg_id, = struct.unpack_from("<H", data, 16)
    if msg_id == MSG_ACK:
        cmd_id, = struct.unpack_from("<H", data, 32)
        result, = struct.unpack_from("<b", data, 34)
        print(f"  应答：被响应命令=0x{cmd_id:04X} 结果={result}")
    elif msg_id == MSG_SILENCE_FB:
        start, end = struct.unpack_from("<HH", data, 32)
        print(f"  静默区反馈 0x2092：{start}–{end}（0.01°）")
    elif msg_id == MSG_POS_FB:
        lon, lat, alt = struct.unpack_from("<ddf", data, 32)
        print(f"  位置反馈 0x2012：lon={lon:.6f} lat={lat:.6f} alt={alt:.3f}")
    else:
        print(f"  收到其他报文 0x{msg_id:04X}，{len(data)} 字节")


def listen(args) -> int:
    """抓主动上报报文并做独立字节级校验（不依赖 C++ 解码器）。"""
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind((args.host, args.port))
    s.settimeout(0.5)
    end_at = time.monotonic() + args.seconds

    status_pkts: list[dict] = []
    track_pkts: list[dict] = []
    all_seqs: list[int] = []
    bad = 0
    other = 0
    while time.monotonic() < end_at:
        try:
            data, _ = s.recvfrom(2048)
        except socket.timeout:
            continue
        if len(data) < 34 or data[:4] != MAGIC:
            bad += 1
            continue
        total, = struct.unpack_from("<H", data, 4)
        msg_id, = struct.unpack_from("<H", data, 16)
        counter, = struct.unpack_from("<I", data, 28)
        seq = data[27]
        if total != len(data) or (sum(data[:-2]) & 0xFFFF) != struct.unpack_from("<H", data, len(data) - 2)[0]:
            bad += 1
            continue
        if msg_id in (MSG_STATUS, MSG_TRACK):
            all_seqs.append(seq)
        if msg_id == MSG_STATUS and len(data) == 200:
            # StatusPayload: anomaly[4]@0, work_state@4
            work_state = data[32 + 4]
            status_pkts.append({"seq": seq, "counter": counter, "state": work_state})
        elif msg_id == MSG_TRACK and len(data) == 142:
            # 0x3001 载荷：ins_valid@0, radar_lon@1, radar_lat@9, radar_alt@17, track@21
            # TrackInfo: track_id@0, range@22, azimuth@26, target_type@50, quality@55
            base = 32 + 21
            batch, = struct.unpack_from("<H", data, base + 0)
            rng, az = struct.unpack_from("<ff", data, base + 22)
            ttype, quality = struct.unpack_from("<BB", data, base + 50)
            track_pkts.append({"seq": seq, "counter": counter, "batch": batch,
                               "range": round(rng, 3), "azimuth": round(az, 3),
                               "target_type": ttype, "quality": quality})
        else:
            other += 1

    s.close()
    # seq 是全局报文序号（0-255 循环），0x3001/0x3002 共用同一发送流
    seq_monotonic = all(((all_seqs[i + 1] - all_seqs[i]) & 0xFF) == 1
                        for i in range(len(all_seqs) - 1))
    status_counters = [p["counter"] for p in status_pkts]
    counter_monotonic = all(status_counters[i + 1] > status_counters[i]
                            for i in range(len(status_counters) - 1))
    batches = sorted({p["batch"] for p in track_pkts})
    azimuth_valid = all(0.0 <= p["azimuth"] < 360.0 for p in track_pkts)
    range_valid = all(500.0 <= p["range"] <= 15000.0 for p in track_pkts)
    summary = {
        "seconds": args.seconds,
        "port": args.port,
        "status_3002": {"count": len(status_pkts), "hz": round(len(status_pkts) / args.seconds, 2),
                        "len": 200, "seq_monotonic": seq_monotonic,
                        "counter_monotonic": counter_monotonic,
                        "states": sorted({p["state"] for p in status_pkts})},
        "track_3001": {"count": len(track_pkts), "len": 142,
                       "batches": batches, "batch_count": len(batches),
                       "azimuth_valid": azimuth_valid, "range_valid": range_valid},
        "bad": bad, "other": other,
    }
    print(json.dumps(summary, ensure_ascii=False, indent=2))
    return 0 if bad == 0 else 1


def main() -> int:
    ap = argparse.ArgumentParser(description="iEye 协议探针")
    ap.add_argument("mode", choices=["cmd", "raw", "listen"])
    ap.add_argument("msg_id", nargs="?", type=lambda s: int(s, 0), help="报文 ID，如 0x1004")
    ap.add_argument("-t", "--task", type=lambda s: int(s, 0), default=1, help="任务类型")
    ap.add_argument("-b", "--batch", type=lambda s: int(s, 0), default=0,
                    help="0x1005 目标批号，默认 0")
    ap.add_argument("--distance", type=float, default=0.0, help="0x1005 目标距离（米），0 忽略")
    ap.add_argument("--azimuth", type=float, default=0.0, help="0x1005 目标方位（度），0 忽略")
    ap.add_argument("--elevation", type=float, default=0.0, help="0x1005 目标俯仰（度），0 忽略")
    ap.add_argument("--course", type=float, default=0.0, help="0x1005 目标航向（度），0 忽略")
    ap.add_argument("--speed", type=float, default=0.0, help="0x1005 目标速度（m/s），0 忽略")
    ap.add_argument("--query", type=lambda s: int(s, 0), default=MSG_SILENCE_FB,
                    help="0xF001 查询的反馈报文 ID，默认 0x2092")
    ap.add_argument("--start", type=lambda s: int(s, 0), default=3000,
                    help="0x2091 静默区起点（0.01°），默认 3000")
    ap.add_argument("--end", type=lambda s: int(s, 0), default=6000,
                    help="0x2091 静默区终点（0.01°），默认 6000")
    ap.add_argument("--lon", type=float, default=117.123456, help="0x2011 经度")
    ap.add_argument("--lat", type=float, default=31.123456, help="0x2011 纬度")
    ap.add_argument("--alt", type=float, default=50.0, help="0x2011 海拔（米）")
    ap.add_argument("--ip-mode", type=lambda s: int(s, 0), default=0,
                    help="0x2081 配置模式：0 批量 / 1 指定，默认 0")
    ap.add_argument("--dsp", type=lambda s: int(s, 0), default=0,
                    help="0x2081 DSP 编号（批量模式忽略），默认 0")
    ap.add_argument("--ip", default="192.0.2.10", help="0x2081 DSP IP 地址")
    ap.add_argument("--mask", default="255.255.255.0", help="0x2081 子网掩码")
    ap.add_argument("--gateway", default="192.0.2.1", help="0x2081 网关")
    ap.add_argument("--ip-port", type=lambda s: int(s, 0), default=6280,
                    help="0x2081 DSP 端口，默认 6280")
    ap.add_argument("-s", "--seq", type=lambda s: int(s, 0), default=1, help="报文序号 0-255")
    ap.add_argument("--seconds", type=float, default=10.0, help="listen 模式抓取秒数，默认 10")
    ap.add_argument("--hex", action="store_true", help="只打印字节，不发送")
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--port", type=lambda s: int(s, 0), default=0x1888)
    ap.add_argument("--wait", type=float, default=1.5, help="等应答的秒数")
    args = ap.parse_args()

    if args.mode == "listen":
        return listen(args)
    if args.msg_id is None:
        ap.error("cmd/raw 模式需要指定 msg_id")

    frame = build_command(args)
    print(f"报文 0x{args.msg_id:04X}（{MSG_CMD.get(args.msg_id, '?')}）"
          f" 任务类型={args.task} seq={args.seq} 长度={len(frame)}")
    print(f"  {hexdump(frame)}")

    if args.hex:
        return 0

    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.settimeout(args.wait)
    s.sendto(frame, (args.host, args.port))
    print(f"  已发送到 {args.host}:{args.port}")

    got_any = False
    try:
        while True:
            data, _ = s.recvfrom(2048)
            got_any = True
            print(f"  收到 {len(data)} 字节")
            parse_ack(data)
            s.settimeout(0.15)
    except socket.timeout:
        return 0 if got_any else 1
    finally:
        s.close()


if __name__ == "__main__":
    sys.exit(main())
