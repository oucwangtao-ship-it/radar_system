# 反无人机雷达仿真—配置—显示系统 用户使用与部署手册（初稿）

> 版本：v0.2（2026-12-27） 负责人：E
> 适用协议：iEye 系列雷达与指挥中心通信协议 V1.00.07
> 说明：本手册面向课程演示、联调部署与日常使用编写，采用要求式环境描述（不含个人本机路径）；凡标有“待模块合入后补全”的界面操作章节，将在 `console/`、`display/` 合入后按真实运行界面复核更新。

---

## 1. 系统概述与部署拓扑

本系统用于模拟 iEye 系列反无人机雷达与指挥中心之间的 UDP 单播通信，规划由共享协议库与三个可执行程序构成：

```text
[console / radar_cfg 配置端]  -- 命令/查询/配置 (UDP) -->  [sim / radar_sim 仿真雷达]
         ^                                                       |
         +---------------- 命令应答 0xF000 / 配置反馈 ------------+
                                                                 |
                                    航迹 0x3001 / 状态 0x3002 (UDP)
                                                                 v
                                                    [display / radar_display 显示与打击端]
```

### 1.1 模块当前可用状态

| 模块 | 目录 | 当前状态 | 说明 |
|---|---|---|---|
| 共享协议内核 | `libs/protocol/` | ✅ 可用 | 静态库 + 43 项契约自测（和校验 / CRC16 / 黄金报文） |
| 雷达仿真器 | `sim/` | 🟡 可运行（第 2 步） | 支持 UDP 收包解码、状态机、`0xF000` 应答、3 秒去重、双写日志；`0x3002`/`0x3001` 待补 |
| Python 协议探针 | `tools/probe.py` | ✅ 可用 | 命令行发包与 `0xF000` 应答解析，用于联调与交叉验证 |
| 独立协议库（成员 A） | `ieye_a/` | 🟡 独立可编译 | 含完整报文定义与超时重发通道 `retry_channel`，待与 `libs/protocol/` 统一接入根 CMake |
| 任务 7 目标打击界面 | `ui/strike/` | ✅ 独立可运行（Mock 模式） | Qt 5 目标打击控制台（威胁分项、自动/手动编组、二次确认、`strike_audit.log` 落盘与 23 项单测），待 C/D 就绪对接真数据 |
| 指挥配置端 | `console/` | ⬜ 待合入 | 完成后支持命令/参数下发、回读与打击分组 |
| 显示与打击端 | `display/` | ⬜ 待合入 | 完成后支持 PPI 扫描、航迹表、威胁排序与打击界面 |

### 1.2 默认网络参数

| 参数 | 默认值 | 说明 |
|---|---|---|
| 仿真器监听地址 | `127.0.0.1` | 联调默认回环地址，可通过 `-a` 覆盖，严禁写死真实设备网卡地址 |
| 仿真器监听端口 | `6280`（`0x1888`） | 可通过 `-p` 覆盖（如端口冲突时改用 `16280`） |
| 指挥中心默认端口 | `6553`（`0x1999`） | 预留给配置端/显示端监听 |
| 传输层协议 | UDP 单播 | 强制 1 字节对齐、小端字节序 |

---

## 2. 环境要求与编译部署

### 2.1 软件环境要求

| 组件 | 最低要求 | 备注 |
|---|---|---|
| 操作系统 | Windows 10 / 11（x64） | 终端建议执行 `chcp 65001` 避免中文乱码 |
| 编译器 | MSVC 2019 或 2022（C++17） | 安装“使用 C++ 的桌面开发”工作负载 |
| 构建工具 | CMake ≥ 3.20 | VS 多配置生成器（`-A x64`）或 Ninja 任选 |
| Qt 框架 | Qt 5（当前根 `CMakeLists.txt` 要求 Qt 5.15+） | 仅构建协议自测时设 `-DRADAR_WITH_APPS=OFF`，不依赖 Qt |
| Python（可选） | Python 3.8+ | 仅运行 `tools/probe.py` 时需要，无第三方包依赖 |

### 2.2 场景 A：仅构建协议内核与自测（无需 Qt）

