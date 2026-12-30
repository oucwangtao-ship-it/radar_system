# 测试用例与执行记录

> 版本：v1.3（2026-12-30） 负责人：E
> 协议版本：iEye 系列雷达与指挥中心通信协议 V1.00.07（统一口径：`0x1005` 75 B / `0x3001` 142 B / `0x3002` 200 B / `0x2081` 164 B）
> 状态标记：✅ 通过 / ❌ 失败 / 🟡 阶段已验 / ⏸ 阻塞或待测。
> 历史记录只追加不覆盖；失败/阻塞用例保留历史，修复后追加复测结论。

## 1. 执行约定

| 项 | 内容 |
|---|---|
| 前置 | 仓库根 `Project\`，按 `README.md` 完成 Debug 构建（全量应用需 Qt 5.15+；仅协议门禁可传 `-DRADAR_WITH_APPS=OFF`） |
| 协议自测命令 | `.\build\libs\protocol\Debug\test_protocol.exe` |
| 全量测试命令 | `ctest --test-dir build -C Debug --output-on-failure`（共 **18 组**：协议内核 + `ieye_a` 2 组 + 打击逻辑/控件 2 组 + 仿真器 2 组 + 显示端 2 组 + 配置端 9 组） |
| 协议自测判定 | 退出码 0；输出末尾 `通过 65 项，失败 0 项`、`协议内核自测：全部通过`；全量 `ctest` `100% tests passed, 0 tests failed out of 18` |
| 仿真器探针命令 | 启动 `radar_sim.exe` 后，另开终端运行 `python tools\probe.py cmd <msg_id> ...` 或 `python tools\probe.py listen --seconds 10` |
| 证据规范 | 输出原文与日志/截图留存个人证据区（不提交仓库），本文与报告按相对文件名引用并贴输出原文末尾 |
| 当前核对版本 | `1b2ad95`（`origin/main` 含 PR #1–#36 全量合入，含 PR #36 `ieye_a/` 边界防护）+ 本地 `ui/strike/` 单测扩充 |

## 2. 用例总览

| 模块 | 编号前缀 | 数量 | 当前状态 | 对应验收项 |
|---|---|---|---|---|
| 协议内核（10 分组 + `IEYE_A_CROSS_CHECK`） | `TC-PROTO-*` | 65 | ✅ **65/65 通过**（含 16 条跨库 `static_assert`） | AC-01 |
| 端到端与仿真/配置闭环 | `TC-E2E-*` | 14 | ✅ **14/14 通过**（其中 `TC-E2E-006` 复测关单；`TC-E2E-013` 已完成 60 s / 7200 包实测） | AC-02 / AC-03 / AC-06 |
| 显示/配置/打击界面 | `TC-UI-*` | 7 | ✅ **5 通过 / 2 阶段已验**（C 已交 `display/PERF.md` 实测、B/E 已通 `threat_ranking_unit`/`strike_logic_unit`；四端同屏终演待彩排） | AC-07 |
| 性能、稳定性与日志 | `TC-NFR-*` | 5 | ✅ **4 通过 / 1 阶段已测**（`AC-02` 306,001 包零丢包、`AC-05` 30 分钟内存句柄零泄漏、`AC-06` 三端日志与渲染均通过；仅 `AC-04` 已测分布待师定书面阈值） | AC-02 / AC-04 / AC-05 / AC-06 |
| **合计** | | **91**（协议 65 + 集成/系统 26） | **88 通过 / 3 阶段已测（0 失败）** | |

> 另纳入 `ctest` 自动化回归（18 组全通过，0 失败）：`ieye_a` 协议/重发（312 + 32 断言，含 PR #36 边界防护）、`ui/strike` 逻辑（81 断言）与控件回归（24 断言）、`sim` 跟踪命令与威胁排序/真态势适配（`track_command_unit`、`threat_ranking_unit`）、`display` 几何与航迹存储（`display_geometry`、`display_track_store`）、`console` 9 组单测（`cfg_core`/`cfg_window`/`cfg_live`/`cfg_cli`/`cfg_settings`/`cfg_session`/`cfg_history`/`cfg_service`/`cfg_query`）及 `console/demo.cmake` 17 项检查。

---

## 3. 协议内核用例明细（`TC-PROTO-*`，65 条）

> 与 `libs/protocol/tests/test_protocol.cpp` 的 65 个 `CHECK` 断言一一对应（PR #12/#17 统一协议口径后由 43 条扩充至 65 条，并在根构建启用 `IEYE_A_CROSS_CHECK` 锁死与 `ieye_a/` 的 16 条编译期布局断言）。

### 3.1 LAY — 布局（10 条）

| 编号 | 断言 | 期望 | 实测 | 结论 |
|---|---|---|---|---|
| TC-PROTO-LAY-001 | `sizeof(FrameHead) == 32` | 32 B | 32 | ✅ |
| TC-PROTO-LAY-002 | `sizeof(CommandPayload) == 17` | 17 B | 17 | ✅ |
| TC-PROTO-LAY-003 | `sizeof(TrackCmdPayload) == 41`（PR #12 新增） | 41 B | 41 | ✅ |
| TC-PROTO-LAY-004 | `sizeof(AckPayload) == 19` | 19 B | 19 | ✅ |
| TC-PROTO-LAY-005 | `sizeof(QueryPayload) == 18`（PR #12 新增） | 18 B | 18 | ✅ |
| TC-PROTO-LAY-006 | `sizeof(SilenceZonePayload) == 20`（PR #12 新增） | 20 B | 20 | ✅ |
| TC-PROTO-LAY-007 | `sizeof(PositionPayload) == 36`（PR #12 新增） | 36 B | 36 | ✅ |
| TC-PROTO-LAY-008 | `sizeof(TrackInfo) == 71`（PR #12 由 50 B 统一为 71 B） | 71 B | 71 | ✅ |
| TC-PROTO-LAY-009 | `sizeof(TrackPayload) == 108`（PR #12 由 87 B 统一为 108 B） | 108 B | 108 | ✅ |
| TC-PROTO-LAY-010 | `sizeof(StatusPayload) == 166` | 166 B | 166 | ✅ |

### 3.2 CKS — 校验（2 条）

| 编号 | 断言 | 期望 | 实测 | 结论 |
|---|---|---|---|---|
| TC-PROTO-CKS-001 | `sum16({01,02,03}, 3) == 0x0006` | 0x0006 | 0x0006 | ✅ |
| TC-PROTO-CKS-002 | `crc16Modbus("123456789") == 0x4B37` | 0x4B37 | 0x4B37 | ✅ |

### 3.3 CMD — 0x1004 命令往返（10 条，seq=7, counter=100, CHECK_SUM）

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

### 3.3b TCMD — 0x1005 跟踪命令往返（12 条，PR #12 新增，seq=12, counter=104）

| 编号 | 断言 | 期望 | 实测 | 结论 |
|---|---|---|---|---|
| TC-PROTO-TCMD-001 | 整包长度 `tn` | 75 = 32+41+2 | 75 | ✅ |
| TC-PROTO-TCMD-002 | `decode(tbuf, tn, v)` | true | true | ✅ |
| TC-PROTO-TCMD-003 | `v.head.msg_id` | `MSG_CMD_TRACK`(0x1005) | 一致 | ✅ |
| TC-PROTO-TCMD-004 | `v.payload_len` | `sizeof(TrackCmdPayload)`(41) | 41 | ✅ |
| TC-PROTO-TCMD-005 | `asPayload(v, tcmdBack)` | true | true | ✅ |
| TC-PROTO-TCMD-006..012 | `task_type=1`, `batch_no=2026`, `distance=8500`, `azimuth=45.5`, `elevation=12`, `course=210`, `speed=25` | 7 项逐一相等 | 全一致 | ✅ |

### 3.4 NEG — 篡改与截断（4 条）

| 编号 | 操作 | 期望 | 实测 | 结论 |
|---|---|---|---|---|
| TC-PROTO-NEG-001 | 翻转载荷 1 bit（`bad[40] ^= 1`） | decode 失败 | 失败 | ✅ |
| TC-PROTO-NEG-002 | 翻转帧头长度字段（`bad[4] ^= 1`） | decode 失败 | 失败 | ✅ |
| TC-PROTO-NEG-003 | 截断 1 字节（`n-1`） | decode 失败 | 失败 | ✅ |
| TC-PROTO-NEG-004 | 魔数改 `'X'` | decode 失败 | 失败 | ✅ |

### 3.5 CRC — CRC16 模式往返（3 条，seq=8, counter=101）

| 编号 | 断言 | 期望 | 实测 | 结论 |
|---|---|---|---|---|
| TC-PROTO-CRC-001 | 整包长度 | 51 | 51 | ✅ |
| TC-PROTO-CRC-002 | `decode(buf2, n2, v)` | true | true | ✅ |
| TC-PROTO-CRC-003 | `v.head.checksum_mode` | CHECK_CRC16(2) | 2 | ✅ |

### 3.6 ACK — 应答 0xF000（6 条，确认 0x1004，result=1）

| 编号 | 断言 | 期望 | 实测 | 结论 |
|---|---|---|---|---|
| TC-PROTO-ACK-001 | 整包长度 | 53 = 32+19+2 | 53 | ✅ |
| TC-PROTO-ACK-002 | `decode` | true | true | ✅ |
| TC-PROTO-ACK-003 | `v.head.msg_id` | `MSG_ACK`(0xF000) | 一致 | ✅ |
| TC-PROTO-ACK-004 | `asPayload` | true | true | ✅ |
| TC-PROTO-ACK-005 | `ackBack.cmd_msg_id` | `MSG_CMD_SEARCH` | 一致 | ✅ |
| TC-PROTO-ACK-006 | `ackBack.result` | 1 | 1 | ✅ |

### 3.7 TRK — 航迹 0x3001（11 条，统一 142 B，含 PR #12 补齐的 6 项扩展字段断言）

| 编号 | 断言 | 期望 | 实测 | 结论 |
|---|---|---|---|---|
| TC-PROTO-TRK-001 | 整包长度 | 142 = 32+108+2 | 142 | ✅ |
| TC-PROTO-TRK-002 | `decode` | true | true | ✅ |
| TC-PROTO-TRK-003 | `asPayload` | true | true | ✅ |
| TC-PROTO-TRK-004 | `trBack.track.track_id` | 1001 | 1001 | ✅ |
| TC-PROTO-TRK-005 | `trBack.track.azimuth` | 45.5 | 45.5 | ✅ |
| TC-PROTO-TRK-006..011 | `target_type=1`, `target_size=2`, `quality=92`, `raw_distance=8490`, `raw_azimuth=45.2`, `raw_elevation=11.8` | 6 项逐一相等 | 全一致 | ✅ |

### 3.8 STA — 状态 0x3002（5 条，work_state=SEARCH，探测距离 15000）

| 编号 | 断言 | 期望 | 实测 | 结论 |
|---|---|---|---|---|
| TC-PROTO-STA-001 | 整包长度 | 200 = 32+166+2 | 200 | ✅ |
| TC-PROTO-STA-002 | `decode` | true | true | ✅ |
| TC-PROTO-STA-003 | `asPayload` | true | true | ✅ |
| TC-PROTO-STA-004 | `stBack.work_state` | `STATE_SEARCH`(0x14) | 一致 | ✅ |
| TC-PROTO-STA-005 | `stBack.detect_range_m` | 15000 | 15000 | ✅ |

### 3.9 GLD — 黄金报文（2 条，逐字节基线）

| 编号 | 断言 | 期望 | 实测 | 结论 |
|---|---|---|---|---|
| TC-PROTO-GLD-001 | 0x1004 + 和校验 整包 HEX | 51 B，`48 52 47 4B … 0F 05` | 一字不差 | ✅ |
| TC-PROTO-GLD-002 | 0x1004 + CRC16 整包 HEX | 51 B，`48 52 47 4B … 45 AE` | 一字不差 | ✅ |

---

## 4. 协议覆盖缺口（登记，不删）

| 编号 | 缺口 | 风险 | 建议 | 状态 |
|---|---|---|---|---|
| GAP-001 | `SilenceZonePayload`(20 B) 在 `test_protocol.cpp` 仅测 `sizeof`，往返由 E2E 与 `ieyea_protocol_unit` 覆盖 | 低（已跨端实测覆盖） | 视余量补进 `test_protocol.cpp` | 🟡 已由 E2E/ieye_a 覆盖 |
| GAP-002 | `kMaxPacket`(2048) 上限与超长包拒绝在 `test_protocol.cpp` 未单独断言（`ieyea_protocol_unit` 已覆盖） | 低 | 视余量补边界用例 | 🟡 已由 `ieye_a` 覆盖 |
| GAP-003 | `checksum_mode` 非法值（如 3）行为未在 `test_protocol.cpp` 单独断言 | 低 | 明确策略并补测 | ⏸ 观察 |
| GAP-004 | `seq` 0–255 回绕在 `test_protocol.cpp` 未测（已在 10201 包 E2E 连续流中实测 39 轮回绕全单调） | 已实测覆盖 | 留档 | ✅ E2E 已验 |
| GAP-005 | `0x1005` 已单列 12 项往返，`0x1003`/`0x1008` 共用 `CommandPayload` 且经 E2E 全覆盖 | 低 | 留档 | ✅ E2E 已验 |
| OBS-001 | `libs/protocol/tests/test_protocol.cpp` 的 `CHECK(sizeof(...))` 曾触发 MSVC `/W4` C4127 常量条件告警 | 告警噪声 | PR #24（`0d71073`）将 `CHECK` 改为函数调用，2026-12-30 复测全工程零编译告警 | ✅ 已修复关闭 |

---

## 5. 端到端、界面与非功能用例（26 条）

> 执行人默认为 E；失败历史保留，复测结论追加记录。

### 5.1 端到端与仿真/配置闭环（`TC-E2E-*`，14 条）

| 编号 | 对应报文/需求 | 前置条件 | 操作步骤 | 期望结果 | 实测结果 | 状态 | 执行人/日期 |
|---|---|---|---|---|---|---|---|
| TC-E2E-001 | `0x3001` 航迹回环 | `radar_sim -r 50 -n 12` 切搜索态（`0x1004`） | 在 `127.0.0.1:0x1889` 接收并独立校验 `0x3001` 整包与字段 | 整包 142 B（统一口径）；`track_id`/斜距/方位/速度合法，校验通过，`seq` 单调递增 | 实收 7200 包 142 B 航迹（12 批 `1001..1012`），`bad=0`，`seq` 全程单调（`e2e_nfr_summary.log`） | ✅ 通过 | E / 2026-12-29 |
| TC-E2E-002 | 状态机合法迁移（`0x1004`/`0x1005` 75 B/`0x1003` + `0xF000`） | `radar_sim` 启动（默认待机、已展开） | 依次发 `0x1004` → `0x1005(t=1,b=1001)`(75 B) → `0x1005(t=0)`(75 B) → `0x1003` | 4 次均收到 53 B 的 `0xF000`，`result=1`，状态依次：待机→搜索→跟踪→搜索→待机 | 12/23 初测通过；12/29 升级 75 B `0x1005` 后复测 4/4 返回 `result=1`（`e2e_nfr_summary.log`） | ✅ 通过 | E / 2026-12-29 |
| TC-E2E-003 | 状态机非法迁移拒绝对照（`0x1005`/`0x1008`） | `radar_sim` 处于待机且已展开 | 待机发 `0x1005(t=1)` → `0x1008(t=0)` 撤收 → `0x1004` → `0x1008(t=1)` 展开 → `0x1004` | 返回序列：`-1 / 1 / -1 / 1 / 1` | 12/23 初测通过；12/29 复测返回 `-1 / 1 / -1 / 1 / 1` 逐项一致（`e2e_nfr_summary.log`） | ✅ 通过 | E / 2026-12-29 |
| TC-E2E-004 | `0x1008` 撤收中断搜索/跟踪 | `radar_sim` 处于搜索态 | 发 `0x1008 -t 0` → 再发 `0x1004` → 再发 `0x1008 -t 1` | 撤收返 `1` 回待机；未展开搜索返 `-1`；展开返 `1` | 12/23 初测通过；12/29 复测 `retract->1; search->-1; deploy->1`（`e2e_nfr_summary.log`） | ✅ 通过 | E / 2026-12-29 |
| TC-E2E-005 | 超时重发去重（同 `(device_id, msg_id, seq)` 3 秒内） | `radar_sim` 运行中 | 1 秒内连发两次 `0x1004 seq=30`；等待 3.2 秒再发 `seq=30` | 第 1 次执行；第 2 次日志标"重复包，未重复执行"；3.2 秒后第 3 次正常执行 | 12/23 初测通过；12/29 复测 11:11:19 执行→重复拦截、11:11:22 恢复执行（`radar_sim.log`） | ✅ 通过 | E / 2026-12-29 |
| TC-E2E-006 | 去重键隔离回归（3 秒内同 `seq` 不同 `msg_id`） | `radar_sim` 处于待机状态 | 1 秒内连发 `0x1004 seq=31` 与 `0x1005(t=1,b=1001) seq=31` | 第 2 条因 `msg_id` 不同不得判重，应转入跟踪并返回 `result=1` | **历史（2026-12-23）**：❌ 失败，复现 `DEF-002`（误判重复停在搜索）。<br>**复测（2026-12-29，PR #11 修复后）**：✅ `[#17] CMD_SEARCH(0x1004) seq=31 → 状态=搜索` 后立即 `[#18] CMD_TRACK(0x1005) seq=31 → 结果=1 状态=跟踪 转入跟踪（已应用目标参数）`，`DEF-002` 正式关闭（`e2e_nfr_summary.log`） | ✅ 复测通过 | E / 2026-12-29 |
| TC-E2E-007 | 非法包拦截计数与双写日志 | `radar_sim` 启动，写 `radar_sim.log` | 发送 3 类非法包：错魔数、截断 1 B、翻转 1 bit | 3 包均无回包；stderr 与 `radar_sim.log` 递增输出 `累计非法 1/2/3` | 12/23 初测通过；12/29 复测 3 包均无回包，`radar_sim.log` 实时输出 `累计非法 1/2/3`（`e2e_nfr_summary.log`） | ✅ 通过 | E / 2026-12-29 |
| TC-E2E-008 | `0x3002` 状态报文 50 Hz 周期与 10 Hz 可配 | `radar_sim` 分别以 `-r 50` 与 `-r 10` 启动 | 两档各连续抓包 ≥10 秒统计 `0x3002` 包数与长度 | 50 Hz 档 10 秒 `480–520` 包（200 B）；10 Hz 档 10 秒 `95–105` 包（200 B） | 50 Hz 档：10 秒实收 **500 包**（60 秒均频 **50.02 Hz**）；10 Hz 档：10 秒实收 **101 包**（**10.10 Hz**），均为 200 B，`bad=0`（`e2e_nfr_summary.log`） | ✅ 通过 | E / 2026-12-29 |
| TC-E2E-009 | 静默区配置与回读（`0x2091`/`0x2092`） | `radar_sim` 搜索态（12 批目标） | 下发 `0x2091(0, 18000)`（0°–180°）→ 发 `0xF001(0x2092)` 回读 → 抓 1.5 s `0x3001` → 清零 `(0,0)` 复抓 | 回读 `(0,18000)` 一致；扇区内 0 条航迹上报；清零后恢复 12 批 | `0x2092` 反馈与查询回读均为 `(0,18000)`；静默期间 0°–180° 上报 **0 条**（仅其余 6 批）；清零后恢复全 12 批（`e2e_nfr_summary.log`） | ✅ 通过 | E / 2026-12-29 |
| TC-E2E-010 | 雷达位置配置/回读与航迹同步（`0x2011`/`0x2012`） | `radar_sim` 搜索态 | 下发 `0x2011(120.491234, 36.161234, 88.5)` → 查 `0x2012` → 检后续 `0x3001` | `0x2012` 误差 ≤ 1e-5；后续 `0x3001` 雷达经纬高同步更新 | `0x2012` 回读 `(120.491234, 36.161234, 88.50)`；后续 `0x3001` 嵌入坐标完全同步（`e2e_nfr_summary.log`） | ✅ 通过 | E / 2026-12-29 |
| TC-E2E-011 | 雷达 IP 批量模式配置与提示（`0x2081`） | `radar_sim` + `console` `cfg_live`/`cfg_window` | 真 UDP 下发 164 B `0x2081(mode=0)` + 复跑 `cfg_live`/`cfg_window` 单测 | 164 B 校验通过、`result=1`，仿真与配置端均明示"需下电重启生效"且不改本机网卡 | 真 UDP 返回 `result=1`，`radar_sim.log` 记 `IP 配置已接收，需下电重启生效`；`cfg_live` 与 `cfg_window` 均通过（`e2e_nfr_summary.log`、`verify.log`） | ✅ 通过 | E / 2026-12-29 |
| TC-E2E-012 | `console` 命令超时重发（1 s × 3 次） | `console/test_live_link.cpp`（`cfg_live`）+ `cfg_session` + `ieyea_retry_unit` | 断开/禁回包下发 `0x1004`，校验首发 + 3 次同 `seq` 重发与超时回调 | 共发 4 帧同 `seq` 命令并触发 `timeout(retries=3)`；边界 999/1000/3999/4000 ms 准确 | `ctest` 中 `cfg_live`（0.34 s）、`cfg_session`（0.04 s）、`ieyea_retry_unit`（29/29）及 `demo.cmake` 第 8–10 步均通过（`verify.log`、`console_demo.log`） | ✅ 通过 | E / 2026-12-29 |
| TC-E2E-013 | 多目标持续上报（≥10 批） | `radar_sim -r 50 -n 12` 搜索态 | 连续采集 `0x3001` 校验批号、方位 `[0,360)`、距离 `[500,15000]` 与校验位 | ≥10 批持续更新、无重号、无非法包 | 60 秒连续实测：12 批（`1001..1012`）稳定上报 7200 包，方位 `[0.043°, 359.993°]`，距离全合法，`bad=0`（注：60 s 阶段通过，5 分钟长跑可按需复跑；`e2e_nfr_summary.log`） | ✅ 通过（60 s） | E / 2026-12-29 |
| TC-E2E-014 | 端口与 IP 配置化（禁硬编码） | `radar_sim -a 127.0.0.1 -p 16280 -o 16281` | `probe.py cmd 0x1004 -s 50 --port 16280` + `probe.py listen --port 16281 --seconds 2` | 命令返回 `result=1`，`listen` 退出码 0 且 `bad=0` | `probe_cmd_rc=0`（`被响应命令=0x1004 结果=1`），`probe_listen_rc=0`（`e2e_nfr_summary.log`、`probe_listen_2s.json`） | ✅ 通过 | E / 2026-12-29 |

### 5.2 界面与交互用例（`TC-UI-*`，7 条）

| 编号 | 对应模块/需求 | 前置条件 | 操作步骤 | 期望结果 | 实测结果 | 状态 | 执行人/日期 |
|---|---|---|---|---|---|---|---|
| TC-UI-001 | PPI 静态刻度与极坐标方位 | `display` 启动（`display_geometry` 单测 + C 实机） | 校验 0°/90°/180°/270° 半量程落点与极坐标变换 | 0° 正上、90° 正右、180° 正下、270° 正左，落于半量程环 | `ctest` 中 `display_geometry` 通过（`verify.log`）；C 在 `display/PERF.md` 提交 12 批实机核对通过记录，E 复核通过 | ✅ 通过 | C / E / 2026-12-29 |
| TC-UI-002 | 航迹表维护与目标老化移除 | `display_track_store` 单测 + C 实机 | 目标 3 s 无更新置灰失效、10 s 移除 | 失效批 3 s 置灰、10 s 自动移除无幽灵点 | `ctest` 中 `display_track_store` 与 `threat_ranking_unit` 老化断言均通过（`verify.log`）；C 在 `display/PERF.md` 实机核对通过 | ✅ 通过 | C / E / 2026-12-29 |
| TC-UI-003 | 状态栏回显与断链/丢包告警 | `display` 接收 `0x3002`（50 Hz） | 切换 `0x1004`/`0x1003`、注入故障位、关闭仿真器 >3 s | 状态条实时同步、故障位高亮、断链 3 s 红条告警且恢复消除 | C 在 `display/PERF.md` 实机核对通过；`threat_ranking_unit` 验证 3 s 断链判定通过（`verify.log`） | ✅ 通过 | C / E / 2026-12-29 |
| TC-UI-004 | 配置端四区联动（连接/任务/参数/状态） | `radar_cfg` Qt 窗口（`cfg_window` + `cfg_live`） | 覆盖模拟连接、成功/超时、三类表单读写、频点只读提示与真 UDP 发送 | 表单反馈、状态回显、频点只读提示、日志筛选全部正确 | `ctest` 中 `cfg_window`（真实 Qt 控件离屏验证）、`cfg_live`、`cfg_cli` 与 `demo.cmake` 17/17 全部通过（`verify.log`、`console_demo.log`）；待答辩前四端实屏彩排留图 | 🟡 自动化全过，待实屏彩排 | D / E / 2026-12-29 |
| TC-UI-005 | 目标威胁排序可解释性（任务 5） | `threat_ranking_unit` + `display` + `radar_strike_live` | 注入逼近/侧向/背离多目标，核对降序排列与四维分项得分（35/25/25/15） | 列表按总分降序、高威胁高亮，可解释距离/速度/航向/高度四项得分 | `ctest` 中 `threat_ranking_unit` 通过（覆盖满分 100、逼近>背离、单调性、三档分级与同分排序）；C 在 `display/PERF.md` 实机核对通过（`verify.log`） | ✅ 通过 | B / C / E / 2026-12-29 |
| TC-UI-006 | 目标打击分组与容量约束（任务 6） | `strike_logic_unit` + `threat_ranking_unit` | 触发自动分组按威胁降序均衡分配，验证不超单组容量与超容拦截 | 各组目标数 ≤ `max_capacity`，手动调组即时刷新负载 | `strike_logic_unit`（23/23）与 `threat_ranking_unit` 真态势适配器分组断言全通过（`verify.log`） | ✅ 通过 | B / E / 2026-12-29 |
| TC-UI-007 | 打击界面完整闭环与防误操作（任务 7） | `radar_strike_live`（B 真态势 + E `StrikeWidget`）+ `strike_logic_unit` | 1) 未选拦截；2) 二次确认默认焦点“取消”；3) 确认下发与断链/丢目标拦截及审计落盘 | 按钮禁用态、默认取消焦点、在线确认回执、断链拦截、`strike_audit.log` 实时落盘 | `strike_logic_unit`（23/23）与 `threat_ranking_unit`（真态势包驱动断链拒绝+在线下发 `result=1`）全通过；`radar_strike_live.exe` 已编译就绪，待答辩前与 `radar_sim` 实屏彩排录屏 | 🟡 单测/真适配全过，待实屏录屏 | B / E / 2026-12-29 |

