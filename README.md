# iEye 雷达系统 · 成员 A 工作区

> 角色：架构与协议负责人　目录归属：`common/`、`tests/`、`ci/`
> 一句话：**先把"报文契约"钉死，让 B/C/D 能同时开工，然后转做集成与发布。**


## 我的完成度看板

| 块 | 状态 | 说明 |
|---|---|---|
| 帧头 + 10 类报文体 | ✅ 可交 | `protocol.h`，`static_assert` 锁定布局 |
| 编解码 / 和校验 / CRC-16 | ✅ 可交 | 307 项断言 |
| ACK seq 回填 / 超时重发 1s×3 | ✅ 可交 | 29 项断言 |
| 编解码单测 + 时序单测 | ✅ 可交 | `ctest` 两条用例 |
| 端到端自测（C++ ↔ Python 对端） | ✅ 可交 | 证明字节真能被别人读懂 |
| CI（编译 + 单测 + 冒烟） | ✅ 可交 | `.github/workflows/ci.yml` |
| 发布打包脚本 | ✅ 可交 | `ci/package.sh` 产出 tar.gz + 发布说明 |
| 协议解读 + 数据字典 | 🟡 V0.2 | 8→10 条差异**等组内表决**才算定稿 |
| 集成版本 V0.9 / V1.0 | ⛔ 做不了 | 需要 B/C/D 的代码才能集成 |
| 需求变更裁决 | ⛔ 做不了 | 课程中途才出现，模板已备好 |
| 答辩 / 演示 | ⛔ 做不了 | 时间未到 |

**结论**：A 能独立完成的部分已经全部做完，剩下 3 项必须等外部条件。

## 目录

```
iEye-radar/
├── common/include/protocol.h        # 协议"宪法"：帧头 + 全部报文体 + 偏移断言
├── common/include/packet_codec.h    # 打包/解包/校验 API（B/C/D 只调用这个）
├── common/src/packet_codec.cpp      # 和校验、CRC-16/MODBUS、帧头解析、hexdump
├── tests/test_protocol.cpp          # 307 项断言的编解码单测
├── tools/pack_demo.cpp              # 造一条 0x3001，打印 + 可 UDP 发送
├── common/include/retry_channel.h   # 超时重发状态机（1 s × 3 次）
├── tests/test_retry.cpp             # 时序单测（ACK seq 回填 / 重发时间轴）
├── tools/udp_peer.py                # Python 假对端，独立验证字节是否合规
├── ci/package.sh                    # 发布打包（版本号 + 发布说明 + tar.gz）
├── .github/workflows/ci.yml         # push 自动编译 + 单测 + 端到端冒烟
└── docs/
    ├── 协议解读与数据字典.md         # 课程任务 1 交付物（V0.2）
    ├── 模板-项目日志.md              # 课程要求 4
    └── 模板-需求变更记录表.md        # 课程任务 8
```

## 编译与验收（4 条命令）

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j4
./build/test_protocol                     # 期望：307 passed, 0 failed
./build/test_retry                        # 期望：29 passed, 0 failed
ctest --test-dir build --output-on-failure  # 一把跑完两条用例
./build/pack_demo                         # 打印 142 字节 0x3001 帧 + 解析结果
```

端到端联调（证明"发出去的字节别人真能读懂"）：

```bash
python3 tools/udp_peer.py 8888 &          # 终端 1：假指挥中心
./build/pack_demo crc 127.0.0.1:8888      # 终端 2：雷达发一帧
```

对端应打印出 `批号=101 距离=3200.5m 方位=45.0° ...`，与发送端一致。

## 迭代节奏提醒

`分工表.md` 写的是 12/02 立项、12/04 帧头冻结。**今天已是 12/20**，
若你从现在开始，按下面顺序压到 5 天，不要照抄 S1–S2 的原排期。

## 打一个可提交的包

```bash
chmod +x ci/package.sh && ./ci/package.sh 0.9.0
# 产出 dist/iEye-radar-0.9.0.tar.gz：bin + include + docs + 发布说明
```

## 你的施工顺序（A 专用）

| 步 | 做什么 | 完成标志 |
|---:|---|---|
| 1 | 把 `protocol.h` 的 `static_assert` 全部跑通，编译 0 warning | `test_protocol` 第 [1] 组全绿 |
| 2 | 把差异清单 8 条发到组群，逐条要"同意/反对" | 每条都有结论，记进数据字典第 6 节 |
| 3 | 确定校验方案（建议 CRC-16/MODBUS），广播给 B/C/D | 四人回复确认，写进数据字典第 5 节 |
| 4 | 建 Git 仓库 + 目录骨架 + `main` 保护分支 + CI 跑 `test_protocol` | 任何人 push 后 CI 自动编译+单测 |
| 5 | 打 tag `protocol-v0.1`，通知 B/C/D 可以开始引用 | 三人各跑通一次 `pack_demo` |
| 6 | 联调环境：把 IP/端口做成配置项，不写死 192.168.10.10 | 改配置文件即可换端点 |
| 7 | 集成期：每迭代出 V0.9/V1.0 集成包 + 发布说明 | 周五能演示 |

## 三条最容易翻车的地方

1. **别用默认对齐**。`#pragma pack(1)` 少写一次，0x3001 会从 142 字节变成 152 字节，
   而 `total_len` 字段却是对的 —— 对端只在"校验失败"上报错，极难定位。
   所以所有结构体都配了 `static_assert(sizeof(...) == N)`。
2. **别让业务代码自己拼字节**。B 想发航迹就调 `encodePacket(ctx, kMsgTrack, body)`，
   想加字段必须找 A。否则协议会在两周内长出五个版本。
3. **校验范围一定要写进文档**。brief 没定义，如果口头说了没落纸，
   B 算 [0, len-1)、C 算 [0, len-2)，联调会烧掉整整一天。

## 与其他角色的接口

| 谁 | 怎么用你的东西 | 你欠他们什么 |
|---|---|---|
| B 仿真 | `#include "protocol.h"` + `encodePacket` | 帧头、0x3001/0x3002 结构体、seq/计数分配 |
| C 显示 | `decodeHeader` + `peekMsgId` + `decodePacket` | 长度自检、校验通过性判断 |
| D 配置 | `encodePacket` × 命令 + 超时重发封装 | 命令报文体、`TxContext` 的 seq 语义 |
| E 测试 | 调用 `test_protocol` 的用例思路 | 每个报文的整包长度表（数据字典第 3 节） |

> `common/` 刻意**不依赖 Qt**：纯 C++17，任何单测、任何命令行工具都能链接。
> UI 层（C/E）自己去引 Qt，不要把 `QString` 漏进协议库。
