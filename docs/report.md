# 反无人机雷达仿真—配置—显示系统 项目报告

> 版本：v1.3（2026-12-30，基于 `origin/main` 基线 `1b2ad95`，含 PR #1–#36 全量合入 + `ui/strike/` 单测补强）
> 评分口径：成果演示 50（功能 20 / 指标 15 / 效果 10 / 设计 5）+ 项目文档 40（文档 20 / 编码 10 / 日志 10）+ 出勤 10。
> 写作原则：每节先结论后证据；所有数字可追溯至真实命令、用例编号或验收表，未满时长或未定阈值项如实标注。
> 主笔：E；协作：A（协议/构建/CI）、B（仿真/威胁排序/真态势联调）、C（显示）、D（配置/真链路）。

---

## 0. 摘要

**总结论**：本项目围绕 iEye 系列雷达与指挥中心通信协议（V1.00.07），完成了**统一共享协议库 + 仿真/配置/显示/打击四端可执行程序 + 单窗口一体化综合工作台（`radar_workbench`）+ 威胁排序/打击分组/打击界面三项反无人机高级任务**。截至 2026-12-30（代码基线 `1b2ad95` + 打击单测扩充），全工程在 Windows + MSVC + CMake + Qt 5.15 环境下**零错误零告警**构建通过，**全量 `ctest` 18 组测试 100% 通过（0 失败，7.69 s）**：

- **协议单一真源与跨库锁死**：PR #10/#12/#17/#24/#36 完成 `libs/protocol/` 与 `ieye_a/` 的二进制口径统一（`0x1005` 75 B、`0x3001` 142 B、`0x3002` 200 B、`0x2081` 164 B）与边界加固（空指针/短包拦截、未知校验模式拒绝、时钟回拨保护），通过 `IEYE_A_CROSS_CHECK` 在编译期以 16 项 `static_assert` 锁死两套实现布局，并消除 `test_protocol.cpp` 的 MSVC `C4127` 告警；`test_protocol` **65/65 通过**，`ieye_a` **344 断言（312 + 32）**全过，且已接入双作业 GitHub Actions CI。
- **四端解耦 + 一体化综合工作台双形态交付**：`radar_sim` 实现完整状态机、三元组 3 秒去重（关闭 `DEF-002`）、`0x3002`（50 Hz/10 Hz）与 `0x3001`（12 批）双路主动上报（`--dest-port2`）、静默区/位置/IP 配置、威胁排序 V0.1 与真态势打击入口 `radar_strike_live`；`radar_display` 实现 31 fps 稳态 PPI 显示与航迹老化；`radar_cfg` 实现深色 Qt 窗口（`--gui --remote`）/CLI/参数回读/断链告警/JSON 配置导入导出/真 UDP 链路与 17 步离线验证；`ui/strike` 实现防误操作打击控制台、共享样式 `strike_style.h` 与审计落盘；PR #25/#26/#28 进一步合入 `workbench/` 单窗口一体化综合工作台（`radar_workbench.exe`），融合显示/配置/打击、隐藏内部通信字样并由左侧正式 PPI 直接联动打击页；`run_demo.bat` 同步升级为纯 ASCII 四端一键启动脚本（关闭 `DEF-007`）。
- **量化指标实测**：连续 **30 分钟（1800.02 s）**高频实收 **306,001 包零丢包、零乱序、零非法包**，内存（`Private` 2,532 → 2,436 KB）与句柄（228 → 225）零泄漏（`AC-05` 通过），另附 20 目标 250 pkt/s 零丢包；`0x3002` 实测 **50.0 Hz / 10.10 Hz** 双档精准；500 包本地 UDP 指令 RTT 均值 **0.089 ms**（P95 0.158 ms）；显示端单帧渲染 **6.36 ms**、延迟 `age_ms` 均值 **29.7 ms**。

---

## 1. 需求理解

### 1.1 系统目标与范围裁剪

**结论**：系统分为**基本目标**（发现与跟踪无人机：仿真 + 配置 + 显示三件套 UDP 闭环）和**高级目标**（反无人机：威胁排序 + 打击分组 + 打击交互界面），并在 30 自然日周期内采用 MoSCoW 裁剪聚焦核心交付。

