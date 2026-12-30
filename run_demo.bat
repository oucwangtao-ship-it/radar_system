@echo off
setlocal enabledelayedexpansion
rem =====================================================================
rem  Four-end launcher: radar_sim + radar_display + radar_strike_live + radar_cfg
rem  ASCII-only on purpose: cmd.exe codepages vary across machines (DEF-007).
rem  Qt is discovered from QT_BIN / QT_ROOT_DIR / PATH; python from PATH.
rem  Build first:
rem    cmake -S . -B build -A x64 -DCMAKE_PREFIX_PATH="<Qt root>"
rem    cmake --build build --config Debug
rem =====================================================================

set "ROOT=%~dp0"
set "BUILD=%ROOT%build"

rem ---- 1) Qt runtime ----
if not defined QT_BIN if defined QT_ROOT_DIR (
    if exist "%QT_ROOT_DIR%\bin\Qt5Core.dll" set "QT_BIN=%QT_ROOT_DIR%\bin"
    if exist "%QT_ROOT_DIR%\bin\Qt6Core.dll" set "QT_BIN=%QT_ROOT_DIR%\bin"
)
if not defined QT_BIN (
    for /f "delims=" %%Q in ('where qmake 2^>nul') do (
        if not defined QT_BIN set "QT_BIN=%%~dpQ"
    )
)
if defined QT_BIN set "PATH=%QT_BIN%;%PATH%"

where Qt5Core.dll >nul 2>&1
if errorlevel 1 (
    where Qt6Core.dll >nul 2>&1
    if errorlevel 1 (
        echo [ERROR] Qt5Core.dll / Qt6Core.dll not found on PATH.
        echo         Set QT_BIN or QT_ROOT_DIR, or add Qt bin to PATH.
        echo         e.g. set QT_BIN=D:\Qt\5.15.2\msvc2019_64\bin
        exit /b 1
    )
)

rem ---- 2) Locate the four executables (VS Debug/Release or single-config) ----
call :findExe SIM    "radar_sim.exe"         "sim"     || goto :missBuild
call :findExe DISP   "radar_display.exe"     "display" || goto :missBuild
call :findExe STRIKE "radar_strike_live.exe" "sim"     || goto :missBuild
call :findExe CFG    "radar_cfg.exe"         "console" || goto :missBuild

echo [1/4] radar_sim          : %SIM%
echo [2/4] radar_display      : %DISP%
echo [3/4] radar_strike_live  : %STRIKE%
echo [4/4] radar_cfg          : %CFG%
echo.

rem ---- 3) Sim broadcasts one dataset to 6281 (display) and 6282 (live strike) ----
echo [1/4] Starting radar_sim (12 tracks, 50Hz status, dest ports 6281/6282) ...
start "radar_sim" /min "%SIM%" -n 12 -r 50 -o 0x1889 --dest-port2 6282
ping -n 3 127.0.0.1 >nul

echo [2/4] Switching radar to SEARCH (0x1004) ...
where python >nul 2>&1
if not errorlevel 1 (
    python "%ROOT%tools\probe.py" cmd 0x1004 --port 0x1888
) else (
    echo [WARN] python not on PATH; skip auto-switch, use the cfg window instead.
)
ping -n 2 127.0.0.1 >nul

echo [3/4] Starting radar_display (6281) and radar_strike_live (6282) ...
start "radar_display" "%DISP%"
start "radar_strike_live" "%STRIKE%" -p 6282
ping -n 2 127.0.0.1 >nul

echo [4/4] Starting radar_cfg (live GUI: --gui --remote 127.0.0.1:6280) ...
start "radar_cfg" "%CFG%" --gui --remote 127.0.0.1:6280

echo.
echo Four ends are running. Close each window to exit; minimized radar_sim is the radar.
echo If radar_cfg shows disconnected, click "Connect" (target 127.0.0.1:6280).
ping -n 3 127.0.0.1 >nul
endlocal
exit /b 0

:findExe
set "%1="
for %%P in ("%BUILD%\%~3\Debug\%~2" "%BUILD%\%~3\Release\%~2" "%BUILD%\%~3\%~2") do (
    if not defined %1 if exist %%~P set "%1=%%~P"
)
if not defined %1 exit /b 1
exit /b 0

:missBuild
echo [ERROR] Executable missing. Build first:
echo         cmake -S . -B build -A x64 -DCMAKE_PREFIX_PATH="<Qt root>"
echo         cmake --build build --config Debug
echo Probe: SIM=%SIM%  DISP=%DISP%  STRIKE=%STRIKE%  CFG=%CFG%
endlocal
exit /b 1
