# 协议解读与全局数据字典

> 版本：v1.1（2026-12-30，基于 `origin/main` 基线 `1b2ad95`，含 PR #1–#36）
> 协议依据：《iEye 系列雷达与指挥中心通信协议 V1.00.07（教学版 阶段 E）》
> 维护：A（协议契约裁决）、E（全局文档同步）；配置端本地文件与日志细则另见 `console/DATA_DICTIONARY.md`。
> 单一真源：`libs/protocol/include/protocol/{frame,messages,checksum,codec}.h` 与 `ieye_a/protocol.h`（编译期通过 `IEYE_A_CROSS_CHECK` 16 项 `static_assert` 强制锁死字节布局）。

---

## 1. 传输约定与通用规则

| 规则项 | 协议规定（V1.00.07） | 本项目实现口径 |
|---|---|---|
| 传输层协议 | UDP 点对点单播 | UDP 单播（全部 IP/端口通过命令行参数配置，默认 `127.0.0.1`） |
| 字节序 | 小端（低字节在前） | 小端；校验位 2 B 亦按小端追加至包尾 |
| 结构对齐 | 强制 1 字节对齐 | `#pragma pack(push, 1)` + 全字段 `static_assert(sizeof/offsetof)` |
| 缓冲区初始化 | 数据先清零，再赋值发送 | 所有载荷结构体均值初始化 `{}` 后再逐字段赋值，确保预留位全 0 |
| 单包长度上限 | `total_len` 为 `uint16` | `kMaxPacket = 2048` B（超限即判定脏包丢弃） |
| 网络地址与端口 | 雷达 `192.168.10.10:0x1888`；指挥中心 `192.168.20.10:0x1999` | 本机联调默认 `127.0.0.1:0x1888`（6280 雷达命令入口）、`0x1889`（6281 显示端上报入口）、`6282`（真态势打击端第二上报入口），均可通过命令行覆盖（见 `CR-017`） |
| 雷达型号 / 设备 ID | iEye 教育系列（型号 `6000`），设备 ID `80001` | 型号默认 `6000`；因帧头 `device_id` 为 `uint16`（上限 65535）装不下 `80001`，`libs/protocol` 默认 `0`（协议定义 `0` 表示忽略），`ieye_a` 提供低 16 位常量 `0x3881`（见 `CR-017`） |
| 超时与重发 | `ACK_TIME_OUT = 1 s`，`RESEND_NUM = 3` 次 | `t=0` 首发，`1 s / 2 s / 3 s` 同 `seq` 重发，`4 s` 判定通信超时；仿真端按 `(device_id, msg_id, seq)` 三元组 3 秒窗口去重 |

---

## 2. 标准协议帧头（`FrameHead`，固定 32 B）

所有报文均以 `FrameHead` 开头，以 `uint16` 校验位结尾（`total_len = 32 + sizeof(Payload) + 2`）。

| 偏移 | 字段名（`libs/protocol` / `ieye_a`） | 类型 | 默认值 | 说明与取值范围 |
|---:|---|---|---|---|
| 0 | `magic[4]` | `char[4]` / `uint8[4]` | `"HRGK"` | ASCII 魔数 `0x48 0x52 0x47 0x4B` |
| 4 | `total_len` | `uint16` | — | 整包总字节数（含 32 B 帧头 + 载荷 + 2 B 校验位） |
| 6 | `device_model` | `uint16` | `6000` | 雷达设备型号（iEye 教育系列） |
| 8 | `utc_ms` | `uint64` | 当前时间戳 | 1970-01-01 起 UTC 毫秒数（单测可传固定值生成黄金报文） |
| 16 | `msg_id` | `uint16` | — | 报文类型标识，见第 3 节 |
| 18 | `ext_msg_id` / `msg_id_ext` | `uint16` | `0` | 兼容外部协议 ID，默认填 0 |
| 20 | `device_id` / `dev_id` | `uint16` | `0` | 雷达设备 ID；`0` 表示忽略 |
| 22 | `ext_device_id` / `dev_id_ext` | `uint16` | `0` | 外部设备 ID；`0` 表示忽略 |
| 24 | `reserved` | `uint16` | `0` | 保留字段，填 0 |
| 26 | `checksum_mode` / `checksum_type` | `uint8` | `1` | `0` 不校验 / `1` 16 位和校验 / `2` CRC-16(MODBUS) |
| 27 | `seq` | `uint8` | 循环 `0..255` | 命令序号；应答 `0xF000` 必须回填请求 `seq` 以便配对与去重 |
| 28 | `counter` / `msg_count` | `uint32` | 递增 | 发送方本地累计报文计数，用于丢包率统计与联调定位 |

