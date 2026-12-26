# 测试用例与执行记录

> 版本：v0.5（2026-12-27） 负责人：E
> 协议版本：iEye 系列雷达与指挥中心通信协议 V1.00.07（冻结契约）
> 状态标记：✅ 通过 / ❌ 失败 / ⏸ 阻塞或待测。
> 历史记录只追加不覆盖；失败/阻塞用例保留，修复后追加复测行。

## 1. 执行约定

| 项 | 内容 |
|---|---|
| 前置 | 仓库根 `Project\`，按 `README.md` 完成 Debug 构建（协议自测加 `-DRADAR_WITH_APPS=OFF`） |
| 协议自测命令 | `.\build\libs\protocol\Debug\test_protocol.exe` 与 `ctest --test-dir build -C Debug --output-on-failure` |
| 协议自测判定 | 退出码 0；输出末尾 `通过 43 项，失败 0 项`、`协议内核自测：全部通过`；`ctest` `1/1 Passed` |
| 仿真器探针命令 | 启动 `radar_sim.exe` 后，另开终端运行 `python tools\probe.py cmd <msg_id> [-t <task>] [-s <seq>]` |
| 证据规范 | 输出原文与日志/截图留存个人证据区（不提交仓库），报告引用时贴原文末尾 |
| 当前核对版本 | `e13f6bc`（含 `origin/main` `cc52001` 与任务 7 `ui/strike/`；已实测 `libs/protocol` + `radar_sim` + `ieye_a` + `ui/strike` 逻辑单测） |

## 2. 用例总览

| 模块 | 编号前缀 | 数量 | 当前状态 | 对应验收项 |
|---|---|---|---|---|
| 协议内核（9 分组） | `TC-PROTO-*` | 43 | ✅ 43/43 通过 | AC-01 |
| 端到端与仿真闭环 | `TC-E2E-*` | 14 | 🟡 6 通过 / 1 失败 / 7 待测 | AC-02 / AC-03 / AC-06 |
| 显示/配置/打击界面 | `TC-UI-*` | 7 | 🟡 1 项 Mock 阶段已验 / 6 项待 `console/`、`display/` 落地 | AC-07 |
| 性能、稳定性与日志 | `TC-NFR-*` | 5 | ⏸ 待联调闭环 | AC-02 / AC-04 / AC-05 / AC-06 |
| **合计** | | **69**（含集成/系统 26 条） | **49 通过 / 1 失败 / 19 待测** | |

---

## 3. 协议内核用例明细（`TC-PROTO-*`，43 条）

> 与 `libs/protocol/tests/test_protocol.cpp` 的 43 个 `CHECK` 断言一一对应。

### 3.1 LAY — 布局（6 条）

| 编号 | 断言 | 期望 | 实测 | 结论 |
|---|---|---|---|---|
| TC-PROTO-LAY-001 | `sizeof(FrameHead) == 32` | 32 B | 32 | ✅ |
| TC-PROTO-LAY-002 | `sizeof(CommandPayload) == 17` | 17 B | 17 | ✅ |
| TC-PROTO-LAY-003 | `sizeof(AckPayload) == 19` | 19 B | 19 | ✅ |
| TC-PROTO-LAY-004 | `sizeof(TrackInfo) == 50` | 50 B | 50 | ✅ |
| TC-PROTO-LAY-005 | `sizeof(TrackPayload) == 87` | 87 B | 87 | ✅ |
| TC-PROTO-LAY-006 | `sizeof(StatusPayload) == 166` | 166 B | 166 | ✅ |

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

### 3.7 TRK — 航迹 0x3001（5 条，track_id=1001，方位 45.5°）

| 编号 | 断言 | 期望 | 实测 | 结论 |
|---|---|---|---|---|
| TC-PROTO-TRK-001 | 整包长度 | 121 = 32+87+2 | 121 | ✅ |
| TC-PROTO-TRK-002 | `decode` | true | true | ✅ |
| TC-PROTO-TRK-003 | `asPayload` | true | true | ✅ |
| TC-PROTO-TRK-004 | `trBack.track.track_id` | 1001 | 1001 | ✅ |
| TC-PROTO-TRK-005 | `trBack.track.azimuth` | 45.5 | 45.5 | ✅ |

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

> 黄金报文一旦红，说明帧头布局、字段顺序或校验范围被改动，必须走协议变更流程。

---

## 4. 协议覆盖缺口（登记，不删）

| 编号 | 缺口 | 风险 | 建议 | 状态 |
|---|---|---|---|---|
| GAP-001 | `SilenceZonePayload`(20 B) 无往返用例 | 静默区功能上线才发现字段错位 | A 补 encode/decode 用例 | ⏸ 待补 |
| GAP-002 | `kMaxPacket`(2048) 上限与超长包拒绝未测 | 超长包行为未定义 | 补边界用例 | ⏸ 待补 |
| GAP-003 | `checksum_mode` 非法值（如 3）行为未测 | 非法模式可能被误判为不校验 | 明确策略并补测 | ⏸ 待补 |
| GAP-004 | `seq` 0–255 回绕未测 | 长时间运行 seq 连续性 | 补回绕用例 | ⏸ 待补 |
| GAP-005 | 0x1003/0x1005/0x1008 未逐条往返（共用 `CommandPayload`，只验了 0x1004） | 报文 ID 映射错误可能漏检 | 参数化补测 | ⏸ 待补 |
| OBS-001 | 构建曾见 C4127（常量条件）告警，测试仍通过 | 告警噪声 | A 后续清理 | 观察 |

---

## 5. 端到端、界面与非功能用例（26 条）

> 执行人默认为 E；所有用例在对应模块满足构建/运行条件后逐条实测并填"实测结果"与证据路径。

### 5.1 端到端与仿真闭环（`TC-E2E-*`，14 条）

| 编号 | 对应报文/需求 | 前置条件 | 操作步骤 | 期望结果 | 实测结果 | 状态 | 执行人/日期 |
|---|---|---|---|---|---|---|---|
| TC-E2E-001 | `0x3001` 单目标回环 | `radar_sim` 实现 `0x3001` 并监听 `127.0.0.1:0x1888` | 启动仿真器发 1 条航迹 → 接收端调用 `decode()` + `asPayload<TrackPayload>()` | 整包 121 B；`track_id`/斜距/方位/速度与发送值一致，校验通过，`seq` 单调递增 | 待测 | ⏸ 待 `sim/` 第 4 步 | E / — |
| TC-E2E-002 | 状态机合法迁移（`0x1004`/`0x1005`/`0x1003` + `0xF000`） | `radar_sim` 启动（默认待机、已展开） | 依次执行：`python tools/probe.py cmd 0x1004 -s 1` → `0x1005 -t 1 -s 2` → `0x1005 -t 0 -s 3` → `0x1003 -s 4` | 4 次均收到 53 B 的 `0xF000`，`result=1`，`seq` 与请求一致；状态依次：待机→搜索→跟踪→搜索→待机 | 4 次均返回 53 B `0xF000`、`result=1`，状态流转一致（`e2e_summary.log`） | ✅ 通过 | E / 2026-12-23 |
| TC-E2E-003 | 状态机非法迁移拒绝对照（`0x1005`/`0x1008`） | `radar_sim` 处于待机且已展开 | 1) 发 `0x1005 -t 1 -s 10`（待机直接跟踪）；2) 发 `0x1008 -t 0 -s 11`（撤收）；3) 发 `0x1004 -s 12`（撤收后搜索）；4) 发 `0x1008 -t 1 -s 13`（展开）→ `0x1004 -s 14` | 步骤 1 返回 `result=-1`（保持待机）；步骤 2 返回 `1`；步骤 3 返回 `-1`（拒绝搜索）；步骤 4 两步均返回 `1` 并转入搜索 | 实测返回：`-1 / 1 / -1 / 1 / 1`，与期望逐项一致（`e2e_summary.log`） | ✅ 通过 | E / 2026-12-23 |
| TC-E2E-004 | `0x1008` 撤收中断搜索/跟踪 | `radar_sim` 处于搜索或跟踪状态 | 发 `python tools/probe.py cmd 0x1008 -t 0 -s 20` | 返回 `0xF000(result=1)`，状态强制回待机且 `deployed=false` | 撤收返 `1`，随后发 `0x1004` 被拒返 `-1`，重新展开返 `1`（`e2e_summary.log`） | ✅ 通过 | E / 2026-12-23 |
| TC-E2E-005 | 超时重发去重（同 `(device_id, msg_id, seq)` 3 秒内） | `radar_sim` 运行中 | 1 秒内连续两次执行 `python tools/probe.py cmd 0x1004 -s 30`；等待 >3 秒后再次发送同 `seq=30` | 第 1 次执行并返 `result=1`；3 秒内第 2 次直接回上次结果且日志标"重复包，未重复执行"；3 秒后第 3 次按新命令执行 | 17:05:39 第 1 次转入搜索、第 2 次标"重复包，未重复执行"；3.2s 后 17:05:42 第 3 次正常执行（`radar_sim.log`） | ✅ 通过 | E / 2026-12-23 |
| TC-E2E-006 | 去重键隔离回归（3 秒内同 `seq` 不同 `msg_id`） | `radar_sim` 处于待机状态 | 1 秒内连续执行 `python tools/probe.py cmd 0x1004 -s 31` 与 `python tools/probe.py cmd 0x1005 -t 1 -s 31` | 第 2 条因 `msg_id` 不同不应被判重复，应进入跟踪状态并返回 `cmd_msg_id=0x1005, result=1` | 实测日志：`[#18] CMD_TRACK(0x1005) seq=31 → 结果=1 状态=搜索 （重复包，未重复执行）`，未转入跟踪，复现 DEF-002（`radar_sim.log`） | ❌ 失败 | E / 2026-12-23 |
| TC-E2E-007 | 非法包拦截计数与双写日志 | `radar_sim` 启动，日志写 `radar_sim.log` | 向 `127.0.0.1:0x1888` 发送 3 类非法包：① 非 `"HRGK"` 魔数；② 截断包；③ 篡改 1 bit 校验错包 | 3 包均被丢弃且不回 `0xF000`；stderr 与 `radar_sim.log` 均实时打印 `[WARN ]` 与递增的"累计非法 1/2/3" | 3 包均无回包；`radar_sim.log` 实时输出 `[WARN ] 非法包 ...（累计非法 1/2/3）` | ✅ 通过 | E / 2026-12-23 |
| TC-E2E-008 | `0x3002` 状态报文 50 Hz 周期与 10 Hz 可配 | `radar_sim` 实现 `0x3002` 发送 | 1) 默认配置抓包 10 秒统计 `0x3002` 包数；2) 改为 10 Hz 配置再抓包 10 秒 | 默认 10 秒收包在 `480–520` 之间（≈50 Hz），整包 200 B；10 Hz 模式在 `95–105` 之间，`work_state` 与当前状态一致 | 待测 | ⏸ 待 `sim/` 第 3 步 | E / — |
| TC-E2E-009 | 静默区配置与回读（`0x2091`/`0x2092`） | `radar_sim` 与 `console` 支持静默区 | 下发静默区 `0x2091`（如 30.00°–60.00°，即 `3000–6000`）→ 发 `0xF001` 查询 `0x2092` → 让目标穿过该扇区 | 回读起止角与下发一致；目标位于 30°–60° 扇区内时不再上报 `0x3001`，离开后恢复上报 | 待测 | ⏸ 待 `sim/`、`console/` | E / — |
| TC-E2E-010 | 雷达位置与误差补偿配置/回读（`0x2011`/`0x2012`） | `radar_sim` 与 `console` 支持位置配置 | 配置经度/纬度/海拔并下发 `0x2011` → 查询 `0x2012` 并检查后续 `0x3001`/`0x3002` | `0x2012` 回读值与设置值误差 ≤ 1e-5；后续航迹/状态报文中雷达经纬高同步更新 | 待测 | ⏸ 待 `sim/`、`console/` | E / — |
| TC-E2E-011 | 雷达 IP 批量模式配置与提示（`0x2081`） | `console` 实现 IP 配置页 | 填写批量模式 IP/掩码/网关/端口并下发 `0x2081` | 报文 `config_mode=0x00` 校验通过；界面明确提示"需下电重启生效"；不写死真实网卡地址 | 待测 | ⏸ 待 `console/` | E / — |
| TC-E2E-012 | `console` 命令超时重发（1 s × 3 次） | 停止 `radar_sim`（模拟断链） | 在配置端点击"搜索"下发 `0x1004` | 每隔 ~1 s 自动重发同 `seq` 命令，共重发 3 次后界面提示"通信超时/失败"；中途恢复 `radar_sim` 则立即收到 `0xF000` 并成功 | 待测 | ⏸ 待 `console/` | E / — |
| TC-E2E-013 | 多目标持续上报（≥10 批） | `radar_sim` 加载 ≥10 目标想定 | 连续运行 5 分钟，统计每个 `track_id` 报文序列与字段合法性 | ≥10 个批号持续更新，无重号、无非法校验包，方位在 `[0,360)`、距离在探测范围内 | 待测 | ⏸ 待 `sim/` 第 4 步 | E / — |
| TC-E2E-014 | 端口与 IP 配置化（禁硬编码） | 启动 `radar_sim` 带 `-a 127.0.0.1 -p 16280` | 用 `probe.py --port 16280` 发 `0x1004` | 仿真器成功绑定 `16280` 并返回 `0xF000(result=1)`；默认端口无占用冲突 | `probe.py cmd 0x1004 -s 50 --port 16280` 收到 53 B 应答 `被响应命令=0x1004 结果=1`（`e2e_summary.log`） | ✅ 通过 | E / 2026-12-23 |