| 层级 | 范围 | 完成情况 |
|---|---|---|
| **Must（必须）** | 共享协议库（帧头 + 核心报文 + 和校验）、仿真器（≥10 批多目标 + 状态机 + 50 Hz `0x3002`）、显示端（PPI + 目标列表 + 状态栏）、配置端（待机/搜索/跟踪 + 位置/IP/静默区）、端到端闭环 | ✅ **100% 落地并通过实测** |
| **Should（应该）** | CRC16/MODBUS 校验、规则加权威胁排序 V0.1（35/25/25/15）、容量约束贪心打击分组 V0.1、防误操作打击界面 + 审计日志、超时/断链/丢失告警、全套集成用例 | ✅ **100% 落地并通过单测/联调** |
| **Could（可选）** | 航迹历史尾迹、误差补偿透传、IP 指定模式、20 目标压测、CSV 导出 | 按需取舍（`display` 已支持 `--stats` CSV 与 12 目标稳态） |
| **Won't（不做）** | `0xF002` 健康监测、杂波抑制配置、频点业务字段（仅保留只读提示/应答）、自校准 `0x12`（iEye100 不支持）、三维地图 | 显式裁决登记于 `docs/change-log.md` |

### 1.2 四端数据流与核心报文

```mermaid
flowchart LR
    CFG["console / radar_cfg<br/>指挥配置端（D）"]
    SIM["sim / radar_sim<br/>雷达仿真器（B）"]
    DISP["display / radar_display<br/>指挥中心 PPI 显示（C）"]
    STRIKE["sim / radar_strike_live<br/>真态势打击控制台（B + E）"]

    CFG -- "0x1003/1004/1005(75B)/1008<br/>0xF001 · 0x2011/2081(164B)/2091" --> SIM
    SIM -- "0xF000 应答 · 0x2012/2092 反馈" --> CFG
    SIM -- "0x3001 航迹 (142B, 10Hz×12批)<br/>0x3002 状态 (200B, 默认 50Hz)" --> DISP
    SIM -- "0x3001 / 0x3002 真态势 UDP" --> STRIKE
```

---

## 2. 系统设计

### 2.1 分层架构与模块边界

**结论**：采用"协议单一真源 + 业务核心与 UI 解耦 + 跨语言独立探针验证"的分层架构，使 5 名成员可在独立目录并行开发且合并后一次通过全量集成测试。

```mermaid
flowchart TB
    subgraph Apps["应用与界面层"]
        SIM["sim/ (B)<br/>radar_sim · threat_ranking · live_strike_backend · radar_strike_live"]
        DISP["display/ (C)<br/>radar_display · PpiWidget · TrackStore · LinkMonitor"]
        CFG["console/ (D)<br/>radar_cfg · ConsoleService · ConfigWindow · LiveLink"]
        UI["ui/strike/ (E)<br/>IStrikeBackend · StrikeWidget · strike_style.h · radar_strike_ui"]
        WB["workbench/<br/>radar_workbench 单窗口一体化综合工作台"]
    end

    subgraph Core["共享协议层（A 主责，编译期跨库锁死）"]
        PROTO["libs/protocol (65 项自测 + 16 项跨库 static_assert)"]
        IEYEA["ieye_a/ (312 协议 + 32 重发断言，接入根 CMake/CI)"]
    end

    subgraph QA["自动化验证与 CI"]
        CTEST["ctest 18 组回归 + GitHub Actions 双作业 CI"]
        PROBE["tools/probe.py (Python 独立协议探针)"]
    end

    SIM --> PROTO
    SIM --> UI
    DISP --> PROTO
    DISP --> SIM
    CFG --> PROTO
    PROTO -. "IEYE_A_CROSS_CHECK" .- IEYEA
    PROBE -. "UDP 交叉验证" .-> SIM
    CTEST --> Apps
    CTEST --> Core
```

### 2.2 四条关键架构与工程决策

