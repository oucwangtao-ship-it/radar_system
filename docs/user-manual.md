# 反无人机雷达仿真—配置—显示系统 用户使用与部署手册

> 版本：v1.0（2026-12-29，基于 `origin/main` `05d0331`） 负责人：E
> 适用协议：iEye 系列雷达与指挥中心通信协议 V1.00.07（统一口径：`0x1005` 75 B / `0x3001` 142 B / `0x3002` 200 B / `0x2081` 164 B）
> 说明：本手册采用要求式环境描述，不包含个人绝对路径，适用于课程演示、四端联调与回归验证。

---

## 1. 系统概述与部署拓扑

本系统实现 iEye 系列反无人机雷达与指挥中心之间的 UDP 单播通信，由统一共享协议库与四个可执行程序构成：

```text
[console / radar_cfg 配置端]  -- 命令/查询/配置 (UDP 0x1888) -->  [sim / radar_sim 仿真雷达]
         ^                                                               |
         +---------------- 0xF000 应答 / 0x2012,0x2092 反馈 -------------+
                                                                         |
                                        0x3001 航迹(142B) / 0x3002 状态(200B)
                                                     (UDP 0x1889)
                                                                         v
                                 [display / radar_display 显示端] 或 [sim / radar_strike_live 打击控制台]
```

> 端口提示：`radar_display` 与 `radar_strike_live` 均默认监听单播主动上报端口 `0x1889`（6281），单机回环演示时请错开依次启动，或用 `radar_sim -o <端口>` 分别指向目标端口。

### 1.1 模块交付清单

| 模块 | 目录 / 可执行文件 | 状态 | 说明 |
|---|---|---|---|
| 共享协议内核 | `libs/protocol/`（`test_protocol.exe`） | ✅ 完成 | 统一协议单一真源，65 项自测 + 16 项 `IEYE_A_CROSS_CHECK` 编译期跨库断言 |
| 独立协议与重发库 | `ieye_a/`（`ieyea_test_*`） | ✅ 已接入根构建与 CI | 完整协议体与指挥端 1 s × 3 次重发状态机，`307 + 29` 断言随 `ctest` 运行 |
| 雷达仿真器 | `sim/`（`radar_sim.exe`） | ✅ 完成 | 状态机、三元组 3 s 去重、50/10 Hz `0x3002`、12 批 `0x3001`、静默区/位置/IP 配置、双写日志 |
| 指挥中心显示端 | `display/`（`radar_display.exe`） | ✅ 完成 | 31 fps PPI 扫描圆盘、目标列表（含威胁评分）、8 段状态条、断链与丢包监测、`--stats` 性能统计 |
| 雷达配置端 | `console/`（`radar_cfg.exe`） | ✅ 完成 | Qt 窗口 + CLI 双入口、参数校验/比对、离线仿真与真 UDP `live_link`（含 `0x2081` 批量 IP）、17 步演示脚本 |
| 目标打击控制台 | `ui/strike/`（`radar_strike_ui.exe`）& `sim/`（`radar_strike_live.exe`） | ✅ 完成 | 任务 7 打击界面（四维威胁分项、容量自动分组、防误操作二次确认、`strike_audit.log` 落盘）；支持 Mock 演示与真 UDP 态势联调 |
| Python 协议探针 | `tools/probe.py` | ✅ 完成 | 独立于 C++/Qt 的发包与 `listen` 主动上报统计脚本 |

### 1.2 默认网络参数

| 参数 | 默认值 | 说明 |
|---|---|---|
| 仿真器命令监听地址 / 端口 | `127.0.0.1:6280`（`0x1888`） | 可通过 `-a` / `-p` 覆盖 |
| 仿真器主动上报目的地址 / 端口 | `127.0.0.1:6281`（`0x1889`） | 可通过 `-d` / `-o` 覆盖 |
| 状态报文 `0x3002` 周期 | `50 Hz` | 可通过 `-r 50` 或 `-r 10` 配置 |
| 目标批数 | `12 批`（`1001..1012`） | 可通过 `-n <1..64>` 配置 |
| 传输与字节序 | UDP 单播 / 1 字节对齐 / 小端序 | 严禁写死真实设备网卡地址 |

---

## 2. 环境要求与编译部署

### 2.1 软件环境要求

| 组件 | 最低要求 | 备注 |
|---|---|---|
| 操作系统 | Windows 10 / 11（x64） | 终端建议执行 `chcp 65001` 避免中文乱码 |
| 编译器 | MSVC 2019 或 2022（C++17） | 安装“使用 C++ 的桌面开发”工作负载 |
| 构建工具 | CMake ≥ 3.20 | VS 多配置生成器（`-A x64`）或 Ninja 任选 |
| Qt 框架 | Qt 5.15+（MSVC 64-bit，含 Core / Network / Widgets） | 仅构建协议门禁时设 `-DRADAR_WITH_APPS=OFF`，不依赖 Qt |
| Python（可选） | Python 3.8+ | 运行 `tools/probe.py` 时需要，无第三方包依赖 |

### 2.2 场景 A：仅构建协议门禁（无需 Qt）

```powershell
cmake -S . -B build -A x64 -DRADAR_WITH_APPS=OFF
cmake --build build --config Debug
.\build\libs\protocol\Debug\test_protocol.exe
ctest --test-dir build -C Debug --output-on-failure
```

- 预期判定：`test_protocol.exe` 输出 `通过 65 项，失败 0 项` / `协议内核自测：全部通过`；`ctest` 3/3 通过（`protocol` + `ieyea_protocol_unit` + `ieyea_retry_unit`）。

### 2.3 场景 B：全量构建四端应用并跑全量 17 组测试（需要 Qt 5.15+）

