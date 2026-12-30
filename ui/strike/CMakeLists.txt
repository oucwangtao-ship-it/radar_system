cmake_minimum_required(VERSION 3.20)
project(radar_strike_ui LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

if (MSVC)
    add_compile_options(/utf-8 /W4)
else()
    add_compile_options(-Wall -Wextra)
endif()

find_package(Qt5 5.12 REQUIRED COMPONENTS Core Widgets)

add_library(strike_logic STATIC
    mock_strike_backend.cpp
    audit_logger.cpp
)
target_include_directories(strike_logic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(strike_logic PUBLIC Qt5::Core)

add_library(strike_ui_lib STATIC
    radar_ppi_widget.cpp
    strike_confirm_dialog.cpp
    strike_widget.cpp
)
target_include_directories(strike_ui_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(strike_ui_lib PUBLIC strike_logic Qt5::Widgets)

add_executable(radar_strike_ui WIN32
    main.cpp
)
target_link_libraries(radar_strike_ui PRIVATE strike_ui_lib)

enable_testing()
add_executable(test_strike_logic
    test_strike_logic.cpp
)
target_link_libraries(test_strike_logic PRIVATE strike_logic)
add_test(NAME strike_logic_unit COMMAND test_strike_logic)

add_executable(test_strike_widget
    test_strike_widget.cpp
)
target_link_libraries(test_strike_widget PRIVATE strike_ui_lib)
if (WIN32)
    add_test(NAME strike_widget_unit COMMAND test_strike_widget -platform windows)
else()
    add_test(NAME strike_widget_unit COMMAND test_strike_widget -platform offscreen)
endif()
set_tests_properties(strike_widget_unit PROPERTIES TIMEOUT 20)
