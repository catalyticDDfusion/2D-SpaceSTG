cmake_minimum_required(VERSION 3.12)
project(SpaceSTG)

option(SPACESTG_ENABLE_EDITOR "在主菜单显示舰船/模块编辑器入口（玩家发布版设为 OFF）" ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# 源文件分组：core = 基础设施，game = 模拟/表现/状态，app = 外壳。
file(GLOB_RECURSE CORE_SOURCES CONFIGURE_DEPENDS
     "src/core/*.cpp" "src/contract/*.cpp")
file(GLOB_RECURSE GAME_SOURCES CONFIGURE_DEPENDS
     "src/system/*.cpp" "src/entities/*.cpp" "src/entity/*.cpp"
     "src/shipyard/*.cpp" "src/cmd/*.cpp" "src/fleet/*.cpp"
     "src/levels/*.cpp" "src/world/*.cpp" "src/ui/*.cpp"
     "src/editor/*.cpp" "src/states/*.cpp")
file(GLOB_RECURSE APP_SOURCES CONFIGURE_DEPENDS "src/app/*.cpp")

list(APPEND GAME_SOURCES "addon/fusion/fusion.cpp" "addon/fusion/nozzle.cpp")

add_library(stg_core STATIC ${CORE_SOURCES})
add_library(stg_game STATIC ${GAME_SOURCES})
add_executable(main WIN32 "src/main.cpp" ${APP_SOURCES})

if(SPACESTG_ENABLE_EDITOR)
    target_compile_definitions(stg_game PRIVATE ENABLE_SHIP_EDITOR_UI=1)
else()
    target_compile_definitions(stg_game PRIVATE ENABLE_SHIP_EDITOR_UI=0)
endif()

target_include_directories(stg_core PUBLIC
    "${CMAKE_SOURCE_DIR}/src"
    "${CMAKE_SOURCE_DIR}/src/core"
    "${CMAKE_SOURCE_DIR}/src/contract"
)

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
    target_link_libraries(main PRIVATE imm32)
endif()

# 运行目录的内容副本：每次构建同步 data/ 与 assets/，不改写运行时生成的 settings.txt。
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

add_custom_target(sync_content ALL
    ${_sync_cmds}
    COMMENT "sync content: data/ + assets/ -> run dir"
    VERBATIM)
add_dependencies(main sync_content)

# 优先使用 vendored 静态 SFML，否则查找系统 SFML 3。
add_library(stg_sfml INTERFACE)
target_link_libraries(stg_core PUBLIC stg_sfml)

set(SFML_VENDORED_DIR "${CMAKE_SOURCE_DIR}/SFML-3.1.0")
if(EXISTS "${SFML_VENDORED_DIR}/include" AND EXISTS "${SFML_VENDORED_DIR}/lib")
    message(STATUS "SpaceSTG: vendored SFML (${SFML_VENDORED_DIR})")
    target_compile_definitions(stg_sfml INTERFACE SFML_STATIC)
    target_link_options(stg_sfml INTERFACE
        -static
        -static-libgcc
        -static-libstdc++
    )
    target_include_directories(stg_sfml INTERFACE "${SFML_VENDORED_DIR}/include")
    target_link_directories(stg_sfml INTERFACE "${SFML_VENDORED_DIR}/lib")
    target_link_libraries(stg_sfml INTERFACE
        sfml-main
        sfml-graphics-s
        sfml-window-s
        sfml-system-s
        sfml-audio-s
        flac vorbisenc vorbisfile vorbis ogg
        freetype harfbuzz
        mbedcrypto mbedtls mbedx509
        ssh2
        opengl32 winmm gdi32 ws2_32
    )
else()
    message(STATUS "SpaceSTG: vendored SFML not found -> system SFML (find_package)")
    find_package(SFML 3 REQUIRED COMPONENTS Graphics Window System Audio)
    target_link_libraries(stg_sfml INTERFACE
        SFML::Graphics
        SFML::Window
        SFML::System
        SFML::Audio
    )
endif()
