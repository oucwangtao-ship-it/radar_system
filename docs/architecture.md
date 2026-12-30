# 总体设计说明书

> 版本：v1.1（2026-12-30，基于 `origin/main` 基线 `1b2ad95`，含 PR #1–#36）
> 依据：`docs/requirements.md`、`docs/data-dictionary.md`、`CMakeLists.txt`
> 涵盖：系统分层架构、双形态部署拓扑、模块与接口契约、线程与性能设计、**任务 5 威胁排序与任务 6 打击分组算法设计**、容错与安全机制。

---

## 1. 总体架构设计

### 1.1 分层架构与“三条硬规矩”

系统采用**四层解耦架构**（共享协议层 → 无头业务核心层 → Qt 界面应用层 → 自动化验证层），并在全仓库强制执行三条工程约束：

1. **只有协议层能碰字节**：所有业务端通过 `radar::proto::encodeMsg()` / `decode()` / `asPayload<T>()` 编解码，禁止业务代码直接拼装或 `memcpy` 原始字节流。
2. **核心逻辑与界面解耦**：仿真状态机（`radar_sim_core`）、显示模型（`display_core`）、配置服务（`cfg_core`）、打击逻辑（`strike_logic`）均编译为不依赖 `Qt5::Widgets` 的静态库，支持全自动无头 `ctest` 回归。
3. **配置化与单一真源**：IP/端口全参数化（默认 `127.0.0.1`）；`libs/protocol/` 与 `ieye_a/` 通过编译期 `IEYE_A_CROSS_CHECK` 16 项 `static_assert` 锁定结构体尺寸与偏移。

```mermaid
flowchart TB
    subgraph L3["应用与展示层（Qt 5 Widgets / CLI）"]
        WB["workbench / radar_workbench<br/>单窗口一体化综合工作台"]
        SIM_APP["sim / radar_sim & radar_strike_live<br/>仿真进程 & 真态势打击入口"]
        DISP_APP["display / radar_display<br/>圆形 PPI 态势显示端"]
        CFG_APP["console / radar_cfg<br/>指挥配置端（GUI / CLI）"]
        UI_APP["ui/strike / radar_strike_ui<br/>任务 7 目标打击控制台（独立演练）"]
    end

    subgraph L2["无头业务核心层（静态库，可无头单测）"]
        SIM_CORE["radar_sim_core<br/>状态机 · 目标运动 · 威胁排序 V0.1"]
        DISP_CORE["display_core<br/>UdpReceiver · TrackStore · LinkMonitor"]
        CFG_CORE["cfg_core + LiveLink<br/>校验/回读/比对 · 离线会话 · UDP 重发"]
        STRIKE_CORE["strike_logic<br/>IStrikeBackend · 分组 V0.1 · AuditLogger"]
    end

    subgraph L1["共享协议契约层（唯一允许操作字节）"]
        PROTO["libs/protocol (65 项契约自测)"]
        IEYEA["ieye_a (312 协议 + 32 重发断言)"]
    end

    WB --> DISP_APP & SIM_CORE & CFG_CORE & UI_APP
    SIM_APP --> SIM_CORE & STRIKE_CORE
    DISP_APP --> DISP_CORE & SIM_CORE
    CFG_APP --> CFG_CORE
    UI_APP --> STRIKE_CORE

    SIM_CORE & DISP_CORE & CFG_CORE --> PROTO
    PROTO -. "IEYE_A_CROSS_CHECK (16 static_assert)" .- IEYEA
```

### 1.2 目录与模块边界

| 目录 | 归属 | 产出库 / 可执行文件 | 核心职责 |
|---|---|---|---|
| `libs/protocol/` | A | `proto`、`test_protocol` | 统一帧头、校验（和校验/CRC-16）、编解码、载荷结构体与 65 项自测 |
| `ieye_a/` | A | `ieye_protocol`、`ieyea_*_unit` | 成员 A 协议库与 `CommandChannel` 超时重发状态机（344 断言，含 PR #36 空指针/未知校验/时钟回拨保护） |
| `sim/` | B | `radar_sim_core`、`radar_sim`、`radar_strike_live` | 雷达状态机、目标运动模型、双路主动上报、威胁排序 V0.1、真态势打击适配 |
| `display/` | C | `display_core`、`radar_display` | 独立收包线程、航迹老化聚合、丢包/断链监测、圆形 PPI 与状态条渲染 |
| `console/` | D | `cfg_core`、`radar_cfg` | 位置/网络/静默区本地管理、三列比对、离线/真 UDP 链路、配置导入导出、日志检索 |
| `ui/strike/` | E | `strike_logic`、`strike_ui_lib`、`radar_strike_ui` | 任务 7 三栏打击界面、共享深色样式 `strike_style.h`、二次确认弹窗、审计落盘 |
| `workbench/` | A（集成） | `radar_workbench` | 单窗口一体化工作台，内嵌仿真内核并融合显示/配置/打击 |
| `tools/` | A / B | `probe.py` | 独立于 C++ 的 Python UDP 协议交叉验证探针 |

---