### 5.3 性能、稳定性与日志用例（`TC-NFR-*`，5 条）

| 编号 | 对应验收项 | 前置条件 | 操作步骤 | 期望结果 | 实测结果 | 状态 | 执行人/日期 |
|---|---|---|---|---|---|---|---|
| TC-NFR-001 | 单包收发 ≥1000 包无丢包（AC-02） | `radar_sim -r 50 -n 12` 搜索态 | 连续接收 `0x3002` + `0x3001` 60 秒，逐包校验 `counter`、`seq` 与校验位 | ≥1000 包无丢包、无乱序、非法包 = 0 | 60 秒实收 **10,201 包**（远超 1000 包），`lost=0`，`out_of_order=0`，`seq_monotonic=True`，`bad=0`（`e2e_nfr_summary.log`） | ✅ 通过 | E / 2026-12-29 |
| TC-NFR-002 | 单包端到端延迟（AC-04） | 同机高精度时钟打点 | 1) 500 包独立 UDP 命令往返 RTT；2) 复核 `radar_display --stats` 的 `age_ms` | 记录均值/P95/最大分布（课程阈值待教师书面确认） | 500 包命令 RTT（`miss=0`）：**min 0.049 ms / mean 0.089 ms / P95 0.158 ms / max 0.926 ms**（`e2e_nfr_summary.log`）；C 显示端 `age_ms` 均值 **29.7 ms / P95 52.0 ms / max 59.0 ms**（`display/PERF.md`） | 🟡 已实测，阈值待定 | E / 2026-12-29 |
| TC-NFR-003 | 长时间运行内存稳定（AC-05） | `radar_sim -r 50 -n 12`（170 pkt/s）+ 附 20 目标高压（250 pkt/s） | 连续运行 30 分钟（1800 s），每 30 秒采样 WorkingSet / PrivateBytes / Handles 与全量包序（共 61 点），结束后发 `0xF001` 验活 | 进程无崩溃卡死、内存与句柄平稳无持续线性增长、零丢包 | **历史（2026-12-29，60 s 阶段）**：7 点平稳。<br>**终测（2026-12-30，30 分钟全时长）**：连续 **1800.02 s** 实收 **306,001 包**（50.0 Hz `0x3002` + 12 批 `0x3001`），`lost=0 / out_of_order=0 / bad=0`；`WorkingSet = 17,468–17,652 KB`（后 18.5 分钟恒定 17,612 KB），`Private = 2,436–2,536 KB`（起 2,532 → 终 2,436，Δ −96 KB），`Handles = 225–228`，结束后 `0xF001` 返回 `ack=1`；另 20 目标 30 s 高压实收 **7,501 包**（250.03 pkt/s）零丢包且 `Private` 恒定 2,560 KB（`ac05_30min_summary.log`、`memory_samples.csv`） | ✅ 通过 | E / 2026-12-30 |
| TC-NFR-004 | 关键事件日志完整性（AC-06） | 仿真、配置、打击三端落盘日志 | 抽查 `radar_sim.log`、`radar_cfg.log`、`strike_audit.log` | 均含时间戳、级别、事件内容与关键 ID，可完整追溯并实时刷盘 | `radar_sim.log` 完整记录启停/状态切换/去重/3 类非法包/配置回执/10 s 统计；`console/demo.cmake` 17 步通过并生成 `radar_cfg.log`；`ui/strike` 验证 `strike_audit.log` 落盘（`e2e_nfr_summary.log`、`console_demo.log`） | ✅ 通过 | E / 2026-12-29 |
| TC-NFR-005 | 高频渲染不卡顿（50 Hz × ≥10 目标） | `radar_display --stats` 接 `radar_sim -n 12`（170 pkt/s） | 连续 69 秒稳态采样与交互观察 | 帧率稳定 ~30 fps，单帧耗时远低于 33 ms 预算，无假死 | C 于 2026-12-28 实测（`display/PERF.md`）：**fps 31.0（恒定）**，单帧 **6.36 ms**（P95 7.00 ms），**169.9 pkt/s 零丢包**，12 批在线无漏批 | ✅ 通过 | C / E / 2026-12-29 |