### 5.2 界面与交互用例（`TC-UI-*`，7 条）

| 编号 | 对应模块/需求 | 前置条件 | 操作步骤 | 期望结果 | 实测结果 | 状态 | 执行人/日期 |
|---|---|---|---|---|---|---|---|
| TC-UI-001 | PPI 静态刻度与极坐标方位 | `display` 启动 | 注入 4 个定点目标（方位 0°/90°/180°/270°，距离 = 50% 最大量程） | 0° 在正北上方、90° 在正右、180° 在正下、270° 在正左，落点位于半半径距离环上 | 待测 | ⏸ 待 `display/` | E / — |
| TC-UI-002 | 航迹表维护与目标老化移除 | `display` 接通 `radar_sim`（10 目标） | 正常显示 10 目标后，在仿真端移除其中 2 个目标，观察超过老化周期（`missCount > N`） | 被移除的 2 个目标从 PPI 屏幕与目标列表中自动消失，无"幽灵点"残留；其余 8 目标批号稳定 | 待测 | ⏸ 待 `display/` | E / — |
| TC-UI-003 | 状态栏回显与断链/丢包告警 | `display` 接收 `0x3002`（50 Hz） | 1) 切换雷达状态待机→搜索；2) 注入硬件故障位 `anomaly[0]=0x01`；3) 关闭 `radar_sim` 超过 3 秒 | 状态栏实时同步工作状态/探测范围/频点；故障位触发告警高亮；断链 >3 秒出现断链提示，恢复后自动消除 | 待测 | ⏸ 待 `display/` | E / — |
| TC-UI-004 | 配置端四区联动（连接/任务/参数/状态） | `console` 与 `radar_sim` 联调 | 在配置端点击"搜索"→"待机"，并打开频点配置项查看 | 状态区同步显示"搜索"/"待机"无需人工查日志；频点页标注"该版本协议未定义频点参数"且仅应答 | 待测 | ⏸ 待 `console/` | E / — |
| TC-UI-005 | 目标威胁排序可解释性（任务 5） | 存在 ≥5 个不同距离/速度/航向目标 | 在显示端查看威胁排序列表，选中排名第 1 的目标展开得分明细 | 列表按威胁分降序排列且高威胁高亮；可查看距离/速度/航向/高度各分项得分并能解释排序依据 | 待测 | ⏸ 待 B/C 联调 | E / — |
| TC-UI-006 | 目标打击分组与容量约束（任务 6） | 存在 ≥6 个已排序目标，设置单组容量上限 | 触发"自动分组" → 手动将一个目标拖拽/切换至另一组 | 自动分组按威胁度降序均衡分配且不超单组容量；手动调整后各组目标数与负载即时刷新 | 待测 | ⏸ 待 D/E 联调 | E / — |
| TC-UI-007 | 打击界面完整闭环与防误操作（任务 7） | 已完成目标排序与分组（见 `docs/strike-ui-spec.md`） | 1) 未选目标点"下发打击"；2) 选目标→编组→选打击单元→点"下发"→在二次确认弹窗点"取消"；3) 再次点"下发"并在弹窗点"确认" | 步骤 1 按钮禁用或提示拦截；步骤 2 取消后不下发且记录"取消"或无指令发出；步骤 3 下发模拟指令、界面显示回执、审计操作日志追加含时间戳/目标批号/单元/结果的记录 | `ui/strike/` 独立 Mock 模式下已通过 23 项逻辑单测（`test_strike_logic.exe`）与实机交互验证（禁用态/默认取消焦点/确认回执/`strike_audit.log` 落盘/断链与丢目标拦截）；待 C/D 真链路联调终验 | 🟡 Mock 已验，待联调 | E / 2026-12-27 |