1. **只有协议层能碰字节**：所有业务端统一走 `proto::encodeMsg()` / `proto::decode()` / `proto::asPayload<T>()`，应用层零报文级 `memcpy`；两套协议库（`libs/protocol` 与 `ieye_a`）由编译期 `IEYE_A_CROSS_CHECK` 锁死尺寸与偏移，彻底根治双库分叉（`CR-009`）。
2. **数据与界面解耦、逻辑可无头单测**：`radar_sim_core`、`display_core`、`cfg_core`、`strike_logic` 均抽离为不依赖 `Qt5::Widgets` 的静态库，实现 18 组秒级 `ctest` 回归。
3. **收包线程与渲染限频解耦**：`display/` 采用工作线程 `QUdpSocket` 收包写 `TrackStore`，UI 线程 33 ms 定时器只读快照渲染，配合静态底图/HUD 烘焙与列表 5 Hz 降频，将单帧渲染耗时从初版 215 ms 优化至 **6.36 ms**（提速 34 倍）。
4. **接口契约复用而非重复造轮子**：C 的 `display/model/threat_eval.cpp` 直接复用 B 的 `radar::sim::scoreTrack()`；B 的 `sim/live_strike_backend.cpp` 直接实现 E 的 `IStrikeBackend` 契约并挂载 E 的 `StrikeWidget`，确保显示端与打击端的威胁分、存活/移除阈值（3 s / 10 s）和断链阈值（3 s）全系统一致。

---

## 3. 实现

### 3.1 协议层（`libs/protocol/` + `ieye_a/`，A 主责）

| 模块 / 文件 | 核心实现 |
|---|---|
| `libs/protocol/include/protocol/{frame,checksum,messages,codec}.h` | 32 B `FrameHead`（`pack(1)` + 全字段 `offsetof` 静态断言）、和校验 + CRC16/MODBUS（`"123456789" -> 0x4B37`）、统一后全量载荷结构（`CommandPayload` 17 B、`TrackCmdPayload` 41 B、`AckPayload` 19 B、`QueryPayload` 18 B、`SilenceZonePayload` 20 B、`PositionPayload` 36 B、`IpConfigPayload` 130 B、`TrackInfo` 71 B、`TrackPayload` 108 B、`StatusPayload` 166 B）与零拷贝 `PacketView` 解码 |
| `libs/protocol/tests/test_protocol.cpp` | 65 项契约自测 + 2 套逐字节黄金报文（`0x1004` 和校验 `0x050F` / CRC16 `0xAE45`）+ 16 项 `IEYE_A_CROSS_CHECK` 编译期跨库断言 |
| `ieye_a/` | 完整协议编解码与指挥端 `CommandChannel` 重发通道（1 s × 3 次、同 `seq` 配对、RTT 统计与 PR #36 空指针/未知校验/时钟回拨保护），已接入根 `CMakeLists.txt` 与 CI，`312 + 32 = 344` 断言随 `ctest` 运行 |

### 3.2 仿真雷达与威胁/真态势联调（`sim/` + `tools/probe.py`，B 主责）

| 文件 / 目标 | 核心实现 |
|---|---|
| `sim/radar_sim.h/.cpp`、`sim/main.cpp`、`sim/log.h` | `radar_sim.exe`：支持命令行 `-a/-p/-d/-o/-r/-n` 配置化；完整状态机与非法迁移拦截；`(device_id, msg_id, seq)` 三元组 3 秒去重（PR #11 关闭 `DEF-002`）；`0x1005` 目标参数生效与原子校验；`0x2091`/`0x2092` 静默区扇区过滤（支持跨 0°）；`0x2011`/`0x2012` 雷达位置更新并同步写入 `0x3001`；`0x2081` 批量 IP 配置（提示"需下电重启生效"）；`0x3002`（50/10 Hz）与 `0x3001`（10 Hz × 12 批）主动上报；stderr + `radar_sim.log` 双写实时刷盘 |
| `sim/threat_ranking.h/.cpp` | 任务 5 威胁排序 V0.1：按距离 35 / 速度 25 / 航向 25 / 高度 15 四维加权并保留分项得分，输出 `radar::ui::ThreatScoredTarget`，供 `display` 与 `radar_strike_live` 共用 |
| `sim/live_strike_backend.h/.cpp`、`sim/live_strike_main.cpp` | `radar_strike_live.exe`：监听真 UDP `0x3001`/`0x3002`，实现 E 的 `IStrikeBackend` 契约，将真实雷达态势直接接入任务 7 打击控制台 |
| `tools/probe.py` | 独立于 C++/Qt 的 Python 探针，支持全部命令/配置发包（含 75 B `0x1005`、164 B `0x2081`）与 `listen` 主动上报统计校验 |

