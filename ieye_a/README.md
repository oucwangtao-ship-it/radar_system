# iEye 协议库（成员 A）

依据《iEye 系列雷达与指挥中心通信协议 V1.00.07》实现，
任何模块都可以直接链接。目录自包含，可整体拷走。

## 构建与自测

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

预期输出：`100% tests passed, 0 tests failed out of 2`。
两个用例分别是编解码 307 条断言、时序 29 条断言，失败时打印具体断言与行号。

## 文件

| 文件 | 内容 |
|---|---|
| `protocol.h` | 32 B 帧头 + 全部报文体结构体；`static_assert` 锁定每个字段偏移与整体尺寸 |
| `packet_codec.h` / `.cpp` | 和校验、CRC-16/MODBUS、打包、解包、篡改检测、十六进制打印 |
| `retry_channel.h` / `.cpp` | 命令通道：超时重发、ACK 按 seq 配对、RTT 统计 |
| `test_protocol.cpp` | 尺寸、偏移、往返编解码、校验、篡改、各报文整包长度 |
| `test_retry.cpp` | ACK seq 回填、超时判定、重发次数、迟到应答丢弃 |

## 报文长度对账

帧头 32 B + 报文体 + 校验 2 B。下表已写成编译期断言，改坏尺寸直接编译失败。

| 报文 | ID | 整包长度 | 状态 |
|---|---|---|---|
| 命令应答 | 0xF000 | 53 | ✅ |
| 查询雷达状态 | 0xF001 | 52 | ✅ |
| 通用命令（初始化/自校准/待机/搜索/模拟/上下电/展开撤收/伺服转停） | 0x1001~0x1009 | 51 | ✅ |
| 跟踪任务（独立字段表，比通用命令多 24 B） | 0x1005 | 75 | ✅ |
| IP 配置 / 反馈 | 0x2081 / 0x2082 | 164 | ✅ |
| 静默区配置 / 反馈 | 0x2091 / 0x2092 | 54 | ✅ |
| 航迹报文 | 0x3001 | 142 | ✅ |
| 状态报文 | 0x3002 | 200 | ✅ |

## 接口速查

```cpp
#include "packet_codec.h"
#include "retry_channel.h"
using namespace ieye;

TxContext tx;
tx.dev_id = kRadarDevId16;        // 0x3881，见下节「设备 ID」

// 1) 组一帧 0x3002 状态报文（seq / msg_count 由 ctx 自增）
StatusReportBody st{};
st.detect_range = 3000;
std::vector<uint8_t> pkt = encodePacket(tx, kMsgStatus, st);   // pkt.size() == 200

// 2) 解包：先验帧头与校验，再按类型拷贝报文体
FrameHead head;
StatusReportBody body;
DecodeError err;
if (!decodePacket(pkt.data(), pkt.size(), head, body, err)) {
    std::printf("坏包：%s\n", err.what.c_str());
}

// 3) 收到命令后组应答：seq 自动回填请求的 seq，业务代码没有机会写错
std::vector<uint8_t> ack = encodeAckFor(head, /*result=*/1, tx);

// 4) 指挥中心侧：下发命令 + 超时重发
CommandChannel ch;                          // 默认 1000 ms × 3 次
std::vector<uint8_t> cmd = encodePacket(tx, kMsgCmdSearch, TaskBody{});
FrameHead cmdHead;
std::memcpy(&cmdHead, cmd.data(), sizeof(cmdHead));
ch.send(cmd, cmdHead.seq, /*now_ms=*/0);

CommandChannel::Step s = ch.tick(1000);     // 上层的 10~20 ms 定时器里调用
if (s.should_send) { /* 把 ch.lastPacket() 重发出去 */ }

CommandChannel::AckResult r = ch.onAck(seq, result, now_ms);
// NoMatch   seq 对不上，丢弃（多为上一条命令的迟到应答）
// Ok        result >= 0，命令执行成功
// Rejected  result <  0，雷达执行失败
```

## 协议缺陷与当前裁决

协议原文有若干处自相矛盾或缺失，以下为当前实现的取舍，需在站会确认后写入数据字典：

| # | 问题 | 当前裁决 |
|---|---|---|
| 1 | 校验范围未定义 | 整包去掉末尾 2 字节；和校验取低 16 位；CRC-16/MODBUS（0xA001 反射、初值 0xFFFF、无最终异或）；小端存放。**默认方式取协议帧头默认值 1（和校验）**，CRC-16 按帧头字段切换 |
| 2 | 状态报文周期：正文两处写 50 Hz，报文总述表写 10 Hz | **默认 50 Hz，可配 10 Hz**。带宽核算：200 B × 50 Hz = 10 KB/s，按 8 部雷达组播约 80 KB/s，百兆链路余量充足 |
| 3 | 设备 ID 80001 装不进 `uint16` | 取低 16 位 `0x3881`；若改用 `uint32` 需升协议版本 |
| 4 | 命令应答的 `seq` 未说明 | 必须复制请求的 `seq`，否则请求方无法配对；`encodeAckFor` 强制此规则 |
| 5 | `msg_count` 是否两端共用 | 各角色独立计数，互不干扰 |
| 6 | 0x2011 / 0x2012 位置配置与反馈：总述表有 ID，正文无字段表 | 按「经度 double + 纬度 double + 海拔 float + 预留 16」推定，待与指挥中心方确认 |
| 7 | 0xF002 健康监测：总述表有 ID，正文无字段表 | 暂不实现 |
| 8 | 0x1001 / 0x1002 / 0x1007 / 0x1009：只有任务名，无载荷表 | 复用 17 B 通用命令载荷 |
| 9 | 频点配置、杂波抑制配置：有字段表但未标报文 ID | 载荷已定义（16 B / 15 B），ID 待分配 |
| 10 | 查询协议表把 0x2072 写作「雷达IP反馈」，与 0x2081/0x2082 冲突 | 以 0x2081/0x2082 为准 |

## 时序规则

`ACK_TIME_OUT` 默认 1 s、`RESEND_NUM` 默认 3 次。时间轴：

```
t=0     首发
t=1000  重发 #1
t=2000  重发 #2
t=3000  重发 #3
t=4000  判定通信错误（共发送 4 次）
```

RTT 从**首发**时刻计算，不从最近一次重发算，否则重发会把 RTT 算短。
