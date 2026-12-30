set(CMAKE_AUTOMOC ON)

# 一体化综合工作台：单进程单窗口，内部封装雷达仿真内核与回环通信，
# 复用显示端视图、配置端命令链路与打击端控件；不暴露任何端口/报文/重发界面。
add_executable(radar_workbench WIN32
    main.cpp
    workbench_window.cpp
    workbench_window.h
    ${CMAKE_SOURCE_DIR}/display/view/ppi_widget.cpp
    ${CMAKE_SOURCE_DIR}/display/view/status_strip.cpp
    ${CMAKE_SOURCE_DIR}/display/view/target_table.cpp
)
target_include_directories(radar_workbench PRIVATE
    ${CMAKE_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/console)
target_link_libraries(radar_workbench PRIVATE
    radar_sim_core
    display_core
    strike_ui_lib
    live_strike_backend
    cfg_live
    Qt5::Widgets
    Qt5::Network
)