### 3.3 显示端（`display/`，C 主责）

| 文件 / 目标 | 核心实现 |
|---|---|
| `display/net/udp_receiver.*`、`model/{track_store,link_monitor,threat_eval,ppi_math}.*` | 独立收包线程 + `proto::decode` 解包 + 按 `track_id` 聚合与 3 s 失效 / 10 s 移除老化 + 基于 `counter` 跳变的丢包率统计 + 3 s 断链监测 + 调用 `scoreTrack()` 输出威胁视图 |
| `display/view/{ppi_widget,target_table,status_strip,main_window}.*` | `radar_display.exe`：极坐标 PPI 圆盘（静态底图/HUD 烘焙 + 60° 扇形扫描 + 预烘焙光晕 + 目标点击联动）、5 Hz 目标列表、8 段状态条、断链红条告警与 `--stats` 性能采样输出 |

### 3.4 配置端（`console/`，D 主责 + PR #17 真链路联调）

| 文件 / 目标 | 核心实现 |
|---|---|
| `console/{config,position_config,network_config,virtual_session,history,status_view,comparison,console_service}.*` | `cfg_core` 业务库：支持位置/网络/静默区校验与失败保留原值、三列对照比对、频点只读提示、日志等级与关键词检索 |
| `console/{config_window,parameter_panel,dashboard,profile,main}.*` | `radar_cfg.exe`：PR #24/#27 升级深色 Qt 窗口与 `--gui --remote` 入口，完善仪表盘、参数回读、断链告警与 JSON 配置导入导出，支持 `console/demo.cmake` 17 步可重复回归 |
| `console/live_link.h/.cpp` | PR #17/#24 补齐真 UDP 链路：支持 `0x1003`/`0x1004`/`0x1005`（75 B `TrackCmdPayload`）/`0x1008`/`0x2011`/`0x2081`/`0x2091` 真收发与 1 s × 3 次同 `seq` 自动重发 |

### 3.5 任务 7 目标打击控制台（`ui/strike/`，E 主责）

| 文件 / 目标 | 核心实现 |
|---|---|
| `ui/strike/{strike_types.h,strike_style.h,mock_strike_backend.*,audit_logger.*,strike_confirm_dialog.*,radar_ppi_widget.*,strike_widget.*}` | `strike_logic` + `strike_ui_lib` + `radar_strike_ui.exe`：按 `docs/strike-ui-spec.md` 实现三栏联动、共享深色样式 `strike_style.h`、四维可解释威胁进度条、容量约束贪心自动分组与超容拦截、二次确认弹窗（默认焦点锁定"取消"、已去除 `?` 问号图标并统一等宽按钮）、断链/丢目标拦截、高频刷新防滚动闪烁及 `strike_audit.log` 双写实时落盘；支持隐藏内嵌小 PPI（`setEmbeddedPpiVisible(false)`）以供综合工作台复用，并已被 `radar_strike_live.exe` 与 `radar_workbench.exe` 直接链接（PR #30 完成 9 类 UI/交互缺陷清零） |

### 3.6 一体化综合工作台与四端脚本（`workbench/`、`run_demo.bat`）

| 文件 / 目标 | 核心实现 |
|---|---|
| `workbench/{CMakeLists.txt,main.cpp,workbench_window.h,workbench_window.cpp}` | `radar_workbench.exe`（PR #25/#26/#28）：单进程单窗口融合 `display` 视图、`console/live_link` 命令链路、`sim/radar_sim_core` + `live_strike_backend` 与 `ui/strike/StrikeWidget`；进程内自动启动仿真回环并进入搜索态，向操作员隐藏端口/报文 ID/频率/重发细节，左侧正式 PPI 与目标表选中直接联动右侧打击详情（无重复小 PPI） |
| `run_demo.bat` | PR #24 升级为纯 ASCII、零个人路径的四端一键启动脚本，自动探测 `QT_BIN`/`QT_ROOT_DIR`/`PATH` 并通过 `--dest-port2 6282` 一份态势同步驱动显示端与真态势打击端 |

---

## 4. 测试