### 2.1 校验规则与黄金报文锚点

- **覆盖范围**：整包去掉末尾 2 字节（即 `buf[0 .. total_len - 3]`），结果按小端写入末尾 2 字节。
- **和校验（`mode = 1`）**：逐字节无符号累加取低 16 位（`sum & 0xFFFF`）。
- **CRC-16/MODBUS（`mode = 2`）**：初值 `0xFFFF`，反射多项式 `0xA001`，无最终异或；标准锚点 `CRC16("123456789") = 0x4B37`。
- **黄金报文（`0x1004` 搜索命令，整包 51 B，`utc_ms=1700000000000`）**：和校验 `0x050F`（包尾 `0F 05`），CRC-16 `0xAE45`（包尾 `45 AE`），固化于 `libs/protocol/tests/test_protocol.cpp`。

---

## 3. 报文类型与整包长度总表

| 报文 ID | 名称 | 方向 | 载荷结构体 | 载荷长度 | 整包长度 | 实现状态 |
|---|---|---|---|---:|---:|---|
| `0xF000` | 命令应答 | 雷达 → 指挥 | `AckPayload` / `AckBody` | 19 B | 53 B | ✅ 已实现 |
| `0xF001` | 参数查询 | 指挥 → 雷达 | `QueryPayload` / `QueryBody` | 18 B | 52 B | ✅ 已实现（支持查 `0x2012`/`0x2092`） |
| `0xF002` | 健康监测 | 双向 | — | — | — | ⛔ Won't（原文未定义结构，`CR-004`） |
| `0x1001` | 初始化任务 | 指挥 → 雷达 | `CommandPayload` | 17 B | 51 B | ⛔ Won't（仅枚举预留，`CR-018`） |
| `0x1002` | 自校准任务 | 指挥 → 雷达 | — | — | — | ⛔ Won't（iEye100 不支持） |
| `0x1003` | 雷达待机任务 | 指挥 → 雷达 | `CommandPayload` / `TaskBody` | 17 B | 51 B | ✅ 已实现（`task_type` 协议默认 `0`） |
| `0x1004` | 雷达搜索任务 | 指挥 → 雷达 | `CommandPayload` / `TaskBody` | 17 B | 51 B | ✅ 已实现（`task_type = 1`） |
| `0x1005` | 雷达跟踪任务 | 指挥 → 雷达 | `TrackCmdPayload` / `TrackCmdBody` | 41 B | 75 B | ✅ 已实现（`CR-009` 统一为 75 B） |
| `0x1006` | 雷达模拟任务 | 指挥 → 雷达 | — | — | — | ⛔ Won't（协议正文标“忽略”，`CR-018`） |
| `0x1007` | 雷达上下电任务 | 指挥 → 雷达 | — | — | — | ⛔ Won't（原文缺载荷表，`CR-018`） |
| `0x1008` | 雷达展开/撤收 | 指挥 → 雷达 | `CommandPayload` / `TaskBody` | 17 B | 51 B | ✅ 已实现（`0x01` 展开 / `0x00` 撤收） |
| `0x1009` | 伺服转停任务 | 指挥 → 雷达 | — | — | — | ⛔ Won't（原文缺载荷表，`CR-018`） |
| `0x2011` / `0x2012` | 雷达位置配置 / 反馈 | 双向 | `PositionPayload` / `PositionBody` | 36 B | 70 B | ✅ 已实现（36 B 裁剪口径见 `CR-015`） |
| `0x2081` | 雷达 IP 配置 | 指挥 → 雷达 | `IpConfigPayload` / `IpCfgBody` | 130 B | 164 B | ✅ 已实现（单播联调见 `CR-016`） |
| `0x2082` | 雷达 IP 反馈 | 雷达 → 指挥 | — | — | — | ⏸ 暂不实现（ID 冲突待师确认，`CR-004`） |
| `0x2091` / `0x2092` | 静默区配置 / 反馈 | 双向 | `SilenceZonePayload` / `SilentZoneBody` | 20 B | 54 B | ✅ 已实现（支持跨 0°） |
| `0x3001` | 雷达航迹报文 | 雷达 → 指挥 | `TrackPayload` / `TrackReportBody` | 108 B | 142 B | ✅ 已实现（一包一条，10 Hz × 多目标） |
| `0x3002` | 雷达状态报文 | 雷达 → 指挥 | `StatusPayload` / `StatusReportBody` | 166 B | 200 B | ✅ 已实现（默认 50 Hz，可配 10 Hz） |

