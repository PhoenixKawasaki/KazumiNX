cmake_minimum_required(VERSION 3.16)
project(KazumiNX VERSION 0.17.0 LANGUAGES C CXX)
# Public 0.x.x version: no developer/alpha suffix. Bumped per completed
# improvement wave (0.4 baseline + five shipped waves: compact/search,
# player OSD, Metro tiles, cross-links/timeline, feedback/control remap).
set(KAZUMI_DISPLAY_VERSION "${PROJECT_VERSION}")
set(KAZUMI_AUTHOR "Kazumi contributors / Animeko contributors / PhoenixKawasaki")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(KAZUMINX_SWITCH "Build Nintendo Switch NRO target" OFF)
option(KAZUMINX_UI_TEST "Replay controller input in the emulator test package" OFF)
option(KAZUMINX_FIXTURES "Use deterministic offline responses during replay" OFF)
option(KAZUMINX_ENABLE_COVERS "Show poster covers (ECH route validated 2026-12-14, see docs/boringssl-switch-research.md)" ON)
if(KAZUMINX_FIXTURES AND NOT KAZUMINX_UI_TEST)
    message(FATAL_ERROR "Fixtures require KAZUMINX_UI_TEST")
endif()

if(MSVC)
    add_compile_options(/utf-8 /W4)
else()
    add_compile_options(-Wall -Wextra)
endif()

# ---- Platform-independent core (Bangumi / Danmaku / Resolver) ----
set(KAZUMI_CORE_SOURCES
    src/core/bangumi.cpp
    src/core/bangumi_sync.cpp
    src/core/danmaku.cpp
    src/core/danmaku_text.cpp
    src/core/dandanplay_source.cpp
    src/core/animeko_danmaku_parse.cpp
    src/core/animeko_danmaku_source.cpp
    src/core/animeko_playback_source.cpp
    src/core/anikoto_english_source.cpp
    src/core/anime_title.cpp
    src/core/subtitle_cache.cpp
    src/core/tiny_aes.c
    src/core/chinese_conversion.cpp
    src/core/i18n.cpp
    src/core/danmaku_registry.cpp
    src/core/sha256.cpp
    src/core/resolver.cpp
    src/core/rule_engine.cpp
    src/core/rule_update.cpp
    src/core/source_selector.cpp
    src/core/store.cpp
    src/core/switch_accounts.cpp
)

if(KAZUMINX_FIXTURES)
    list(APPEND KAZUMI_CORE_SOURCES tests/fixture_http.cpp src/core/ech_client.cpp src/core/dandanplay_source.cpp)
elseif(KAZUMINX_SWITCH)
    list(APPEND KAZUMI_CORE_SOURCES src/core/curl_http.cpp src/core/ech_client.cpp src/core/ech_shims.c src/core/dandanplay_source.cpp)
endif()

# BoringSSL Switch 静态库（单线程宏 + fPIC 构建，见 docs/boringssl-scripts/bs_cross_build_st.sh）。
# fixture 构建用 ech_client 离线桩，不需要链接。
set(KAZUMINX_BSSL_DIR "$ENV{HOME}/bs-build/boringssl-main" CACHE PATH "BoringSSL source tree (include/ + build-nx-st)")
if(KAZUMINX_SWITCH AND NOT KAZUMINX_FIXTURES)
    if(NOT EXISTS "${KAZUMINX_BSSL_DIR}/build-nx-st/libssl.a")
        message(FATAL_ERROR "Missing ${KAZUMINX_BSSL_DIR}/build-nx-st/libssl.a — run docs/boringssl-scripts/bs_cross_build_st.sh in WSL first")
    endif()
endif()

add_library(kazumi_core STATIC ${KAZUMI_CORE_SOURCES})
# 主机测试构建（无 HTTP 实现）不含弹弹play 源，注册表为空、由测试注入 fake 源
if(KAZUMINX_FIXTURES OR KAZUMINX_SWITCH)
    target_compile_definitions(kazumi_core PRIVATE KAZUMINX_HAS_HTTP)
endif()
if(KAZUMINX_SWITCH)
    # kazumi_core 创建于 borealis 工具链 include 之前，不会拿到工具链的 __SWITCH__ 定义。
    # 不补上的话，core 里所有 __SWITCH__ 代码块（curl_http 代理、dandanplay 凭证、
    # ech_client 真实实现）会被静默编译成空桩 —— 阶段 3 集成时发现并修复。
    target_compile_definitions(kazumi_core PUBLIC __SWITCH__)