**结论**：全工程自动化与系统级测试全面通过，**0 失败、0 编译告警**：
1. **全量 `ctest`（2026-12-30 复测，基线 `1b2ad95`）**：**18/18 组全部通过（7.69 s）**，全工程（含 `radar_workbench.exe`、PR #36 `ieye_a/` 加固与 `ui/strike/` 单测扩充）MSVC `/W4` 零告警编译通过；涵盖 `protocol`（65 断言）、`ieyea_protocol_unit`（312 断言）、`ieyea_retry_unit`（32 断言）、`strike_logic_unit`（81 断言）、`strike_widget_unit`（24 断言）、`track_command_unit`、`threat_ranking_unit`、`display_geometry`、`display_track_store` 及 `cfg_*` 9 组配置端测试（含真 Qt 窗口 `cfg_window` 与真 UDP `cfg_live`）。
2. **端到端系统用例（`TC-E2E-001`–`014`）**：**14/14 全部通过**，其中此前 12/23 实测失败并暴露 `DEF-002` 的 `TC-E2E-006` 已在 PR #11 修复后复测通过正式关单；静默区 0°–180° 过滤（0 条漏报）、位置回读与 `0x3001` 坐标同步、`0x2081` 164 B 批量 IP 配置及 `console/demo.cmake` 17 步均实测通过。
3. **缺陷闭环**：评审与测试阶段登记的全部 7 项缺陷（`DEF-001`–`DEF-007`，含 PR #24 修复的 `run_demo.bat` 路径规范问题）以及 `OBS-001`（`test_protocol.cpp` `C4127` 告警）均已验证关闭。

完整 91 条用例（65 项协议 + 26 项集成/界面/非功能）及历史执行记录见 `docs/test-cases.md`（v1.2）。

---

## 5. 日志与指标

| 编号 | 指标 / 验收项 | 关联用例 | 目标值 | 最新实测结果（12/29–12/30） | 结论 |
|---|---|---|---|---|---|
| AC-01 | 协议与全量自测 | `TC-PROTO-*` + `ctest` | 协议全过、0 失败；`ctest` 全过 | 零告警编译（含 `radar_workbench.exe`）；`test_protocol.exe`：`通过 65 项，失败 0 项`（+ 16 项跨库 `static_assert`）；`ctest`：`100% tests passed, 0 tests failed out of 18`（7.69 s，含 `ieye_a` 344 断言、`strike_logic` 81 断言 + `strike_widget` 24 断言） | **通过** |
| AC-02 | 单包收发无丢包 | `TC-NFR-001`、`TC-E2E-001` | 连续 ≥1000 包无丢包、无乱序 | 60 秒 10,201 包与 **30 分钟 306,001 包**均 `lost=0`、`out_of_order=0`、`bad=0`；另显示端 69 秒 169.9 pkt/s 丢包率 `0.0%` | **通过** |
| AC-03 | `0x3002` 状态频率 | `TC-E2E-008` | 默认 50 Hz，支持 10 Hz 可配 | 50 Hz 档：10 s 实收 **500 包**（60 s 均频 **50.02 Hz**）；10 Hz 档：10 s 实收 **101 包**（**10.10 Hz**），均为 200 B | **通过** |
| AC-04 | 单包延迟 | `TC-NFR-002` | 阈值待教师书面确认 | 500 包本地 UDP 指令 RTT（miss=0）：**min 0.049 ms / mean 0.089 ms / P95 0.158 ms / max 0.926 ms**；显示端 `age_ms`：**均值 29.7 ms / P95 52.0 ms / 最大 59.0 ms** | **阶段已测（阈值待定）** |
| AC-05 | 长时间运行内存稳定 | `TC-NFR-003` | 30 分钟无持续增长与崩溃 | 连续 **30 分钟（1800.02 s）** 61 点采样：实收 **306,001 包**零丢包零乱序，`WorkingSet` 17,468→17,612 KB（后 18.5 分钟恒定）、`Private` 2,532→2,436 KB（Δ −96 KB）、`Handles` 228→225，无泄漏且结束后 `0xF001` 正常响应；附 20 目标 30 s（250 pkt/s，7,501 包）零丢包 | **通过** |
| AC-06 | 日志完整性 | `TC-NFR-004`、`TC-E2E-007` | 启停/迁移/非法包/配置/打击全可追溯 | `radar_sim.log`、`radar_cfg.log`（`demo.cmake` 17/17）、`strike_audit.log` 三端均实测落盘，字段含时间戳/级别/序号/状态/结果 | **通过** |
| AC-07 | 高级功能闭环 | `TC-UI-005`–`007` | 威胁排序 + 分组 + 打击界面闭环 | 威胁排序 V0.1、容量分组、`radar_display` 威胁展示、`radar_strike_live` 与 `radar_workbench` 全部编译通过且单测全过（PR #30 修复 `ui/strike/` 9 类交互缺陷）；**待汇报前完成终版实屏彩排录屏** | **阶段已测（代码/单测全过，待录屏）** |

