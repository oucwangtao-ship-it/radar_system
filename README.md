# radar_system

软件工程课程实践项目 3：反无人机软件系统原型（Qt + C++17）。

当前进度：**协议内核已完成并通过 43 项自测**，下一步是 UDP 收发。

## 快速开始

```powershell
# 在 Developer PowerShell for VS 里执行
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
build\libs\protocol\test_protocol.exe
```

期望输出结尾：

```
通过 43 项，失败 0 项
协议内核自测：全部通过
```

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