---

## 6. 执行记录

| 日期 | 代码版本 | 用例范围 | 命令 | 结果 | 证据 |
|---|---|---|---|---|---|
| 2026-12-03 | `9d53d24` | `TC-PROTO-*` 全部 43 项 | `.\build\libs\protocol\Debug\test_protocol.exe` | 通过 43 项，失败 0 项，退出码 0 | `selftest.log`（个人证据区留存） |
| 2026-12-23 | `39bc03d`（合并 `origin/main` `8c18473` 后复测） | `TC-PROTO-*` 全部 43 项 + `ctest` | `cmake -S . -B build -A x64 -DRADAR_WITH_APPS=OFF` → Debug 构建 → `test_protocol.exe` + `ctest` | `通过 43 项，失败 0 项`、`协议内核自测：全部通过`；`100% tests passed, 0 tests failed out of 1` | 终端实测原文 |
| 2026-12-23 | `98c7b62`（全量构建 `RADAR_WITH_APPS=ON`） | `TC-PROTO-*`（43 项）+ `TC-E2E-002`–`007`、`014`（7 项） | `cmake -S . -B build -A x64 -DRADAR_WITH_APPS=ON` → Debug 构建 → 自动化 E2E 探针脚本 | 协议 43/43 通过；`radar_sim` E2E：**6 通过 / 1 失败**（`TC-E2E-006` 复现 `DEF-002`） | `e2e_summary.log`、`radar_sim.log` |
| 2026-12-26 | `591f17a`（PR #4 合入 `ieye_a/`） | `ieye_a` 编解码（307）+ 重发（29） | `cmake -S ieye_a -B <构建目录> -A x64` → Debug 构建 → `ctest -V` | `ieyea_protocol_unit` 307/307、`ieyea_retry_unit` 29/29，`ctest` 2/2 Passed；发现双库分叉 `DEF-005`/`DEF-006` | `ctest_verbose.log` |
| 2026-12-27 | `e13f6bc`（任务 7 `ui/strike/`） | `ui/strike` 逻辑单测（23）+ `TC-UI-007` Mock | `cmake -S ui/strike -B build/strike -A x64` → Debug 构建 → `ctest -V` | `通过 23 项，失败 0 项` / `ctest` 1/1 Passed；实机验证确认弹窗焦点与 `strike_audit.log` | `test_strike_logic.log` |
| 2026-12-29 | `05d0331`（`origin/main` PR #9–#17 全量合入） | **全工程 17 组 `ctest` + 65 项协议自测 + 全链路 E2E/NFR 基准 + `console/demo.cmake` 17 步** | `cmake -S . -B build -A x64 -DRADAR_WITH_APPS=ON` → Debug 构建 → `ctest --test-dir build -C Debug --output-on-failure` → `test_protocol.exe` → 自动化 E2E/NFR 基准脚本 → `cmake -DAPP=... -P console/demo.cmake` | `ctest` **`100% tests passed, 0 tests failed out of 17`**（7.58 s）；`test_protocol.exe` **`通过 65 项，失败 0 项`**；`TC-E2E-001`–`014` 全过（`TC-E2E-006` 复测关单 `DEF-002`）；`10201` 包零丢包、50.02/10.10 Hz 精确、500 包 RTT 均值 0.089 ms、60 s 内存零增长、`Offline demo passed: 17 checks` | `verify.log`、`e2e_nfr_summary.log`、`metrics.json`、`radar_sim.log`、`console_demo.log`（个人证据区留存） |
| 2026-12-30 | `c10cd36`（`origin/main` PR #23–#28 全量合入，含 `workbench/` 单窗口工作台与单 PPI 联动） | **全工程零告警编译（含 `radar_workbench.exe`）+ 65 项协议自测 + 全量 17 组 `ctest` + `radar_workbench.exe` 启动冒烟** | `cmake -S . -B build -A x64 -DRADAR_WITH_APPS=ON` → `cmake --build build --config Debug --parallel` → `test_protocol.exe` → `ctest --test-dir build -C Debug --output-on-failure` | 0 错误 0 警告（`OBS-001` C4127 已清零）；`test_protocol.exe` **`通过 65 项，失败 0 项`** / `协议内核自测：全部通过`；`ctest` **`100% tests passed, 0 tests failed out of 17`**（6.53 s）；`radar_workbench.exe` 主窗口拉起与退出均正常；`DEF-007` 已关闭 | `verify.log`（2026-12-30，个人证据区留存） |
| 2026-12-30 | `d1c1d88`（`origin/main` PR #29–#30 合入，含 `ui/strike/` 9 类 UI/闪烁修复） | **全工程零告警编译 + `test_strike_logic`（23 项）+ 65 项协议自测 + 全量 17 组 `ctest` + 双窗口启动冒烟** | `cmake --build build --config Debug --parallel` → `test_strike_logic.exe` → `test_protocol.exe` → `ctest --test-dir build -C Debug --output-on-failure` | 0 错误 0 警告；`test_strike_logic.exe` **`通过 23 项，失败 0 项`**；`test_protocol.exe` **`通过 65 项，失败 0 项`**；`ctest` **`100% tests passed, 0 tests failed out of 17`**（7.63 s）；`radar_workbench.exe` 与 `radar_strike_ui.exe` 无异常启动退出 | 终端复测日志（2026-12-30，PR #30 验证） |
| 2026-12-30 | `d1c1d88` | **AC-05 / `TC-NFR-003` 30 分钟连续稳定性压测 + 20 目标 30 秒高压测试** | `radar_sim -n 12 -r 50` 连续 1800 s（61 点内存/句柄采样）+ `radar_sim -n 20 -r 50` 30 s | **30 分钟（1800.02 s）**实收 **306,001 包**（`lost=0 / out_of_order=0 / seq_breaks=0 / bad=0`），`WorkingSet` 17,468→17,612 KB、`Private` 2,532→2,436 KB（Δ −96 KB）、`Handles` 228→225，结束后 `0xF001` 正常响应；20 目标 30 s 实收 **7,501 包**（250.03 pkt/s）零丢包，**AC-05 正式通过** | `ac05_30min_summary.log`、`memory_samples.csv`、`ac05_30min_metrics.json`（个人证据区留存） |
| 2026-12-30 | `1b2ad95`（合入 PR #35–#36 + `ui/strike/` 单测扩充） | **`ieye_a` 边界加固（312+32）+ `strike_logic_unit`（81）+ `strike_widget_unit`（24）+ 全量 18 组 `ctest`** | `cmake --build build --config Debug --parallel` → `ieyea_test_protocol.exe` → `ieyea_test_retry.exe` → `test_strike_logic.exe` → `test_strike_widget.exe -platform windows` → `ctest --test-dir build -C Debug --output-on-failure` | 零错误零告警；`ieyea_test_protocol` **`312 passed, 0 failed`**；`ieyea_test_retry` **`32 passed, 0 failed`**；`test_strike_logic` **`通过 81 项，失败 0 项`**；`test_strike_widget` **`通过 24 项，失败 0 项`**；`ctest` **`100% tests passed, 0 tests failed out of 18`**（7.69 s） | 终端实测原文（2026-12-30，PR #36 合并后复测） |

