# 目标打击界面模块（任务 7 · `ui/strike/`）

> 主责：E（交互与测试）
> 规范依据：`docs/strike-ui-spec.md`
> 对应测试用例：`TC-UI-005`、`TC-UI-006`、`TC-UI-007`、`TC-NFR-004`

## 模块定位与职责边界

本目录属于 E 的分工目录 `ui/`，主责**课程任务 7（目标打击界面与交互）**，提供可独立运行的 Qt 5 目标打击控制台（`radar_strike_ui`）以及可复用的 `radar::ui::StrikeWidget` 控件库（`strike_ui_lib`）：

- **接口解耦**：界面仅依赖 `strike_types.h` 中的 `IStrikeBackend` 与数据结构，不直接拼接或解析 UDP 字节；
- **模拟桩说明（联调占位，不越权替代队友模块）**：
  - `MockStrikeBackend`：模拟 B/D 的 8 批目标态势、贪心分组与打击回执；
  - `RadarPpiWidget`：独立演示/联调占位用的模拟 PPI 态势预览圆盘（用于验证任务 7“点击态势目标 → 联动右侧打击面板”闭环，**并非任务 4 正式显示端**）；
- **后续联调接入**：待 B（`sim/`）、C（`display/`）、D（`console/`）就绪后，直接实现 `IStrikeBackend` 适配器并将 `StrikeWidget` 嵌入 C 的真实显示端主界面，替换上述模拟桩即可。

## 独立构建与自测

```powershell
cmake -S ui/strike -B build/strike -A x64 -DCMAKE_PREFIX_PATH="<你的 Qt5 套件根目录>"
cmake --build build/strike --config Debug

# 运行逻辑自测（需将 Qt bin 加入 PATH）
$env:PATH = "<你的 Qt5 套件根目录>\bin;" + $env:PATH
ctest --test-dir build/strike -C Debug --output-on-failure

# 启动图形界面
.\build\strike\Debug\radar_strike_ui.exe
```

## 审计日志

界面所有分组、取消确认、下发回执、容量拦截、断链与目标丢失事件均同步逐行刷盘至当前工作目录的 `strike_audit.log`。
