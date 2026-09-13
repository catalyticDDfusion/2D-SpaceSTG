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
# ★ GLOB 只扫 src/：仓库顶层的临时文件（如 smoke_*.cpp）不会被卷进来。
file(GLOB_RECURSE SOURCES "src/*.cpp")

# 聚变推进模块 (addon/fusion, 不含 main.cpp)
list(APPEND SOURCES "addon/fusion/fusion.cpp" "addon/fusion/nozzle.cpp")

# 告诉 CMake 我们要生成 main.exe
# ★ WIN32 = GUI 子系统（MinGW 下即 -mwindows）：链接出来的 exe 不带控制台。
#   发布时若想要黑窗调试，看 src/main.cpp 顶部的“附着父进程控制台”说明。
add_executable(main WIN32 ${SOURCES})

# 项目源码路径（按子目录分层引用）
target_include_directories(main PRIVATE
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

# ============================================================
# SFML 依赖：两种来源自动切换（跨平台，不动同学的 Windows 工作流）
#   1) vendored 静态包 SFML-3.1.0/（Windows/MinGW 发布用，静态链接无需 DLL）
#   2) 系统安装的 SFML（Linux 开发机，find_package 导入 target）
# ============================================================
set(SFML_VENDORED_DIR "${CMAKE_SOURCE_DIR}/SFML-3.1.0")
if(EXISTS "${SFML_VENDORED_DIR}/include" AND EXISTS "${SFML_VENDORED_DIR}/lib")
    message(STATUS "SpaceSTG: 使用 vendored SFML（${SFML_VENDORED_DIR}）")

    # 静态链接 SFML（无需外部 DLL）
    target_compile_definitions(main PRIVATE SFML_STATIC)

    # ★ 静态链接 MinGW 运行时（libstdc++/libgcc/winpthread），
    #   生成的 main.exe 不再依赖外置的 libstdc++-6.dll 等，
    #   发给别人只需 exe + 资源，避免"无法定位程序输入点"。
    #   想改回动态：删掉下面这几行重新编译即可。
    target_link_options(main PRIVATE
        -static
        -static-libgcc
        -static-libstdc++
    )

    target_include_directories(main PRIVATE "${SFML_VENDORED_DIR}/include")
    target_link_directories(main PRIVATE "${SFML_VENDORED_DIR}/lib")

    # 链接 SFML 静态库（-s 后缀）+ 所有依赖
    target_link_libraries(main PRIVATE
        sfml-main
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
else()
    message(STATUS "SpaceSTG: 未发现 vendored SFML，改用系统 SFML (find_package)")

    # 系统动态 SFML：SFML::* 导入 target 自带 include/lib/依赖，无需 SFML_STATIC
    find_package(SFML 3 REQUIRED COMPONENTS Graphics Window System Audio)
    target_link_libraries(main PRIVATE
        SFML::Graphics
        SFML::Window
        SFML::System
        SFML::Audio
    )
endif()
