# 从零实现：反无人机软件系统（分步教程）

> 这份文档按"能跑起来"的顺序排，不按知识点排。
> 每一步都有**验收标准**——达不到就别进下一步，否则后面全是返工。

---

## 0. 先把要造的东西想清楚

三个程序，一本协议。协议是插头，三个程序都必须插同一个插头。

```
        ┌──────────────┐   0x1003/0x1004/0x1005/0x1008   ┌──────────────┐
        │  radar_cfg   │ ───────────────────────────────▶ │  radar_sim   │
        │  （指挥中心） │ ◀─────────────────────────────── │  （假雷达）  │
        └──────────────┘        0xF000 应答               └──────────────┘
                                                                    │
                                                    0x3001 航迹 / 0x3002 状态
                                                                    ▼
                                                          ┌──────────────┐
                                                          │radar_display │
                                                          │  （PPI 屏幕） │
                                                          └──────────────┘
```

| 程序 | 输入 | 输出 | 谁依赖它 |
|---|---|---|---|
| `radar_sim` | 指挥中心命令 | 航迹报文、状态报文、命令应答 | 显示端、配置端都要它 |
| `radar_cfg` | 人点按钮 | 命令报文、配置报文 | 只依赖协议 |
| `radar_display` | 航迹/状态报文 | 屏幕上的目标 | 只依赖协议 |

**关键判断：`libproto` 必须先于三个程序存在。** 它只有一份，三端都 link 它。
任何一端自己写一份"差不多的"解析代码，联调那天必然对不上。

---

## 1. 环境

### 需要什么

| 组件 | 版本 | 说明 |
|---|---|---|
| Visual Studio | 2019 或 2022 | 只要装 "使用 C++ 的桌面开发" |
| CMake | ≥ 3.20 | VS 2022 自带，不必单独装 |
| Qt | ≥ 5.15 | 勾 MSVC 64-bit 套件（含 Core / Network / Widgets），**别勾 MinGW**；仅跑协议门禁时传 `-DRADAR_WITH_APPS=OFF` 不依赖 Qt |
| Git | 任意 | 版本管理 |

> 各人安装路径不同，文档不写死；CMake 能找到 Qt 即可。
> 生成器二选一：装了 Ninja 可加 `-G Ninja`；没装就用下面的 VS 生成器命令。

### 怎么建工程（两条路，选一条）

**路线 A：直接用 Visual Studio 打开文件夹**（最省事）

VS 原生支持 CMake：`文件 → 打开 → 文件夹`，选中仓库根 `Project/`，它会自己配置。
调试直接在 VS 里下断点。

**路线 B：命令行**

打开 **Developer PowerShell for VS**（不是普通 PowerShell，环境变量不一样）：

```powershell
cmake -S . -B build -A x64
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

> 踩坑记录：
> - `cmake` 报 `No CMAKE_CXX_COMPILER could be found`：九成是没在 Developer 环境里跑（`cl.exe` 不在 PATH）。
> - 没装 Ninja 时 `-G Ninja` 会报找不到 ninja；去掉它，改用 VS 生成器（`-A x64`）。
> - 普通终端里 `PATH` 混入非 Windows 路径也会导致找不到编译器。

### 验收

```powershell
cmake --build build --config Debug
.\build\libs\protocol\Debug\test_protocol.exe
```

> VS 多配置生成器的可执行文件比单配置生成器**多一层 `Debug\`**：
> 是 `build\libs\protocol\Debug\test_protocol.exe`，不是 `build\libs\protocol\test_protocol.exe`。

看到 `通过 65 项，失败 0 项`（以及全量 `ctest` 18/18 通过）才算环境通了。

---

## 2. 工程骨架

```
radar_system/
├── CMakeLists.txt              根：全局设置、IEYE_A_CROSS_CHECK 与 add_subdirectory
├── libs/
│   └── protocol/               ★ 三端共用的协议库（65 项自测）
│       ├── include/protocol/
│       │   ├── frame.h         帧头 + 报文 ID + 编译期断言
│       │   ├── checksum.h      和校验 / CRC16
│       │   ├── messages.h      各类载荷结构
│       │   └── codec.h         encode / decode
│       ├── src/
│       └── tests/
│           └── test_protocol.cpp
├── ieye_a/                     成员 A 独立协议库与重发通道（已接入根构建与 CI）
├── sim/                        雷达仿真器 + 威胁排序 + radar_strike_live（第 5 步）
├── console/                    指挥配置端 radar_cfg（第 6 步）
├── display/                    指挥显示端 radar_display（第 7 步）
├── ui/strike/                  任务 7 目标打击控制台（第 8 步）
├── workbench/                  一体化综合工作台 radar_workbench（单窗口融合显示/配置/打击）
├── run_demo.bat                四端独立进程一键启动脚本
└── tools/probe.py              Python 独立协议探针
```

三条设计原则，后面每一步都靠它们兜底：

1. **协议独立成静态库**，三个 app 只 `target_link_libraries(protocol)`。
2. **只有 codec.cpp 能碰字节**。app 里出现 `memcpy` 到报文缓冲区，就是设计出问题了。
3. **测试跟库走**，不跟 app 走。库改了先跑测试，再谈联调。

---

## 3. 协议内核（已实现，逐段讲）

### 3.1 帧头：为什么必须 `#pragma pack(1)`

