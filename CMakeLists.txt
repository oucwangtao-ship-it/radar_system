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

# Qt 应用。只用 Core + Network 的（仿真器/配置端）不依赖 Widgets，
# 依赖 Widgets 的（显示端）到那一步再单独加组件。
option(RADAR_WITH_APPS "构建 Qt 应用（需要 Qt5）" ON)

if (RADAR_WITH_APPS)
    find_package(Qt5 5.15 REQUIRED COMPONENTS Core Network)
    add_subdirectory(sim)
    # add_subdirectory(console)
    # add_subdirectory(display)
endif()

# ===== 雷达协议库（A 负责）=====
add_library(ieye_protocol STATIC
    common/src/packet_codec.cpp
    common/src/retry_channel.cpp
)
target_include_directories(ieye_protocol PUBLIC common/include)

add_executable(test_protocol tests/test_protocol.cpp)
target_link_libraries(test_protocol PRIVATE ieye_protocol)
add_test(NAME protocol_unit COMMAND test_protocol)

add_executable(test_retry tests/test_retry.cpp)
target_link_libraries(test_retry PRIVATE ieye_protocol)
add_test(NAME retry_unit COMMAND test_retry)