```powershell
cmake -S . -B build -A x64 -DRADAR_WITH_APPS=ON -DCMAKE_PREFIX_PATH="<你的 Qt 5.15 套件根目录>"
cmake --build build --config Debug --parallel

$env:PATH = "<你的 Qt 5.15 套件根目录>\bin;" + $env:PATH
ctest --test-dir build -C Debug --output-on-failure
```

- 预期判定：`100% tests passed, 0 tests failed out of 17`。
- `<你的 Qt 5.15 套件根目录>` 可通过 `qmake -query QT_INSTALL_PREFIX` 查询。
- 若使用 Ninja 单配置生成器，可执行文件路径去掉 `Debug\` 一层。

---

## 3. 各模块运行与操作指南

运行任何 Qt 可执行程序前，先在 PowerShell 中执行：

```powershell
chcp 65001
$env:PATH = "<你的 Qt 5.15 套件根目录>\bin;" + $env:PATH
```

### 3.1 雷达仿真器（`radar_sim.exe`）

```powershell
# 默认启动（监听 127.0.0.1:6280，上报至 127.0.0.1:6281，50 Hz，12 目标）
.\build\sim\Debug\radar_sim.exe

# 自定义端口与 10 Hz 状态频率
.\build\sim\Debug\radar_sim.exe -a 127.0.0.1 -p 16280 -d 127.0.0.1 -o 16281 -r 10 -n 12
```

运行日志实时双写至终端与当前目录 `radar_sim.log`（含启动参数、命令迁移、去重、非法包计数、配置回执与每 10 秒上报统计）。

### 3.2 Python 协议探针（`tools/probe.py`）

```powershell
python tools\probe.py cmd 0x1004 -s 1                          # 待机 -> 搜索
python tools\probe.py cmd 0x1005 -t 1 -b 1001 -s 2             # 跟踪批号 1001（75 B）
python tools\probe.py cmd 0x1005 -t 0 -s 3                     # 取消跟踪回搜索
python tools\probe.py cmd 0x2091 --start 3000 --end 6000 -s 4  # 配静默区 30°-60°
python tools\probe.py cmd 0xF001 --query 0x2092 -s 5           # 查询静默区回读
python tools\probe.py cmd 0x2011 --lon 120.49 --lat 36.16 --alt 88.5 -s 6
python tools\probe.py cmd 0x2081 --ip 192.0.2.10 --ip-port 6280 -s 7  # 批量 IP（164 B）
python tools\probe.py listen --port 0x1889 --seconds 10        # 抓取 10 s 主动上报统计
```

### 3.3 指挥配置端（`radar_cfg.exe`）

- **启动 Qt 界面**：直接运行 `.\build\console\Debug\radar_cfg.exe`（无参数），可在窗口内进行连接设置、待机/搜索/跟踪/展开/撤收控制、位置/网络/静默区参数校验与真 UDP 下发、三列比对及日志筛选；频点页按协议口径展示只读说明，IP 配置成功后明确提示“需下电重启生效”。
- **运行 17 步自动化离线演示**：
  ```powershell
  cmake "-DAPP=build/console/Debug/radar_cfg.exe" -P console/demo.cmake
  ```
  预期输出末尾：`Offline demo passed: 17 checks`。

### 3.4 指挥中心显示端（`radar_display.exe`）

1. 先启动 `radar_sim.exe` 并切入搜索态（`0x1004`）；
2. 启动 `.\build\display\Debug\radar_display.exe`（如需采集帧率与延迟指标可加 `--stats`）；
3. 观察 PPI 圆盘 12 批实时扫描、右侧目标威胁排序列表与底部 8 段状态条；
4. 停止仿真器超过 3 秒可验证断链红条告警与目标 3 s 置灰 / 10 s 自动移除机制，重启仿真器后自动恢复。

### 3.5 任务 7 目标打击控制台（`radar_strike_live.exe` / `radar_strike_ui.exe`）

- **真态势联调模式**：确保 `radar_sim.exe` 处于搜索态（且未同时运行占用 `0x1889` 的 `radar_display.exe`），运行 `.\build\sim\Debug\radar_strike_live.exe`；
- **独立 Mock 演示模式**：直接运行 `.\build\ui\strike\Debug\radar_strike_ui.exe`（内置模拟态势与断链/目标丢失演练按钮）；
- **操作闭环**：选中目标查看四维威胁分项 → 勾选高威胁并点击“自动分组” → 点击“下发模拟打击指令” → 在二次确认弹窗（默认焦点在“取消”）核对单元与目标后确认 → 底部审计栏与 `strike_audit.log` 实时落盘。

---

## 4. 常见问题与排障（FAQ）

| 现象 | 原因 | 解决方法 |
|---|---|---|
| CMake 报错找不到 `Qt5 5.15` | 未指定 `CMAKE_PREFIX_PATH` 或本机 Qt 版本低于 5.15 | 传入 `-DCMAKE_PREFIX_PATH="<Qt5.15根目录>"`；仅跑协议测试改传 `-DRADAR_WITH_APPS=OFF` |
| 启动 exe 提示缺少 `Qt5Core*.dll` / `Qt5Widgets*.dll` | Qt `bin` 目录未加入当前终端 `PATH` | 执行 `$env:PATH = "<Qt5.15根目录>\bin;" + $env:PATH` 后重试 |
| `radar_display` 与 `radar_strike_live` 同时启动时后者收不到航迹 | 两者默认均绑定单播端口 `0x1889`（6281） | 单机演示时错开依次运行，或指定独立上报端口 |
| 端口 `6280` 绑定失败 | 已有残留仿真器进程或其他程序占用 | 关闭残留进程，或改用 `-p 16280` 启动 |
| 终端中文乱码 | Windows 控制台默认非 UTF-8 | 执行 `chcp 65001` |