> 显示端渲染专项实测（`display/PERF.md`，69 秒 12 批 170 pkt/s）：帧率恒定 **31.0 fps**，单帧渲染 **6.36 ms**（仅占 33 ms 预算 19%），较初版 215 ms 优化 **34 倍**。

---

## 6. 分工与贡献

| 角色 | 职责定位 | 主责目录 / 模块 | 建议贡献度 | 已合入核心产出 |
|---|---|---|---|---|
| A | 架构与协议负责人 | `libs/protocol/`、`ieye_a/`、`workbench/`、`CMakeLists.txt`、`.github/`、`tools/` | 20% | 共享协议库（65 项自测）、`ieye_a/`（344 断言 + 重发通道与边界防护）、双库统一与 `IEYE_A_CROSS_CHECK`、双作业 CI、`workbench/`、`tools/probe.py` |
| B | 仿真雷达与威胁负责人 | `sim/` | 20% | `radar_sim` 全功能状态机/去重/主动上报/静默区/位置/IP、威胁排序 V0.1、`LiveStrikeBackend` 与 `radar_strike_live` 真态势联调、2 组单测 |
| C | 显示端负责人 | `display/` | 19% | `radar_display` PPI 圆盘/目标表/状态条/断链与丢包监测、34 倍渲染优化、`display/HANDOFF.md` 与 `PERF.md`、2 组单测 |
| D | 指挥配置端负责人 | `console/` | 21% | `radar_cfg` Qt 窗口 + CLI + 参数管理/三列比对/离线仿真/日志查询、真 UDP `live_link` 与 `0x2081`、9 组单测、`demo.cmake` 17 步演示与 `HANDOFF.md`/`TEST_REPORT.md` |
| E | 交互、测试与文档负责人 | `ui/strike/`、`docs/`、测试与验收 | 20% | 任务 7 目标打击控制台 `ui/strike/`（`IStrikeBackend`/`StrikeWidget`/81+24 项单测，已接入真态势与工作台）、91 条用例与 30 分钟长跑实测归档、全套 13 份课程交付文档维护 |

> 贡献度表决口径（站会出勤 + Git 提交与 PR 记录 + 模块交付）及 ≥2/3 成员签字表决结果将在结课提交前完成留痕。

---

## 7. 总结与项目经验复盘

### 7.1 已验证有效的工程实践与核心经验

1. **契约先行 + 编译期跨库断言**：通过 `pack(1)`、`static_assert`、两套黄金报文及 `IEYE_A_CROSS_CHECK`，在编译期彻底消除双协议分叉（`DEF-005`），五人多分支合入 `main` 后零协议错位。**经验教训**：多成员并行开发时切忌出现两份独立手写的结构体副本；哪怕出于教学实验需要并行实现，也必须尽快用编译期跨库断言将其锁死为单一契约。
2. **测试前移与缺陷闭环**：E 侧早期 E2E 自动化测试精准复现了 `DEF-002`（跨 `msg_id` 误去重），PR 评审阶段拦截了 `DEF-005`（双协议分叉）与 `DEF-007`（脚本个人路径硬编码），推动 PR #11/#12/#24 迅速根治。**经验教训**：把自动化脚本和评审清单前移到 S2/S3，比冲刺期肉眼联调排错效率高出一个数量级。
3. **无头核心库 + 双作业 CI**：将核心业务逻辑与 Qt Widgets 解耦，使 18 组测试 7.7 秒内完成全量回归，同时在 CI 中统一锁定 Qt 5.15.2 基线（`CR-006`），大幅降低冲刺期合并翻车风险。
4. **性能与高频 UI 的数据驱动优化**：显示端通过 `--stats` 量化定位 `QConicalGradient` 瓶颈，5 步迭代将单帧耗时从 215 ms 降至 6.36 ms（34 倍提速）；打击端在 PR #30 中通过“表格原地更新 + 卡片状态指纹比对”根治了 200 ms 高频态势刷新导致的滚动条闪烁。**经验教训**：高频实时系统绝不能在定时器里盲目清空重建 UI 控件，必须做节流与增量更新。
5. **产品形态双轨思维**：在保持四端独立进程协议解耦（便于抓包、排错、单测）的同时，增设单窗口一体化综合工作台（`radar_workbench`）面向操作员隐藏底层报文/端口细节，既保住了工程清晰度，又显著提升了答辩展示体验。