协议原文写"协议强制 1 字节对齐"。C++ 结构体默认按最大成员对齐，
`uint64_t utc_ms` 会要求 8 字节对齐，编译器就会在 `device_model` 后面塞 2 字节填充：

```
不对齐时（默认）:  magic(4) total_len(2) device_model(2) [2字节填充] utc_ms(8) ...
正确（pack 1）:    magic(4) total_len(2) device_model(2)             utc_ms(8) ...
```

结果就是 32 字节变 40 字节，抓包一看整包长度不对，后面所有字段全错位。

`frame.h` 里用编译期断言把它焊死：

```cpp
#pragma pack(push, 1)
struct FrameHead { ... };
#pragma pack(pop)

static_assert(sizeof(FrameHead) == 32, "帧头必须是 32 字节，检查 pack(1)");
static_assert(offsetof(FrameHead, msg_id) == 16, "msg_id 偏移错");
```

**这是整个项目性价比最高的两行代码**——它在编译期拦住错误，而不是等联调时对着 Wireshark 猜。

### 3.2 校验：两种都要实现

协议里出现了两种校验方式，而且自相矛盾：

- 帧头字段 `checksum_mode` 默认值写 1（和校验）
- "杂波抑制配置"表里又写 CRC16MODBUS

所以我们两种都实现，用帧头字段切换，而不是赌哪一种。

```cpp
uint16_t sum16(const uint8_t* d, size_t n);        // 字节累加取低 16 位
uint16_t crc16Modbus(const uint8_t* d, size_t n);  // 多项式 0xA001，初值 0xFFFF
```

CRC16/MODBUS 的标准自检值：字符串 `"123456789"` 应得 `0x4B37`。
测试里必须有这一条——这是唯一能证明你 CRC 实现没写错的锚点。

### 3.3 编解码的契约

```cpp
// 返回整包字节数；容量不够返回 0，绝不越界
size_t encode(uint16_t msg_id, const void* payload, size_t payload_len,
              uint8_t seq, uint32_t counter,
              uint8_t* out, size_t cap,
              ChecksumMode mode, uint16_t device_id, uint64_t utc_ms);

// 校验魔数、长度、校验位；任一不过返回 false
bool decode(const uint8_t* buf, size_t len, PacketView& out);
```

`decode` 只做**View**（指向原缓冲区，不拷贝），因为状态报文 50Hz、航迹报文一包一条，
高频路径上每包都 memcpy 一次是没必要的开销。

三个必须校验的点，少一个都会在联调时咬人：

1. `magic == "HRGK"` —— 挡住串口/网口上的杂包
2. `head.total_len == len` —— 挡住截断包和粘包
3. `校验位 == 重算值` —— 挡住位翻转（UDP 有 checksum，但链路层可能关掉）

### 3.4 载荷为什么不带校验位

协议表格里每个报文最后都有一行"校验位 uint16"。**但结构体里不要定义它。**