### 5.3 性能、稳定性与日志用例（`TC-NFR-*`，5 条）

| 编号 | 对应验收项 | 前置条件 | 操作步骤 | 期望结果 | 实测结果 | 状态 | 执行人/日期 |
|---|---|---|---|---|---|---|---|
| TC-NFR-001 | 单包收发 1000 包无丢包（AC-02） | `radar_sim` 与接收端回环运行 | 连续发送 1000 包有效报文（含 `counter` 连续递增），跑满 5 分钟 | 接收端收到 1000/1000，无丢包、无乱序、非法包数 = 0 | 待测 | ⏸ 待联调 | E / — |
| TC-NFR-002 | 单包端到端延迟（AC-04） | 发送端与接收端同机打点（统一高精度时钟） | 采样 ≥500 包，计算 `t_recv - t_send` 的均值、P95、最大值 | 满足课程指标阈值（阈值待与教师确认；确认前仅记录实测分布，不下"通过"结论） | 待测 | ⏸ 阈值待定 | E / — |
| TC-NFR-003 | 30 分钟长时间运行内存稳定（AC-05） | 三端联调（50 Hz 状态 + ≥10 目标航迹） | 连续运行 30 分钟，每 5 分钟记录各进程工作集内存并截图 | 进程无崩溃、无卡死，内存趋于平稳无持续线性泄漏 | 待测 | ⏸ 待三端联调 | E / — |
| TC-NFR-004 | 关键事件日志完整性（AC-06） | 联调环境运行并落盘日志 | 抽查三类事件：启停日志、状态切换/命令应答、非法包告警与打击操作日志 | 每类事件均含时间戳、级别、事件内容与关键 ID，可完整追溯且即时刷盘 | 待测 | ⏸ 待全链路联调 | E / — |
| TC-NFR-005 | 高频渲染不卡顿（50 Hz × 10 目标） | `display` 接 `radar_sim`（50 Hz `0x3002` + 10 目标 `0x3001`） | 持续观察 UI 响应并点击切换界面控件 2 分钟 | 画面流畅无假死（收包线程与 UI 解耦，渲染限频 ≤30 fps） | 待测 | ⏸ 待 `display/` | E / — |

