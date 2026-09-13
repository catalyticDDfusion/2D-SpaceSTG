@echo off
REM ============================================================
REM Space STG 构建脚本（Windows / MinGW）
REM 放在仓库根，直接执行 build.bat
REM ============================================================
REM 用法:
REM   build.bat           配置 + 编译
REM   build.bat run       配置 + 编译 + 运行
REM   build.bat clean     清理编译产物（不删 assets/data）
REM   build.bat -h        显示帮助
REM ============================================================
setlocal
cd /d "%~dp0"

set ACTION=build

:parse
if "%~1"=="" goto action
if /I "%~1"=="build"   set ACTION=build
if /I "%~1"=="run"     set ACTION=run
if /I "%~1"=="-r"      set ACTION=run
if /I "%~1"=="--run"   set ACTION=run
if /I "%~1"=="clean"   set ACTION=clean
if /I "%~1"=="-c"      set ACTION=clean
if /I "%~1"=="--clean" set ACTION=clean
if /I "%~1"=="-h"      goto help
if /I "%~1"=="--help"  goto help
shift
goto parse

:action
if /I "%ACTION%"=="clean" goto do_clean

echo ==^> 配置 (build\)
cmake -S . -B build -G "MinGW Makefiles"
if errorlevel 1 goto fail

echo ==^> 编译
cmake --build build -j %NUMBER_OF_PROCESSORS%
if errorlevel 1 goto fail

echo ==^> 完成: build\main.exe
if /I "%ACTION%"=="run" (
    echo ==^> 运行（分离启动：不占用控制台，只留游戏窗口）
    cd build
    start "" main.exe
)
goto end

:do_clean
if exist "build\CMakeCache.txt" (
    echo ==^> 清理编译产物
    cmake --build build --target clean
) else (
    echo ==^> 尚未配置，无需清理
)
goto end

:help
echo Space STG 构建脚本
echo 用法: build.bat [build^|run^|clean]
echo   ^(无参数^)   配置 + 编译
echo   run        配置 + 编译 + 运行
echo   clean      清理编译产物
goto end

:fail
echo Build FAILED
exit /b 1

:end
endlocal
