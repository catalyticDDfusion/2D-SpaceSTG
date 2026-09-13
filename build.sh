#!/usr/bin/env bash
# ============================================================
# Space STG 构建 / 运行脚本
# ============================================================
# 放在仓库根，直接执行即可（也可在任意目录调用，脚本自动定位根目录）：
#
#   ./build.sh            配置 + 编译
#   ./build.sh run        配置 + 编译 + 运行
#   ./build.sh clean      清理编译产物（不删 assets/data）
#   ./build.sh -j 8       指定并行度
#   ./build.sh -h         显示帮助
#
# 说明:
#   * 每次都会重新 configure —— CMake 用 GLOB_RECURSE 收集 src/*.cpp，
#     新增源文件后必须重新 configure 才会被纳入编译。
#   * 资源在 build/assets、build/data，运行时必须在 build/ 下（脚本已处理）。
# ============================================================
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="$ROOT_DIR/build"

usage() {
    cat <<'EOF'
Space STG 构建脚本
用法: ./build.sh [build|run|clean] [-j N]
  (无参数)      配置 + 编译
  run           配置 + 编译 + 运行
  clean         清理编译产物（不删 assets/data）
  -j N          并行度（默认 CPU 核数）
  -h, --help    显示本帮助
EOF
}

ACTION="build"
JOBS=""

while [[ $# -gt 0 ]]; do
    case "$1" in
        build|--build)   ACTION="build"; shift ;;
        run|--run|-r)    ACTION="run";   shift ;;
        clean|--clean|-c) ACTION="clean"; shift ;;
        -j)              JOBS="${2:-}"; shift 2 ;;
        -h|--help)       usage; exit 0 ;;
        *) echo "未知参数: $1"; usage; exit 1 ;;
    esac
done

# ── 默认并行度 ──
if [[ -z "$JOBS" ]]; then
    if command -v nproc >/dev/null 2>&1; then
        JOBS="$(nproc)"
    elif command -v sysctl >/dev/null 2>&1; then
        JOBS="$(sysctl -n hw.ncpu)"
    else
        JOBS="4"
    fi
fi

# ── Windows (Git Bash / MSYS / Cygwin) 强制 MinGW Makefiles ──
GENERATOR=""
case "$(uname -s)" in
    MINGW*|MSYS*|CYGWIN*) GENERATOR="MinGW Makefiles" ;;
esac

cd "$ROOT_DIR"

# ── clean：只清编译产物，不碰 build/assets、build/data ──
if [[ "$ACTION" == "clean" ]]; then
    if [[ -f "$BUILD_DIR/CMakeCache.txt" ]]; then
        echo "==> 清理编译产物"
        cmake --build build --target clean
    else
        echo "==> 尚未配置，无需清理"
    fi
    exit 0
fi

echo "==> 配置 (build/)"
if [[ -n "$GENERATOR" ]]; then
    cmake -S . -B build -G "$GENERATOR"
else
    cmake -S . -B build
fi

echo "==> 编译 (-j $JOBS)"
cmake --build build -j "$JOBS"

EXE="main"
[[ -f "$BUILD_DIR/main.exe" ]] && EXE="main.exe"
echo "==> 完成: build/$EXE"

if [[ "$ACTION" == "run" ]]; then
    echo "==> 运行 (cwd=build)"
    ( cd build && "./$EXE" )
fi
