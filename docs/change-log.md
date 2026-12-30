# 需求与协议变更记录表（任务 8）

> 版本：v1.3（2026-12-30） 裁决：A（协议/架构） 记录与跟踪：E（测试/文档）
> 依据：协议契约自 S1 末（2026-12-04）冻结；任何报文结构、字段含义或关键架构变更均须登记在本表，并同步更新源码注释、测试用例与报告版本号。

---

## 1. 变更处理流程

```
提出变更 / 发现矛盾（任何人提 Issue）
  → A 评估影响面（涉及协议结构则版本号 +0.0.1）
  → 同步更新头文件 + 契约测试（libs/protocol/tests/test_protocol.cpp）
  → 站会通报全员，三端当天完成适配
  → E 同步更新本表、docs/test-cases.md 与 docs/report.md
```

---

## 2. 已裁决与已实施变更清单

| 编号 | 日期 | 类别 | 变更内容 / 矛盾描述 | 裁决结论与落地情况 | 影响范围 | 提出/裁决 | 状态 |
|---|---|---|---|---|---|---|---|
| CR-001 | 2026-12-03 | 协议口径 | `0x3002` 状态报文频率在协议文档中同时出现 50 Hz 与 10 Hz | 实现为命令行配置项（`-r 50` / `-r 10`），默认 **50 Hz**；2026-12-29 双档实测通过（50.02 Hz / 10.10 Hz） | `sim/`、`display/`、`docs/test-cases.md` | 全组 / A | ✅ 已落地并验证 |
| CR-002 | 2026-12-03 | 协议口径 | 校验方式同时出现和校验与 CRC16/MODBUS | 两种校验均在 `libs/protocol` 与 `ieye_a` 实现，按帧头 `checksum_mode` 动态切换，黄金报文锁死 | `libs/protocol/`、`ieye_a/` | 全组 / A | ✅ 已落地并验证 |
| CR-003 | 2026-12-03 | 协议口径 | `0x3001` 航迹报文为单条 `struct[1]`，多目标承载方式需明确 | 采用"一包一条"（PR #12 统一为 `TrackPayload` 108 B / 整包 142 B），多目标按批号发多包，显示端按 `track_id` 聚合与 3 s/10 s 老化 | `libs/protocol/`、`sim/`、`display/` | 全组 / A | ✅ 已落地并验证 |
| CR-004 | 2026-12-03 | 协议口径 | `0x2082` 重复定义；频点报文无业务字段；杂波抑制残缺；`0xF002` 未定义；`0x3002` 静默区注释错位 | 1) `0x2082` 暂不实现反馈报文（`0x2081` 统一回 `0xF000` 并注释出处待师确认）；2) 频点在 `console/` 明示只读提示；3) 杂波抑制与 `0xF002` 不实现；4) 静默区按字节偏移为准 | `libs/protocol/`、`console/`、`sim/` | 全组 / A | ✅ 已落地（`0x2082` 待师确认） |
| CR-005 | 2026-12-09 | 工程结构 | 仓库应用目录由原规划 `apps/radar_*` 调整为顶层 `sim/`、`display/`、`console/`、`ui/strike/`、`ieye_a/`，新增 `RADAR_WITH_APPS` 开关与 `tools/probe.py` | 以根 `CMakeLists.txt` 实际目录为准，2026-12-29 已全量同步 `README.md` 与 `docs/step-by-step.md`（关闭 `DEF-004`） | `CMakeLists.txt`、`README.md`、`docs/` | A / B / E | ✅ 已落地并对齐 |
| CR-006 | 2026-12-23 | 构建兼容 | `CMakeLists.txt` 要求 `Qt5 5.15`，评估是否降级至 5.12（`DEF-001`） | PR #14 裁决：仓库与 GitHub Actions CI（`apps-qt5` 作业）统一以 **Qt 5.15.2** 为准；无 Qt 环境用 `-DRADAR_WITH_APPS=OFF` 跑协议门禁 | `CMakeLists.txt`、`.github/workflows/ci.yml` | E / A | ✅ 已定稿（统一 Qt 5.15） |
| CR-007 | 2026-12-23 | 仿真逻辑 | `sim/radar_sim` 去重键由单 `seq` 补全为 `(device_id, msg_id, seq)` 三元组（`DEF-002`/`DEF-003`） | PR #11（`c07c950`）完成三元组去重与精确载荷长度校验；2026-12-29 `TC-E2E-006` 复测通过关单 | `sim/radar_sim.h/.cpp` | E / B | ✅ 已落地并验证 |
| CR-009 | 2026-12-26 | 协议统一 | 统一 `libs/protocol/` 与 PR #4 合入的 `ieye_a/` 双协议库分叉（`DEF-005`/`DEF-006`） | PR #10/#12（`4332231`）与 PR #17 完成统一：`0x1005` 75 B（41 B 载荷）、`0x3001` 142 B（108 B 载荷）、`0x3002` 200 B（默认 50 Hz）、`0x2081` 164 B（130 B 载荷）；`ieye_a` 接入根 CMake/CI 并启用 `IEYE_A_CROSS_CHECK` 16 项编译期布局断言；协议自测扩充至 65 项全过 | `libs/protocol/`、`ieye_a/`、`sim/`、`console/`、`display/`、`tools/probe.py`、CI | E / A / B | ✅ 已落地并验证 |
| CR-010 | 2026-12-28 | 真链路联调 | 新增配置端真 UDP 链路（`console/live_link`）与 `0x2081` 批量 IP 配置报文，并将 B 的威胁排序与真态势适配器（`radar_strike_live`）直连 E 的 `IStrikeBackend` | PR #13/#17 已合入 `origin/main`，全工程 17 组 `ctest` 一次通过 | `console/`、`sim/`、`ui/strike/`、`libs/protocol/` | A / B / D / E | ✅ 已落地并验证 |
| CR-011 | 2026-12-29 | 工程规范 | 清理 `run_demo.bat` 中的个人绝对路径硬编码（`DEF-007`）并升级为四端一键启动 | PR #24（`0d71073`）已清除个人路径、改纯 ASCII、自动探测 `QT_BIN`/`QT_ROOT_DIR`/`PATH` 并按双路端口拉起四端，2026-12-30 复核关闭 | `run_demo.bat`、`docs/demo-script.md`、`docs/user-manual.md` | E / B | ✅ 已落地并验证 |
| CR-012 | 2026-12-29 | 集成修复 | 修复四端整合问题 #18–#22：配置端 `0x1005` 统一走 75 B `TrackCmdPayload` 与 `--gui --remote` 入口、仿真器新增 `--dest-port2` 双路分发、`live_strike_main` 补齐信号绑定、协议测试消除 MSVC `C4127` | PR #24（`0d71073`）已合入 `origin/main`，2026-12-30 复测零告警构建且 `ctest` 17/17 通过 | `console/`、`sim/`、`libs/protocol/tests/`、`run_demo.bat` | A / B / D | ✅ 已落地并验证 |
| CR-013 | 2026-12-30 | 一体化交互 | 新增单窗口一体化综合工作台 `workbench/`（`radar_workbench.exe`），隐藏端口/报文/频率/重发字样，抽出共享深色样式 `strike_style.h`，并去除打击页重复小 PPI 由左侧正式 PPI 统一联动 | PR #25（`66cb631`）、PR #26（`cfc2041`）、PR #28（`cf50105`）已合入 `origin/main`，2026-12-30 零告警编译且窗口启动冒烟通过 | `workbench/`、`ui/strike/`、`CMakeLists.txt`、`docs/` | A / B / C / E | ✅ 已落地并验证 |
| CR-014 | 2026-12-30 | 配置界面 | 优化配置端深色 Qt 界面，完善离线仿真、仪表盘、参数回读、断链告警与 JSON 配置导入导出并扩充单测 | PR #27（`bdeccfd`）已合入 `origin/main`，9 组 `cfg_*` 与全量 17 组 `ctest` 全通过 | `console/` | D | ✅ 已落地并验证 |
| CR-015 | 2026-12-30 | 协议裁剪 | `0x2011/0x2012` 雷达位置配置/反馈载荷口径：协议正文 §5.4 表 21（误差补偿指令）含 6 个误差补偿 `float` + 经纬高共 60 B，而 §2.4 表 5 仅称“外部配置雷达的经纬高” | 采用 36 B 精简载荷（`lon(double)+lat(double)+alt(float)+reserved[16]`，整包 70 B），双协议库 `PositionPayload`/`PositionBody` 编译期锁死一致，误差补偿 6 项列为 Could 裁剪项并登记数据字典 | `libs/protocol/`、`ieye_a/`、`sim/`、`docs/data-dictionary.md` | E / A | ✅ 已登记并对齐 |
| CR-016 | 2026-12-30 | 协议裁剪 | 协议 §5.3 规定 `0x2081` 雷达 IP 配置“应当以广播包形式下发” | 课程本机回环联调环境（`127.0.0.1`）下采用 UDP 单播发往雷达监听口，保留“下电重启生效”提示且绝不修改本机真实网卡；真机部署时可切换目标为广播地址 | `console/live_link`、`sim/`、`workbench/`、`docs/data-dictionary.md` | E / A / D | ✅ 已登记并对齐 |
| CR-017 | 2026-12-30 | 协议口径 | 协议 §2.1 写明设备 ID `80001`（超出帧头 `uint16` 上限 65535）及指挥中心端口 `0x1999` | 1) 设备 ID：`libs/protocol` 与 `sim` 默认 `device_id=0`（协议规定 `0` 表示忽略），`ieye_a` 另提供低 16 位常量 `kRadarDevId16=0x3881` 并在数据字典显式标注；2) 端口：本机联调默认 `6280(0x1888)` 收命令、`6281(0x1889)` 发显示端、`6282` 发打击端，全命令行可覆盖 | `libs/protocol/`、`ieye_a/`、`sim/`、`docs/data-dictionary.md` | E / A | ✅ 已登记并对齐 |
| CR-018 | 2026-12-30 | 范围裁剪 | 协议表 3 中 `0x1001`（初始化）、`0x1006`（模拟，正文标忽略）、`0x1007`（上下电）、`0x1009`（伺服转停）未在 `radar_sim` 实现 | 明确纳入 Won't 裁剪范围（`0x1007`/`0x1009` 原文缺失字段表，`0x1006` 标忽略，`0x1001` 由仿真器上电默认初始化后进待机替代），登记于数据字典与需求规格 | `sim/`、`docs/data-dictionary.md`、`docs/requirements.md` | E / A / B | ✅ 已登记并对齐 |
| CR-019 | 2026-12-30 | 打击交互 | 修复任务 7 打击界面全量巡检发现的 9 类 UI 与交互问题（确认框 `?` 图标与按钮不等宽、深色 QSS 漏项、200 ms 刷新导致表格/卡片滚动条闪烁、掉批残留未下发编组、窄窗截断与隐藏 PPI 定时器空转） | PR #30（`8c6cddd` / `d1c1d88`）已合入 `origin/main`；全量零告警编译通过，`strike_logic_unit` 23/23、`ctest` 17/17 全部通过，并同步更新 `docs/strike-ui-spec.md` | `ui/strike/`、`docs/strike-ui-spec.md` | E | ✅ 已落地并验证 |
| CR-020 | 2026-12-30 | 协议健壮性 | `ieye_a/` 编解码与重发通道边界加固：空指针/短包拦截、拒绝未知校验模式、系统时钟回拨防无符号下溢 | PR #36（`1b2ad95`）已合入 `origin/main`；`ieyea_protocol_unit` 升至 312/312、`ieyea_retry_unit` 升至 32/32，全量 `ctest` 18/18 通过 | `ieye_a/`、`docs/test-cases.md`、`docs/acceptance.md` | A | ✅ 已落地并验证 |
| CR-021 | 2026-12-30 | 测试与验收 | 对齐 `MockStrikeBackend` 四维威胁公式与 `sim/threat_ranking` 同源，修复隐藏 PPI 定时器启动与内嵌按钮显隐，扩充打击逻辑单测（81 项）并新增控件回归单测（24 项）；完成 AC-05 30 分钟长跑压测（306,001 包零丢包） | 全工程零告警编译通过，`ctest` 扩充至 **18/18 Passed**（7.69 s），AC-05 正式升格“通过” | `ui/strike/`、`docs/`、`README.md` | E | ✅ 已落地并验证 |

---

## 3. 待处理变更请求（Open）

| 编号 | 提出日期 | 类别 | 变更建议 | 原因与影响 | 责任人 | 状态 |
|---|---|---|---|---|---|---|
| CR-008 | 2026-12-23 | 课程指标 | 明确单包端到端延迟验收阈值（AC-04） | 已实测 500 包命令 RTT 均值 0.089 ms（最大 0.926 ms）及显示端 `age_ms` 均值 29.7 ms（最大 59.0 ms），待答辩/教师确认书面阈值后正式标"通过" | 组长 / 教师 | ⏸ 待确认 |

---

## 4. 课程中途新增需求变更登记模板

> 课程中途教师发布新需求时，按以下字段追加一行至第 2/3 节，并在本节补充影响评估：

- **变更编号**：`CR-0XX`
- **来源与日期**：教师/助教通知原文摘要 + 日期
- **受影响模块**：`libs/protocol` / `sim` / `console` / `display` / `ui/strike` / `docs`
- **工作量与裁剪评估**：是否影响 Must 范围，是否需要裁剪 Could/Should 项
- **验证方式**：新增或更新的 `TC-*` 用例编号