---

## 4. 核心枚举字典

### 4.1 雷达工作状态（`WorkState` / `RadarState`）

| 值 | 常量 | 含义 | iEye100 支持 |
|---|---|---|---|
| `0x11` | `STATE_INIT` | 初始化 | 支持 |
| `0x12` | `STATE_CALIB` | 自校准 | 不支持 |
| `0x13` | `STATE_STANDBY` | 雷达待机 | 支持（上电后默认） |
| `0x14` | `STATE_SEARCH` | 雷达搜索 | 支持 |
| `0x15` | `STATE_TRACK` | 雷达跟踪 | 支持 |

### 4.2 目标类型与航迹枚举（`TrackInfo`）

| 字段 | 取值定义 |
|---|---|
| `target_type` | `0x00` 未知 / `0x01` 旋翼无人机 / `0x02` 固定翼无人机 / `0x03` 直升机 / `0x04` 民航飞机 / `0x05` 地面车辆 |
| `target_size` | `0x00` 小 / `0x01` 中 / `0x02` 大 / `0x03` 特大 |
| `point_type` | `0x00` 检测点 / `0x01` 外推点 |
| `track_type` | `0x00` 模拟航迹 / `0x01` 搜索航迹 / `0x02` 跟踪航迹 |
| `antenna_power`（`0x3002`） | `0x00` 待机（不加电）/ `0x01` 只接收加电 / `0x02` 只发射加电 / `0x03` 收发均加电 |
| `anomaly[0]`（`0x3002` 硬件故障） | `0x00` 无故障；`bit0` 天线异常、`bit1` 伺服异常、`bit2` 惯导异常 |
| `anomaly[1..3]`（`0x3002` 软件故障） | 24 位故障位图，`0x000000` 表示无故障 |

---

## 5. 各报文载荷字段字典（载荷内偏移，不含 32 B 帧头与 2 B 校验）

### 5.1 通用与命令报文

| 结构体 | 偏移 | 字段 | 类型 | 范围 / 说明 |
|---|---:|---|---|---|
| **`AckPayload` (`0xF000`, 19 B)** | 0 | `cmd_msg_id` | `uint16` | 被响应命令的 `msg_id` |
| | 2 | `result` | `int8` | `0` 仅收到 / 正数成功（本项目成功返回 `1`）/ 负数失败（`-1`） |
| | 3 | `reserved[16]` | `uint8[16]` | 全 0 |
| **`QueryPayload` (`0xF001`, 18 B)** | 0 | `query_msg_id` | `uint16` | 待查询反馈报文 ID（支持 `0x2012` / `0x2092`） |
| | 2 | `reserved[16]` | `uint8[16]` | 全 0 |
| **`CommandPayload` (`0x1003/1004/1008`, 17 B)** | 0 | `task_type` | `uint8` | `0x1003` 协议默认 `0`；`0x1004` 填 `1`；`0x1008` `0x01` 展开 / `0x00` 撤收 |
| | 1 | `reserved[16]` | `uint8[16]` | 全 0 |
| **`TrackCmdPayload` (`0x1005`, 41 B)** | 0 | `task_type` | `uint8` | `1` 开始跟踪 / `0` 取消跟踪（机扫自动回搜索） |
| | 1 | `batch_no` | `uint32` | 目标批号，`0` 表示不指定 |
| | 5 | `distance` | `float` | 目标距离（m），`0` 忽略；非 0 范围 `[500, 15000]` |
| | 9 | `azimuth` | `float` | 目标方位（°），`0` 忽略；非 0 范围 `[0, 360)` |
| | 13 | `elevation` | `float` | 目标俯仰（°），`0` 忽略；非 0 范围 `[-90, 90]` |
| | 17 | `course` | `float` | 目标航向（°，真北参考），`0` 忽略；非 0 范围 `[0, 360)` |
| | 21 | `speed` | `float` | 目标速度（m/s），`0` 忽略；非 0 范围 `[0, 1000]` |
| | 25 | `reserved[16]` | `uint8[16]` | 全 0 |