---

## 6. 执行记录

| 日期 | 代码版本 | 用例范围 | 命令 | 结果 | 证据 |
|---|---|---|---|---|---|
| 2026-12-03 | `9d53d24` | `TC-PROTO-*` 全部 43 项 | `.\build\libs\protocol\Debug\test_protocol.exe` | 通过 43 项，失败 0 项，退出码 0 | `selftest.log`（个人证据区留存） |
| 2026-12-23 | `39bc03d`（合并 `origin/main` `8c18473` 后复测） | `TC-PROTO-*` 全部 43 项 + `ctest` | `cmake -S . -B build -A x64 -DRADAR_WITH_APPS=OFF` → `cmake --build build --config Debug` → `.\build\libs\protocol\Debug\test_protocol.exe` → `ctest --test-dir build -C Debug --output-on-failure` | `通过 43 项，失败 0 项`、`协议内核自测：全部通过`；`100% tests passed, 0 tests failed out of 1` | 终端实测原文（见进度记录） |
| 2026-12-23 | `98c7b62`（全量构建 `RADAR_WITH_APPS=ON`） | `TC-PROTO-*`（43 项）+ `TC-E2E-002`–`007`、`014`（7 项） | `cmake -S . -B build -A x64 -DRADAR_WITH_APPS=ON -DCMAKE_PREFIX_PATH="<Qt5.15路径>"` → Debug 构建 → `test_protocol.exe` + `ctest` + 自动化 E2E 探针脚本 | 协议自测 `通过 43 项，失败 0 项`、`ctest` 1/1 Passed；`radar_sim` E2E：**6 通过 / 1 失败**（`TC-E2E-006` 实测复现 `DEF-002`） | `e2e_summary.log`、`radar_sim.log`（个人证据区留存） |
| 2026-12-26 | `591f17a`（PR #4 合入 `ieye_a/` 后独立构建验证） | `ieye_a` 编解码（307 断言）+ 重发时序（29 断言） | `cmake -S ieye_a -B <构建目录> -A x64` → Debug 构建 → `ctest --test-dir <构建目录> -C Debug --output-on-failure -V` | MSVC 零告警编译通过；`ieyea_protocol_unit`：`307 passed, 0 failed`；`ieyea_retry_unit`：`29 passed, 0 failed`；`ctest` `100% tests passed, 0 tests failed out of 2`（注：尚未接入根 CMake/CI，且与 `libs/protocol` 存在字节契约分叉，见 `DEF-005`/`DEF-006`） | `ctest_verbose.log`（个人证据区留存） |
| 2026-12-27 | `e13f6bc`（新增任务 7 打击控制台 `ui/strike/`） | `ui/strike` 逻辑单测（23 断言）+ `TC-UI-007` Mock 实机走查 | `cmake -S ui/strike -B build/strike -A x64 -DCMAKE_PREFIX_PATH="<Qt5路径>"` → Debug 构建 → `ctest --test-dir build/strike -C Debug --output-on-failure -V` + 运行 `radar_strike_ui.exe` | MSVC `/W4` 零告警编译通过；`strike_logic_unit` 输出 `通过 23 项，失败 0 项` / `打击界面逻辑自测：全部通过`，`ctest` `100% tests passed, 0 tests failed out of 1`；实机验证确认弹窗默认焦点在“取消”、超容/断链/丢目标拦截及 `strike_audit.log` 落盘 | `test_strike_logic.log`（个人证据区留存） |

