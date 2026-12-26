cmake_minimum_required(VERSION 3.16)
project(iEyeRadar LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 编译告警：MSVC 与 GCC/Clang 参数不通用，必须分开写。
# 写成 -Wextra，Windows 上会被 MSVC 当成 /Wextra，直接报 D8021。
if(MSVC)
    add_compile_options(/W3 /utf-8)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# ---- 协议库：纯 C++17，刻意不依赖 Qt，任何人/任何单测都能链接 ----
add_library(ieye_protocol STATIC
    common/src/packet_codec.cpp
    common/src/retry_channel.cpp
)
target_include_directories(ieye_protocol PUBLIC common/include)

# ---- 编解码单测 ----
add_executable(test_protocol tests/test_protocol.cpp)
target_link_libraries(test_protocol PRIVATE ieye_protocol)

enable_testing()
add_test(NAME protocol_unit COMMAND test_protocol)

# ---- 协议时序单测：ACK seq 回填 + 超时重发 ----
add_executable(test_retry tests/test_retry.cpp)
target_link_libraries(test_retry PRIVATE ieye_protocol)
add_test(NAME retry_unit COMMAND test_retry)

# ---- 演示程序：造帧 + 可选 UDP 发送 ----
# 用了 POSIX 专有头文件（sys/socket.h / unistd.h），MSVC 没有，故只在非 Windows 编译。
if(NOT WIN32)
    add_executable(pack_demo tools/pack_demo.cpp)
    target_link_libraries(pack_demo PRIVATE ieye_protocol)
endif()