在仓库根目录 `Project\` 下执行（VS 多配置生成器示例）：

```powershell
cmake -S . -B build -A x64 -DRADAR_WITH_APPS=OFF
cmake --build build --config Debug
.\build\libs\protocol\Debug\test_protocol.exe
ctest --test-dir build -C Debug --output-on-failure
```

- 预期判定：退出码 `0`，输出末尾包含 `通过 43 项，失败 0 项`、`协议内核自测：全部通过`，且 `ctest` 显示 `100% tests passed, 0 tests failed out of 1`。
- 若使用 Ninja 单配置生成器，可执行文件位于 `build\libs\protocol\test_protocol.exe`（无 `Debug\` 目录层）。

### 2.3 场景 B：全量构建协议库与仿真器（需要 Qt 5）

```powershell
cmake -S . -B build -A x64 -DRADAR_WITH_APPS=ON -DCMAKE_PREFIX_PATH="<你的 Qt 套件根目录>"
cmake --build build --config Debug
```

> 提示：`<你的 Qt 套件根目录>` 即对应架构的 Qt 安装前缀（其下包含 `bin/`、`lib/cmake/Qt5/`），可通过 `qmake -query QT_INSTALL_PREFIX` 查询。

### 2.4 场景 C：独立构建并运行 `ieye_a/` 单元测试

在两套协议库统一前，可在 `ieye_a/` 上独立执行构建与测试（无需 Qt）：

```powershell
cmake -S ieye_a -B build-ieye-a -A x64
cmake --build build-ieye-a --config Debug
ctest --test-dir build-ieye-a -C Debug --output-on-failure
```

### 2.5 场景 D：独立构建并运行任务 7 目标打击界面（`ui/strike/`，需要 Qt 5.12+）

```powershell
cmake -S ui/strike -B build/strike -A x64 -DCMAKE_PREFIX_PATH="<你的 Qt 套件根目录>"
cmake --build build/strike --config Debug

# 运行逻辑自测（预期：通过 23 项，失败 0 项）
$env:PATH = "<你的 Qt 套件根目录>\bin;" + $env:PATH
ctest --test-dir build/strike -C Debug --output-on-failure

# 启动目标打击控制台
.\build\strike\Debug\radar_strike_ui.exe
```

---

## 3. 雷达仿真器（`radar_sim`）使用指南

### 3.1 启动仿真器

Windows 下运行 Qt 可执行程序前，需先将对应 Qt 套件的 `bin` 目录加入当前终端 `PATH`：

```powershell
chcp 65001
$env:PATH = "<你的 Qt 套件根目录>\bin;" + $env:PATH
.\build\sim\Debug\radar_sim.exe
```

常用命令行参数：

| 参数 | 默认值 | 说明 |
|---|---|---|
| `-a`, `--addr` | `127.0.0.1` | 绑定监听 IP |
| `-p`, `--port` | `6280`（`0x1888`） | 绑定监听 UDP 端口 |

示例（自定义端口启动）：

```powershell
.\build\sim\Debug\radar_sim.exe -a 127.0.0.1 -p 16280
```

启动成功后，终端与当前目录生成的 `radar_sim.log` 会同步打印启动信息与监听地址。

### 3.2 使用 `tools/probe.py` 下发测试命令

另开一个 PowerShell 窗口，进入 `Project\` 目录，使用探针脚本向仿真器发包：

```powershell
# 1. 待机 -> 搜索（合法，预期返回 result=1）
python tools\probe.py cmd 0x1004 -s 1

# 2. 搜索 -> 跟踪（合法，-t 1 表示跟踪，预期返回 result=1）
python tools\probe.py cmd 0x1005 -t 1 -s 2

# 3. 跟踪 -> 取消跟踪回搜索（合法，-t 0 表示取消跟踪）
python tools\probe.py cmd 0x1005 -t 0 -s 3

# 4. 搜索 -> 待机（合法）
python tools\probe.py cmd 0x1003 -s 4

# 5. 撤收（-t 0）与展开（-t 1）
python tools\probe.py cmd 0x1008 -t 0 -s 5
python tools\probe.py cmd 0x1008 -t 1 -s 6

