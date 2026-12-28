@echo off
setlocal
rem =====================================================================
rem  One-click demo launcher for radar_display (task 4 / member C)
rem  Requires: build already done (build\display\Debug\radar_display.exe)
rem =====================================================================

set "QT_BIN=D:\Qt\5.15.2\msvc2019_64\bin"
set "ROOT=%~dp0"
set "SIM=%ROOT%build\sim\Debug\radar_sim.exe"
set "DISP=%ROOT%build\display\Debug\radar_display.exe"
set "PY=C:\Users\29772\miniconda3\python.exe"

set "PATH=%QT_BIN%;%PATH%"

if not exist "%DISP%" (
    echo [ERROR] radar_display.exe not found:
    echo         %DISP%
    echo         Build it first:
    echo         cmake --build build --config Debug
    pause
    exit /b 1
)

echo [1/3] start radar_sim (12 tracks) ...
start "radar_sim" /min "%SIM%" -n 12
ping -n 3 127.0.0.1 >nul

echo [2/3] switch radar to SEARCH state (0x1004) ...
if exist "%PY%" (
    "%PY%" "%ROOT%tools\probe.py" cmd 0x1004 --port 0x1888
) else (
    python "%ROOT%tools\probe.py" cmd 0x1004 --port 0x1888
)
ping -n 2 127.0.0.1 >nul

echo [3/3] start radar_display ...
start "radar_display" "%DISP%"

echo.
echo Demo started. Close the "radar_display" window to exit.
echo The minimized "radar_sim" console keeps running; close it to stop the radar.
ping -n 3 127.0.0.1 >nul
endlocal