环境：按 `README.md` 要求（Windows / MSVC 2019 或 2022 / CMake ≥ 3.20 / Qt 5.15+）。

---

## 7. 代码评审与测试中发现的缺陷登记（历史保留，关单追踪）

| 编号 | 归属 | 位置 | 现象与风险 | 处理结果 / 建议 | 状态 |
|---|---|---|---|---|---|
| DEF-001 | A | `CMakeLists.txt` | `find_package(Qt5 5.15 ...)` 要求 Qt 5.15+，纯 Qt 5.12 环境无法编应用 | 团队与 CI（`.github/workflows/ci.yml`）已统一升级至 Qt 5.15.2，仅跑协议门禁可用 `-DRADAR_WITH_APPS=OFF` | ✅ 已统一（按 Qt 5.15 基线） |
| DEF-002 | B | `sim/radar_sim.h`、`sim/radar_sim.cpp` | `recent_[256]` 仅按 `seq` 去重，2026-12-23 `TC-E2E-006` 实测复现跨 `msg_id` 误去重 | PR #11（`c07c950`）已改为 `(device_id, msg_id, seq)` 三元组去重；2026-12-29 `TC-E2E-006` 复测通过 | ✅ 已修复并验证关闭 |
| DEF-003 | B | `sim/radar_sim.cpp`、`sim/main.cpp` | 缺少按 `msg_id` 精确载荷长度校验、注释陈旧、退出未调 `shutdown()` | PR #11/#12 已按 `msg_id` 补全精确载荷校验、更新注释并在退出路径调用 `radar::log::shutdown()` | ✅ 已修复并验证关闭 |
| DEF-004 | A / E | `docs/step-by-step.md` vs `CMakeLists.txt` | 教程仍沿用旧规划目录名 `apps/radar_*`，与实际顶层 `sim/`、`console/`、`display/` 不一致 | 2026-12-29 同步更新 `docs/step-by-step.md` 目录树与进度表 | ✅ 已对齐关闭 |
| DEF-005 | A / B | `libs/protocol/` vs `ieye_a/` | 双协议库在 `0x1005`（51 B vs 75 B）、`0x3001`（121 B vs 142 B）等口径分叉 | PR #12（`4332231`）与 PR #17 已彻底统一为 75 B / 142 B / 200 B / 164 B，并在 `test_protocol.cpp` 启用 `IEYE_A_CROSS_CHECK` 编译期 16 项 `static_assert` 锁死布局 | ✅ 已统一并验证关闭 |
| DEF-006 | A | `ieye_a/`、根 `CMakeLists.txt`、CI | `ieye_a/` 未接根 CMake/CI，`peekMsgId()` 魔数仅校首尾 2 字节 | PR #10（`d18dbb4`）与 PR #12 已补齐 4 字节魔数校验并将 `ieye_a/` 接入根 CMake 与双作业 CI | ✅ 已修复并验证关闭 |
| DEF-007 | C / B / E | `run_demo.bat` | 早期一键演示脚本硬编码了个人本机 Qt 与 Python 绝对路径，不符合共享仓库无个人路径规范 | PR #24（`0d71073`）已清除个人绝对路径、改为纯 ASCII，自动探测 `QT_BIN`/`QT_ROOT_DIR`/`PATH` 并升级为四端双路一键启动；2026-12-30 复核关闭 | ✅ 已修复并验证关闭 |
