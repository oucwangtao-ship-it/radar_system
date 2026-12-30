# D 配置端 radar_cfg

`radar_cfg` 提供 Qt 5.15 窗口和命令行两种入口。默认离线，不建立网络连接、不更改系统网卡。主工程保留显式指定远端的 UDP 模式，以下演示一律使用离线入口。静默区沿用主工程 `libs/protocol` 的结构，位置与网络表单只用于本地文件和离线模拟。

[数据字典](DATA_DICTIONARY.md) · [设计说明](DESIGN.md) · [测试记录](TEST_REPORT.md) · [交付清单与答辩演示](HANDOFF.md)

已按下方命令完成独立构建后，可从仓库根目录运行 `cmake -P console/demo.cmake`，自动检查 17 步离线操作。每次演示使用独立目录。

## 窗口入口与 Issue #34 复测

- 无参数或仅传入 `--gui` 时打开八页离线界面。导入 JSON 后先对比，点击“应用所选配置”才替换保存值。当前草稿未保存时无法应用。快照仅在本次运行内有效。
- 普通离线会话从零计时，通信图按本地模拟上报、应用和回读的消息次数统计，单位为次/s。左上角可切换演示模式，显示预设时长、示例曲线和带“[示例]”的日志。切换模式会重新连接，保留草稿和保存值。两种模式共用同一份本地配置，演示时保存也会写盘。日志列表按模式分开，CSV 包含会话编号和运行模式。
- “保存参数”只保存本组。下次启动从 Qt 用户本地数据目录的 offline.json 加载，鼠标停在文件名上可查看路径。主文件损坏时先尝试 .bak，均不可用则提示并加载默认值。再次保存时另存损坏的原文件。关闭窗口可保存全部、放弃或取消。选择“配置文件”页的“内置默认配置”可恢复默认值。
- “模拟回读”读取单独的本机虚拟副本。首次启动时副本采用默认值。保存后先回读查看差异，再点“应用至虚拟端”并回读核对。“虚拟会话”页可模拟差异或超时，失败时保留上次有效值。退出后虚拟副本不会保留。
- 传入 `--classic` 可复测经典离线窗口。导入确认框默认选择“取消”，按 Esc 也会取消。日志列表会复用已有行。
- 联调窗口只接受单个有效的 `--remote IPv4:端口`，例如本机回环 `--gui --remote 127.0.0.1:26389`。断开后重新绑定，目标应保持为原地址和端口。无效、重复或缺失目标返回 2。绑定成功只代表本地端口就绪。
- 仅接受当前目标地址、端口、序号和命令号都匹配的应答。结果 0 表示“仅收到”，对应 `LiveEvent::Kind::received`。命令行收到该应答后退出码为 0，不代表已执行。负数表示拒绝。首发至应答的耗时按实际毫秒计，极快的回环响应仍可能显示 0 ms。

## 经典窗口速览

- 顶部显示当前模式与地址。雷达标识为装饰动画，可在右下角关闭。五项状态在离线会话连接后显示，断开时清空。UDP 本地绑定不代表设备在线，未接入状态回显时读数留空。
- 参数区对照当前草稿、磁盘值、虚拟样例。离线可点击“填入样例”，只改当前页输入。选择“校验并对比”查看橙色差异，修改输入后旧高亮自动清除。频点按协议保持只读。
- 在日志区选择等级和类别，输入关键词并按回车。点击“导出 CSV”将表内结果（最多 100 条）写入底部所示工作目录，文件名含时间及随机后缀。点击“重置筛选”恢复全部记录。
- 示例数据来自 [console_service.h](console_service.h) 和 [status_view.cpp](status_view.cpp)。窗口配色、图标和扫描动效见 [dashboard.cpp](dashboard.cpp)。

## 经典窗口离线演示与恢复

1. 选择“模拟连接”。“运行演示”可以切换任务样例，搜索或跟踪时每秒轮播一次虚构的范围读数。点击“暂停上报”模拟缺失，三次以内可以恢复，连续缺失三次将断开并清空状态。
2. 修改位置、网络或静默区的任意一页。上方“模拟结果”同时用于任务演示和“模拟应用”。成功才会更新本页的模拟副本，失败保留原值。整个过程只在当前进程内执行。
3. 修改输入后点击“回读到表单”，可取回上一次成功应用的模拟值。重连仍保留这些值，重启程序后恢复固定样例。“填入样例”始终使用初始样例。“读取”和“保存配置”只处理本页磁盘文件。
4. 底部“导出配置”将三页当前输入保存为 JSON。导入时先校验全部字段，再请求确认替换三页输入。不会自动写入三份配置文件，也不会改变模拟副本或开启会话。静默区允许两个角度同时留空。

## 在 Qt Creator 里运行

打开仓库根工程，使用 Qt 5.15.2 MSVC2019 64bit 套件重新运行 CMake。在“项目 → 运行”选择 **radar_cfg**，清空旧命令行参数或只填 `--gui`，按 Ctrl+R。要复现下方经典窗口操作，请填写 `--classic`。选择 test_window 会执行窗口测试。