## 2. 双形态部署拓扑与网络端口规划

系统同时支持**一体化单窗口模式**（演示首选）与**四端独立进程模式**（分端联调/抓包首选），两者共用同一套 UDP 端口协议：

| 端口（默认 `127.0.0.1`） | 方向 | 承载报文 | 消费方 |
|---|---|---|---|
| `6280`（`0x1888`） | 指挥端 ↔ 仿真雷达 | `0x1003/1004/1005/1008`、`0xF001`、`0x2011/2081/2091` → `0xF000` / `0x2012` / `0x2092` | `radar_sim`（或 `workbench` 进程内 `cmdSock_`） |
| `6281`（`0x1889`） | 仿真雷达 → 显示端 | `0x3001`（10 Hz × 12 批）、`0x3002`（50/10 Hz） | `radar_display`（或 `workbench` 左侧 PPI） |
| `6282` | 仿真雷达 → 打击端 | 同源复制的一份 `0x3001` / `0x3002`（`--dest-port2 6282`） | `radar_strike_live`（或 `workbench` 打击页） |

> 两种模式使用相同本地回环端口，运行时二选一，不可同时开启。

---

## 3. 核心交互时序与状态机设计

### 3.1 命令超时重发与去重闭环

```mermaid
sequenceDiagram
    participant C as 指挥配置端 (LiveLink / CommandChannel)
    participant R as 雷达仿真器 (RadarSim)

    C->>R: 首发命令 (msg_id, seq=S, counter=N) [t=0]
    Note over C: 启动 ACK_TIME_OUT=1000ms 定时器
    alt 应答丢失或超时
        C->>R: 重发 #1 (同 seq=S) [t=1s]
        C->>R: 重发 #2 (同 seq=S) [t=2s]
        C->>R: 重发 #3 (同 seq=S) [t=3s]
        Note over C: t=4s 仍无应答 → 判定通信超时失败
    else 雷达收到首次命令
        R->>R: 校验合法性 & 检查 (device_id, msg_id, seq) 3s 去重表
        R->>R: 状态机执行并登记去重结果
        R-->>C: 0xF000 应答 (cmd_msg_id, seq=S, result=1/-1)
        opt 配置/查询类命令且成功
            R-->>C: 追加 0x2012 / 0x2092 反馈报文
        end
    else 雷达收到 3s 内重发包
        R->>R: 命中三元组去重表，不重复执行状态变更
        R-->>C: 0xF000 回填上次 result（同 seq=S）
    end
```

### 3.2 雷达工作状态迁移规则

```mermaid
stateDiagram-v2
    [*] --> Standby: 上电初始化完成（默认待机）
    Standby --> Search: 0x1004 搜索（需处于展开态）
    Search --> Track: 0x1005 跟踪 (task_type=1)
    Track --> Search: 0x1005 取消跟踪 (task_type=0)
    Search --> Standby: 0x1003 待机
    Track --> Standby: 0x1003 待机
    Standby --> Standby: 0x1008 撤收（回零并锁转台）
    Search --> Standby: 0x1008 撤收（强制回待机）
    Track --> Standby: 0x1008 撤收（强制回待机）
```

---

## 4. 关键线程模型与渲染性能设计

- **显示端收包/渲染分离（`display/`）**：`UdpReceiver` 运行在独立 `QThread`（高优先级）持续读取 `QUdpSocket` 并更新带互斥保护的 `TrackStore`；主线程以 33 ms 定时器（~30 fps）拉取只读 `Scene` 快照绘制 PPI，目标列表与状态条降频至 5 Hz（200 ms）刷新。
- **PPI 34 倍绘制优化**：将雷达背景底图、距离环、方位刻度与静态 HUD 预烘焙为缓存 `QPixmap`，仅在窗口尺寸变化或参数变更时重绘；扫描扇形采用轻量绘制替代每帧重算高开销渐变，将 12 目标 170 pkt/s 稳态下的单帧耗时从初版 215 ms 降至 **6.36 ms**（实测见 `display/PERF.md`）。
- **打击端防闪烁设计（`ui/strike/`）**：`LiveStrikeBackend` 将 10 Hz × 12 批航迹聚合为 200 ms 节流信号推送；`StrikeWidget` 对目标表采用**原地更新单元格（保持行结构与滚动位置）**、对编组卡片采用**状态指纹比对**（仅内容变化时重建卡片），彻底消除高频数据下的滚动条跳动闪烁；隐藏内嵌小 PPI 时自动停止 30 Hz 动画定时器以节省 CPU。

---

## 5. 高级任务算法设计说明

### 5.1 任务 5：目标威胁排序算法 V0.1（`sim/threat_ranking.h/.cpp`）

**设计目标**：给出可解释、确定性、毫秒级的 0–100 威胁综合评分，供 `display/` 与 `ui/strike/` 共用同一打分口径。

**四维线性归一化加权模型**（满分 100，分项保留 1 位小数）：

$$S_{\text{total}} = S_{\text{range}} + S_{\text{speed}} + S_{\text{heading}} + S_{\text{alt}}$$

