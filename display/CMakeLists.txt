set(CMAKE_AUTOMOC ON)

# 数据层：收包 + 航迹表 + 链路统计 + 威胁评分。
# 不依赖 Widgets，可被单测直接链接。
add_library(display_core STATIC
    model/track_store.cpp
    model/link_monitor.cpp
    model/threat_eval.cpp
    net/udp_receiver.cpp
)
target_include_directories(display_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(display_core PUBLIC protocol threat_ranking Qt5::Core Qt5::Network)

add_executable(radar_display WIN32
    main.cpp
    view/main_window.cpp
    view/ppi_widget.cpp
    view/target_table.cpp
    view/status_strip.cpp
)
target_link_libraries(radar_display PRIVATE display_core Qt5::Widgets)

enable_testing()

add_executable(test_ppi_geometry tests/test_ppi_geometry.cpp)
target_link_libraries(test_ppi_geometry PRIVATE display_core)
add_test(NAME display_geometry COMMAND test_ppi_geometry)

add_executable(test_track_store tests/test_track_store.cpp)
target_link_libraries(test_track_store PRIVATE display_core)
add_test(NAME display_track_store COMMAND test_track_store)

if (MSVC)
    target_compile_options(radar_display PRIVATE /utf-8)
endif()
