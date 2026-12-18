cmake_minimum_required(VERSION 3.20)
project(spotcloud-lyric LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Unicode preprocessor definitions
add_compile_definitions(
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
)

# MSVC-specific flags
if (MSVC)
    # Static CRT (/MT in Release, /MTd in Debug) for standalone single-exe distribution
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_compile_options(
        /std:c++20
        /W4
        /permissive-
        /EHsc
        /utf-8
    )
    # Release optimization flags
    set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} /O2 /Ob2 /GF /Gy")
endif()

# Include directories
include_directories(
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/vendor
    ${CMAKE_CURRENT_SOURCE_DIR}/resources
)

# Static library: spotcloud_foundation
add_library(spotcloud_foundation STATIC
    src/utils/string_utils.h
    src/utils/string_utils.cpp
    src/utils/emoji_mapper.h
    src/utils/emoji_mapper.cpp
    src/utils/raii.h
    src/utils/color_palette.h
    src/utils/color_palette.cpp
    src/config/config.h
    src/config/config.cpp
)

target_include_directories(spotcloud_foundation PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/vendor
)

# color_palette.cpp ships a standalone CLI main; the library build supplies its own entry point.
target_compile_definitions(spotcloud_foundation PRIVATE COLOR_PALETTE_NO_MAIN)

target_link_libraries(spotcloud_foundation PUBLIC
    shell32.lib
    ole32.lib
    shlwapi.lib
    user32.lib
    gdi32.lib
)

# Static library: spotcloud_netease
add_library(spotcloud_netease STATIC
    src/netease/winhttp_utils.h
    src/netease/winhttp_utils.cpp
    src/netease/crypto.h
    src/netease/crypto.cpp
    src/netease/title_cleaner.h
    src/netease/title_cleaner.cpp
    src/netease/song_matcher.h
    src/netease/song_matcher.cpp
    src/netease/lyric_data.h
    src/netease/lyric_data.cpp
    src/netease/qqmusic_client.h
    src/netease/qqmusic_client.cpp
    src/netease/netease_client.h
    src/netease/netease_client.cpp
)

target_include_directories(spotcloud_netease PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/vendor
)

target_link_libraries(spotcloud_netease PUBLIC
    spotcloud_foundation
    bcrypt.lib
    winhttp.lib
)

# Static library: spotcloud_smtc
add_library(spotcloud_smtc STATIC
    src/smtc/track_info.h
    src/smtc/player_filter.h
    src/smtc/player_filter.cpp
    src/smtc/smtc_listener.h
    src/smtc/smtc_listener.cpp
    src/smtc/smtc_controller.h
    src/smtc/smtc_controller.cpp
)

target_include_directories(spotcloud_smtc PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/vendor
)

target_link_libraries(spotcloud_smtc PUBLIC
    spotcloud_foundation
    windowsapp.lib
    user32.lib
    ole32.lib
)

# Static library: spotcloud_window
add_library(spotcloud_window STATIC
    src/window/window.h
    src/window/window.cpp
    src/window/tray.h
    src/window/tray.cpp
    src/window/hotkey.h
    src/window/hotkey.cpp
)

target_include_directories(spotcloud_window PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/vendor
)

target_link_libraries(spotcloud_window PUBLIC
    spotcloud_foundation
    dwmapi.lib
    shell32.lib
    user32.lib
    gdi32.lib
)

# Static library: spotcloud_render
add_library(spotcloud_render STATIC
    src/render/safe_dib_section.h
    src/render/safe_dib_section.cpp
    src/render/font_manager.h
    src/render/font_manager.cpp
    src/render/image_cache.h
    src/render/image_cache.cpp
    src/render/album_palette.h
    src/render/album_palette.cpp
    src/render/d2d_renderer.h
    src/render/d2d_renderer.cpp
    src/render/ui_geometry.h
    src/render/animation.h
    src/render/animation.cpp
    src/render/ui_components.h
    src/render/ui_internal.h
    src/render/ui_context.cpp
    src/render/ui_layout.cpp
    src/render/ui_icons.cpp
    src/render/ui_components.cpp
)

target_include_directories(spotcloud_render PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/vendor
)

target_link_libraries(spotcloud_render PUBLIC
    spotcloud_foundation
    spotcloud_window
    spotcloud_smtc
    spotcloud_netease
    d2d1.lib
    dwrite.lib
    windowscodecs.lib
    dwmapi.lib
    user32.lib
    gdi32.lib
    ole32.lib
    psapi.lib
)

# Enable CTest
enable_testing()

# Test executable: test_foundation
add_executable(test_foundation
    tests/test_foundation.cpp
)

target_link_libraries(test_foundation PRIVATE
    spotcloud_foundation
    windowsapp.lib
    d2d1.lib
    dwrite.lib
    windowscodecs.lib
    dwmapi.lib
    winhttp.lib
    bcrypt.lib
    user32.lib
    gdi32.lib
    shell32.lib
    ole32.lib
    shlwapi.lib
)

add_test(NAME test_foundation COMMAND test_foundation)

