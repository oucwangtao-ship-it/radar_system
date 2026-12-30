# 验收记录

> 版本：v1.2（2026-12-30） 负责人：E
> 用途：逐项记录验收指标、测量方法、证据与结论，作为 `docs/report.md` 第 5 章和答辩演示的直接依据。
> 规则：结论只能填 **通过 / 失败 / 阶段已测 / 未测**；所有结论必须对应真实命令与实测输出，不得编造或把未满时长/未定阈值项强标"通过"。
> 证据归档：原始日志与截图存放在个人证据区（不提交仓库）；本表仅引用相对文件名与输出原文末尾。

## 1. 验收环境约定

| 项 | 说明 |
|---|---|
| 操作系统与工具链 | 按 `README.md` 要求（Windows / MSVC 2019 或 2022 / CMake ≥ 3.20 / Qt 5.15+） |
| 当前核对代码版本 | `1b2ad95`（`origin/main` 含 PR #1–#36 全量合入，含 `workbench/`、PR #30 `ui/strike/` 修复、PR #35 全套课程文档与 PR #36 `ieye_a/` 边界防护）+ 本地 `ui/strike/` 单测扩充 |
| 协议基线 | iEye 系列雷达与指挥中心通信协议 V1.00.07（统一口径：`0x1005` 75 B / `0x3001` 142 B / `0x3002` 200 B / `0x2081` 164 B） |

## 2. 验收项总表

| 编号 | 验收项 | 关联用例 | 目标值 | 测量方法 | 证据 | 结论 | 日期 | 负责人 |
|---|---|---|---|---|---|---|---|---|
| AC-01 | 协议与全量自测 | `TC-PROTO-*`（65 项）+ 全量 `ctest`（18 组） | 协议断言全过、失败 0（只增不减）；`ctest` 全过 | `cmake -S . -B build -A x64 -DRADAR_WITH_APPS=ON` → Debug 构建 → `test_protocol.exe` + `ctest --test-dir build -C Debug --output-on-failure` | 全工程零告警编译（含 `radar_workbench.exe` 与 PR #36 `ieye_a/` 边界防护）；`test_protocol.exe`：`通过 65 项，失败 0 项` / `协议内核自测：全部通过`（含 `IEYE_A_CROSS_CHECK` 16 项编译期断言）；`ctest`：**`100% tests passed, 0 tests failed out of 18`**（7.69 s，涵盖 `ieye_a` 344 断言、`strike_logic_unit` 81 断言、`strike_widget_unit` 24 断言、`sim`/`display`/`console` 全模块） | **通过** | 2026-12-30 | E |
| AC-02 | 单包收发无丢包 | `TC-NFR-001`、`TC-E2E-001` | 连续 ≥1000 包无丢包、无乱序、非法包 0 | `radar_sim -r 50 -n 12` 连续发送 60 秒，接收端逐包比对帧头 `counter`、`seq` 与校验位 | 60 秒连续实收 **10,201 包**（远超 1000 包），`lost=0`，`out_of_order=0`，`seq_monotonic=True`，`bad=0`（`e2e_nfr_summary.log`、`metrics.json`）；另 C 端 69 秒 169.9 pkt/s 丢包率 `0.0%`（`display/PERF.md`） | **通过** | 2026-12-29 | B / C / E |
| AC-03 | `0x3002` 状态频率 | `TC-E2E-008` | 默认 50 Hz，支持 10 Hz 可配置 | 分别以 `-r 50` 与 `-r 10` 抓包 ≥10 秒统计到包数与包长 | 50 Hz 档：10 秒实收 **500 包**（60 秒均频 **50.02 Hz**），200 B；10 Hz 档：10 秒实收 **101 包**（**10.10 Hz**），200 B，`bad=0`（`e2e_nfr_summary.log`） | **通过** | 2026-12-29 | B / E |
| AC-04 | 单包延迟 | `TC-NFR-002` | 满足课程指标（书面阈值待教师确认） | 1) 同机 500 包独立 UDP 命令往返 RTT；2) 显示端 `radar_display --stats` 的 `age_ms` | 命令 RTT（n=500, miss=0）：**min 0.049 ms / mean 0.089 ms / P95 0.158 ms / max 0.926 ms**（`e2e_nfr_summary.log`）；显示端报文至呈现上界 `age_ms`：**均值 29.7 ms / P95 52.0 ms / 最大 59.0 ms**（`display/PERF.md`） | **阶段已测（阈值待定）** | 2026-12-29 | B / C / E |
| AC-05 | 长时间运行内存稳定 | `TC-NFR-003` | 连续 30 分钟无持续增长与崩溃 | 周期采集进程 WorkingSet、PrivateBytes 与 Handles，并核验全过程零丢包及结束后指令响应 | 连续 **30 分钟（1800.02 s）**高频（170 pkt/s）61 点采样：实收 **306,001 包**（`0x3002` 90,001 包 50.0 Hz + `0x3001` 216,000 包 12 批），`lost=0 / out_of_order=0 / seq_breaks=0 / bad=0`；`WorkingSet = 17,468–17,652 KB`（起 17,468 → 终 17,612，后 18.5 分钟恒定 17,612 KB），`Private = 2,436–2,536 KB`（起 2,532 → 终 2,436，Δ −96 KB、斜率 −1.92 KB/min），`Handles = 225–228`（起 228 → 终 225），结束后 `0xF001` 查询正常返回 `ack=1`；另附 20 目标 30 s 高压（250.03 pkt/s，7,501 包）零丢包且 `Private` 恒定 2,560 KB（`ac05_30min_summary.log`、`memory_samples.csv`） | **通过** | 2026-12-30 | B / C / E |
| AC-06 | 日志完整性 | `TC-NFR-004`、`TC-E2E-007` | 启停、状态切换、非法包、配置与打击操作均可追溯 | 抽查 `radar_sim.log`、`radar_cfg.log`、`strike_audit.log` 时间戳、级别与事件字段 | `radar_sim.log` 覆盖启停/迁移/去重/3 类非法包/配置回执/10 s 统计；`console/demo.cmake` 输出 `Offline demo passed: 17 checks` 并留存 `radar_cfg.log`；`ui/strike` 验证 `strike_audit.log` 实时落盘（`e2e_nfr_summary.log`、`console_demo.log`） | **通过** | 2026-12-29 | B / D / E |
| AC-07 | 高级功能闭环 | `TC-UI-005`–`007` | 威胁排序 + 打击分组 + 打击界面完整可用 | 自动化单测 + 真态势适配器联调 + 实机演练 | 1) 威胁排序 V0.1（35/25/25/15）与真态势适配器 `LiveStrikeBackend` 通过 `threat_ranking_unit`（`verify.log`）并在 `radar_display` 实机核对通过（`display/PERF.md`）；2) 打击分组与防误操作界面通过 `strike_logic_unit`（23/23），PR #30 修复 9 类 UI/闪烁缺陷，`radar_strike_live.exe` 与一体化工作台 `radar_workbench.exe` 均已零告警编译并通过启动冒烟；**待汇报前完成终版彩排录屏收口** | **阶段已测（代码/单测/启动冒烟全过，待录屏）** | 2026-12-30 | B / C / D / E |