endif()
if(KAZUMINX_FIXTURES)
    target_compile_definitions(kazumi_core PRIVATE KAZUMINX_FIXTURES)
endif()
if(KAZUMINX_SWITCH AND NOT KAZUMINX_FIXTURES)
    # BoringSSL 头文件（ech_client.cpp）与库同口径的单线程宏
    target_include_directories(kazumi_core PUBLIC "${KAZUMINX_BSSL_DIR}/include")
    target_compile_definitions(kazumi_core PUBLIC
        OPENSSL_NO_THREADS_CORRUPT_MEMORY_AND_LEAK_SECRETS_IF_THREADED)
endif()
target_include_directories(kazumi_core PUBLIC
    "${PROJECT_SOURCE_DIR}/src"
    "${PROJECT_SOURCE_DIR}/third_party/borealis/library/include/borealis/extern"
)

# ---- Host unit tests ----
if(NOT KAZUMINX_SWITCH)
    enable_testing()
    add_executable(kazumi_core_tests tests/test_core.cpp)
    target_link_libraries(kazumi_core_tests PRIVATE kazumi_core)
    target_compile_definitions(kazumi_core_tests PRIVATE
        KAZUMINX_RULES_DIR="${PROJECT_SOURCE_DIR}/src/resources/rules")
    add_test(NAME kazumi_core_tests COMMAND kazumi_core_tests)
    return()
endif()

# ---- Nintendo Switch NRO (borealis + deko3d + libmpv + NanoVG Danmaku) ----
set(BOREALIS_DIR "${PROJECT_SOURCE_DIR}/third_party/borealis")
set(BOREALIS_LIBRARY "${BOREALIS_DIR}/library")

if(NOT EXISTS "${BOREALIS_LIBRARY}/CMakeLists.txt")
    message(FATAL_ERROR "Missing third_party/borealis. Run: git submodule update --init --recursive")
endif()

set(PLATFORM_SWITCH ON CACHE BOOL "" FORCE)
set(USE_DEKO3D ON CACHE BOOL "" FORCE)
set(CMAKE_CXX_EXTENSIONS ON)
add_compile_definitions(_GNU_SOURCE)

include("${BOREALIS_LIBRARY}/cmake/commonOption.cmake")
include("${BOREALIS_LIBRARY}/cmake/toolchain.cmake")
add_definitions(-DFONS_HASH_LUT_SIZE=4096)

add_subdirectory("${BOREALIS_LIBRARY}" "${CMAKE_BINARY_DIR}/borealis")

add_executable(KazumiNX
    src/main.cpp
    src/core/ech_http_client.cpp
    src/view/mpv_core.cpp
    src/view/danmaku_overlay.cpp
    src/view/color_emoji_atlas.cpp
    src/view/image_loader.cpp
    src/view/anime_title_label.cpp
    src/view/video_view.cpp
    src/pages/main_activity.cpp
    src/pages/detail_activity.cpp
    src/pages/player_activity.cpp
    src/pages/player_settings_activity.cpp
    src/pages/log_activity.cpp
    src/pages/info_activity.cpp
    src/pages/emoji_preview_activity.cpp
    "${BOREALIS_LIBRARY}/lib/platforms/switch/switch_wrapper.c"
)

set(KAZUMI_MPV_LIBS
    mpv
    deko3d uam
    avfilter swscale avformat avcodec dav1d swresample avutil
    placebo ass harfbuzz fribidi freetype
    mbedtls mbedx509 mbedcrypto lua5.1
    png16 bz2 z m
)

target_link_libraries(KazumiNX PRIVATE
    kazumi_core
    borealis
    ${KAZUMI_MPV_LIBS}
    curl z nx
)
if(KAZUMINX_SWITCH AND NOT KAZUMINX_FIXTURES)
    target_link_directories(KazumiNX PRIVATE "${KAZUMINX_BSSL_DIR}/build-nx-st")
    target_link_libraries(KazumiNX PRIVATE ssl crypto)
endif()
target_include_directories(KazumiNX PRIVATE "${PROJECT_SOURCE_DIR}/src")
target_compile_definitions(KazumiNX PRIVATE KAZUMI_VERSION="${KAZUMI_DISPLAY_VERSION}")
if(KAZUMINX_FIXTURES)
    set_source_files_properties(tests/ui_replay.cpp src/main.cpp src/pages/emoji_preview_activity.cpp
        PROPERTIES COMPILE_DEFINITIONS KAZUMINX_FIXTURES)