理由：如果每个载荷都自带 `uint16 checksum` 字段，那么 8 个报文就有 8 处"记得算校验"的地方，
漏一处就是线上事故。统一由 `encode` 在末尾追加，只有一处实现。

### 3.5 跑起来，并把一条报文读懂

```
== 3. 命令报文 0x1004 往返 ==
  整包 51 字节（期望 51 = 32 + 17 + 2）
  HEX: 48 52 47 4B 33 00 70 17 00 68 E5 CF 8B 01 00 00 04 10 00 00 00 00 00
       00 00 00 01 07 64 00 00 00 01 00 00 00 00 00 00 00 00 00 00 00 00 00
       00 00 00 0F 05
```

逐字节拆开（这是"能看懂抓包"的基本功）：

| 字节 | 值 | 含义 |
|---|---|---|
| 0–3 | `48 52 47 4B` | 魔数 "HRGK" |
| 4–5 | `33 00` | 整包 51 字节（小端：0x0033） |
| 6–7 | `70 17` | 设备型号 6000 |
| 8–15 | `00 68 E5 CF 8B 01 00 00` | 时间戳 1700000000000 ms |
| 16–17 | `04 10` | 报文 ID 0x1004（搜索任务） |
| 18–19 | `00 00` | 外部报文 ID |
| 20–21 | `00 00` | 设备 ID |
| 22–23 | `00 00` | 外部设备 ID |
| 24–25 | `00 00` | 保留 |
| 26 | `01` | 校验方式 = 和校验 |
| 27 | `07` | 报文序号 = 7（重发去重靠它） |
| 28–31 | `64 00 00 00` | 报文计数 = 100 |
| 32 | `01` | 任务类型 = 1 |
| 33–48 | 全 0 | 预留 16 字节 |
| 49–50 | `0F 05` | 校验位 0x050F |

这条报文还被 Python 独立实现复核过：和校验 `0x050F`、CRC16 `0xAE45`、时间戳 `1700000000000`
三项完全一致。**"自己算对了"和"别人算出来一样"是两件事**，黄金报文的意义就在这。

---

## 4. 下一步：UDP 收发（每端都要）

### 做什么

```cpp
// 极简骨架，先不求并发
#include <QUdpSocket>
QUdpSocket sock;
sock.bind(QHostAddress::LocalHost, 0x1888);   // 仿真器侧监听
connect(&sock, &QUdpSocket::readyRead, this, [&]{
    while (sock.hasPendingDatagrams()) {
        QByteArray buf;
        buf.resize(int(sock.pendingDatagramSize()));
        QHostAddress peer; quint16 port = 0;
        sock.readDatagram(buf.data(), buf.size(), &peer, &port);

        radar::proto::PacketView v;
        if (!radar::proto::decode(reinterpret_cast<const uint8_t*>(buf.constData()),
                                  size_t(buf.size()), v)) {
            qWarning("丢弃非法包，%lld 字节", (long long)buf.size());
            return;
        }
        // 只把 View 交给业务层，业务层不碰原始字节
        dispatch(v);
    }
});
```

### 三个必须做对的点

1. **端口不要写死成 0x1888 / 0x1999 就直接用**。这两个是真实设备的地址，
   你本机没有 192.168.10.10 这块网卡。做法：地址和端口全部从配置文件读，默认 `127.0.0.1`。
2. **非法包要计数并打印**，不要静默丢弃。联调时"我发了你没收到"和"我收到了但判成非法"
   是两种完全不同的故障，分不清就会浪费一整天。
3. **先单机回环跑通，再上两台机器**。单机不通就排查协议，双机不通先排查防火墙。

### 验收

写一个 `udp_echo` 小工具：发一条命令报文，收到后打印 `msgName`、`seq`、`payload_len`。
能稳定跑 1000 次不丢不乱序，这一步算过。

---

## 5. 仿真器最小闭环（radar_sim）

### 顺序很重要

不要一上来就写目标运动。按这个顺序，每步都能单独验证：

```
① 收到 0x1003 → 回 0xF000(result=1)          ← 先证明"能收能回"
② 加状态机：待机/搜索/跟踪，非法迁移回 -1     ← 再证明"状态对"
③ 加 0x3002 状态报文，50Hz 定周期发           ← 再证明"能主动发"
④ 加目标模型 + 0x3001 航迹报文                ← 最后才是"像真雷达"
```

