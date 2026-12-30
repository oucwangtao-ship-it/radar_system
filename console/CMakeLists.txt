cmake_minimum_required(VERSION 3.20)
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    project(radar_cfg LANGUAGES CXX)
    enable_testing()
    if(MSVC)
        add_compile_options(/utf-8 /W4)
    endif()
    add_subdirectory(../libs/protocol protocol)
endif()

add_library(cfg_core
    config.cpp config.h local_config.h
    position_config.cpp position_config.h
    network_config.cpp network_config.h
    virtual_session.cpp virtual_session.h
    history.cpp history.h
    status_view.cpp status_view.h
    comparison.cpp comparison.h
    console_service.cpp console_service.h
)
target_link_libraries(cfg_core PUBLIC protocol)
target_compile_features(cfg_core PUBLIC cxx_std_17)
target_include_directories(cfg_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
add_executable(test_cfg test.cpp)
target_link_libraries(test_cfg PRIVATE cfg_core)
add_test(NAME cfg_core COMMAND test_cfg)

# 在 Qt Creator 中显示交付材料，构建时不运行演示。
set(cfg_docs README.md DESIGN.md TEST_REPORT.md HANDOFF.md DATA_DICTIONARY.md demo.cmake)
set_source_files_properties(${cfg_docs} PROPERTIES HEADER_FILE_ONLY TRUE)
add_executable(radar_cfg main.cpp session_demo.cpp session_demo.h ${cfg_docs})
target_link_libraries(radar_cfg PRIVATE cfg_core)

# 主工程默认带窗口，独立测试可显式关闭 Qt。
option(RADAR_CFG_GUI "构建配置端 Qt 窗口" ${RADAR_WITH_APPS})
if(RADAR_CFG_GUI)
    find_package(Qt5 5.15 REQUIRED COMPONENTS Widgets Network Svg)
    add_library(cfg_widgets config_window.cpp config_window.h parameter_panel.cpp dashboard.cpp dashboard.h
        profile.cpp profile.h simulation.cpp simulation.h simulation_graphs.h simulation_graphs.cpp lucide.inc
        simulation_window.h simulation_window.cpp simulation_ui.h simulation_dashboard.cpp simulation_editor.cpp simulation_style.h LUCIDE-LICENSE.txt)
    target_link_libraries(cfg_widgets PUBLIC cfg_core Qt5::Widgets Qt5::Network Qt5::Svg cfg_live)
    target_link_libraries(radar_cfg PRIVATE cfg_widgets)
    target_compile_definitions(radar_cfg PRIVATE RADAR_CFG_GUI)

    # Windows 下让命令行和离屏测试也能直接找到 Qt。
    if(WIN32)
        add_custom_command(TARGET radar_cfg POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_FILE:Qt5::Core>" "$<TARGET_FILE:Qt5::Gui>" "$<TARGET_FILE:Qt5::Widgets>" "$<TARGET_FILE:Qt5::Network>" "$<TARGET_FILE:Qt5::Svg>"
                "$<TARGET_FILE_DIR:radar_cfg>"
            COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:radar_cfg>/platforms"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_FILE:Qt5::QWindowsIntegrationPlugin>"
                "$<TARGET_FILE_DIR:radar_cfg>/platforms" VERBATIM)
    endif()
    add_executable(test_simulation test_simulation.cpp)
    target_link_libraries(test_simulation PRIVATE cfg_widgets)
    add_dependencies(test_simulation radar_cfg)
    add_test(NAME cfg_simulation COMMAND test_simulation)
    add_executable(test_window test_window.cpp)
    target_link_libraries(test_window PRIVATE cfg_widgets)
    add_dependencies(test_window radar_cfg)
    if(WIN32)
        add_test(NAME cfg_window COMMAND test_window -platform windows)
    else()
        add_test(NAME cfg_window COMMAND test_window -platform offscreen)
    endif()
    set_tests_properties(cfg_window PROPERTIES TIMEOUT 20)

    # 真 UDP 链路：仅 Qt 主工程编译，离线独立构建不受影响
    add_library(cfg_live live_link.cpp live_link.h)
    target_link_libraries(cfg_live PUBLIC cfg_core Qt5::Core Qt5::Network)
    target_link_libraries(radar_cfg PRIVATE cfg_live)
    target_compile_definitions(radar_cfg PRIVATE RADAR_CFG_LIVE)
    add_executable(test_live_link test_live_link.cpp)
    target_link_libraries(test_live_link PRIVATE cfg_live)
    add_dependencies(test_live_link radar_cfg)
    add_test(NAME cfg_live COMMAND test_live_link)
    set_tests_properties(cfg_live PROPERTIES TIMEOUT 20)
endif()
add_test(NAME cfg_cli COMMAND ${CMAKE_COMMAND}
    -DAPP=$<TARGET_FILE:radar_cfg> -P ${CMAKE_CURRENT_SOURCE_DIR}/test_cli.cmake)

add_executable(test_settings test_settings.cpp)
target_link_libraries(test_settings PRIVATE cfg_core)
add_test(NAME cfg_settings COMMAND test_settings)

add_executable(test_session test_session.cpp)
target_link_libraries(test_session PRIVATE cfg_core)
add_test(NAME cfg_session COMMAND test_session)

add_executable(test_history test_history.cpp)
target_link_libraries(test_history PRIVATE cfg_core)
add_test(NAME cfg_history COMMAND test_history)

add_executable(test_service test_service.cpp)
target_link_libraries(test_service PRIVATE cfg_core)
add_test(NAME cfg_service COMMAND test_service)

add_executable(test_query test_query.cpp)
target_link_libraries(test_query PRIVATE cfg_core)
add_test(NAME cfg_query COMMAND test_query)