endif()
if(KAZUMINX_UI_TEST)
    if(KAZUMINX_FIXTURES)
        target_sources(KazumiNX PRIVATE tests/ui_replay.cpp)
    else()
        # Real-network emulator acceptance harness: reads audit_keys.txt and
        # drives the same onControllerButtonPressed path without OS input.
        target_sources(KazumiNX PRIVATE tests/live_audit.cpp)
    endif()
    target_compile_definitions(KazumiNX PRIVATE KAZUMINX_UI_TEST)
endif()
if(KAZUMINX_ENABLE_COVERS)
    target_compile_definitions(KazumiNX PRIVATE KAZUMINX_ENABLE_COVERS)
endif()

# ---- romfs + .nro ----
set(KAZUMI_ROMFS "${CMAKE_BINARY_DIR}/romfs")
gen_dksh("${KAZUMI_ROMFS}/shaders")

set(KAZUMI_ROMFS_ASSETS
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${BOREALIS_DIR}/resources/img/sys" "${KAZUMI_ROMFS}/img/sys"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${BOREALIS_DIR}/resources/material" "${KAZUMI_ROMFS}/material"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${PROJECT_SOURCE_DIR}/src/resources/i18n" "${KAZUMI_ROMFS}/i18n"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${PROJECT_SOURCE_DIR}/src/resources/font" "${KAZUMI_ROMFS}/font"
    # Borealis provides the actual Switch UI fonts. They used to be copied into
    # src/resources/font manually, so a clean checkout built a tofu-only NRO.
    # Copy them from the framework on every build to keep ROMFS reproducible.
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${BOREALIS_DIR}/resources/font" "${KAZUMI_ROMFS}/font"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${PROJECT_SOURCE_DIR}/src/resources/emoji_color" "${KAZUMI_ROMFS}/emoji_color"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${PROJECT_SOURCE_DIR}/src/resources/player" "${KAZUMI_ROMFS}/player"
    COMMAND ${CMAKE_COMMAND} -E remove_directory "${KAZUMI_ROMFS}/licenses"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${PROJECT_SOURCE_DIR}/src/resources/licenses" "${KAZUMI_ROMFS}/licenses"
    # copy_directory 不删除目标里的旧文件；先清掉规则目录，避免已下线的 MXdm/akianime 等
    # 上次构建残留继续被打进 romfs。
    COMMAND ${CMAKE_COMMAND} -E remove_directory "${KAZUMI_ROMFS}/rules"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${PROJECT_SOURCE_DIR}/src/resources/rules" "${KAZUMI_ROMFS}/rules"
)
if(DEFINED ENV{DEVKITPRO})
    set(KAZUMI_CA_BUNDLE "$ENV{DEVKITPRO}/pacman/etc/ssl/certs/cacert.pem")
    if(EXISTS "${KAZUMI_CA_BUNDLE}")
        list(APPEND KAZUMI_ROMFS_ASSETS
            COMMAND ${CMAKE_COMMAND} -E copy "${KAZUMI_CA_BUNDLE}" "${KAZUMI_ROMFS}/cacert.pem")
    endif()
endif()

set(KAZUMI_PACKAGE "KazumiNX.nro")
if(KAZUMINX_FIXTURES)
    set(KAZUMI_PACKAGE "KazumiNX-fixtures.nro")
elseif(KAZUMINX_UI_TEST)
    set(KAZUMI_PACKAGE "KazumiNX-replay.nro")
endif()
add_custom_target(${KAZUMI_PACKAGE} ALL
    DEPENDS KazumiNX
    COMMAND ${CMAKE_COMMAND} -E make_directory "${KAZUMI_ROMFS}"
    ${KAZUMI_ROMFS_ASSETS}
    COMMAND ${NX_NACPTOOL_EXE} --create KazumiNX "${KAZUMI_AUTHOR}" "${KAZUMI_DISPLAY_VERSION}" "${CMAKE_BINARY_DIR}/KazumiNX.nacp"
    COMMAND ${NX_ELF2NRO_EXE} $<TARGET_FILE:KazumiNX> "${CMAKE_BINARY_DIR}/${KAZUMI_PACKAGE}"
            --icon=${PROJECT_SOURCE_DIR}/src/resources/icon.jpg
            --nacp=${CMAKE_BINARY_DIR}/KazumiNX.nacp
            --romfsdir=${KAZUMI_ROMFS}
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
    COMMENT "Packing ${KAZUMI_PACKAGE}"
)
