cmake_minimum_required(VERSION 3.20)
project(radar_system LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 源码里有中文注释，MSVC 必须显式指定 UTF-8，否则会报 C4819
if (MSVC)
    add_compile_options(/utf-8 /W4)
endif()

enable_testing()

add_subdirectory(libs/protocol)

# 成员 A 的独立协议实现：接入根构建与 CI，让 ieyea_protocol_unit / ieyea_retry_unit
# 共 336 条断言随 ctest 一起跑；同时给协议内核测试打开编译期布局交叉校验，
# 防止 DEF-005 / CR-009 那种双实现字节分叉复发。
add_subdirectory(ieye_a)
target_include_directories(test_protocol PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/ieye_a)
target_compile_definitions(test_protocol PRIVATE IEYE_A_CROSS_CHECK)

# Qt 应用。只用 Core + Network 的（仿真器/配置端）不依赖 Widgets，
# 依赖 Widgets 的（显示端）到那一步再单独加组件。
option(RADAR_WITH_APPS "构建 Qt 应用（需要 Qt5）" ON)

if (RADAR_WITH_APPS)
    find_package(Qt5 5.15 REQUIRED COMPONENTS Core Network Widgets)
    # E 的任务 7 打击控件库：提供 IStrikeBackend / StrikeWidget，
    # B 的威胁排序与真态势适配器编译期直接对齐这里的类型契约
    add_subdirectory(ui/strike)
    add_subdirectory(sim)
    # C 的显示端：独立进程 radar_display，收 0x3001/0x3002 画 PPI
    add_subdirectory(display)
    # D 的配置端：radar_cfg，本地参数校验、虚拟会话与日志查询
    add_subdirectory(console)
    # 一体化综合工作台：单窗口融合显示/配置/打击，向用户隐藏内部通信
    add_subdirectory(workbench)
endif()
