add_library(protocol STATIC
    src/checksum.cpp
    src/codec.cpp
)

target_include_directories(protocol PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(protocol PUBLIC cxx_std_17)

add_executable(test_protocol tests/test_protocol.cpp)
target_link_libraries(test_protocol PRIVATE protocol)

add_test(NAME protocol COMMAND test_protocol)
