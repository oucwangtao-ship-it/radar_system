# D 配置端设计说明

**交付范围**　`radar_cfg` 在本地完成参数校验、保存、回读、虚拟会话和日志查询。运行时无需启动其他程序。界面成员可以直接链接 `cfg_core`。演示方法见[交付清单](HANDOFF.md)，验证结果见[测试记录](TEST_REPORT.md)。

## 1. 模块职责

| 入口或组件 | 维护的数据与职责 | 代码 |
|---|---|---|
| Qt 窗口 | 管理控件、样例选择、表单回填、日志筛选和对比高亮 | [窗口](config_window.cpp)、[表单](parameter_panel.cpp) |
| 命令行 | 解析参数，显示结果并返回退出码 | [main.cpp](main.cpp)、[session_demo.cpp](session_demo.cpp) |
| ConsoleService | 持有三套配置和一个虚拟会话，统一业务反馈与日志 | [接口](console_service.h)、[实现](console_service.cpp) |
| Store | 校验角度，复用主工程的 SilenceZonePayload 结构 | [config.cpp](config.cpp) |
| LocalConfig | 共用文件保存、读取、校验失败保护 | [local_config.h](local_config.h) |
| PositionSpec / NetworkSpec | 各自负责字段格式和范围 | [位置](position_config.cpp)、[网络](network_config.cpp) |
| VirtualSession | 维护连接状态、请求序号、重试计数和虚拟耗时 | [virtual_session.cpp](virtual_session.cpp) |
| StatusView / QueryResult | 虚拟状态展示、三列参数对照 | [状态](status_view.cpp)、[对比](comparison.cpp) |
| HistoryResult | 提供结构化的查询结果、跳过行数和读取状态 | [history.h](history.h)、[history.cpp](history.cpp) |

依赖方向为命令行或 Qt 窗口 → ConsoleService → 配置对象、虚拟会话与本地文件。静默区和状态样例分别复用 `libs/protocol` 的 SilenceZonePayload 和 WorkState。位置和网络参数用本地文本表示，未定义任何新协议字段。构建不引用 `ieye_a`。

## 2. 一次保存如何完成

以经度 112.123456、纬度 −34.5、海拔 10 米为例。

1. 界面或命令行将三个字符串交给 `setPosition(fields, true)`。服务复制现有配置，在副本上校验数值是否有效及经纬度是否越界。
2. 校验成功后保留输入文本，避免重新格式化引入精度变化。文件中写入 `position-v1 112.123456 -34.5 10`。
3. 先写同目录临时文件，关闭并检查写入结果，再替换目标文件。只有保存成功才更新服务内的当前值。再次提交经度 181 时返回 2，上次有效值仍可回读。
4. 服务追加操作结果并刷新日志。写日志和写配置是两个步骤。若配置保存成功后日志写入失败，返回 4，此时需要回读配置核对最终值。

| 业务 | 文件与版本 | 重要边界 |
|---|---|---|
| 位置 | `radar_cfg.position` · `position-v1` | 经度 ±180°、纬度 ±90° 均含端点。海拔为有限 float，可为负 |
| 网络 | `radar_cfg.network` · `network-v1` | 四段 IPv4、连续掩码、同网段其他主机作网关或 0.0.0.0、端口 1 至 65535 |
| 静默区 | `radar_cfg.zone` · `zone-v1` | 0 至 360°，至多两位小数。以 0.01° 为单位保存整数，允许跨零 |

服务实例中的预览值可继续读取。命令行每次启动新实例，跨进程读取需显式保存并加载。各文件相互独立，工作目录应固定。临时文件使用固定名称，同一目录不支持多进程并发保存。

## 3. 虚拟会话状态

| 当前状态 | 事件 | 结果 |
|---|---|---|
| 未连接 | 开始请求 / 连接 | 前者返回 offline，后者进入就绪 |
| 就绪 | 开始请求 | 生成新序号，计数清零，进入等待 |
| 等待 | 再次开始请求 / 序号不匹配 | 返回 busy / ignored，保留原请求 |
| 等待 | 第 1、2、3 秒仍无反馈 | 每次生成一个 retry 事件，序号保持不变 |
| 等待 | 匹配的成功或拒绝反馈 | 返回 success 或 rejected，回到就绪 |
| 等待 | 达到第 4 秒 | 返回 timeout，回到就绪 |
| 等待 | 手动断开 | 取消请求，进入未连接，停止计时 |

时间由 `advance(delta)` 推进。一次传入 2500 毫秒会依次生成两次重试事件。最后一次重试后仍有 1 秒反馈窗口。若先推进到 4000 毫秒再传入反馈，该反馈按迟到处理。整个过程只生成本地事件。

## 4. 日志和界面约定

日志按追加顺序记录 Unix 秒、offline、类别、等级和消息。会话事件另含场景名称，请求相关事件含序号、重试次数和虚拟耗时。序号在新会话里重新计数，不能作为跨进程唯一标识。

查询按类别和关键词筛选后保留最近 N 条，默认 20 条，上限 1000 条。文件按行扫描，查询耗时随文件长度增长。缺失文件返回空结果，格式损坏行单独计数，文件不可读返回 readError。当前未实现日志轮转。

Qt 侧建议在同一窗口内复用一个服务实例。先检查 `logOk()`，依据反馈码或事件类型更新状态，避免解析英文提示文字。具体方法见 [README](README.md) 和 [服务测试](test_service.cpp)。
