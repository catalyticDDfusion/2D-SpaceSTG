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

# 源文件分组：core = 基础设施，game = 模拟/表现/状态，app = 外壳
file(GLOB_RECURSE CORE_SOURCES CONFIGURE_DEPENDS
     "src/core/*.cpp" "src/contract/*.cpp")
file(GLOB_RECURSE GAME_SOURCES CONFIGURE_DEPENDS
     "src/system/*.cpp" "src/entities/*.cpp" "src/entity/*.cpp"
     "src/shipyard/*.cpp" "src/cmd/*.cpp" "src/fleet/*.cpp"
     "src/levels/*.cpp" "src/world/*.cpp" "src/ui/*.cpp"
     "src/editor/*.cpp" "src/states/*.cpp")
file(GLOB_RECURSE APP_SOURCES CONFIGURE_DEPENDS "src/app/*.cpp")

# 聚变推进模块 (addon/fusion, 不含 main.cpp)
list(APPEND GAME_SOURCES "addon/fusion/fusion.cpp" "addon/fusion/nozzle.cpp")

add_library(stg_core STATIC ${CORE_SOURCES})
add_library(stg_game STATIC ${GAME_SOURCES})

# 告诉 CMake 我们要生成 main.exe
# ★ WIN32 = GUI 子系统（MinGW 下即 -mwindows）：链接出来的 exe 不带控制台。
#   发布时若想要黑窗调试，看 src/main.cpp 顶部的“附着父进程控制台”说明。
add_executable(main WIN32 "src/main.cpp" ${APP_SOURCES})

# 依赖边界：core 只暴露 src / core / contract；game 才拿到其余目录
target_include_directories(stg_core PUBLIC
    "${CMAKE_SOURCE_DIR}/src"
    "${CMAKE_SOURCE_DIR}/src/core"
    "${CMAKE_SOURCE_DIR}/src/contract"
)

# 项目源码路径（按子目录分层引用）
target_include_directories(stg_game PUBLIC
    "${CMAKE_SOURCE_DIR}/src"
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

target_include_directories(main PRIVATE
    "${CMAKE_SOURCE_DIR}/src"
    "${CMAKE_SOURCE_DIR}/src/app"
)

target_link_libraries(stg_game PUBLIC stg_core)
target_link_libraries(main PRIVATE stg_game)
if(WIN32)
    target_link_libraries(main PRIVATE imm32)   # 游戏窗口禁用输入法上下文
endif()

# ============================================================# 内容同步：仓库根 data/ 与 assets/ 是唯一内容源 → 同步到运行目录
# ============================================================
# 为什么需要：运行时 cwd = 本构建目录，而代码里全是相对路径字面量
#   "data/ships/…"（ShipConfigIO） / "data/modules/…"（ModuleDefIO）
#   "data/missiles/…"（MissileRegistry） / "assets/*.frag"（Bloom / JetExhaust /
#   SimpleExhaustRenderer / ExhaustImpingement） / "assets/*.ogg" 与 SarasaTermSC-Regular.ttf
#   ⇒ 内容必须躺在构建目录下，否则读不到。
#
# ★ settings.txt 是【运行时玩家状态】（GameSettings::save() 会覆写），
#   不参与同步 —— 否则每次构建都会把玩家的相机设置重置回默认值。
#   它只存在于运行目录，由游戏首次保存时自建。
#
# ★ 用 copy_directory 而非逐文件 GLOB：编辑器新建的模块 txt 无需重跑
#   cmake 即可被同步（GLOB 是配置期求值，会漏掉新文件）。
#   代价是新增 data/ 下的内容子目录时，要手动往下面列表里加一项。
set(CONTENT_SUBDIRS data/ships data/modules data/missiles)

set(_sync_cmds)
foreach(_sub IN LISTS CONTENT_SUBDIRS)
    list(APPEND _sync_cmds
        COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${CMAKE_SOURCE_DIR}/${_sub}" "${CMAKE_BINARY_DIR}/${_sub}")
endforeach()
list(APPEND _sync_cmds
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_SOURCE_DIR}/assets" "${CMAKE_BINARY_DIR}/assets")

# ALL 自定义目标：每次构建都会执行（POST_BUILD 只在 main 重链接时触发，
# 改了 .frag / 配置 txt 却没动代码时会漏同步 → 跑的还是旧内容）。
add_custom_target(sync_content ALL
    ${_sync_cmds}
    COMMENT "sync content: data/ + assets/ -> run dir"
    VERBATIM)
add_dependencies(main sync_content)

# ============================================================# 终端 ASCII 渲染试验：独立可执行文件（不进游戏 main，不链接 stg_game）
#   只链接 stg_core 复用 getSharedFont() / Palette；字体相对 cwd，故同样依赖
#   sync_content 把 assets/ 同步到构建目录。
# ============================================================
add_executable(ascii_terminal_test "test/ascii_terminal_test.cpp")
target_link_libraries(ascii_terminal_test PRIVATE stg_core)
add_dependencies(ascii_terminal_test sync_content)

# ============================================================# SFML 依赖：两种来源自动切换（跨平台，不动同学的 Windows 工作流）
#   1) vendored 静态包 SFML-3.1.0/（Windows/MinGW 发布用，静态链接无需 DLL）
#   2) 系统安装的 SFML（Linux 开发机，find_package 导入 target）
# ============================================================
add_library(stg_sfml INTERFACE)
target_link_libraries(stg_core PUBLIC stg_sfml)

set(SFML_VENDORED_DIR "${CMAKE_SOURCE_DIR}/SFML-3.1.0")
if(EXISTS "${SFML_VENDORED_DIR}/include" AND EXISTS "${SFML_VENDORED_DIR}/lib")
    message(STATUS "SpaceSTG: vendored SFML (${SFML_VENDORED_DIR})")

    # 静态链接 SFML（无需外部 DLL）
    target_compile_definitions(stg_sfml INTERFACE SFML_STATIC)

    # ★ 静态链接 MinGW 运行时（libstdc++/libgcc/winpthread），
    #   生成的 main.exe 不再依赖外置的 libstdc++-6.dll 等，
    #   发给别人只需 exe + 资源，避免"无法定位程序输入点"。
    #   想改回动态：删掉下面这几行重新编译即可。
    target_link_options(stg_sfml INTERFACE
        -static
        -static-libgcc
        -static-libstdc++
    )

    target_include_directories(stg_sfml INTERFACE "${SFML_VENDORED_DIR}/include")
    target_link_directories(stg_sfml INTERFACE "${SFML_VENDORED_DIR}/lib")

    # 链接 SFML 静态库（-s 后缀）+ 所有依赖
    target_link_libraries(stg_sfml INTERFACE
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
    message(STATUS "SpaceSTG: vendored SFML not found -> system SFML (find_package)")

    # 系统动态 SFML：SFML::* 导入 target 自带 include/lib/依赖，无需 SFML_STATIC
    find_package(SFML 3 REQUIRED COMPONENTS Graphics Window System Audio)
    target_link_libraries(stg_sfml INTERFACE
        SFML::Graphics
        SFML::Window
        SFML::System
        SFML::Audio
    )
endif()