## 3. 验收历史与复测记录

| 日期 | 验收项 | 代码版本 | 结论 | 说明 |
|---|---|---|---|---|
| 2026-12-03 | AC-01 | `9d53d24` | 通过 | `test_protocol.exe` 输出 `通过 43 项，失败 0 项`，留存 `selftest.log` |
| 2026-12-23 | AC-01 | `39bc03d` | 通过 | 合并 `origin/main`（`8c18473`）后回归复测，`test_protocol.exe` 与 `ctest` 均通过 |
| 2026-12-29 | AC-01 / AC-02 / AC-03 / AC-06 | `05d0331` | **通过** | PR #9–#17 全量合入后实测：协议自测升至 65/65、全量 `ctest` 17/17 Passed、10201 包零丢包、50.02 Hz / 10.10 Hz 精确、三端日志完整可追溯 |
| 2026-12-29 | AC-04 / AC-05 / AC-07 | `05d0331` | **阶段已测** | AC-04 已获 500 包 RTT（均值 0.089 ms）与显示 `age_ms`（均值 29.7 ms），待师定阈值；AC-05 60 s 内存平稳无增长，待补 30 min 长跑；AC-07 四端可执行文件与单测全过，待 12/30 实屏彩排录屏 |
| 2026-12-30 | AC-01 / AC-07 | `c10cd36` | **AC-01 通过 / AC-07 阶段已测** | PR #23–#28 全量合入后复测：零编译告警（含 `radar_workbench.exe`）、`test_protocol.exe` 65/65、`ctest` 17/17 Passed（6.53 s）、`radar_workbench.exe` 主窗口启动冒烟通过、`DEF-007` 关闭 |
| 2026-12-30 | AC-01 / AC-07 | `d1c1d88` | **AC-01 通过 / AC-07 阶段已测** | PR #29–#30（`ui/strike/` 9 类 UI/交互缺陷修复）合入后复测：零编译告警、`test_strike_logic.exe` 23/23、`test_protocol.exe` 65/65、`ctest` 17/17 Passed（7.63 s），工作台与独立打击端启动冒烟均通过；待汇报前完成终版录屏 |
| 2026-12-30 | AC-05 | `d1c1d88` | **通过** | 连续 30 分钟（1800.02 s，61 点采样）`radar_sim -n 12 -r 50` 实收 **306,001 包**零丢包零乱序零坏包，`WorkingSet` 17,468→17,612 KB（后 18.5 分钟恒定）、`Private` 2,532→2,436 KB（Δ −96 KB）、`Handles` 228→225，无泄漏且结束后 `0xF001` 正常响应；附 20 目标 30 s（250.03 pkt/s，7,501 包）零丢包（`ac05_30min_summary.log`、`memory_samples.csv`） |
| 2026-12-30 | AC-01 | `1b2ad95`（PR #35–#36 + `ui/strike/` 单测扩充） | **通过** | 合入 PR #36（`ieye_a/` 空指针/短包/未知校验/时钟回拨防护，`ieyea_protocol_unit` 312/312、`ieyea_retry_unit` 32/32）并完成 `ui/strike/` 评分对齐、隐藏 PPI 定时器修复与 `strike_logic_unit`（81/81）+ `strike_widget_unit`（24/24）；全工程零告警编译，`ctest` **18/18 Passed**（7.69 s） |

## 4. 记录规范

- 每条结论必须能追到真实命令与输出原文；失败项保留，修复后追加"复测"行，不覆盖历史。
- 指标阈值（AC-04）未书面确认前不得强标"通过"，未跑满 30 分钟（AC-05）不得写成"30 分钟通过"。
- 每次验收结束同步更新项目进度看板与 `docs/report.md` 第 5 章。
