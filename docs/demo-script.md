# 演示脚本（v2.1：一体化工作台 + 四端真 UDP 联调答辩版）

> 版本：v2.1（2026-12-30，基于 `origin/main` `c10cd36`，PR #9–#28 全量合入） 负责人：E
> 适用场景：预答辩（12/31）与结课正式答辩（约 8 分钟实机演示 + 2 分钟问答）。
> 方案说明：
> - **主方案（方案 A — 推荐）**：全量 17 组 `ctest` + 协议 65 项自测 → **单窗口一体化综合工作台（`radar_workbench.exe`）**完整走通实时 PPI 态势、任务/跟踪/网络配置与威胁排序/分组/防误操作打击闭环 → 如需展示独立分端与真 UDP 底层日志，辅以 `run_demo.bat`（四端双路同源）或直接切日志与实测指标收尾；
> - **备选方案（方案 A2 — 四端独立同屏）**：设置 `QT_BIN` 后直接运行 `.\run_demo.bat`，一次拉起 `radar_sim`（双路 6281/6282）+ `radar_display`（6281）+ `radar_strike_live`（6282）+ `radar_cfg`（`--gui --remote`）；
> - **兜底方案（方案 B）**：若现场演示机环境异常，切协议 65 项自测 + `console/demo.cmake` 17 步命令行演示 + 提前录制的三段高清实机录屏。

---

## 1. 场景说明与目标

- **演示对象**：课程教师、助教与全组同学。
- **总时长**：10 分钟（实机演示 8 分钟 + 问答 2 分钟）。
- **核心证明五件事**：
  1. **协议单一真源与工程质量**：65 项协议契约自测 + 16 项跨库 `static_assert` + 全工程 **17/17 `ctest` 一次全过**；
  2. **仿真与配置真 UDP 闭环**：`radar_cfg`（与 `probe.py`）下发合法/非法状态迁移、静默区（`0x2091`）、位置（`0x2011`）、IP 批量配置（`0x2081`）与 3 秒三元组去重，状态回显即时同步；
  3. **高频实时显示（31 fps / 6.36 ms）**：`radar_display` 实时接收 50 Hz `0x3002` + 12 批 10 Hz `0x3001`（170 pkt/s），展示 PPI 扫描、目标老化、断链告警与威胁排序；
  4. **反无人机高级任务真态势闭环**：`radar_strike_live` 直连 `radar_sim` 真 UDP 航迹，走通“威胁四维分项 → 容量贪心自动分组 → 超容拦截 → 二次确认（默认取消）→ 模拟下发回执 → `strike_audit.log` 落盘”；
  5. **硬指标与日志可追溯**：现场展示 10,201 包零丢包、50.02/10.10 Hz、0.089 ms 指令 RTT 与三端实时落盘日志。

---

## 2. 演示前 10 分钟检查清单