# 6. 向自定义端口发包
python tools\probe.py cmd 0x1004 -s 50 --port 16280
```

### 3.3 状态机迁移规则速查

| 当前状态 | 下发命令 | 是否允许 | 应答 `0xF000` `result` | 迁移后状态 |
|---|---|---|---|---|
| 待机（已展开） | `0x1004` 搜索 | ✅ 允许 | `1` | 搜索 |
| 待机 | `0x1005 -t 1` 直接跟踪 | ❌ 拒绝 | `-1` | 保持待机 |
| 搜索 | `0x1005 -t 1` 跟踪 | ✅ 允许 | `1` | 跟踪 |
| 跟踪 | `0x1005 -t 0` 取消跟踪 | ✅ 允许 | `1` | 搜索 |
| 任意工作态 | `0x1008 -t 0` 撤收 | ✅ 允许 | `1` | 待机（未展开） |
| 待机（未展开） | `0x1004` 搜索 | ❌ 拒绝 | `-1` | 保持待机（未展开） |
| 待机（未展开） | `0x1008 -t 1` 展开 | ✅ 允许 | `1` | 待机（已展开） |

> 注意：在 3 秒窗口内连续发送相同序号 `seq` 的重发包，仿真器会直接返回缓存的上次结果并在日志标注“重复包，未重复执行”。（已知缺陷 `DEF-002`：当前版本未同时校验 `msg_id`，测试不同命令时请使用递增的 `-s <seq>`，待 B 修复后解除。）

### 3.4 查看运行日志

仿真器运行期间会在当前工作目录生成 `radar_sim.log`，与终端 `stderr` 实时双写且逐行刷盘，记录以下关键事件：
- `[INFO ]`：启动参数、合法命令接收、状态迁移结果、重复包命中；
- `[WARN ]`：非法魔数、截断包、校验失败包及“累计非法 N”计数。

---

## 4. 指挥配置端（`console/`）与显示/打击端（`display/`）操作指引

> ⚠️ **当前状态**：`console/` 与 `display/` 尚未合入仓库，以下为既定交互流程，待对应程序合入后按实际窗口与控件名补齐截图与操作细则。

### 4.1 指挥配置端（计划能力）

1. **连接设置**：填写仿真雷达 IP（默认 `127.0.0.1`）与端口（默认 `6280`），点击“连接/检测”。
2. **任务控制**：点击“展开 / 搜索 / 跟踪 / 待机 / 撤收”，界面实时回显 `0xF000` 应答；若 1 秒未收到应答自动重发，最多 3 次后提示“通信超时/失败”。
3. **参数配置与回读**：
   - 雷达位置（`0x2011`/`0x2012`）：设置经度、纬度、海拔并下发回读；
   - 静默区（`0x2091`/`0x2092`）：设置起止角度（0.00°–360.00°，顺时针扇区）；
   - 雷达 IP 批量模式（`0x2081`/`0x2082`）：配置完成后界面明确提示“需下电重启生效”。

### 4.2 显示与目标打击端（`ui/strike/` 已独立可运行；`display/` 待合入）

> 说明：任务 7 目标打击控制台 `ui/strike/`（`radar_strike_ui.exe`）现已支持在内置 Mock 模拟模式下独立操作与演示（含模拟 PPI 预览桩）；待 C 的 `display/` 合入后将无缝嵌入正式显示端。

1. **态势监控与双向选中**：左上角模拟 PPI 态势圆盘（支持 `6/10/15 km` 量程切换）与左下角威胁排序表双向联动，单击圆盘目标或表格行即可同步高亮并在右侧展开四维威胁分项依据。
2. **打击分组与容量校验**：
   - 点击 **“勾选高威胁”** 或手动勾选目标后点击 **“自动分组”**，系统按威胁降序均衡分配至各打击单元且不超容量上限；
   - 在右侧下拉框选择打击单元点击 **“加入单元”** 可手动调整，超出单元容量上限时界面即时红字拦截并写入 `[WARN]` 审计日志。
3. **防误操作二次确认与审计落盘**：
   - 点击 **“下发模拟打击指令”** 弹出模态确认框（默认焦点锁定在 **“取消”**），明确列出打击单元、目标批号、距离与方位；
   - 点击 **“取消”** 不下发但记录取消审计日志；点击 **“确认下发”** 后重新校验链路与目标存活，返回回执并锁定目标防重复下发，所有流水实时落盘至 `strike_audit.log`。
4. **异常演练注入（顶部工具栏）**：可点击 **“模拟断链”**（锁定下发并暂停扫描）、**“模拟目标丢失”**（航迹消失并移出待下发编组）或 **“重置想定”** 复现异常拦截场景。

---

## 5. 常见问题与排障（FAQ）

| 现象 | 原因 | 解决方法 |
|---|---|---|
| CMake 报错找不到 `Qt5 5.15` | 环境变量未指向 Qt 5.15+，或本机仅安装 Qt 5.12（`DEF-001`） | 传入 `-DCMAKE_PREFIX_PATH="<Qt5.15路径>"`；仅测协议库可改传 `-DRADAR_WITH_APPS=OFF` |
| 运行 `radar_sim.exe` 提示缺少 `Qt5Core*.dll` / `Qt5Network*.dll` | Qt `bin` 目录未在 `PATH` 中 | 执行 `$env:PATH = "<Qt路径>\bin;" + $env:PATH` 后重试 |
| 找不到 `build\libs\protocol\test_protocol.exe` | VS 多配置生成器会在输出路径多建一层 `Debug\` | 改用 `.\build\libs\protocol\Debug\test_protocol.exe` |
| 终端中文输出乱码 | Windows 控制台默认代码页非 UTF-8 | 在当前窗口执行 `chcp 65001` |
| 启动提示端口 `6280` 被占用 | 已有残留仿真器进程或其他程序占用 | 结束残留进程，或启动时加 `-p 16280` 并同步给 `probe.py` 加 `--port 16280` |
| 发送不同命令返回了上一条命令的状态 | 3 秒内复用了相同 `seq`（触发已知缺陷 `DEF-002`） | 发包时为每条不同命令指定不同 `-s <seq>`，等待 `DEF-002` 修复 |
