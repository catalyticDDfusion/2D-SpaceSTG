cmake_minimum_required(VERSION 3.10)
project(SpaceSTG)

# 设置 C++17 标准
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ★ 默认 Release 构建：MinGW Makefiles 未指定 build type 时无优化且不定义 NDEBUG，
#   整个游戏以 -O0 编译、assert 全开（点 Settings 即 abort）。
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# 自动收集 src/ 下所有 .cpp 源文件（无需手动列出）
file(GLOB_RECURSE SOURCES "src/*.cpp")

# 聚变推进模块 (addon/fusion, 不含 main.cpp)
list(APPEND SOURCES "addon/fusion/fusion.cpp" "addon/fusion/nozzle.cpp")

# 除 WinMain 之外的同一批源文件：校验工具与 main 共用，避免各写一份源文件清单。
set(GAME_SOURCES ${SOURCES})
list(FILTER GAME_SOURCES EXCLUDE REGEX "src/main\\.cpp$")

# 告诉 CMake 我们要生成 main.exe
add_executable(main WIN32 ${SOURCES})

# ── 公共编译/链接配置（main 与 tools/smoke_*.cpp 共用）──
add_library(game_common INTERFACE)

# 静态链接 SFML（无需外部 DLL）
target_compile_definitions(game_common INTERFACE SFML_STATIC)

# ★ 静态链接 MinGW 运行时（libstdc++/libgcc/winpthread），
#   生成的 main.exe 不再依赖外置的 libstdc++-6.dll 等，
#   发给别人只需 exe + 资源，避免"无法定位程序输入点"。
#   想改回动态：删掉下面这几行重新编译即可。
target_link_options(game_common INTERFACE
    -static
    -static-libgcc
    -static-libstdc++
)

# SFML 头文件路径
target_include_directories(game_common INTERFACE "${CMAKE_SOURCE_DIR}/SFML-3.1.0/include")

# 项目源码路径（按子目录分层引用）
target_include_directories(game_common INTERFACE
    "${CMAKE_SOURCE_DIR}/src"
    "${CMAKE_SOURCE_DIR}/src/core"
    "${CMAKE_SOURCE_DIR}/src/entities"
    "${CMAKE_SOURCE_DIR}/src/entity"
    "${CMAKE_SOURCE_DIR}/src/states"
    "${CMAKE_SOURCE_DIR}/src/ui"
    "${CMAKE_SOURCE_DIR}/src/ui/core"
    "${CMAKE_SOURCE_DIR}/src/ui/layout"
    "${CMAKE_SOURCE_DIR}/src/cmd"
    "${CMAKE_SOURCE_DIR}/src/shipyard"
    "${CMAKE_SOURCE_DIR}/src/system/armor"
    "${CMAKE_SOURCE_DIR}/src/system/fluid"
    "${CMAKE_SOURCE_DIR}/src/system/propulsion"
    "${CMAKE_SOURCE_DIR}/src/system/weapon"
    "${CMAKE_SOURCE_DIR}/src/system/weapon/warhead"
    "${CMAKE_SOURCE_DIR}/src/world"
    "${CMAKE_SOURCE_DIR}/addon/fusion"
)

# SFML 库目录
target_link_directories(game_common INTERFACE "${CMAKE_SOURCE_DIR}/SFML-3.1.0/lib")

# 链接 SFML 静态库（-s 后缀）+ 所有依赖
target_link_libraries(game_common INTERFACE
    sfml-graphics-s
    sfml-window-s
    sfml-system-s
    sfml-audio-s
    # SFML 音频依赖
    flac vorbisenc vorbisfile vorbis ogg
    # SFML 图形/窗口依赖
    freetype harfbuzz
    # 网络/系统依赖 (mbedTLS)
    mbedcrypto mbedtls mbedx509
    ssh2
    # Windows 系统库
    opengl32 winmm gdi32 ws2_32
)

target_link_libraries(main PRIVATE game_common sfml-main)

# ── 离线校验工具（控制台，不含 WinMain）──
# 用法：cmake --build build --target smoke_load smoke_roundtrip
#       cd build && ../build/smoke_load
add_executable(smoke_load ${GAME_SOURCES} tools/smoke_load.cpp)
target_link_libraries(smoke_load PRIVATE game_common)

add_executable(smoke_roundtrip ${GAME_SOURCES} tools/smoke_roundtrip.cpp)
target_link_libraries(smoke_roundtrip PRIVATE game_common)
