# radar_system

软件工程课程实践项目 3：反无人机软件系统原型（Qt + C++17）。

当前进度：**协议内核已完成并通过 43 项自测**，下一步是 UDP 收发。

## 环境要求

| 组件 | 要求 |
|---|---|
| CMake | ≥ 3.20 |
| Qt | ≥ 5.12（仅 `radar_display` 需要；协议内核只用标准库） |
| 编译器 | MSVC 2019 或 2022，装"使用 C++ 的桌面开发" |
| 生成器 | VS 生成器（`-A x64`）或 Ninja，任选 |

> 各人 Qt 安装路径不同，文档不写死路径；CMake 能找到即可。
> 生成器二选一：装了 Ninja 可加 `-G Ninja`；没装就用下面的 VS 生成器命令。

## 快速开始

```powershell
# 在仓库根 Project\ 下执行；普通 PowerShell 即可
cmake -S . -B build -A x64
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

## 目录

```
libs/protocol/    三端共用的协议库（帧头 / 校验 / 编解码 / 载荷结构）
  include/protocol/
  src/
  tests/          黄金报文与往返测试
apps/             三个应用，随教程逐步加入
  radar_sim/      雷达仿真器
  radar_cfg/      配置程序
  radar_display/  雷达显示
docs/
  step-by-step.md 从零实现的分步教程
```

## 三条硬规矩

1. 只有 `libs/protocol` 能碰字节，app 里不许出现报文级 `memcpy`。
2. 协议改动先改测试，再改实现，最后才通知其他人。
3. 端口和 IP 一律从配置读，默认 `127.0.0.1`，不许写死真实设备地址。

## 致谢 / 依据

协议依据：`iEye系列雷达与指挥中心的通信协议 V1.00.07`。
