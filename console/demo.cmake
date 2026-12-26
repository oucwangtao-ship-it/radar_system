cmake_minimum_required(VERSION 3.20)
if(NOT DEFINED APP)
    set(APP "${CMAKE_CURRENT_LIST_DIR}/../build-d-offline/Debug/radar_cfg.exe")
endif()
get_filename_component(APP "${APP}" ABSOLUTE)
if(NOT EXISTS "${APP}" OR IS_DIRECTORY "${APP}")
    message(FATAL_ERROR "Build radar_cfg first or specify -DAPP=<path to radar_cfg.exe>")
endif()

# 每次使用新的目录，演示不会覆盖原有配置和操作日志。
get_filename_component(bin "${APP}" DIRECTORY)
string(RANDOM LENGTH 10 ALPHABET "0123456789abcdef" id)
set(work "${bin}/demo-${id}")
if(EXISTS "${work}")
    message(FATAL_ERROR "Demo folder exists. Please retry.")
endif()
file(MAKE_DIRECTORY "${work}")
message(STATUS "Demo directory: ${work}")

function(step code expected)
    string(JOIN " " args ${ARGN})
    message(STATUS "radar_cfg ${args}")
    execute_process(COMMAND "${APP}" ${ARGN} WORKING_DIRECTORY "${work}"
        RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err
        OUTPUT_STRIP_TRAILING_WHITESPACE ENCODING UTF-8 TIMEOUT 10)
    if(NOT "${rc}" STREQUAL "${code}" OR NOT out MATCHES "${expected}")
        message(FATAL_ERROR "Unexpected exit=${rc}: ${out} ${err}")
    endif()
    message(STATUS "${out} [exit=${rc}]")
endfunction()

# 先保存有效值，再尝试越界输入并重新启动程序回读。
step(0 "save: longitude=112.123456" --position 112.123456 -34.5 10 --save)
step(2 "invalid longitude" --position 181 -34.5 10 --save)
step(0 "load: longitude=112.123456 latitude=-34.5 altitude_m=10" --position --load)
step(0 "save: ip=192.0.2.10" --network 192.0.2.10 255.255.255.0 192.0.2.1 6280 --save)
step(0 "load: ip=192.0.2.10.*port=6280" --network --load)
step(0 "start=35025 end=1000" 350.25 10 --save)
step(0 "load: readback.*start=35025 end=1000" --load)

# 对比恢复和超时，再从历史记录中找到超时事件。
step(0 "success seq=1 retries=2 elapsed=2500ms" --simulate recover)
step(3 "timeout seq=1 retries=3 elapsed=4000ms" --simulate timeout)
step(0 "event=timeout seq=1 retries=3 elapsed=4000ms" --history --group session --contains event=timeout --limit 1)
# 检查状态样例、参数差异和历史等级。
step(0 "different_fields=1" --query position --preview 1 -34.5 10)
step(0 "different_fields=0" --query network --preview 192.0.2.10 255.255.255.0 192.0.2.1 6280)
step(0 "different_fields=0" --query zone --preview 350.25 10)
step(0 "faults=01000000" --status fault)
step(0 "data=unavailable" --status offline)
step(0 "ack-only" --frequency)
step(0 "WARN status .*data=unavailable" --history --group status --level WARN --limit 1)
message(STATUS "Offline demo passed: 17 checks")
