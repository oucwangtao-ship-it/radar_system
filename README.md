# radar_system

软件工程课程实践项目 3：反无人机软件系统原型（Qt + C++17）。

当前进度：

- **协议内核**：已完成，43 项自测通过
- **仿真器 `sim/`**：第 1 步完成——能启动、能收包、能解码、非法包会被拦住并计数

## 快速开始

### 只跑协议库测试（不需要 Qt）

```powershell
# 在 Developer PowerShell for VS 里执行
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DRADAR_WITH_APPS=OFF
cmake --build build
build\libs\protocol\test_protocol.exe
```

期望输出结尾：

```
通过 43 项，失败 0 项
协议内核自测：全部通过
```

### 连仿真器一起构建（需要 Qt5）

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug `
      -DCMAKE_PREFIX_PATH="你的 Qt 安装路径"
cmake --build build
```

`CMAKE_PREFIX_PATH` 指向 Qt 的根目录（即 `qmake -query QT_INSTALL_PREFIX` 的输出）。
本机（Anaconda 自带 Qt 5.15.2）为 `C:/ProgramData/anaconda3/Library`。

运行时需要 Qt 的 dll 在 PATH 里，否则报找不到 `Qt5Core*.dll`：

```powershell
$env:PATH = "C:\ProgramData\anaconda3\Library\bin;" + $env:PATH
build\sim\radar_sim.exe
```

## 目录

```
libs/protocol/    三端共用的协议库（帧头 / 校验 / 编解码 / 载荷结构）
  include/protocol/
  src/
  tests/          黄金报文与往返测试
sim/              雷达仿真器（B 负责）
  main.cpp        UDP 收包 + 解码 + 日志
  log.h           stderr + 文件双写日志，逐行 flush
docs/
  step-by-step.md 从零实现的分步教程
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