### 7.2 后续改进与汇报前收口项

- **30 分钟长时稳定性压测（AC-05）已正式通过**：2026-12-30 完成 1800.02 s 连续压测（306,001 包零丢包、PrivateBytes 2,532→2,436 KB 零泄漏、句柄稳定 225–228）及 20 目标 250 pkt/s 高压验证。
- **延迟书面阈值确认（AC-04）**：已获得 0.089 ms 命令 RTT 与 29.7 ms 显示延迟上界，待向教师确认课程阈值后正式关单。
- **跨角色巡检问题清零与终版演示录屏**：全项目深度巡检已定位工作台位置/静默区配置入口、`0x1003` `task_type` 字段对齐、配置端 `LiveLink` 真 UDP 位置/静默区收发与显示端刻度重叠等剩余细节；将在队友修复合入后开展终版复测、3 段高清兜底录屏、终版答辩 PPT 定稿与 ≥2/3 成员贡献度表决留痕。

---

## 附录

### 附录 A：协议矛盾与既定裁决口径（V1.00.07）

| # | 矛盾 / 空缺点 | 既定裁决口径 |
|---|---|---|
| 1 | `0x3002` 频率一处 50 Hz、一处 10 Hz | 做成配置项（`-r 50`/`-r 10`），默认 **50 Hz**；双档均已实测通过 |
| 2 | `0x2082` 重复定义（雷达 IP 反馈 / 行进间功能反馈） | 暂不发 `0x2082`，`0x2081` 统一走 `0xF000` 应答，代码注释标明出处待师确认 |
| 3 | 频点配置报文内容为空（仅 16 B 预留） | 不发明业务字段，配置端明示只读提示 |
| 4 | 静默区字段描述错位 | 按字节偏移逐字段核对，已通过 `0x2091`/`0x2092` 跨端验证 |
| 5 | 航迹报文单条 vs 多目标 | 坚持一包一条（统一后 `TrackPayload` 108 B / 整包 142 B），多目标发多包 |
| 6 | `0xF002` 健康监测未定义报文结构 | 不实现 |
| 7 | 杂波抑制报文残缺（缺帧头） | 不实现，留 TODO |
| 8 | 校验方式同时出现和校验与 CRC16/MODBUS | 两种均实现，按帧头 `checksum_mode` 动态切换 |

### 附录 B：配套文档索引（对齐课程结课交付清单）

- 项目需求分析说明书：`docs/requirements.md`（v1.0）
- 总体设计说明书（含任务 5/6 算法说明）：`docs/architecture.md`（v1.0）
- 协议解读与全局数据字典：`docs/data-dictionary.md`（v1.0）
- 项目开发日志与敏捷迭代记录：`docs/project-log.md`（v1.0）
- 项目任务与分工表（含出勤/表决区）：`docs/team-division.md`（v2.1）
- 测试用例与执行记录：`docs/test-cases.md`（v1.2）
- 验收记录：`docs/acceptance.md`（v1.2）
- 演示脚本：`docs/demo-script.md`（v2.2）
- 目标打击界面与交互规范：`docs/strike-ui-spec.md`（v1.0）
- 需求与协议变更记录：`docs/change-log.md`（v1.2）
- 用户使用与部署手册：`docs/user-manual.md`（v1.2）
- 分步开发教程：`docs/step-by-step.md`
- 模块专项交接：`display/HANDOFF.md`、`display/PERF.md`、`console/HANDOFF.md`、`console/DESIGN.md`、`console/DATA_DICTIONARY.md`、`console/TEST_REPORT.md`