环境：按 `README.md` 要求（Windows / MSVC 2019 或 2022 / CMake ≥ 3.20）。

---

## 7. 代码评审与测试中发现的缺陷登记（供提 Issue）

| 编号 | 归属 | 位置 | 现象与风险 | 建议处理 | 状态 |
|---|---|---|---|---|---|
| DEF-001 | A | `CMakeLists.txt`（第 22 行） | `find_package(Qt5 5.15 REQUIRED COMPONENTS Core Network)` 要求 Qt ≥ 5.15，但 `sim/` 仅用 `QCoreApplication`/`QUdpSocket`/`QCommandLineParser`/`QDateTime`，导致 Qt 5.12 环境无法编译 `radar_sim` | 将版本约束放宽为 `Qt5 5.12`（或与团队统一升级 Qt 最低要求并在 `docs/step-by-step.md` 同步） | ⏸ 待 A 确认 |
| DEF-002 | B | `sim/radar_sim.h`、`sim/radar_sim.cpp` | `recent_[256]` 仅用 `seq` 索引去重，未校验 `msg_id` 和 `device_id`，违背"同一 `(device_id, msg_id, seq)` 3 秒内去重"口径；2026-12-23 `TC-E2E-006` 已实测复现：`0x1004 seq=31` 后立即发 `0x1005 seq=31` 被误判重复且状态停在搜索 | 在 `CmdRecord` 中增存 `msg_id`（及 `device_id`），仅三元组一致且在时间窗内才判重复 | ❌ 已实测复现，待 B 修复 |
| DEF-003 | B | `sim/radar_sim.cpp`、`sim/main.cpp` | 1) `onMessage` 仅判 `payloadLen < 1` 并直接读 `payload[0]`，未用 `asPayload<CommandPayload>` 校验 17 B；2) `sim/main.cpp` 顶部注释仍写"第 1 步不回应命令"；3) 退出前未显式调用 `radar::log::shutdown()` | 补 `CommandPayload` 长度/结构体校验，更新文件头注释，并在退出路径调用 `shutdown()` | ⏸ 待 B 修复 |
| DEF-004 | A / E | `docs/step-by-step.md` vs `CMakeLists.txt` | 仓库已采用 `sim/`（及预留 `console/`、`display/`），与 `docs/step-by-step.md` 中旧目录名 `apps/radar_*` 不一致 | 确认最终目录命名后同步更新教程文档 | ⏸ 待对齐 |
| DEF-005 | A / B | `libs/protocol/include/protocol/messages.h` vs `ieye_a/protocol.h` | PR #4 合入独立协议库 `ieye_a/` 后，仓库并存两套二进制不兼容的协议实现：1) `0x1005` 跟踪命令整包 51 B（`libs/protocol`）vs 75 B（`ieye_a`）；2) `0x3001` 航迹报文整包 121 B vs 142 B（`TrackPoint` 差 21 B）；3) `0x3002` 默认周期 50 Hz vs 10 Hz；4) 默认校验模式 `CHECK_SUM`(1) vs `kChecksumCrc16`(2)。若不统一，三端联调必解包失败 | A 与 B/C/D 立即拍板唯一协议库基线（推荐以完整度更高的结构统一合并，并同步更新 `sim/`、`tools/probe.py` 与用例期望值） | 🔴 高优阻塞，待 A/B 裁决 |
| DEF-006 | A | `ieye_a/CMakeLists.txt`、`ieye_a/packet_codec.h`、`.github/workflows/ci.yml` | 1) `ieye_a/` 未接入根 `CMakeLists.txt` 与 CI，CI 实际未覆盖其 336 条断言；2) `ieye_a/CMakeLists.txt` 注释写 `add_subdirectory(libs/ieye_a)` 与实际顶层目录 `ieye_a/` 不一致；3) `ieye_a/packet_codec.h:134` 的 `peekMsgId()` 仅校 `magic[0]` 和 `magic[3]`，漏校 `magic[1..2]` | 协议统一后将唯一协议库接入根 CMake 与 CI，并补齐 `peekMsgId()` 全 4 字节魔数校验 | ⏸ 待 A 处理 |