1. 在仓库根 `Project\` 确认 `git status` 干净，记录当前提交号：`git rev-parse --short HEAD`。
2. 打开 PowerShell 窗口执行 `chcp 65001`，并将 Qt 5.15 `bin` 目录加入 `PATH`：
   ```powershell
   $env:PATH = "<Qt5.15套件根目录>\bin;" + $env:PATH
   ```
3. 确认 6 个核心可执行文件及一键脚本均已就绪：
   - `.\build\libs\protocol\Debug\test_protocol.exe`
   - `.\build\workbench\Debug\radar_workbench.exe`（单窗口一体化综合工作台，主演示首选）
   - `.\build\sim\Debug\radar_sim.exe`
   - `.\build\display\Debug\radar_display.exe`
   - `.\build\console\Debug\radar_cfg.exe`
   - `.\build\sim\Debug\radar_strike_live.exe`（及离线兜底 `.\build\ui\strike\Debug\radar_strike_ui.exe`）
   - `.\run_demo.bat`（四端独立同屏一键脚本）
4. 确认 UDP 端口 `6280`（`0x1888`）、`6281`（`0x1889`）、`6282` 未被占用；注意 `radar_workbench.exe` 与 `run_demo.bat` 勿同时开启。
5. 提前把 3 段兜底录屏文件打开最小化（演示机本地留存，不提交仓库）。

---

## 3. 主流程（方案 A：一体化工作台 + 指标收尾，约 8 分钟）

| 时间点 | 环节 | 操作 / 可复制命令 | 预期画面 / 输出 | 口播要点 |
|---|---|---|---|---|
| 0:00–0:45 | 架构与工程健康度 | `ctest --test-dir build -C Debug --output-on-failure`<br>`.\build\libs\protocol\Debug\test_protocol.exe` | `100% tests passed, 0 tests failed out of 17`（约 6.5 s）；协议自测结尾 `通过 65 项，失败 0 项` | "全系统围绕一份协议单一真源展开，零编译告警、所有应用零报文级 memcpy，`ieye_a` 与 `libs/protocol` 由编译期 16 条静态断言锁死，17 组自动化测试全部通过。" |
| 0:45–2:30 | 一体化综合工作台实时态势（PPI + 状态） | `.\build\workbench\Debug\radar_workbench.exe`<br>1) 观察启动即自动进入搜索态，左侧 PPI 圆盘 12 批目标 31 fps 实时扫描；<br>2) 在左侧 PPI 或目标表点击高威胁目标，演示右侧详情即时联动（无重复小 PPI）；<br>3) 切换量程环与任务状态（待机 / 搜索 / 跟踪） | 单窗口深色指挥界面、无外部黑窗，不出现端口/报文 ID/重发字样；左侧大 PPI 与右侧目标/打击面板同步联动 | "答辩面向用户呈现一体化综合工作台，底层仍走完整的真实 UDP 回环与 `libs/protocol` 编解码，前端将显示、配置、打击融为一屏并隐藏通信调试细节。" |
| 2:30–4:10 | 任务配置与独立配置端能力 | 在工作台右侧切换“任务与参数”页：<br>1) 下发跟踪参数（`0x1005` 75 B 生效）与雷达网络参数（`0x2081`，明示“需下电重启生效”）；<br>2) 如需展示静默区/位置三列比对、频点只读提示与 JSON 导入导出，可关闭工作台后运行 `run_demo.bat` 或 `radar_cfg.exe` 展示深色配置窗口 | 任务切换即时反馈、参数校验严密、IP 提示清晰；独立 `radar_cfg` 支持离线仿真、参数回读、断链告警与 JSON 配置包导入导出 | "配置链路支持真 UDP 1 秒 × 3 次同 `seq` 重发，仿真端按三元组 3 秒去重，既防丢包又防重复触发高危动作。" |
| 4:10–6:30 | 任务 5/6/7 反无人机打击闭环 | 在工作台右侧切换“打击指挥”页：<br>1) 点击左侧大 PPI 中的最高威胁目标，展示四维可解释进度条（距离/速度/航向/高度 35/25/25/15）；<br>2) 点击“勾选高威胁”→“自动分组”，演示容量均衡与超容拦截；<br>3) 点“下发模拟打击指令”→ 展示二次确认弹窗默认焦点锁定“取消”，先点取消再确认下发，展示底部审计流水与 `strike_audit.log` | 左侧正式 PPI 与打击页无缝联动；取消、超容拦截、确认下发全流水即时落盘，状态栏仅展示业务态（无报文/频率泄漏） | "高级任务走通了威胁排序、容量贪心分组到防误操作打击界面的完整闭环；所有高危动作二次确认默认锁定取消，且断链或目标失活时自动锁死下发。" |
| 6:30–8:00 | 量化指标、日志与过程收尾 | 展示 `radar_sim.log` / `strike_audit.log` 与 `docs/acceptance.md` 指标表（必要时跑 10 s `probe.py` 或 `console/demo.cmake` 复核） | 10,201 包零丢包、50.02/10.10 Hz、0.089 ms RTT、31 fps（6.36 ms）、17/17 `ctest` 全过，未满 30 分钟长跑如实标注 | "最后汇总我们的实测指标与诚实验收口径：60 秒 10,201 包零丢包，双档频率精准，全套文档与 17 组测试均可一键复现。感谢老师，请提问。" |

> **四端独立同屏演示（方案 A2）**：关闭 `radar_workbench.exe` 后，在 PowerShell 执行 `$env:QT_BIN = "<Qt5.15根目录>\bin"; .\run_demo.bat`，脚本将自动启动 `radar_sim`（双路发往 `6281`/`6282`）、切搜索态并同屏拉起 `radar_display`（6281）、`radar_strike_live`（6282）与 `radar_cfg`（`--gui --remote 127.0.0.1:6280`），适合老师追问进程解耦、独立显示/配置端或实时抓包时切换展示。

---

## 4. 兜底方案

| 风险场景 | 现场处理方式 |
|---|---|
| 端口 `6280`/`6281`/`6282` 被占用 | 确认没有同时运行 `radar_workbench.exe` 与 `run_demo.bat`；如被其他程序占用，独立模式改用 `-p 16280 -o 16281 --dest-port2 16282` |
| 某 GUI 程序现场受显卡/缩放影响异常 | 立即切提前录制的高清兜底视频，并辅以 `test_protocol.exe` + `ctest` + `cmake -DAPP=build/console/Debug/radar_cfg.exe -P console/demo.cmake`（17 项检查）现场命令行实跑证明代码真实可用 |
| `run_demo.bat` 提示找不到 Qt DLL | 先执行 `$env:QT_BIN = "<Qt5.15根目录>\bin"` 再运行脚本 |
| 终端中文乱码 | 执行 `chcp 65001`；必要时直接打开 UTF-8 日志文件展示 |

### 兜底录屏清单（本地留存，不提交仓库）

1. `01-build-ctest-protocol.mp4`（60 s）：17 组 `ctest` 全过 + 65 项协议自测与黄金报文特写。
2. `02-workbench-live-flow.mp4`（90–120 s）：`radar_workbench.exe` 单窗口全流程（31 fps PPI、左侧点击联动、任务/跟踪/网络配置、威胁排序、自动分组、二次确认与审计落盘）。
3. `03-four-ends-run-demo.mp4`（60–90 s）：`run_demo.bat` 一键拉起四端双路同源联调（`radar_sim` + `radar_cfg` + `radar_display` + `radar_strike_live` 与断链告警）。

---

## 5. 彩排记录

| 日期 | 方案 | 结果 | 总用时 | 暴露问题 | 处理措施 |
|---|---|---|---|---|---|
| 2026-12-03 | S1 v0 | 阶段升级 | — | 仅协议内核就绪 | 升级至 v1 |
| 2026-12-23 | v1 | 阶段升级 | — | 实测暴露 `DEF-002`（已于 PR #11 修复） | 补全四端后升级至 v2.0 |
| 2026-12-29 | v2.0 | 阶段升级 | — | 发现 `run_demo.bat` 路径硬编码（`DEF-007`）与单播口争用 | PR #24–#28 推出 `radar_workbench` 与双路 `run_demo.bat`，升级至 v2.1 |
| 2026-12-30 | v2.1 预检 | 启动冒烟通过，待完整录屏 | — | 需在终端预先将 Qt 5.15 `bin` 加入 `PATH` 或设 `QT_BIN`；`radar_workbench.exe` 启动与关闭正常（零崩溃） | 已在准备清单与兜底表注明；待完成 3 段完整彩排录屏 |
