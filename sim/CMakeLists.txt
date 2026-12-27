set(CMAKE_AUTOMOC ON)

# 状态机核心独立成静态库，便于不启网络地单测 0x1005 跟踪命令参数
add_library(radar_sim_core STATIC
    radar_sim.cpp
)
target_link_libraries(radar_sim_core PUBLIC protocol Qt5::Core)

add_executable(radar_sim
    main.cpp
)

# protocol 是只读依赖：任何三端共用的字节处理都不许在 sim 里重写
target_link_libraries(radar_sim PRIVATE radar_sim_core Qt5::Core Qt5::Network)

add_executable(test_track_command
    test_track_command.cpp
)
target_link_libraries(test_track_command PRIVATE radar_sim_core)
add_test(NAME track_command_unit COMMAND test_track_command)

# 任务 5 威胁排序 V0.1：直接产出 E 的 radar::ui::ThreatScoredTarget
add_library(threat_ranking STATIC
    threat_ranking.cpp
)
target_include_directories(threat_ranking PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../ui/strike
)
target_link_libraries(threat_ranking PUBLIC protocol Qt5::Core)

# 真态势适配器：实现 E 的 IStrikeBackend 契约，分组/下发委托 strike_logic
add_library(live_strike_backend STATIC
    live_strike_backend.cpp
)
target_include_directories(live_strike_backend PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(live_strike_backend PUBLIC
    threat_ranking
    strike_logic
    Qt5::Core
    Qt5::Network
)

# B 真态势 + E 打击界面联调入口
add_executable(radar_strike_live
    live_strike_main.cpp
)
target_link_libraries(radar_strike_live PRIVATE
    live_strike_backend
    strike_ui_lib
    Qt5::Widgets
)

add_executable(test_threat_ranking
    test_threat_ranking.cpp
)
target_link_libraries(test_threat_ranking PRIVATE live_strike_backend)
add_test(NAME threat_ranking_unit COMMAND test_threat_ranking)

if (MSVC)
    # fopen / localtime 在 MSVC 上会报 C4996 弃用警告，日志模块有意使用它们
    target_compile_definitions(radar_sim PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