### 5.2 参数配置与反馈报文

| 结构体 | 偏移 | 字段 | 类型 | 范围 / 说明 |
|---|---:|---|---|---|
| **`PositionPayload` (`0x2011/0x2012`, 36 B)** | 0 | `lon` | `double` | 雷达经度（°），`[-180, 180]` 东正 |
| | 8 | `lat` | `double` | 雷达纬度（°），`[-90, 90]` 北正 |
| | 16 | `alt` | `float` | 雷达海拔（m） |
| | 20 | `reserved[16]` | `uint8[16]` | 全 0 |
| **`SilenceZonePayload` (`0x2091/0x2092`, 20 B)** | 0 | `start_001deg` | `uint16` | 起点，`[0, 36000]`，单位 `0.01°`（顺时针至终点，允许跨 0°） |
| | 2 | `end_001deg` | `uint16` | 终点，`[0, 36000]`，单位 `0.01°`（`0,0` 表示关闭静默区） |
| | 4 | `reserved[16]` | `uint8[16]` | 全 0 |
| **`IpConfigPayload` (`0x2081`, 130 B)** | 0 | `mode` | `uint8` | `0x00` 批量模式（忽略 `dsp_id`）/ `0x01` 指定模式 |
| | 1 | `dsp_id` | `uint8` | DSP 编号（`0` 主控，`1..7` 算法 DSP） |
| | 2..113 | 8 组 `Ip4Tuple`（每组 14 B） | `Ip4Tuple[8]` | 依次为 `dsp_now/fb`、`tcp_now/fb`、`udp_now/fb`、`cli_udp_now/fb`；每组为 `ip(u32)+mask(u32)+gateway(u32)+port(u16)`；下发时需下电重启生效 |
| | 114 | `reserved[16]` | `uint8[16]` | 全 0 |

### 5.3 航迹报文 `0x3001`（`TrackPayload`, 108 B；整包 142 B）

| 偏移 | 字段 | 类型 | 说明与范围 |
|---:|---|---|---|
| 0 | `ins_valid` | `uint8` | `0x01` 惯导有效 / `0x00` 无效 |
| 1 | `radar_lon` | `double` | 雷达经度（°），`[-180, 180]` |
| 9 | `radar_lat` | `double` | 雷达纬度（°），`[-90, 90]` |
| 17 | `radar_alt` | `float` | 雷达海拔（m） |
| 21 | `track`（`TrackInfo`, 71 B） | `struct` | 见下表（`TrackInfo` 相对 `TrackPayload` 偏移 +21） |
| 92 | `reserved[16]` | `uint8[16]` | 全 0 |

**`TrackInfo`（71 B，结构体内部偏移）**：

| 内部偏移 | 字段 | 类型 | 单位与范围 |
|---:|---|---|---|
| 0 | `track_id` | `uint16` | 目标航迹批号（本项目想定 `1001..1012`） |
| 2 / 10 | `lon` / `lat` | `double` × 2 | 目标经纬度（°） |
| 18 | `alt` | `float` | 目标海拔（m） |
| 22 | `range` | `float` | 斜距（m） |
| 26 | `azimuth` | `float` | 方位角，正北顺时针 `[0, 360)`° |
| 30 | `elevation` | `float` | 俯仰角 `[-90, 90]`° |
| 34 | `speed` | `float` | 目标线速度（m/s） |
| 38 | `course` | `float` | 目标航向，正北顺时针 `[0, 360)`° |
| 42 | `intensity` | `float` | 回波强度（dB） |
| 46 | `reserved[4]` | `uint8[4]` | 全 0 |
| 50..55 | `target_type / target_size / point_type / track_type / lost_count / quality` | `uint8` × 6 | 类型 / 尺寸 / 点类型 / 航迹类型 / 连续丢失次数 / 质量 `0..100%` |
| 56 / 60 / 64 | `raw_distance / raw_azimuth / raw_elevation` | `float` × 3 | 未补偿原始测量值 |
| 68 | `reserved3[3]` | `uint8[3]` | 全 0 |

