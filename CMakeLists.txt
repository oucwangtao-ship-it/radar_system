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

# 三个应用在后续步骤里逐步打开：
# add_subdirectory(apps/radar_sim)
# add_subdirectory(apps/radar_cfg)
# add_subdirectory(apps/radar_display)
