add_executable(radar_sim
    main.cpp
    radar_sim.cpp
)

# protocol 是只读依赖：任何三端共用的字节处理都不许在 sim 里重写
target_link_libraries(radar_sim PRIVATE protocol Qt5::Core Qt5::Network)

if (MSVC)
    # fopen / localtime 在 MSVC 上会报 C4996 弃用警告，日志模块有意使用它们
    target_compile_definitions(radar_sim PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
