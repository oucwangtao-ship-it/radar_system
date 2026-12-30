# D 配置端离线测试记录

## 离线模拟与配置包回归

在 `4dc017b` 主线副本中替换本分支的 console 后，VS 2022 v142、Qt 5.15.2、Debug 构建成功，含 radar_workbench。全量 CTest 17/17 通过。工作台仅做编译兼容检查，未做设备或多端联调。

- cfg_query 覆盖三页模拟值、固定样例及磁盘隔离、拒绝和超时不更新、中断与重连、连续缺失及恢复。
- cfg_window 覆盖应用、回读、网络地址显示、暂停与恢复、断链清空，以及 JSON 中文路径、精度保留、空静默区、越界值、未知版本、超长和损坏文件。文件选择和确认弹窗不由自动测试操作。

## 深色配置窗口回归

基线为主工程 `8368561`，使用 Windows、Qt 5.15.2、VS 2022 / v142、x64 Debug。构建目录与日常运行目录分离。

| 检查 | 结果 |
|---|---|
| 单独配置 console，打开 RADAR_CFG_GUI，筛选 cfg_ 测试 | 9/9 通过 |
| 根工程打开 RADAR_WITH_APPS 和 RADAR_CFG_GUI，全量 CTest | 17/17 通过 |
| console/demo.cmake 本地演示 | 17/17 通过 |

窗口测试覆盖五项状态、无效任务、断开时按钮禁用、填入样例不写盘、当前输入与保存值比对、校验错误高亮、日志筛选与 CSV 导出。检查 1190 × 870 下的底栏和 1024 × 700 下的横向布局，测试目录生成 `cfg-startup.png`、`cfg-window-preview.png`、`cfg-compact.png`。

#18 的报文长度与 #19 的入口修复来自基线。现有 cfg_live 仅使用本机回环虚拟端。本次未连接实际设备，未验证远端状态回显。公共协议测试源文件的 MSVC C4819 编码警告保留。

## Qt 基础窗口 · 2026-12-27（UTC+8）

Qt 主工程启用 `RADAR_CFG_GUI=ON` 后增加 [cfg_window](test_window.cpp)。Windows 使用原生 Qt 平台隐藏窗口运行，测试在临时目录内调用真实控件，核对业务反馈与保存值。覆盖模拟连接、成功及失败分支、日志筛选、错误输入、三个表单的读写、静默区单位转换和频点只读限制。运行后预览图位于 Qt 构建目录下的 `console/cfg-window-preview.png`。测试无需网络，也不打开用户日常的配置文件。

## 第六至第九阶段复测 · 2026-12-27（UTC+8）

| 阶段 | 新增检查 | 本轮实测 |
|---|---|---|
| 六 | 日志等级、正常业务启停、旧记录兼容、历史只读 | 独立构建 7/7 通过 |
| 七 | 状态与会话分离、故障回显、断开后清空 | 独立构建 7/7 通过 |
| 八 | 当前、磁盘、固定样例三列比对，缺失值和损坏文件 | 独立构建 8/8 通过 |
| 九 | 频点只读提示、拒绝参数、中文重启说明、全量回归 | 独立构建 8/8（1.85 s），Qt 主工程配置端 7/7（1.60 s） |

最终独立构建目录为 `build-d-offline`。默认独立程序和 Qt 主工程程序的 [demo.cmake](demo.cmake) 都通过 17/17 步。第 11 至 13 步分别发现位置 1 个差异、网络和静默区 0 个差异。第 14 至 17 步显示故障位 01000000、断开状态 data=unavailable、频点只读说明和对应的 WARN 记录。

这些结果验证了本地代码路径，固定对照样例没有经过仿真器收发。新增字段见[数据字典](DATA_DICTIONARY.md)。

**复测范围**　当前独立工程包含 7 组配置端测试和公共协议自测。新增 [cfg_query](test_query.cpp) 覆盖当前输入、文件回读和虚拟反馈对比。cfg_cli 新增启停和等级、只读状态、频点提示及异常输入验证。演示脚本扩展为 17 步。下方第 1 至 3 节保留早期版本的耗时和演示记录。

**早期基线**　2026-12-27（UTC+8），独立 Debug 构建 7/7 组通过，Qt 主工程配置端 6/6 组通过，演示脚本 10/10 步通过。主工程重复运行了同一批 D 模块测试，独立工程另含公共协议自测。两次结果不累加统计。

## 1. 测试条件

| 项目 | 本次记录 |
|---|---|
| 代码 | Branch-D，基线 591f17a 加工作区中的 console 源码及已启用的根工程入口。基线提交本身不包含本轮交付 |
| 工具 | Windows x64，VS 2022，v142，MSVC 19.29.30154.0，C++17，CMake 4.4.3 |
| 独立构建 | 新目录 `build-d-review`，CTest 总耗时 1.29 秒，报告 `build-d-review/results.xml` |
| 主工程 | Qt 5.15.2 MSVC2019 64 位套件，使用现有构建目录，CTest 总耗时 0.76 秒 |
| 环境隔离 | 本地虚拟数据、独立演示目录，无设备连接，无仿真器进程依赖 |

