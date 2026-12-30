# radar_system

软件工程课程实践项目 3：反无人机软件系统原型（Qt 5 + C++17）。

当前进度（基线 `1b2ad95` + 本地 `ui/strike` 补强，PR #1–#36 全量合入）：

- **协议层 `libs/protocol/` + `ieye_a/`**：已完成并统一二进制口径（`0x1005` 75 B / `0x3001` 142 B / `0x3002` 200 B / `0x2081` 164 B），启用 `IEYE_A_CROSS_CHECK` 16 项编译期跨库断言，并消除 MSVC `/W4` `C4127` 告警；PR #36 补齐 `ieye_a` 空指针/短包、未知校验模式拒绝与时钟回拨保护；`test_protocol` **65 项全过**，`ieye_a` **344 项断言（312 + 32）**已纳入根构建与 CI
- **仿真器 `sim/`**：已完成状态机、三元组 3 s 去重、`0x3002`（50/10 Hz）与 `0x3001`（12 批）主动上报、`--dest-port2` 双路分发（同时发显示端与打击端）、静默区/位置/IP 配置、威胁排序 V0.1 与真态势打击入口 `radar_strike_live`
- **显示端 `display/`**：已完成 PPI 圆盘（31 fps / 单帧 6.36 ms）、目标列表、8 段状态条、断链告警与 2 组单测
- **配置端 `console/`**：已完成深色 Qt 窗口（`--gui --remote`）+ CLI、参数校验/回读/比对、断链告警、JSON 配置导入导出、真 UDP `live_link`（1 s × 3 重发、`0x1005` 75 B 与 `0x2081`）、9 组测试与 17 步 `demo.cmake`
- **打击界面 `ui/strike/`**：已完成任务 7 目标打击控制台（`IStrikeBackend` / `StrikeWidget` / 共享深色样式 `strike_style.h` / 二次确认 / `strike_audit.log` / 81 项逻辑单测 + 24 项控件回归单测），PR #30 及后续补强修复确认框 `?` 图标、深色 QSS、高频刷新滚动闪烁、窄窗截断与隐藏 PPI 定时器空转，支持独立运行、真态势 `radar_strike_live` 与综合工作台复用
- **一体化综合工作台 `workbench/`**：已完成单窗口 `radar_workbench.exe`，进程内封装仿真内核与回环分发，融合显示态势、任务配置与打击指挥，统一由左侧正式 PPI 联动打击页并向操作员隐藏端口/报文/重发细节
- **全量回归**：全工程零告警编译通过，`ctest` **18/18 全部通过**，双作业 GitHub Actions CI 已就绪

## 环境要求

| 组件 | 要求 |
|---|---|
| CMake | ≥ 3.20 |
| Qt | Qt 5.15+（含 Core / Network / Widgets；仅跑协议门禁时设 `-DRADAR_WITH_APPS=OFF`，不依赖 Qt） |
| 编译器 | MSVC 2019 或 2022，装"使用 C++ 的桌面开发" |
| 生成器 | VS 生成器（`-A x64`）或 Ninja，任选 |

> 各人 Qt 安装路径不同，文档不写死路径；CMake 能找到即可。
> 生成器二选一：装了 Ninja 可加 `-G Ninja -DCMAKE_BUILD_TYPE=Debug`；没装就用下面的 VS 生成器命令。

## 快速开始

### 只跑协议门禁（不需要 Qt）

```powershell
# 在仓库根 Project\ 下执行；VS 多配置生成器，普通 PowerShell 即可
cmake -S . -B build -A x64 -DRADAR_WITH_APPS=OFF
cmake --build build --config Debug
.\build\libs\protocol\Debug\test_protocol.exe
ctest --test-dir build -C Debug --output-on-failure
```

期望输出结尾：

```
通过 65 项，失败 0 项
协议内核自测：全部通过
```

（`ctest` 3/3 通过：`protocol`、`ieyea_protocol_unit`、`ieyea_retry_unit`。）

> 注意 `Debug\` 这一层：VS 多配置生成器的产物在 `build\libs\protocol\Debug\` 下；
> 用 Ninja 这类单配置生成器则在 `build\libs\protocol\` 下。

### 全量构建四端应用与 18 组测试（需要 Qt 5.15+）

```powershell
cmake -S . -B build -A x64 -DRADAR_WITH_APPS=ON -DCMAKE_PREFIX_PATH="<你的 Qt 5.15 安装路径>"
cmake --build build --config Debug --parallel