# Test executable: test_emoji_mapper
add_executable(test_emoji_mapper
    tests/test_emoji_mapper.cpp
)

target_link_libraries(test_emoji_mapper PRIVATE
    spotcloud_foundation
)

add_test(NAME test_emoji_mapper COMMAND test_emoji_mapper)

# Test executable: test_color_palette
add_executable(test_color_palette
    tests/test_color_palette.cpp
)

target_link_libraries(test_color_palette PRIVATE
    spotcloud_foundation
)

add_test(NAME test_color_palette COMMAND test_color_palette)

# Test executable: test_crypto
add_executable(test_crypto
    tests/test_crypto.cpp
)

target_link_libraries(test_crypto PRIVATE
    spotcloud_netease
    spotcloud_foundation
    bcrypt.lib
    winhttp.lib
)

add_test(NAME test_crypto COMMAND test_crypto)

# Test executable: test_matcher
add_executable(test_matcher
    tests/test_matcher.cpp
)

target_link_libraries(test_matcher PRIVATE
    spotcloud_netease
    spotcloud_foundation
    bcrypt.lib
    winhttp.lib
)

add_test(NAME test_matcher COMMAND test_matcher)

# Test executable: test_lyrics
add_executable(test_lyrics
    tests/test_lyrics.cpp
)

target_link_libraries(test_lyrics PRIVATE
    spotcloud_netease
    spotcloud_foundation
    bcrypt.lib
    winhttp.lib
)

add_test(NAME test_lyrics COMMAND test_lyrics)

# Test executable: test_smtc
add_executable(test_smtc
    tests/test_smtc.cpp
)

target_link_libraries(test_smtc PRIVATE
    spotcloud_smtc
    spotcloud_foundation
    windowsapp.lib
    user32.lib
    ole32.lib
)

add_test(NAME test_smtc COMMAND test_smtc)

# Test executable: test_window
add_executable(test_window
    tests/test_window.cpp
)

target_link_libraries(test_window PRIVATE
    spotcloud_window
    spotcloud_foundation
    dwmapi.lib
    shell32.lib
    user32.lib
    gdi32.lib
)

add_test(NAME test_window COMMAND test_window)

# Test executable: test_render_mem
add_executable(test_render_mem
    tests/test_render_mem.cpp
)

target_link_libraries(test_render_mem PRIVATE
    spotcloud_render
    spotcloud_window
    spotcloud_foundation
    spotcloud_smtc
    spotcloud_netease
    d2d1.lib
    dwrite.lib
    windowscodecs.lib
    dwmapi.lib
    user32.lib
    gdi32.lib
    ole32.lib
    psapi.lib
)

add_test(NAME test_render_mem COMMAND test_render_mem)

# Test executable: test_input_handler
add_executable(test_input_handler
    tests/test_input_handler.cpp
    src/app/input_handler.h
    src/app/input_handler.cpp
    src/app/async_tasks.h
    src/app/async_tasks.cpp
)

target_link_libraries(test_input_handler PRIVATE
    spotcloud_render
    spotcloud_window
    spotcloud_smtc
    spotcloud_netease
    spotcloud_foundation
    windowsapp.lib
    d2d1.lib
    dwrite.lib
    windowscodecs.lib
    dwmapi.lib
    winhttp.lib
    bcrypt.lib
    user32.lib
    gdi32.lib
    shell32.lib
    ole32.lib
    shlwapi.lib
    psapi.lib
)

add_test(NAME test_input_handler COMMAND test_input_handler)

# Optional live network probe (not part of automated offline ctest)
add_executable(test_netease_live
    tests/test_netease_live.cpp
)

target_link_libraries(test_netease_live PRIVATE
    spotcloud_netease
    spotcloud_foundation
    bcrypt.lib
    winhttp.lib
)

# Main Native Desktop Widget Executable: spotcloud
add_executable(spotcloud
    src/main.cpp
    src/app/app_state.h
    src/app/async_tasks.h
    src/app/async_tasks.cpp
    src/app/cover_appearance.h
    src/app/cover_appearance.cpp
    src/app/input_handler.h
    src/app/input_handler.cpp
    src/app/lyric_sync.h
    src/app/lyric_sync.cpp
    src/app/app_controller.h
    src/app/app_controller.cpp
    src/spotcloud.manifest
    resources/spotcloud.rc
)

target_include_directories(spotcloud PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/vendor
)

target_link_libraries(spotcloud PRIVATE
    spotcloud_render
    spotcloud_window
    spotcloud_smtc
    spotcloud_netease
    spotcloud_foundation
    windowsapp.lib
    d2d1.lib
    dwrite.lib
    windowscodecs.lib
    dwmapi.lib
    winhttp.lib
    bcrypt.lib
    user32.lib
    gdi32.lib
    shell32.lib
    ole32.lib
    shlwapi.lib
    psapi.lib
)

set_target_properties(spotcloud PROPERTIES
    OUTPUT_NAME "spotcloud-lyric"
)

if (MSVC)
    set_target_properties(spotcloud PROPERTIES
        WIN32_EXECUTABLE TRUE
        VS_DPI_AWARE "PerMonitor"
    )
endif()