- 主工程默认启用窗口。若单独打开 `console/CMakeLists.txt`，请将 CMake 选项 `RADAR_CFG_GUI` 设为 ON 并使用 Qt 套件。独立命令行构建默认不需要 Qt。
- “模拟连接”只启动本地会话。选择任务样例和模拟结果，点击“运行演示”。成功更新状态，拒绝或超时保留上次样例，断开清空状态。虚拟时间不产生真实等待。
- 参数区按页操作。保存会替换该页工作目录中的配置文件。读取会用磁盘值替换本页输入。重置、清空和校验对比不改写文件。静默区表格统一用度显示。
- 操作日志按新到旧显示最近 100 条匹配记录，悬停查看完整文本。窗口底部显示实际工作目录。若 GUI 启动目录不可写且没有旧日志或配置，会改用 Qt 的 AppLocalDataLocation 用户数据目录，原文件不会迁移。Qt Creator 和 PowerShell 需要使用相同工作目录才能读取同一份配置。
- 仍可在命令行参数中填入 `--position 112.123456 -34.5 10 --save` 等命令。带这些参数时只执行对应操作并退出。

在仓库根目录也可以这样构建和运行带窗口的版本。

```powershell
cmake -S . -B build-d-gui -G "Visual Studio 17 2022" -A x64 -T v142 "-DCMAKE_PREFIX_PATH=D:/QT/5.15.2/msvc2019_64" -DRADAR_CFG_GUI=ON
cmake --build build-d-gui --config Debug --target radar_cfg
.\build-d-gui\console\Debug\radar_cfg.exe --gui
```

Windows 构建会把 Qt Core、Gui、Widgets 和平台插件复制到程序目录。保留相邻 DLL 和 platforms 子目录。Debug 版本仅供开发机调试。

## 独立命令行构建与测试

在仓库根目录使用 PowerShell 执行以下命令。

```powershell
cmake -S console -B build-d-offline -G "Visual Studio 17 2022" -A x64 -T v142 -DRADAR_CFG_GUI=OFF
cmake --build build-d-offline --config Debug
ctest --test-dir build-d-offline -C Debug --output-on-failure
Set-Location build-d-offline
.\Debug\radar_cfg.exe --help
```

## 离线操作示例

以下命令在上面的构建目录中运行。普通输入只预览，`--save` 会替换对应配置文件。参数不合法时保留原文件。

```powershell
.\Debug\radar_cfg.exe --position 112.123456 -34.5 10 --save
.\Debug\radar_cfg.exe --position --load
.\Debug\radar_cfg.exe --network 192.0.2.10 255.255.255.0 192.0.2.1 6280 --save
.\Debug\radar_cfg.exe --network --load
.\Debug\radar_cfg.exe --network --reset
.\Debug\radar_cfg.exe --position --reset --save
.\Debug\radar_cfg.exe 350.25 10 --save
.\Debug\radar_cfg.exe --load
.\Debug\radar_cfg.exe 1 2 --fail
```

| 设置 | 字段顺序及校验 | 工作目录中的文件 |
|---|---|---|
| 位置 | 经度 −180 到 180 度，纬度 −90 到 90 度，海拔为有限 float（米），允许负值 | radar_cfg.position |
| 网络 | 主机 IPv4、连续子网掩码、同网段其他主机作为网关、端口 1 到 65535 | radar_cfg.network |
| 静默区 | 顺时针起止角，允许跨零，0 到 360 度，最多两位小数。回读单位为 0.01 度，相同端点原样保留 | radar_cfg.zone |

位置和网络的 `--reset` 只预览默认值，追加 `--save` 才写入。位置默认全零，网络默认 127.0.0.1、255.0.0.0、0.0.0.0、6280。网关 0.0.0.0 表示不启用网关。IPv4 每段用十进制且不带多余前导零。/31、/32 不排除首尾地址。协议中“IP 配置需下电重启生效”只作为提示，本程序不操作设备。静默区的 Store::reset() 只清空内存。

日志追加到工作目录下的 `radar_cfg.log`，记录 Unix 秒时间戳、类别和反馈。退出码 0 成功、2 参数错误、3 模拟失败、4 日志错误、5 配置文件错误。

## 测试范围

`cfg_core` 覆盖静默区，`cfg_settings` 覆盖位置和网络校验、重置及损坏文件保护，`cfg_cli` 检查跨进程回读、日志与退出码。对应 TC-E2E-010、011 中的本地参数部分。未验证仿真器联调、误差补偿、设备反馈或 UI 验收。

## 虚拟连接和超时演示

在 Qt Creator 选择 `radar_cfg`，把下表中的参数填入运行配置。每次启动新建一个会话，自动模拟连接和一次本地请求。无需运行仿真器。