| 维度 | 权重上限 | 计算公式（$\text{clamp}_{0,1}(x)=\min(1,\max(0,x))$） | 工程基准与物理含义 |
|---|---:|---|---|
| **距离威胁** $S_{\text{range}}$ | **35** | $35 \times \text{clamp}_{0,1}\!\left(1 - \dfrac{R}{15000}\right)$ | 基准 `15000 m`（对齐 `0x3002` 探测上限），距离越近威胁越高 |
| **速度威胁** $S_{\text{speed}}$ | **25** | $25 \times \text{clamp}_{0,1}\!\left(\dfrac{v}{60}\right)$ | 基准 `60 m/s`，高速突防目标留给拦截的窗口越短、威胁越高 |
| **航向接近度** $S_{\text{heading}}$ | **25** | $25 \times \left(1 - \dfrac{\theta_{\text{approach}}}{180^\circ}\right)$ | $\theta_{\text{approach}}$ 为目标航向与“目标→雷达”连线 $(\text{az}+180^\circ)\bmod 360^\circ$ 的最小夹角；`0°` 正对我方逼近得满分，`180°` 远离得 0 分 |
| **低空突防** $S_{\text{alt}}$ | **15** | $15 \times \text{clamp}_{0,1}\!\left(1 - \dfrac{h}{1000}\right)$ | 基准 `1000 m`，低空目标易受地物遮挡、隐蔽性强、威胁更高 |

- **排序规则**：按 $S_{\text{total}}$ 降序；同分按 `track_id` 升序保证确定性。
- **威胁分级**：$\ge 75$ 为 **高威胁**（红），$[45, 75)$ 为 **中威胁**（橙），$< 45$ 为 **低威胁**（蓝）。
- **边界与后续演进**：当前 V0.1 为纯几何运动特征模型；下阶段可扩展加入 `target_type`（区分固定翼/旋翼无人机与民航飞机）及 `quality` 航迹质量修正系数。

### 5.2 任务 6：目标打击分组算法 V0.1（`IStrikeBackend::computeGroups`）

**设计目标**：在单打击单元同时拦截容量受限（默认单元 A 射频干扰上限 3、单元 B 光电激光上限 3、单元 C 备用网捕上限 2，总容量 8）的约束下，实现高威胁优先覆盖与多单元负载均衡。

**容量约束贪心均衡算法流程**：
1. **输入过滤与排序**：剔除 `alive == false` 的失效目标，对活跃候选目标按威胁总分 $S_{\text{total}}$ 降序、批号升序排列。
2. **迭代均衡分配**：依次取出当前最高威胁目标 $t_i$，遍历所有 `available == true` 且当前负载 $\text{used}_u < \text{cap}_u$ 的打击单元，选择**当前已分配目标数最少**的单元 $u^*$（负载相同时按单元编号顺序打破平局）加入。
3. **超容安全处理**：若所有可用单元均满载（超过总容量 $\sum \text{cap}_u$），剩余低威胁目标保持在“未分配活跃目标”区，绝不强行超容分配。
4. **复杂度**：$O(N \log N + N \cdot U)$，其中 $N$ 为目标批数、$U$ 为打击单元数，实测微秒级完成。

---

## 6. 跨模块接口契约表

| 接口 | 提供方 → 调用方 | 契约定义 |
|---|---|---|
| 协议编解码 | A (`libs/protocol`) → B/C/D | `encodeMsg<T>()` / `decode()` / `asPayload<T>()` |
| 威胁评分复用 | B (`sim/threat_ranking.h`) → C (`display`), B (`live_strike_backend`) | `scoreTrack(TrackPayload, bool)`、`rankTracks()` |
| 打击后端抽象 | E (`ui/strike/strike_types.h`) ← B (`LiveStrikeBackend`) / E (`MockStrikeBackend`) | `IStrikeBackend`（`loadScenarioTargets` / `loadStrikeUnits` / `computeGroups` / `dispatchStrike`） |
| 综合工作台联动 | A (`workbench`) → E (`StrikeWidget`) | `setEmbeddedPpiVisible(false)`、`setTargets()`、`setRadarOnline()`、`setRadarStateText()`、`selectTrack(trackId)` |

---

## 7. 安全防误操作与容错设计

- **协议层防脏数据**：魔数检查 + 长度范围检查（`34..2048` B 且 `total_len == len`）+ 校验位核验 + 按 `msg_id` 校验精确载荷字节数，任意一项不通过立即丢弃并计数落盘。
- **配置保存原子性（`console/`）**：先写同目录临时文件、校验刷盘成功后再原子替换目标文件；任意字段校验失败直接返回原值，不污染已保存配置。
- **打击指令三重防护（`ui/strike/`）**：
  1. 未选中有效目标或未编组时禁用下发按钮；
  2. 模态二次确认弹窗明确展示单元、批号、距离、方位、威胁分，且默认焦点锁定“取消”；
  3. 确认瞬间二次复核雷达链路状态与目标存活状态，断链或掉批立即拦截并写入 `strike_audit.log`；已下发批号进入防重复锁定态。