$env:PATH = "<你的 Qt 5.15 安装路径>\bin;" + $env:PATH
ctest --test-dir build -C Debug --output-on-failure
```

`CMAKE_PREFIX_PATH` 指向 Qt 套件根目录（即 `qmake -query QT_INSTALL_PREFIX` 的输出）。期望 `ctest` 输出 `100% tests passed, 0 tests failed out of 18`。

### 启动运行与联调

> 下述两种方式均使用本地回环端口 `6280 / 6281 / 6282`，请二选一启动，勿同时打开。

#### 方式一：启动单窗口一体化综合工作台（推荐）

```powershell
$env:PATH = "<你的 Qt 5.15 安装路径>\bin;" + $env:PATH
.\build\workbench\Debug\radar_workbench.exe
```

#### 方式二：四端独立进程一键启动（`run_demo.bat`）或手动分端启动

```powershell
# 一键拉起 radar_sim + radar_display + radar_strike_live + radar_cfg
$env:QT_BIN = "<你的 Qt 5.15 安装路径>\bin"
.\run_demo.bat
```

如需手动分端调试：

```powershell
$env:PATH = "<你的 Qt 5.15 安装路径>\bin;" + $env:PATH

# 1. 启动仿真雷达（监听 127.0.0.1:6280，一份态势双路发往 6281 显示端与 6282 打击端）
.\build\sim\Debug\radar_sim.exe -n 12 -r 50 -o 0x1889 --dest-port2 6282

# 2. 启动指挥配置端（直连本地仿真器）或用探针切搜索态
.\build\console\Debug\radar_cfg.exe --gui --remote 127.0.0.1:6280
# 或：python tools\probe.py cmd 0x1004

# 3. 分别启动指挥中心 PPI 显示端（6281）与真态势打击控制台（6282）
.\build\display\Debug\radar_display.exe
.\build\sim\Debug\radar_strike_live.exe -p 6282
```

## 目录

```
libs/protocol/      三端共用的协议库（帧头 / 校验 / 编解码 / 载荷结构，65 项自测 + 跨库断言）
ieye_a/             成员 A 协议库与超时重发通道（已接入根构建与 CI，344 项断言：312 协议 + 32 重发）
sim/                雷达仿真器 + 威胁排序 V0.1 + 真态势打击联调入口（B 负责）
display/            指挥中心 PPI 显示端（C 负责，含 HANDOFF.md / PERF.md 与 2 组单测）
console/            指挥配置端 Qt/CLI + 真 UDP live_link（D 负责，含 HANDOFF.md / TEST_REPORT.md / 9 组测试）
ui/strike/          任务 7 目标打击控制台（E 负责，含 IStrikeBackend / StrikeWidget / strike_style.h / 81 项逻辑单测 + 24 项控件回归单测）
workbench/          一体化综合工作台 radar_workbench（单窗口融合显示/配置/打击，左侧正式 PPI 联动）
run_demo.bat        四端独立进程一键启动脚本（纯 ASCII，自动探测 QT_BIN / QT_ROOT_DIR / PATH）
tools/
  probe.py          Python 独立协议探针（与 C++ 交叉验证）
docs/
  requirements.md   项目需求分析说明书（v1.0）
  architecture.md   总体设计说明书（v1.0，含任务 5 威胁排序 / 任务 6 打击分组算法说明）
  data-dictionary.md 协议解读与全局数据字典（v1.0）
  project-log.md    项目开发日志与敏捷迭代记录（v1.0）
  team-division.md  项目任务与分工表（v2.1，含出勤与 ≥2/3 贡献度表决区）
  step-by-step.md   从零实现的分步教程
  user-manual.md    用户使用与部署手册（v1.2）
  test-cases.md     测试用例与执行记录（v1.2，91 条）
  demo-script.md    演示脚本（v2.2，工作台 + 四端联调答辩版）
  report.md         项目报告与项目经验总结（v1.2）
  acceptance.md     验收记录（v1.2）
  strike-ui-spec.md 目标打击界面与交互规范（v1.0）
  change-log.md     需求与协议变更记录（v1.2，CR-001~019）
```

## 仿真器当前能力

| 能力 | 状态 |
|---|---|
| 绑定 UDP 端口（默认 `127.0.0.1:0x1888`，支持 `-a/-p/-d/-o/--dest-port2/-r/-n` 配置） | ✅ |
| 收包并解码，非法包拦截并计数，日志双写（stderr + `radar_sim.log`） | ✅ |
| 状态机：待机 / 搜索 / 跟踪（`0x1005` 75 B 参数生效）+ 展开撤收 | ✅ |
| 命令应答 `0xF000` 与 `(device_id, msg_id, seq)` 三元组 3 秒去重 | ✅ |
| 配置与查询：`0x2091`/`0x2092` 静默区过滤、`0x2011`/`0x2012` 雷达位置、`0x2081` IP 批量配置、`0xF001` 回读 | ✅ |
| 状态报文 `0x3002` 默认 50 Hz / 可配 10 Hz（200 B） | ✅ |
| 航迹报文 `0x3001` 10 Hz × 12 批（142 B，单包单目标） | ✅ |
| 威胁排序 V0.1 与 `radar_strike_live` 真态势打击联调 | ✅ |

## 三条硬规矩

1. 只有协议层能碰字节，app 里不许出现报文级 `memcpy`。
2. 协议改动先改测试，再改实现，最后才通知其他人。
3. 端口和 IP 一律从配置读，默认 `127.0.0.1`，不许写死真实设备地址。

## 致谢 / 依据

协议依据：`iEye系列雷达与指挥中心的通信协议 V1.00.07`。