| 命令行参数 | 预期反馈 | 退出码 |
|---|---|---|
| `--simulate success` | 100 毫秒后成功 | 0 |
| `--simulate recover` | 第 1、2 秒重试，2.5 秒收到成功反馈 | 0 |
| `--simulate timeout` | 第 1、2、3 秒重试，第 4 秒超时 | 3 |
| `--simulate reject` | 100 毫秒后收到拒绝反馈，到此结束 | 3 |
| `--simulate disconnect` | 第 1 秒重试，1.5 秒断开并取消等待 | 3 |

程序立即输出整个过程。日志里的 `elapsed` 是虚拟耗时，行首是实际记录时间。同一请求的 `seq` 固定，`retries` 不包含首次请求。上述失败场景返回 3 属于预期行为。

`VirtualSession` 独立于命令行和 Qt。调用 `connect()` 后可用 `start()` 创建一次虚拟请求。通过 `advance()` 推进时间，`respond()` 接收模拟反馈，`disconnect()` 取消等待。同一时刻只允许一个待处理请求。超时或收到反馈后回到就绪状态。重复、迟到、序号不匹配的反馈均被忽略。

`cfg_session` 测试虚拟时间边界及状态变化，`cfg_cli` 测试场景输出和日志。这里只覆盖 TC-E2E-012 的本地逻辑，没有进行网络收发或真实计时验收。

## 只读状态和参数对比

Qt Creator 中选择 radar_cfg，每次取下面一行作为命令行参数。保持同一工作目录。

```text
--status standby
--status fault
--status offline
--position 112.123456 -34.5 10 --save
--query position --preview 1 -34.5 10
--query network
--query zone --preview 350.25 10
--frequency
--history --group app --limit 4
--history --level WARN --limit 5
```

状态样例还支持 search、track 和 retracted，默认 standby。只展示固定数据。频点仅返回本地提示，禁止传入数值。

对比列为 current（当前输入）、saved（文件）、sample（虚拟反馈）。不带 --preview 时使用本次启动的表单默认值，静默区初始为空。以上位置示例的经度 current=1 与 sample 不同，saved=112.123456 与 sample 相同。查询不会改写任何配置文件。字段及比较规则见[数据字典](DATA_DICTIONARY.md)。

## 查询历史

在同一个工作目录运行，或把 `--history` 开始的部分填入 Qt Creator 的命令行参数。

```powershell
.\Debug\radar_cfg.exe --history
.\Debug\radar_cfg.exe --history --group session --contains "event=timeout" --limit 5
.\Debug\radar_cfg.exe --history --group network --contains "invalid port"
```

默认展示最近 20 条。类别可选 app、zone、position、network、session、status、query、frequency。可用 --level 筛选 INFO、WARN、ERROR 或旧日志 UNKNOWN。关键词在消息正文中区分大小写，条数可设为 1 到 1000。按文件顺序筛选，再保留最后 N 条。时间以 Unix 秒展示。查询不会创建或追加日志。没有文件或匹配项时显示 No matching records。格式错误的行会被跳过并统计，无法读取文件时返回 4。

## 给 E 的 Qt 对接说明

现有界面见 [config_window.cpp](config_window.cpp) 和 [parameter_panel.cpp](parameter_panel.cpp)。界面目标链接 `cfg_core`，包含 `console_service.h`。把一个 `radar::cfg::ConsoleService` 实例作为窗口成员，在同一线程复用。保持工作目录固定。每次操作后检查 `logOk()`，日志写入失败时提醒用户核对当前值。

```cpp
#include "console_service.h"

radar::cfg::ConsoleService service;
auto feedback = service.setPosition({"112.123456", "-34.5", "10"}, true);
if (feedback.code == 0) {
    auto values = service.position();
    // values 按经度、纬度、海拔排列，供表单回填。
}
auto history = service.history({"position", "", 10});
```

| 界面操作 | 调用 |
|---|---|
| 位置与网络 | setPosition / setNetwork，第二个参数为 true 时保存。loadPosition / loadNetwork 回读，resetPosition / resetNetwork 恢复默认值 |
| 静默区 | setZone(起点, 终点, 是否保存, 是否模拟失败)，loadZone() 回读，zone() 返回可选值 |
| 虚拟连接 | connect、disconnect 和 state。start 返回含序号的事件，advance 接收毫秒增量，respond 接收序号和是否成功 |
| 日志表格 | ConsoleService::history 返回 status、entries 和 skipped。每条记录含 timestamp、group、message、level 和 udp 模式标识 |

配置操作返回 Feedback，code 为 0 表示成功，message 可作提示。校验或配置文件写入失败时保留上次有效值。虚拟会话返回事件，可用 ConsoleService::describeEvent 转为文字。仅查询日志时直接使用静态 history 方法，无需创建服务实例。

`cfg_history` 检查筛选、条数与异常行。`cfg_service` 验证窗口连续操作、写入失败保护和即时回读。上述接口只处理本地仿真数据。
