cmake_minimum_required(VERSION 3.16)

# ===========================================================================
# 成员 A 的协议库独立实现（自包含单元）
#
# 目录约定：本目录可以被整体拷走，不依赖仓库里任何其它目录。
# 命名约定：所有 target 统一加 ieyea_ 前缀，避免与 libs/protocol 下的
#           test_protocol 等同名 target 冲突（CMake policy CMP0002）。
#
# 【接入构建的方法】在仓库根 CMakeLists.txt 末尾追加一行：
#     add_subdirectory(libs/ieye_a)
# 本目录当前不写进根 CMakeLists，属有意为之：两套协议实现并存期间，
# 由谁接入构建需要先与 libs/protocol 负责人对齐，详见 README.md。
# ===========================================================================
project(ieye_a_protocol LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 告警参数 MSVC 与 GCC 不通用：写成 -Wextra 在 Windows 上会报 D8021。
if(MSVC)
    add_compile_options(/W3 /utf-8)   # /utf-8：源码含中文注释，不加会乱码
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

add_library(ieyea_protocol STATIC
    packet_codec.cpp
    retry_channel.cpp
)
target_include_directories(ieyea_protocol PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(ieyea_test_protocol test_protocol.cpp)
target_link_libraries(ieyea_test_protocol PRIVATE ieyea_protocol)

add_executable(ieyea_test_retry test_retry.cpp)
target_link_libraries(ieyea_test_retry PRIVATE ieyea_protocol)

enable_testing()
add_test(NAME ieyea_protocol_unit COMMAND ieyea_test_protocol)
add_test(NAME ieyea_retry_unit    COMMAND ieyea_test_retry)
