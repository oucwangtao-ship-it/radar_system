# D 配置端数据字典

适用范围为 `console/` 的本地表单、虚拟样例与日志。本文不定义新协议报文。公共类型沿用 [frame.h](../libs/protocol/include/protocol/frame.h) 和 [messages.h](../libs/protocol/include/protocol/messages.h)。界面入口见 [ConsoleService](console_service.h)。

## 1. 配置字段

| 文件 / 版本 | 字段（按文件顺序） | 类型和有效范围 | 虚拟对照样例 |
|---|---|---|---|
| radar_cfg.position / position-v1 | longitude | 十进制文本，按 double 校验，−180 至 180 度 | 112.123456 |
| 同上 | latitude | 十进制文本，按 double 校验，−90 至 90 度 | −34.5 |
| 同上 | altitude_m | 十进制文本，有限 float，米 | 10 |
| radar_cfg.network / network-v1 | ip | IPv4 主机地址，四段十进制，不带多余前导零 | 192.0.2.10 |
| 同上 | mask | 高位连续为 1 的 IPv4 掩码，允许 /0 至 /32 | 255.255.255.0 |
| 同上 | gateway | 同网段的其他主机，0.0.0.0 表示无网关 | 192.0.2.1 |
| 同上 | port | 十进制整数，1 至 65535 | 6280 |
| radar_cfg.zone / zone-v1 | start_001deg、end_001deg | 输入 0 至 360 度，最多两位小数。保存为 0 至 36000 的整数，单位 0.01 度 | 35025、1000 |

每个文件一行，首项为版本，后续字段用空格分隔。当前表单初始值为位置全零、网络 127.0.0.1 / 255.0.0.0 / 0.0.0.0 / 6280、静默区未设置。样例取自 [离线演示](demo.cmake)，独立于这些默认值。网络配置不影响本机网卡。

### 离线配置包

JSON 文件最大 64 KB，根对象中 format 为字符串 radar-cfg-v1。position 包含 longitude、latitude、altitude_m，network 包含 ip、mask、gateway、port，zone 包含 start_deg、end_deg。所有字段值均为字符串，角度单位为度，静默区两项可同时为空。配置包不包含日志、任务或会话状态。

## 2. 查询与比较

`ConsoleService::inspect(ParameterGroup)` 为只读预览，不追加日志。`ConsoleService::query(ParameterGroup)` 返回 [QueryResult](comparison.h)。只读配置，追加一条查询摘要日志。

| 字段 | 含义 |
|---|---|
| code / summary | 退出码与查询摘要。file=loaded、missing、invalid-or-unreadable 对应成功、尚未保存、损坏或不可读 |
| fields[].name | 表格中的字段名 |
| current / saved / sample | 当前表单值、单独读出的文件值和对照值。断开时为固定样例，模拟连接期间为内存副本。缺失值用空字符串表示 |
| currentMatches / savedMatches | 分别与 sample 对比。可选布尔值，空表示不可比较，输出 n/a |
| different_fields | 至少一列明确不同的字段数，同一字段只计一次。缺值不算差异，需同时检查 file 状态 |

位置采用绝对误差 1e-5，另留 1e-12 浮点舍入余量。端口按整数值比较，地址和掩码按规范化输入文本比较，静默区按 0.01 度整数值比较。差异不改变配置，也不等同于查询执行失败。

## 3. 虚拟状态与频点

[StatusView](status_view.h) 是只读快照。link 来自虚拟连接，工作状态来自选定样例，选择样例不会改变工作任务。

| 字段 | 类型与说明 |
|---|---|
| link | disconnected、ready、waiting。断开时 radar 为空，状态区应清空旧值 |
| radar.work | 复用 proto::WorkState，当前样例覆盖 standby、search、track |
| rangeMeters / frequencyGHz | 无符号整数米 / double GHz。待机样例为 5000 米、15.80 GHz。搜索和跟踪时，范围只读样例按上报序号循环，不能据此推断设备能力 |
| deployed | 布尔，retracted 样例为 false，其他有数据样例为 true |
| faults | 4 个字节，先硬件后软件。fault 样例为 01 00 00 00，其余全零 |
| frequencyNotice() | 只返回“该版本协议未定义频点参数”的本地提示，不接受设置值，不写配置文件 |

## 4. 日志与异常

新日志格式为 `Unix秒 模式 类别 [等级] 消息`。模式为 `offline` 或 `udp`，表示程序运行模式。UDP 模式的日志在表格及导出中增加 `[UDP]` 前缀。历史查询会识别旧记录并将其等级标为 UNKNOWN。服务正常启动和结束时命令行写入 app 事件，帮助与历史查询除外。异常终止或日志文件不可写时不能保证退出记录。

| 字段 | 取值与说明 |
|---|---|
| group | app、position、network、zone、session、status、query、frequency |
| level | INFO 常规操作，WARN 校验失败、重试、断开样例或对比差异等，ERROR 超时、拒绝或文件错误等 |
| seq / retries / elapsed | 会话内请求序号、重试次数、虚拟毫秒数。序号不跨进程唯一 |
| HistoryQuery | group、contains、limit、level。按全部条件筛选，再取最近 1 至 1000 条，默认 20 条 |
| HistoryResult | status 为 ok、invalidQuery 或 readError。entries 按写入顺序排列，skipped 为格式异常行数 |
| 退出码 | 0 操作成功，2 参数错误，3 模拟失败，4 日志错误，5 配置文件错误 |

表单反馈 Feedback.field 为从 0 开始的错误字段序号，−1 表示无具体错误字段。窗口显示静默区角度时把百分之一度换算成度。

Qt 窗口在创建和正常退出时各调用一次 `started()`、`stopped(code)`。状态或对比读取成功时仍可能有 WARN，界面应根据结构化字段提示用户。
