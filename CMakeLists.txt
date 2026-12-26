cmake_minimum_required(VERSION 3.16)
project(iEyeRadar LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(-Wall -Wextra -Wpedantic)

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

# ---- 演示程序：手动填一条 0x3001，打印十六进制 ----
add_executable(pack_demo tools/pack_demo.cpp)
target_link_libraries(pack_demo PRIVATE ieye_protocol)
