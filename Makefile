# CMake 构建封装：make / make run / make reconfigure / make clean
.RECIPEPREFIX = >

JOBS := $(shell nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo $(NUMBER_OF_PROCESSORS) 2>/dev/null || echo 4)
ifeq ($(strip $(JOBS)),)
JOBS := 4
endif

ifeq ($(OS),Windows_NT)
BIN := main.exe
else
BIN := main
endif

.PHONY: all build run reconfigure clean

all: build

build:
> cmake -S . -B build
> cmake --build build -j$(JOBS)

reconfigure:
> cmake -S . -B build

run: build
> cd build && ./$(BIN)

clean:
> cmake --build build --target clean
