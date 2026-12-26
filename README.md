# radar_system

软件工程课程实践项目 3：反无人机软件系统原型（Qt + C++17）。

当前进度：

- **协议内核**：已完成，43 项自测通过
- **仿真器 `sim/`**：第 2 步完成——UDP 收包解码、非法包拦截计数、状态机（待机/搜索/跟踪 + 展开撤收）、`0xF000` 应答与超时重发去重

## 环境要求

| 组件 | 要求 |
|---|---|
| CMake | ≥ 3.20 |
| Qt | Qt 5（当前 `CMakeLists.txt` 要求 `Qt5 5.15+`；仅跑协议内核测试时可设 `-DRADAR_WITH_APPS=OFF`，不依赖 Qt） |
| 编译器 | MSVC 2019 或 2022，装"使用 C++ 的桌面开发" |
| 生成器 | VS 生成器（`-A x64`）或 Ninja，任选 |

> 各人 Qt 安装路径不同，文档不写死路径；CMake 能找到即可。
> 生成器二选一：装了 Ninja 可加 `-G Ninja -DCMAKE_BUILD_TYPE=Debug`；没装就用下面的 VS 生成器命令。

## 快速开始

### 只跑协议库测试（不需要 Qt）

```powershell
# 在仓库根 Project\ 下执行；VS 多配置生成器，普通 PowerShell 即可
cmake -S . -B build -A x64 -DRADAR_WITH_APPS=OFF
cmake --build build --config Debug
.\build\libs\protocol\Debug\test_protocol.exe
```

期望输出结尾：

```
通过 43 项，失败 0 项
协议内核自测：全部通过
```

> 注意 `Debug\` 这一层：VS 多配置生成器的产物在 `build\libs\protocol\Debug\` 下；
> 用 Ninja 这类单配置生成器则在 `build\libs\protocol\` 下。

### 连仿真器一起构建（需要 Qt5）

```powershell
cmake -S . -B build -A x64 -DCMAKE_PREFIX_PATH="<你的 Qt 安装路径>"
cmake --build build --config Debug
```

`CMAKE_PREFIX_PATH` 指向 Qt 套件根目录（即 `qmake -query QT_INSTALL_PREFIX` 的输出）。

运行时需要 Qt 的 `bin` 目录在 `PATH` 里，否则报找不到 `Qt5Core*.dll`：

```powershell
$env:PATH = "<你的 Qt 安装路径>\bin;" + $env:PATH
.\build\sim\Debug\radar_sim.exe
```

（若使用 Ninja 单配置生成器，可执行文件路径为 `build\sim\radar_sim.exe`。）

另开终端可用 Python 协议探针向仿真器发包验证：

```powershell
python tools\probe.py cmd 0x1004
```

## 目录

```
libs/protocol/      三端共用的协议库（帧头 / 校验 / 编解码 / 载荷结构）
  include/protocol/
  src/
  tests/            黄金报文与往返测试
ieye_a/             成员 A 提交的独立协议库与重发通道（待与 libs/protocol 统一接入构建）
sim/                雷达仿真器（B 负责）
  main.cpp          UDP 收包 + 解码 + 应答 + 日志
  radar_sim.h/.cpp  雷达状态机与 3 秒 seq 去重
  log.h             stderr + 文件双写日志，逐行 flush
tools/
  probe.py          Python 独立协议探针（与 C++ 交叉验证）
ui/
  strike/           任务 7 目标打击界面（Qt5，E 负责，含独立演示用模拟桩与逻辑自测）
docs/
  step-by-step.md   从零实现的分步教程
  user-manual.md    用户使用与部署手册
  test-cases.md     测试用例与执行记录（69 条）
  demo-script.md    演示脚本
  report.md         项目报告
  acceptance.md     验收记录
  strike-ui-spec.md 目标打击界面与交互规范
  change-log.md     需求与协议变更记录
```

## 仿真器当前能力

| 能力 | 状态 |
|---|---|
| 绑定 UDP 端口（默认 127.0.0.1:0x1888） | ✅ |
| 收包并解码，打印报文名 / 序号 / 载荷长度 | ✅ |
| 非法包拦截并计数 | ✅ |
| 日志双写（stderr + `radar_sim.log`） | ✅ |
| 状态机：待机 / 搜索 / 跟踪 + 展开撤收 | ✅ 第 2 步 |
| 命令应答 `0xF000`（成功 / 失败 / 非法迁移） | ✅ 第 2 步 |
| 超时重发去重（同 seq 3 秒内不重复执行） | ✅ 第 2 步 |
| 状态报文 `0x3002` 50Hz | ⬜ 第 3 步 |
| 航迹报文 `0x3001` | ⬜ 第 4 步 |

## 三条硬规矩

1. 只有 `libs/protocol` 能碰字节，app 里不许出现报文级 `memcpy`。
2. 协议改动先改测试，再改实现，最后才通知其他人。
3. 端口和 IP 一律从配置读，默认 `127.0.0.1`，不许写死真实设备地址。

## 致谢 / 依据

协议依据：`iEye系列雷达与指挥中心的通信协议 V1.00.07`。