### 状态机的最小实现

```cpp
struct RadarSim {
    WorkState state = STATE_INIT;

    bool onCommand(uint8_t taskType) {
        switch (taskType) {
            case 0x01:  // 搜索
                if (state != STATE_STANDBY) return false;   // 非法迁移
                state = STATE_SEARCH;
                return true;
            // ...
        }
    }
};
```

**非法迁移必须返回 -1，不能"顺手就转了"。** 这是需求里唯一能证明你实现过状态机的地方，
演示时老师大概率会点这个。

### 超时重发与去重

指挥中心 1 秒没收到应答会重发，最多 3 次。仿真器如果不去重，
同一条"搜索"命令会被执行 3 次；如果命令是"撤收"，后果自己想想。

去重键用帧头里的 `seq`（0–255 循环自增）：

```cpp
std::array<int64_t, 256> lastSeen{};   // 每个 seq 上次执行的时间
if (now - lastSeen[h.seq] < 3000) { /* 直接回上次结果，不重复执行 */ }
```

### 验收

- 配置端连发 20 条命令，20 条都应答
- 断网 3 秒后恢复，能继续工作
- 抓包里同一条重发命令只出现一次业务效果

---

## 6. 配置端最小闭环（radar_cfg）

界面上只有四块，先做前三块：

```
[连接]  IP / 端口 / 连接状态灯
[任务]  待机 | 搜索 | 跟踪 | 展开 | 撤收
[参数]  静默区起止角 / 误差补偿 / IP 配置
[状态]  回显 0x3002：工作状态、探测范围、频点、故障位
```

**注意几个协议本身的坑**：

- 频点配置报文（5.1）表里只有"预留 16 字节"，**没有任何业务字段**。不要自己发明字段，
  按"仅应答"实现，并在界面上标注"该版本协议未定义频点参数"。
- IP 配置要下电重启才生效，界面上必须写这句话，否则演示时会被问倒。
- 0x2082 这个 ID 在协议里被定义了两次（雷达 IP 反馈 / 行进间功能反馈），
  用之前先和老师确认，代码里留一行注释说明你选了哪个。

### 验收

点"搜索"，仿真器状态变成 `0x14`，配置端状态区同步显示"搜索"。
中间任何一环靠人工看日志确认，就不算过。

---

## 7. 显示端最小 PPI（radar_display）

### 先画静态的，再接数据

```
第 1 天：画一个圆 + 距离环 + 方位刻度，不接任何数据
第 2 天：加扫描线（QTimer 33ms 转 1.2°）
第 3 天：接 UDP，来一条航迹就画一个点
第 4 天：加航迹表（批号维持、老化）
```

### 极坐标转屏幕坐标

```cpp
// 方位角 0° 在正上方，顺时针为正
QPointF toScreen(float azimuthDeg, float rangeM, float maxRangeM, QPointF center, float radius) {
    const double r = radius * (rangeM / maxRangeM);
    const double a = qDegreesToRadians(azimuthDeg);
    return center + QPointF(r * std::sin(a), -r * std::cos(a));
}
```

注意 `-cos`：屏幕 y 轴向下，北在上的坐标系必须翻一下。这是新手第一个坑。

### 航迹表才是真活

画点只需要 20 行，难的是**批号管理**：

```cpp
struct TrackEntry {
    uint16_t id;
    TrackInfo info;
    QDateTime lastUpdate;
    int missCount = 0;      // 连续多少周期没收到
};

// 每收到一条 0x3001：更新或新建
// 每个周期扫描：missCount > N 的删除，屏幕上的点随之消失
```

没有老化机制，目标飞走了点还留在屏幕上——演示时一眼就能看出来。

### 验收

10 个目标同时飞 5 分钟：不掉批、不重号、消失的目标会从屏幕上移除。

---

## 8. 高级任务（威胁排序 / 分组 / 打击界面）

### 威胁度：先能解释，再谈准

