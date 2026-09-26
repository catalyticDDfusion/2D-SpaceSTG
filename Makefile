# ============================================================
# Space STG 便捷构建入口（CMake 封装）
# ============================================================
#   make            配置 + 编译
#   make build      同上
#   make run        编译并运行
#   make test       同 run（习惯用法）
#   make reconfigure 仅重新配置（新增/删除源文件后需要，GLOB 是配置期求值）
#   make clean      清理编译产物（不删 assets/data）
#
# 用 .RECIPEPREFIX 指定 '>' 作为配方前缀，避免编辑器把 TAB 转成空格。
# 依赖：cmake、C++17 编译器；SFML 走 CMakeLists 的自动切换（vendored / 系统）。
# ============================================================
.RECIPEPREFIX = >

# 并行度：Linux(nproc) / macOS(sysctl) / Windows(NUMBER_OF_PROCESSORS) / 兜底 4
JOBS := $(shell nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo $(NUMBER_OF_PROCESSORS) 2>/dev/null || echo 4)
ifeq ($(strip $(JOBS)),)
JOBS := 4
endif

# 可执行文件名：Windows/MinGW 带 .exe
ifeq ($(OS),Windows_NT)
BIN := main.exe
else
BIN := main
endif

.PHONY: all build run test reconfigure clean

all: build

build:
> cmake -S . -B build
> cmake --build build -j$(JOBS)

# 重新配置：仅在新增/删除源文件（GLOB_RECURSE 是配置期求值）时需要
reconfigure:
> cmake -S . -B build

run test: build
> cd build && ./$(BIN)

clean:
> cmake --build build --target clean