重新编译公共库的 `libs/protocol/tests/test_protocol.cpp` 时观察到 C4127（常量条件）与 C4819（字符编码）警告。公共协议测试通过，本次未改动该文件。

## 2. CTest 实测结果

| 测试组与入口 | 验证重点 | 独立工程 | 主工程 |
|---|---|---:|---:|
| [cfg_core](test.cpp) | 角度边界、跨零、非法输入、失败后保留原值 | 通过 0.07 s | 通过 0.02 s |
| [cfg_cli](test_cli.cmake) | 跨进程回读、退出码、日志错误与只读查询 | 通过 0.59 s | 通过 0.66 s |
| [cfg_settings](test_settings.cpp) | 经纬度和网络字段、重置、损坏文件 | 通过 0.10 s | 通过 0.02 s |
| [cfg_session](test_session.cpp) | 999/1000 ms、3999/4000 ms 边界，断开和旧反馈 | 通过 0.07 s | 通过 0.01 s |
| [cfg_history](test_history.cpp) | 按组及关键词筛选、同秒排序、异常行和上限 | 通过 0.07 s | 通过 0.01 s |
| [cfg_service](test_service.cpp) | 连续调用、服务内回读、日志即时可查、写入失败保护 | 通过 0.10 s | 通过 0.02 s |
| protocol | 主工程已有公共库自测 | 通过 0.05 s | 未选入本轮筛选 |

## 3. 原演示脚本前十步的实际观察

[demo.cmake](demo.cmake) 对退出码与输出内容同时断言。默认路径、显式指定新构建路径均通过。本轮新构建的日志位于 `build-d-review/Debug/demo-ffb892aeed/radar_cfg.log`，重跑时目录名会变化。

| 步骤 | 操作 | 实测结果 | 退出码 |
|---|---|---|---|
| 1–3 | 保存位置、提交越界经度、重新读取 | 拒绝 181，读回 112.123456、−34.5、10 | 0、2、0 |
| 4–5 | 保存并读取虚拟网络设置 | 读回 192.0.2.10、255.255.255.0、192.0.2.1、6280 | 0、0 |
| 6–7 | 保存并读取跨零角度 | 350.25° 和 10° 回读为 35025 和 1000 | 0、0 |
| 8 | 模拟中途收到反馈 | seq=1，重试 2 次，2500 ms 成功 | 0 |
| 9 | 模拟一直无反馈 | seq=1，重试 3 次，4000 ms 超时 | 3 |
| 10 | 查询最近一次超时 | 返回 event=timeout、retries=3、elapsed=4000ms | 0 |

这里的 2500 和 4000 毫秒是虚拟耗时。退出码 2 和 3 属于预期的异常分支。

## 4. 与课程验收用例的对应关系

以下用例均保留**待验收**状态。参照仓库[测试用例](../docs/test-cases.md)和[验收记录](../docs/acceptance.md)。

| 用例 | 已有本地证据 | 未覆盖内容 |
|---|---|---|
| TC-E2E-009 | 角度输入、跨零、文件回读 | 仿真器反馈与联动行为 |
| TC-E2E-010 | 位置校验、原文本回读 | 误差补偿、协议精度及仿真状态同步 |
| TC-E2E-011 | IPv4 校验、重启提示文字 | 批量模式协议验证及界面提示验收 |
| TC-E2E-012 | 虚拟重试时间、序号复用、超时与恢复 | 实际计时和仿真器联调 |
| TC-UI-004 | Qt 基础窗口四区离线联动、断开清空、频点只读提示 | 与仿真器的实时状态联调及正式交互验收 |
| TC-NFR-004 / AC-06 | 日志等级、正常业务启停、查询及时间戳 | 全链路关键事件及跨模块追溯 |
| AC-07 | 未测 | 高级功能不在本轮交付范围内，后续仅限非操作性展示 |

## 5. 复测

从仓库根目录运行以下 PowerShell 命令。本机已验证 JUnit 导出，若环境不支持可省略 `--output-junit results.xml`。

```powershell
cmake -S console -B build-d-review -G "Visual Studio 17 2022" -A x64 -T v142
cmake --build build-d-review --config Debug
ctest --test-dir build-d-review -C Debug --output-on-failure --output-junit results.xml
cmake "-DAPP=build-d-review/Debug/radar_cfg.exe" -P console/demo.cmake

$qt = "build/Desktop_Qt_5_15_2_MSVC2019_64bit"
cmake --build $qt --config Debug --target radar_cfg test_cfg test_settings test_session test_history test_service test_query test_window
ctest --test-dir $qt -C Debug -R "^cfg_" --output-on-failure
```

主工程命令使用本机已配置的 Qt Creator 构建路径。其他电脑需改为各自的构建目录。