```cpp
double threatScore(const TrackInfo& t, const RadarPose& me) {
    double s = 0;
    s += w_range   * norm(1.0 - t.range / maxRange);      // 越近越危险
    s += w_speed   * norm(t.speed / maxSpeed);            // 越快越危险
    s += w_heading * norm(cos(angleToMe(t) - t.course));  // 朝我飞来更危险
    s += w_height  * norm(1.0 - t.alt / maxAlt);          // 越低越危险
    return s;
}
```

**每一项都要能单独打印出来**。答辩问"为什么这个目标排第一"，你要能指着屏幕说
"它距离最近、航向正对我、速度最快，三项都拿满分"。算不出理由的排序等于没做。

### 分组：先贪心，再优化

```cpp
// 容量约束下的贪心：按威胁度降序，依次塞进当前负载最轻的组
for (auto& t : sortedTracks)
    assign(t, groupWithMinLoad());
```

贪心能跑通再考虑 K-means 或均衡优化。**先有能演示的，再有好看的。**

### 打击界面

流程必须走完整闭环：
`选中目标 → 编组 → 分配打击单元 → 二次确认 → 下发（模拟）→ 显示回执`

少任何一环，"交互设计"这项就没有说服力。

---

## 9. 常见坑清单（按踩到的概率排序）

| 坑 | 症状 | 解法 |
|---|---|---|
| 忘了 `pack(1)` | 帧头 40 字节，字段全错位 | `static_assert(sizeof==32)`，编译期就红 |
| 端口写死真实设备地址 | 本机收不到任何包 | 地址端口全部配置化，默认 127.0.0.1 |
| 中文注释导致 C4819 | 编译报错 / 乱码 | CMake 里加 `/utf-8` |
| 配置端和仿真器各写一份解析 | 联调时"我这边是对的" | 只允许 link 同一个 `libproto` |
| 重发不去重 | 一条命令执行 3 次 | 按 `seq` 去重，3 秒窗口 |
| 目标飞走了点还在 | 屏幕上一堆幽灵 | 航迹表加 `missCount` 老化 |
| 状态报文 50Hz 直接刷 UI | 界面卡死 | 收包线程 + 队列，UI 限 30fps 重绘 |
| 协议 ID 冲突不确认 | 解析到错误的报文类型 | 0x2082 / 0x2092 先书面确认再用 |

---

## 附：当前进度

| 步骤 | 状态 | 产物 |
|---|---|---|
| 1 环境 | ✅ 已验证 | VS2019/2022 + CMake ≥ 3.20 + Qt 5.15 已跑通（双作业 CI 就绪） |
| 2 骨架 | ✅ | `radar_system/`（`libs/protocol`、`ieye_a`、`sim`、`console`、`display`、`ui/strike`、`workbench`） |
| 3 协议内核 | ✅ 65 项测试全过 + `ieye_a` 344 断言 | `libs/protocol/`、`ieye_a/`（含 `IEYE_A_CROSS_CHECK` 与 PR #36 边界防护，零编译告警） |
| 4 UDP 收发 | ✅ 30 分钟实测 306,001 包零丢包（附 20 目标 250 pkt/s） | `sim/`、`console/live_link`、`display/net`、`tools/probe.py` |
| 5 仿真器 | ✅ 全功能闭环 | `sim/`（`radar_sim.exe`，50/10 Hz `0x3002` + 12 批 `0x3001` + `--dest-port2` 双路分发 + 静默区/位置/IP） |
| 6 配置端 | ✅ 深色 Qt/CLI + 真 UDP 链路 | `console/`（`radar_cfg.exe`、`--gui --remote`、参数回读/断链告警/JSON 导入导出 + 9 组 `ctest` + 17 步 `demo.cmake`） |
| 7 显示端 | ✅ 31 fps 稳态 PPI | `display/`（`radar_display.exe` + `HANDOFF.md` + `PERF.md` + 2 组单测） |
| 8 高级任务 | ✅ 代码与单测全过 | `sim/threat_ranking`、`sim/radar_strike_live`、`ui/strike/`（81 项逻辑单测 + 24 项控件回归单测） |
| 9 综合工作台 | ✅ 单窗口融合就绪 | `workbench/`（`radar_workbench.exe`，融合显示/配置/打击，左侧正式 PPI 联动）与 `run_demo.bat` 四端一键启动 |
