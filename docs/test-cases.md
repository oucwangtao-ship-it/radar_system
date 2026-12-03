# 测试用例与执行记录

> 版本：v0.1（2026-12-03） 负责人：E
> 用例与 `libs/protocol/tests/test_protocol.cpp` 的 43 个 `CHECK` 断言一一对应：一条用例 = 一个断言。
> 状态标记：✅ 通过 / ❌ 失败 / ⏸ 阻塞或待补。

## 1. 执行约定

| 项 | 内容 |
|---|---|
| 前置 | 仓库根 `Project\`，已按 `README.md` 完成 Debug 构建 |
| 命令 | `.\build\libs\protocol\Debug\test_protocol.exe` |
| 判定 | 退出码 0；输出 `通过 43 项，失败 0 项`；失败项会打印 `[FAIL] 文件:行 断言` |
| 证据 | 输出全文留存（个人工作区，不提交）；报告引用时贴原文 |
| 版本 | 代码 `9d53d24`（master，文档改动未提交） |

## 2. 汇总

| 组 | 范围 | 用例数 | 状态 |
|---|---|---|---|
| LAY | 帧头与载荷布局 | 6 | ✅ |
| CKS | 校验算法（和校验 / CRC16） | 2 | ✅ |
| CMD | 0x1004 命令往返 | 10 | ✅ |
| NEG | 篡改与截断检测 | 4 | ✅ |
| CRC | CRC16 模式往返 | 3 | ✅ |
| ACK | 0xF000 应答 | 6 | ✅ |
| TRK | 0x3001 航迹 | 5 | ✅ |
| STA | 0x3002 状态 | 5 | ✅ |
| GLD | 黄金报文（回归基线） | 2 | ✅ |
| **合计** | | **43** | **全部通过** |

## 3. 用例明细

### 3.1 LAY — 布局

| 编号 | 断言 | 期望 | 实测 | 结论 |
|---|---|---|---|---|
| TC-PROTO-LAY-001 | `sizeof(FrameHead) == 32` | 32 B | 32 | ✅ |
| TC-PROTO-LAY-002 | `sizeof(CommandPayload) == 17` | 17 B | 17 | ✅ |
| TC-PROTO-LAY-003 | `sizeof(AckPayload) == 19` | 19 B | 19 | ✅ |
| TC-PROTO-LAY-004 | `sizeof(TrackInfo) == 50` | 50 B | 50 | ✅ |
| TC-PROTO-LAY-005 | `sizeof(TrackPayload) == 87` | 87 B | 87 | ✅ |
| TC-PROTO-LAY-006 | `sizeof(StatusPayload) == 166` | 166 B | 166 | ✅ |

### 3.2 CKS — 校验

| 编号 | 断言 | 期望 | 实测 | 结论 |
|---|---|---|---|---|
| TC-PROTO-CKS-001 | `sum16({01,02,03}, 3) == 0x0006` | 0x0006 | 0x0006 | ✅ |
| TC-PROTO-CKS-002 | `crc16Modbus("123456789") == 0x4B37` | 0x4B37 | 0x4B37 | ✅ |

### 3.3 CMD — 0x1004 命令往返（seq=7, counter=100, CHECK_SUM）

| 编号 | 断言 | 期望 | 实测 | 结论 |
|---|---|---|---|---|
| TC-PROTO-CMD-001 | 整包长度 `n` | 51 = 32+17+2 | 51 | ✅ |
| TC-PROTO-CMD-002 | `decode(buf, n, v)` | true | true | ✅ |
| TC-PROTO-CMD-003 | `v.head.msg_id` | `MSG_CMD_SEARCH`(0x1004) | 一致 | ✅ |
| TC-PROTO-CMD-004 | `v.head.total_len` | 等于 `n` | 一致 | ✅ |
| TC-PROTO-CMD-005 | `v.head.seq` | 7 | 7 | ✅ |
| TC-PROTO-CMD-006 | `v.head.counter` | 100 | 100 | ✅ |
| TC-PROTO-CMD-007 | `v.head.checksum_mode` | CHECK_SUM(1) | 1 | ✅ |
| TC-PROTO-CMD-008 | `v.payload_len` | `sizeof(CommandPayload)` | 一致 | ✅ |
| TC-PROTO-CMD-009 | `asPayload(v, back)` | true | true | ✅ |
| TC-PROTO-CMD-010 | `back.task_type` | 0x01 | 0x01 | ✅ |

### 3.4 NEG — 篡改与截断

| 编号 | 操作 | 期望 | 实测 | 结论 |
|---|---|---|---|---|
| TC-PROTO-NEG-001 | 翻转载荷 1 bit（`bad[40] ^= 1`） | decode 失败 | 失败 | ✅ |
| TC-PROTO-NEG-002 | 翻转帧头长度字段（`bad[4] ^= 1`） | decode 失败 | 失败 | ✅ |
| TC-PROTO-NEG-003 | 截断 1 字节（`n-1`） | decode 失败 | 失败 | ✅ |
| TC-PROTO-NEG-004 | 魔数改 `'X'` | decode 失败 | 失败 | ✅ |

### 3.5 CRC — CRC16 模式往返（seq=8, counter=101）

| 编号 | 断言 | 期望 | 实测 | 结论 |
|---|---|---|---|---|
| TC-PROTO-CRC-001 | 整包长度 | 51 | 51 | ✅ |
| TC-PROTO-CRC-002 | `decode(buf2, n2, v)` | true | true | ✅ |
| TC-PROTO-CRC-003 | `v.head.checksum_mode` | CHECK_CRC16(2) | 2 | ✅ |

### 3.6 ACK — 应答 0xF000（确认 0x1004，result=1）

| 编号 | 断言 | 期望 | 实测 | 结论 |
|---|---|---|---|---|
| TC-PROTO-ACK-001 | 整包长度 | 53 = 32+19+2 | 53 | ✅ |
| TC-PROTO-ACK-002 | `decode` | true | true | ✅ |
| TC-PROTO-ACK-003 | `v.head.msg_id` | `MSG_ACK`(0xF000) | 一致 | ✅ |
| TC-PROTO-ACK-004 | `asPayload` | true | true | ✅ |
| TC-PROTO-ACK-005 | `ackBack.cmd_msg_id` | `MSG_CMD_SEARCH` | 一致 | ✅ |
| TC-PROTO-ACK-006 | `ackBack.result` | 1 | 1 | ✅ |

### 3.7 TRK — 航迹 0x3001（track_id=1001，方位 45.5°）

| 编号 | 断言 | 期望 | 实测 | 结论 |
|---|---|---|---|---|
| TC-PROTO-TRK-001 | 整包长度 | 121 = 32+87+2 | 121 | ✅ |
| TC-PROTO-TRK-002 | `decode` | true | true | ✅ |
| TC-PROTO-TRK-003 | `asPayload` | true | true | ✅ |
| TC-PROTO-TRK-004 | `trBack.track.track_id` | 1001 | 1001 | ✅ |
| TC-PROTO-TRK-005 | `trBack.track.azimuth` | 45.5 | 45.5 | ✅ |

### 3.8 STA — 状态 0x3002（work_state=SEARCH，探测距离 15000）

| 编号 | 断言 | 期望 | 实测 | 结论 |
|---|---|---|---|---|
| TC-PROTO-STA-001 | 整包长度 | 200 = 32+166+2 | 200 | ✅ |
| TC-PROTO-STA-002 | `decode` | true | true | ✅ |
| TC-PROTO-STA-003 | `asPayload` | true | true | ✅ |
| TC-PROTO-STA-004 | `stBack.work_state` | `STATE_SEARCH`(0x14) | 一致 | ✅ |
| TC-PROTO-STA-005 | `stBack.detect_range_m` | 15000 | 15000 | ✅ |

### 3.9 GLD — 黄金报文（逐字节基线）

| 编号 | 断言 | 期望 | 实测 | 结论 |
|---|---|---|---|---|
| TC-PROTO-GLD-001 | 0x1004 + 和校验 整包 HEX | 51 B，`48 52 47 4B … 0F 05` | 一字不差 | ✅ |
| TC-PROTO-GLD-002 | 0x1004 + CRC16 整包 HEX | 51 B，`48 52 47 4B … 45 AE` | 一字不差 | ✅ |

> 黄金报文一旦红，说明帧头布局、字段顺序或校验范围被改动，按协议变更流程处理。

## 4. 覆盖缺口（登记，不删）

| 编号 | 缺口 | 风险 | 建议 | 状态 |
|---|---|---|---|---|
| GAP-001 | `SilenceZonePayload`(20 B) 无往返用例 | 静默区功能上线才发现字段错位 | A 补 encode/decode 用例 | ⏸ 待补 |
| GAP-002 | `kMaxPacket`(2048) 上限与超长包拒绝未测 | 超长包行为未定义 | 补边界用例 | ⏸ 待补 |
| GAP-003 | `checksum_mode` 非法值（如 3）行为未测 | 非法模式可能被误判为不校验 | 明确策略并补测 | ⏸ 待补 |
| GAP-004 | `seq` 0–255 回绕未测 | 长时间运行 seq 连续性 | 补回绕用例 | ⏸ 待补 |
| GAP-005 | 0x1003/0x1005/0x1008 未逐条往返（共用 `CommandPayload`，只验了 0x1004） | 报文 ID 映射错误可能漏检 | 参数化补测 | ⏸ 待补 |
| OBS-001 | 构建有 C4127（常量条件）告警，测试仍通过 | 不影响结论，告警噪声 | A 后续清理 | 观察 |

## 5. 端到端用例（⏸ 依赖 `apps/`）

| 编号 | 场景 | 步骤要点 | 期望 | 状态 |
|---|---|---|---|---|
| TC-E2E-001 | 0x3001 loopback | sim 发一包 → 解码 | track_id/距离/方位一致，seq 连续 | ⏸ 待 `radar_sim` |
| TC-E2E-002 | 状态机 | 0x1003 → 状态回显 → F000 应答 | 状态与应答一致 | ⏸ |
| TC-E2E-003 | 静默区 | 0x2091 配置后目标进入静默区 | 不再上报该目标 | ⏸ |
| TC-E2E-004 | 多目标 | 50 条航迹持续上报 | 不丢包、不乱序 | ⏸ |
| TC-E2E-005 | seq 去重 | 同一 `(device_id,msg_id,seq)` 3 秒内重发 | 只执行一次并计数 | ⏸ |

## 6. 执行记录

| 日期 | 用例范围 | 命令 | 结果 | 证据 |
|---|---|---|---|---|
| 2026-12-03 | 全部 43 项 | `.\build\libs\protocol\Debug\test_protocol.exe` | 通过 43，失败 0，退出码 0 | `selftest.log`（留存） |

环境：按 `README.md` 要求（VS2022 / CMake ≥ 3.20 / Windows），构建命令 `cmake -S . -B build -A x64` + `cmake --build build --config Debug`。

> 复测规则：新增用例追加行；失败修复后追加"复测"行，不覆盖历史。
