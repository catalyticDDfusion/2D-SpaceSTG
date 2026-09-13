# ============================================================
# Space STG 便捷构建入口（与 build.sh 同源，二选一即可）
# ============================================================
#   make        配置 + 编译
#   make run    编译并运行
#   make test   同 run（习惯用法）
#   make clean  清理编译产物（不删 assets/data）
#
# 用 .RECIPEPREFIX 指定 '>' 作为配方前缀，避免编辑器把 TAB 转成空格。
# ============================================================
.RECIPEPREFIX = >

JOBS := $(shell nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)

.PHONY: all build run test clean

all: build

build:
> cmake -S . -B build
> cmake --build build -j$(JOBS)

run test: build
> cd build && ./main

clean:
> cmake --build build --target clean