### 5.4 状态报文 `0x3002`（`StatusPayload`, 166 B；整包 200 B）

| 偏移 | 字段 | 类型 | 说明 |
|---:|---|---|---|
| 0 | `anomaly[4]` | `uint8[4]` | `[0]` 硬件故障位；`[1..3]` 软件故障位 |
| 4 | `work_state` | `uint8` | 见 `WorkState`（`0x11..0x15`） |
| 5 | `reserved0` | `uint8` | 0 |
| 6 | `detect_range_m` | `uint16` | 探测范围（m，仿真默认 `15000`） |
| 8..11 | `ins_valid / sim_enabled / retracted / driving` | `uint8` × 4 | 惯导有效 / 模拟状态 / 撤收状态（`1` 已撤收）/ 行驶状态 |
| 12 / 20 / 28 | `radar_lon / radar_lat / radar_alt` | `double/double/float` | 雷达位置 |
| 32 / 36 / 40 | `yaw / pitch / roll` | `float` × 3 | 偏航 `0..360`°、俯仰/滚转 `-90..90`° |
| 44..104 | `reserved1[8]` / `version_reserved[21]` / `sp_reserved[32]` | `uint8[61]` | 预留全 0 |
| 105 | `freq_ghz` | `float` | 工作频点，默认 `15.80` GHz |
| 109 | `antenna_power` | `uint8` | 天线上电模式（`0..3`） |
| 110..149 | `antenna_reserved[16]` / `channel_reserved[8]` / `servo_reserved[16]` | `uint8[40]` | 预留全 0 |
| 150 / 152 | `silence_start_001deg / silence_end_001deg` | `uint16` × 2 | 静默区起止（`0.01°`，按字节偏移对齐，忽略原文表 24 终点栏误注） |
| 154 | `reserved2[12]` | `uint8[12]` | 全 0 |

---

## 6. 业务域数据契约与本地数据字典索引

| 数据域 | 结构体 / 存储 | 定义位置 |
|---|---|---|
| 威胁评估与打击接口 | `ThreatScoredTarget`、`StrikeUnit`、`StrikeAssignment`、`StrikeDispatchResult`、`IStrikeBackend` | `ui/strike/strike_types.h`、`docs/strike-ui-spec.md` |
| 显示端场景快照 | `Scene`、`TrackEntry`、`LinkStats`（3 s 失效 / 10 s 移除 / 3 s 断链） | `display/model/scene.h`、`display/model/track_store.h` |
| 配置端本地配置与日志 | `radar_cfg.position / network / zone`、离线 JSON 配置包 `radar-cfg-v1`、`radar_cfg.log` | `console/DATA_DICTIONARY.md` |
| 审计与运行日志 | `radar_sim.log`、`radar_cfg.log`、`strike_audit.log` | `sim/log.h`、`console/console_service.cpp`、`ui/strike/audit_logger.h` |

---

## 7. 协议原文矛盾与本项目裁决速查

完整变更记录见 `docs/change-log.md`（`CR-001`–`CR-021`）：
1. `0x3002` 频率 50 Hz vs 10 Hz → 默认 50 Hz，支持 `-r 10` 配置（`CR-001`）。
2. 和校验 vs CRC-16/MODBUS → 均实现并按帧头 `checksum_mode` 动态切换（`CR-002`）。
3. `0x3001` 单航迹 vs 多目标 → 严格单包单航迹 142 B，多目标分包上报、显示端按 `track_id` 聚合（`CR-003`）。
4. `0x2082` ID 冲突 / 频点空载荷 / `0xF002` 与杂波抑制残缺 → 显式裁剪或只读提示（`CR-004`）。
5. `0x2011/0x2012` 36 B（仅经纬高）vs 原文表 21 的 60 B（含 6 个误差补偿 float）→ 采用 36 B 裁剪口径（`CR-015`）。
6. `0x2081` 广播下发 → 本机回环联调默认单播发往雷达监听口（`CR-016`）。
7. 设备 ID `80001` 超 `uint16` 上限与端口 `0x1999` → 本机默认 `device_id=0`（`ieye_a` 另提供 `0x3881`），上报端口默认 `0x1889/6282` 且全命令行可配（`CR-017`）。
8. `0x1001/1006/1007/1009` 未实现 → 明确列为 Won't 裁剪范围（`CR-018`）。
