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
