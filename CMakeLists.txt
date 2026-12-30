# piccoletto: piccolo's companion app. The phone as a gamepad for piccolo,
# remote play (piccolo streams, the phone plays) and managing devices. It never
# runs games itself. Self-contained: every dependency is a submodule in deps/
# (third-party ones, and multitap's libraries in deps/common). Build:
#   git clone --recursive https://github.com/multitap-org/piccoletto.git
#   cmake -S piccoletto -B piccoletto/build -G Ninja && cmake --build piccoletto/build

cmake_minimum_required(VERSION 3.25)

# ccache as a compiler launcher when it's installed and runs (see piccolo).
find_program(MULTITAP_CCACHE ccache)
if(MULTITAP_CCACHE)
    execute_process(COMMAND "${MULTITAP_CCACHE}" --version
                    RESULT_VARIABLE _ccache_result OUTPUT_QUIET ERROR_QUIET)
    if(_ccache_result EQUAL 0)
        set(CMAKE_C_COMPILER_LAUNCHER   "${MULTITAP_CCACHE}" CACHE STRING "")
        set(CMAKE_CXX_COMPILER_LAUNCHER "${MULTITAP_CCACHE}" CACHE STRING "")
    else()
        message(WARNING "ccache (${MULTITAP_CCACHE}) doesn't run; building without it")
    endif()
endif()

project(piccoletto LANGUAGES C CXX)

# ---------------------------------------------------------------------------
# Options (the MULTITAP_ names are the project's: its libraries read them)
# ---------------------------------------------------------------------------
option(MULTITAP_SYSTEM_SDL3        "Use the system SDL3 instead of deps/SDL" OFF)
option(MULTITAP_WARNINGS_AS_ERRORS "Treat warnings in our own code as errors"    OFF)
option(MULTITAP_SANITIZE           "Build our own code with ASan + UBSan"         OFF)
option(MULTITAP_BUILD_TESTS        "Build tests and register CTest tests"         ON)
option(MULTITAP_DRMINGW           "Windows (MSYS2 UCRT64): a crash leaves a report with its stack, piccoletto-debug.RPT" OFF)
if(WIN32 AND MULTITAP_DRMINGW)
    # What the report reads: DWARF line numbers, and the frame pointers to walk
    # the stack, in the libraries too.
    add_compile_options(-g -fno-omit-frame-pointer)
endif()
# OpenGL ES path (piccolo's docs/gl.md): the window falls back to GLES when Vulkan
# isn't usable (MULTITAP_GPU=gl forces it). ImGui's GL backend is built either in its
# desktop mode (GLES 3 / desktop GL) or, with this ON, for GLES 2 (Android 5, Tegra 4).
option(MULTITAP_GL_ES2             "ImGui's GL backend for GLES 2 (and GLES 2.0 contexts)" OFF)
# Vulkan in the build. OFF: OpenGL ES only, nothing links libvulkan (the
# browser build, web/build.sh: WebGL 2).
option(MULTITAP_GPU_VULKAN         "Vulkan in the build (OFF: OpenGL ES only, the browser)" ON)


if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ---------------------------------------------------------------------------
# Submodule check
# ---------------------------------------------------------------------------
foreach(_dep imgui/imgui.cpp libsamplerate/src/samplerate.c gamemode/lib/gamemode_client.h enet/include/enet.h
             beacon/wire/beacon_wire.cpp
             monocypher/src/monocypher.c 7zip/C/Sha256.c librashader/include/librashader.h piccolo-shaders/README.md
             piccolo-shaders-legacy/README.md
             common/hosts-common/CMakeLists.txt common/multitap-net/CMakeLists.txt common/frontends-common/CMakeLists.txt
             common/retroui/CMakeLists.txt)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/deps/${_dep}")
        message(FATAL_ERROR "deps/${_dep} is missing. Run: git submodule update --init --recursive")
    endif()
endforeach()

# ---------------------------------------------------------------------------
# Third-party dependencies (built with their own defaults, not our warnings)
# ---------------------------------------------------------------------------
if(MULTITAP_GPU_VULKAN)
    find_package(Vulkan REQUIRED)
endif()

if(MULTITAP_SYSTEM_SDL3)
    find_package(SDL3 CONFIG REQUIRED)
else()
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/deps/SDL/CMakeLists.txt")
        message(FATAL_ERROR "deps/SDL is empty. Run: git submodule update --init --recursive")
    endif()
    set(SDL_SHARED       OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC       ON  CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SDL_EXAMPLES     OFF CACHE BOOL "" FORCE)
    add_subdirectory(deps/SDL EXCLUDE_FROM_ALL SYSTEM)
endif()

# Dear ImGui core + SDL3 platform backend + Vulkan and OpenGL renderer backends, straight
# from the submodule (nothing copied or patched).
set(IMGUI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/deps/imgui")
add_library(imgui STATIC
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_demo.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_sdl3.cpp
    ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
)
target_include_directories(imgui SYSTEM PUBLIC ${IMGUI_DIR} ${IMGUI_DIR}/backends)
target_link_libraries(imgui PUBLIC SDL3::SDL3)
if(MULTITAP_GPU_VULKAN)
    target_sources(imgui PRIVATE ${IMGUI_DIR}/backends/imgui_impl_vulkan.cpp)
    target_link_libraries(imgui PUBLIC Vulkan::Vulkan)
endif()
if(MULTITAP_GL_ES2)
    # GLES 2 mode calls libGLESv2 directly (its own header, no loader).
    find_library(MULTITAP_GLESV2_LIBRARY NAMES GLESv2 REQUIRED)
    target_compile_definitions(imgui PUBLIC IMGUI_IMPL_OPENGL_ES2)
    target_link_libraries(imgui PUBLIC ${MULTITAP_GLESV2_LIBRARY})
elseif(EMSCRIPTEN)
    # The browser: WebGL 2. ImGui's backend would pick ES 2 ("#version 100")
    # by itself under Emscripten; gl_context makes an ES 3.0 context and
    # gives ImGui "#version 300 es", so both are told ES 3 (as piccolo).
    target_compile_definitions(imgui PUBLIC IMGUI_IMPL_OPENGL_ES3)
elseif(ANDROID)
    # On Android ImGui's backend picks GLES 3 itself and calls libGLESv3 directly.
    target_link_libraries(imgui PUBLIC GLESv3)
else()
    # Desktop mode loads GL at run time (dlopen).
    target_link_libraries(imgui PUBLIC ${CMAKE_DL_LIBS})
endif()

if(MULTITAP_BUILD_TESTS)
    enable_testing()
endif()

# ---------------------------------------------------------------------------
# multitap's libraries (submodules). hosts-common first: it brings the
# project's CMake helpers (multitap_set_project_flags, ...).
# ---------------------------------------------------------------------------
set(MULTITAP_DEPS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/deps")
# The project's CMake helpers (hosts-common's cmake/multitap.cmake) included
# here first, as piccolo does: MULTITAP_COPY_PRESETS_SCRIPT, set in
# hosts-common's own scope, would not reach this file (the presets' copy got
# an empty script on Windows and in the Flatpak). hosts-common's own include
# then does nothing (include_guard).
include("${CMAKE_CURRENT_SOURCE_DIR}/deps/common/hosts-common/cmake/multitap.cmake")
add_subdirectory(deps/common/hosts-common)
# The network core (no GUI), before frontends-common: its frontend_net builds on it.
add_subdirectory(deps/common/multitap-net)
add_subdirectory(deps/common/frontends-common)
add_subdirectory(deps/common/retroui)

# Where builds are copied so they're easy to find and run, like piccolo's
# (hosts-common's multitap_default_install_dir: Linux
# $XDG_DATA_HOME/piccoletto, macOS ~/Library/Application Support/piccoletto,
# Windows %USERPROFILE%/piccoletto; nothing from sanitizer builds): the same
# folder piccoletto keeps its files in (app_files.cpp, frontends-common's
# app_paths_root; on Windows next to the program). Empty =
# don't copy. A git worktree doesn't copy unless MULTITAP_COPY_FROM_WORKTREE
# is on (multitap_install_dir_for_checkout): parallel work would otherwise
# overwrite the piccoletto being tried. The copy steps use
# _piccoletto_install, the result of that rule.
multitap_default_install_dir(_piccoletto_dir_default piccoletto)
set(MULTITAP_PICCOLETTO_DIR "${_piccoletto_dir_default}" CACHE PATH "Copy piccoletto here after building (empty = don't)")
multitap_install_dir_for_checkout(_piccoletto_install "${MULTITAP_PICCOLETTO_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}" piccoletto)

# ---------------------------------------------------------------------------
# piccoletto
# ---------------------------------------------------------------------------
# src/'s folders, named as piccolo's: files include
# each other by name alone.
# (src/ itself has app_icon.h and piccoletto.rc.in: hosts-common's
# make_app_icon.py writes them there.)
set(PICCOLETTO_SOURCE_FOLDERS
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/app"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/windows"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/widgets"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/net"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/input"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/settings"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/ui"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/platform"
)
# What needs no screen: talking to the hosts, the settings, the platform's
# bodies. Built once as piccoletto_logic, which the app and the tests link (as
# piccolo's piccolo_logic). It sees only its own folders: a file of src/net
# that includes a screen's header fails to compile, and so does one that
# includes ImGui's: it links the libraries' no-ImGui parts (the _core targets).
set(PICCOLETTO_NET_SOURCES
    src/net/hosts.cpp
    src/net/known_hosts.cpp
    src/net/discovery.cpp
    src/net/host_link.cpp
    src/net/paired_link.cpp
    src/net/speed_test.cpp
    src/net/pairing.cpp
    src/net/remote_stream.cpp
    src/net/stream_latency.cpp
    src/net/host_ports.cpp
    src/net/guest_link.cpp
    src/net/public_rooms.cpp
    src/net/host_texts.cpp
)
set(PICCOLETTO_SOURCES
    src/app/main.cpp
    src/app/app_hosts.cpp
    src/app/app_files.cpp
    src/app/app_ui_modes.cpp
    src/app/app_input.cpp
    src/app/app_pair.cpp
    src/app/app_rooms.cpp
    src/app/app_shaders.cpp
    src/app/app_stream.cpp
    src/app/app_ui.cpp
    src/app/app_web.cpp
    src/app/app_debug.cpp
    src/windows/home_screen.cpp
    src/windows/pair_screen.cpp
    src/windows/settings_screen.cpp
    src/windows/gamepad_screen.cpp
    src/windows/remote_play_screen.cpp
    src/windows/debug_screen.cpp
    src/windows/rooms_screen.cpp
    src/widgets/title_bar.cpp
    src/widgets/quick_menu.cpp
    src/widgets/ports_widget.cpp
    src/widgets/stream_view.cpp
    src/widgets/held_connecting.cpp
    src/widgets/stream_stats.cpp
    src/widgets/remote_hud.cpp
    src/widgets/touch_pad.cpp
    src/widgets/game_pointer.cpp
    src/input/real_gamepad.cpp
    src/ui/web_shell.cpp
    src/ui/piccoletto_text.cpp
    src/ui/piccoletto_theme.cpp
    src/windows/first_start_screen.cpp
    src/widgets/theme_list.cpp
    src/widgets/setting_rows.cpp
)
# UI text: src/ui/strings.txt is the one English source (as piccolo's). The
# build turns it into the string IDs (enum class Str), the English table and
# piccoletto.pot (the translators' template), all in the build folder. The
# table is built into piccoletto_logic: the network layer names its words by
# Str (hosts_refusal_text...) and the screens translate them.
set(PICCOLETTO_GENERATED "${CMAKE_CURRENT_BINARY_DIR}/generated")
add_custom_command(
    OUTPUT "${PICCOLETTO_GENERATED}/piccoletto_strings.h" "${PICCOLETTO_GENERATED}/piccoletto_strings.cpp"
           "${PICCOLETTO_GENERATED}/piccoletto.pot"
    COMMAND multitap_strings_generator "${CMAKE_CURRENT_SOURCE_DIR}/src/ui/strings.txt" piccoletto "${PICCOLETTO_GENERATED}"
    DEPENDS multitap_strings_generator "${CMAKE_CURRENT_SOURCE_DIR}/src/ui/strings.txt"
    COMMENT "Generating piccoletto's string IDs from strings.txt"
    VERBATIM)

set(PICCOLETTO_LOGIC_FOLDERS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/net"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/settings"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/platform"
    "${PICCOLETTO_GENERATED}"
)
add_library(piccoletto_logic STATIC
    ${PICCOLETTO_NET_SOURCES}
    src/settings/piccoletto_settings.cpp
    src/settings/shader_presets.cpp
    src/platform/platform.cpp
    src/platform/platform_fetch.cpp
    "${PICCOLETTO_GENERATED}/piccoletto_strings.cpp"
)
target_include_directories(piccoletto_logic PUBLIC ${PICCOLETTO_LOGIC_FOLDERS})
target_link_libraries(piccoletto_logic PUBLIC frontend_common_core frontend_net_core retroui_core)
multitap_set_project_flags(piccoletto_logic)
# net_http (the build record's download, the beacon's public rooms) where
# frontends-common built it; the browser build has none (its page fetches).
if(TARGET frontend_download)
    target_compile_definitions(piccoletto_logic PUBLIC PICCOLETTO_HTTP=1)
endif()
if(EMSCRIPTEN)
    # platform.h's bodies that only the page has (ROTATE's orientation lock).
    target_sources(piccoletto_logic PRIVATE src/platform/platform_web.cpp)
    # The functions the page calls (web_shell.h's bridge): browser only.
    list(APPEND PICCOLETTO_SOURCES src/platform/web_shell_web.cpp)
endif()
if(ANDROID)
    # Android (hosts-common's cmake/android-toolchain.cmake, android/build-apk.sh):
    # the same piccoletto as libmain.so, which SDL's Java activity loads and
    # whose SDL_main (main.cpp's main, renamed by SDL_main.h) it calls.
    add_library(piccoletto SHARED ${PICCOLETTO_SOURCES})
    set_target_properties(piccoletto PROPERTIES
        OUTPUT_NAME "main"
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")   # where build-apk.sh picks it up
    target_link_libraries(piccoletto PRIVATE android log)
else()
    add_executable(piccoletto ${PICCOLETTO_SOURCES})
endif()
target_include_directories(piccoletto PRIVATE ${PICCOLETTO_SOURCE_FOLDERS})
target_link_libraries(piccoletto PRIVATE piccoletto_logic frontend_common frontend_net retroui)

set(PICCOLETTO_VERSION_BASE 0.3.5)
multitap_version(PICCOLETTO_VERSION ${PICCOLETTO_VERSION_BASE} "${CMAKE_CURRENT_SOURCE_DIR}")
multitap_write_version_header("${PICCOLETTO_GENERATED}" piccoletto PICCOLETTO_VERSION "${PICCOLETTO_VERSION}")
# piccoletto_commit.h, PICCOLETTO_COMMIT: the commit, for DEBUG.
multitap_write_commit_header("${PICCOLETTO_GENERATED}" piccoletto PICCOLETTO_COMMIT "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(piccoletto PRIVATE "${PICCOLETTO_GENERATED}")
message(STATUS "piccoletto ${PICCOLETTO_VERSION}")

# Windows: the .exe's icon, as a resource (assets/windows/piccoletto.ico, made
# by hosts-common's tools/make_app_icon.py from the same PNGs as the window
# icon, src/app_icon.h).
if(WIN32)
    enable_language(RC)
    set(PICCOLETTO_ICO "${CMAKE_CURRENT_SOURCE_DIR}/assets/windows/piccoletto.ico")
    configure_file(src/piccoletto.rc.in "${PICCOLETTO_GENERATED}/piccoletto.rc" @ONLY)
    target_sources(piccoletto PRIVATE "${PICCOLETTO_GENERATED}/piccoletto.rc")
    set_source_files_properties("${PICCOLETTO_GENERATED}/piccoletto.rc" PROPERTIES OBJECT_DEPENDS "${PICCOLETTO_ICO}")
    # A GUI program, as piccolo: a double click opens no console window
    # (Andrés, 2026-12-17). SDL_main.h gives it its WinMain; from a terminal
    # its text still shows there (frontends-common's app_console_attach).
    set_target_properties(piccoletto PROPERTIES WIN32_EXECUTABLE ON)
    # A debug build is piccoletto-debug.exe: copied to piccoletto's folder it
    # sits next to the normal one (Andrés, 2026-12-25, as piccolo's).
    # It is a console program: it always opens with its log window, and writes
    # piccoletto-debug.log in piccoletto's folder.
    if(CMAKE_BUILD_TYPE MATCHES "^(Debug|RelWithDebInfo)$")
        set_target_properties(piccoletto PROPERTIES OUTPUT_NAME piccoletto-debug WIN32_EXECUTABLE OFF)
        target_compile_definitions(piccoletto PRIVATE PICCOLETTO_WINDOWS_DEBUG=1)
    endif()
endif()
frontends_common_copy_crash_log(piccoletto "${_piccoletto_install}")

multitap_set_project_flags(piccoletto)
if(EMSCRIPTEN)
    # The browser build (web/build.sh): piccoletto.js + piccoletto.wasm, the
    # same recipe as piccolo's (its CMakeLists.txt, docs/wasm.md). WebGL 2;
    # threads (net_client_service's thread; WebRTC itself lives on the page's
    # main thread, multitap-net's net_webrtc.js, linked by multitap_net);
    # fixed memory (growing it with threads makes every JS access slow).
    # WasmFS in memory: piccoletto's folder is kept on OPFS by the page
    # (frontends-common's app_storage, web/multitap-storage.js). REMOTE PLAY's
    # shaders: the OpenGL ES presets (deps/piccolo-shaders-legacy), embedded
    # at /shaders/gl (SDL's base path is /; a few KB, so no .data file for
    # the page to ship); the slang ones need librashader, which doesn't run
    # in a browser.
    target_link_options(piccoletto PRIVATE
        -pthread
        -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2
        -sINITIAL_MEMORY=128mb
        -sSTACK_SIZE=1mb -sDEFAULT_PTHREAD_STACK_SIZE=1mb
        -sEXPORTED_RUNTIME_METHODS=FS,ENV,ccall
        -sWASMFS -sPTHREAD_POOL_SIZE=5   # 5: the paired links' thread too
        "--embed-file=${CMAKE_CURRENT_SOURCE_DIR}/deps/piccolo-shaders-legacy@/shaders/gl"
        "--exclude-file=${CMAKE_CURRENT_SOURCE_DIR}/deps/piccolo-shaders-legacy/.git"
        # COLOR PROFILE's pass 0 and the final scales on OpenGL ES
        # (frontends-common's shaders/picture/gl), where main.cpp looks.
        "--embed-file=${FRONTENDS_COMMON_PICTURE_SHADERS}/gl@/shaders/picture/gl"
        # The translations (lang/<code>.po, a few KB), where piccoletto_text.cpp
        # looks next to the program.
        "--embed-file=${CMAKE_CURRENT_SOURCE_DIR}/lang@/lang"
        # The page's FS calls (mkdirTree, writeFile: multitap-storage.js) need
        # the whole JS filesystem API.
        -sFORCE_FILESYSTEM
        $<$<CONFIG:Debug>:-sASSERTIONS=2>)
elseif(NOT ANDROID)
    multitap_copy_after_build(piccoletto "${_piccoletto_install}")
endif()

# Translations (lang/<code>.po) next to the program, in the build folder and
# in piccoletto's own folder (as piccolo's). Android packs lang/ into the APK
# (android/build-apk.sh) and the browser embeds it (above).
if(NOT ANDROID AND NOT EMSCRIPTEN)
    add_custom_command(TARGET piccoletto POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/lang" "$<TARGET_FILE_DIR:piccoletto>/lang"
        VERBATIM)
    if(_piccoletto_install)
        add_custom_target(copy_piccoletto_lang ALL
            COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/lang" "${_piccoletto_install}/lang"
            DEPENDS piccoletto
            COMMENT "Copying piccoletto's translations to ${_piccoletto_install}/lang"
            VERBATIM)
    endif()
endif()

# REMOTE PLAY's shaders next to the program, where shader_presets.h looks:
# piccolo's curated slang presets (deps/piccolo-shaders, each file under its
# own license) in shaders/presets, the OpenGL ES ones
# (deps/piccolo-shaders-legacy) in shaders/gl, and COLOR PROFILE's pass 0
# with the final scales (frontends-common's, as piccolo's) in shaders/picture.
# (Android: build-apk.sh puts them in the APK; the browser embeds shaders/gl
# and shaders/picture/gl, above.)
if(NOT ANDROID AND NOT EMSCRIPTEN)
    # hosts-common's copy_presets.cmake (MULTITAP_COPY_PRESETS_SCRIPT, the
    # same as piccolo's): the folders without the submodules' .git file.
    set(PICCOLETTO_COPY_PRESETS "${MULTITAP_COPY_PRESETS_SCRIPT}")
    set(PICCOLETTO_PRESETS "${CMAKE_CURRENT_SOURCE_DIR}/deps/piccolo-shaders")
    set(PICCOLETTO_GL_PRESETS "${CMAKE_CURRENT_SOURCE_DIR}/deps/piccolo-shaders-legacy")
    add_custom_command(TARGET piccoletto POST_BUILD
        COMMAND ${CMAKE_COMMAND} -DSOURCE=${PICCOLETTO_PRESETS}
                -DDESTINATION=$<TARGET_FILE_DIR:piccoletto>/shaders/presets -P "${PICCOLETTO_COPY_PRESETS}"
        COMMAND ${CMAKE_COMMAND} -DSOURCE=${PICCOLETTO_GL_PRESETS}
                -DDESTINATION=$<TARGET_FILE_DIR:piccoletto>/shaders/gl -P "${PICCOLETTO_COPY_PRESETS}"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${FRONTENDS_COMMON_PICTURE_SHADERS}"
                "$<TARGET_FILE_DIR:piccoletto>/shaders/picture"
        COMMENT "Copying the shader presets next to piccoletto"
        VERBATIM)
    if(_piccoletto_install)
        add_custom_target(copy_piccoletto_presets ALL
            COMMAND ${CMAKE_COMMAND} -DSOURCE=${PICCOLETTO_PRESETS}
                    -DDESTINATION=${_piccoletto_install}/shaders/presets -P "${PICCOLETTO_COPY_PRESETS}"
            COMMAND ${CMAKE_COMMAND} -DSOURCE=${PICCOLETTO_GL_PRESETS}
                    -DDESTINATION=${_piccoletto_install}/shaders/gl -P "${PICCOLETTO_COPY_PRESETS}"
            COMMAND ${CMAKE_COMMAND} -E copy_directory "${FRONTENDS_COMMON_PICTURE_SHADERS}"
                    "${_piccoletto_install}/shaders/picture"
            DEPENDS piccoletto
            COMMENT "Copying the shader presets to ${_piccoletto_install}/shaders"
            VERBATIM)
    endif()
endif()

# Tests: tests/<name>_test.cpp as piccoletto_<name>_test, registered as
# piccoletto_<name> with the arguments after the name (as piccolo's). Any
# "FAIL:" line or a sanitizer's report fails it, whatever it returns.
function(piccoletto_test name)
    add_executable(piccoletto_${name}_test tests/${name}_test.cpp)
    target_link_libraries(piccoletto_${name}_test PRIVATE piccoletto_logic)
    multitap_set_project_flags(piccoletto_${name}_test)
    add_test(NAME piccoletto_${name} COMMAND piccoletto_${name}_test ${ARGN})
    set_tests_properties(piccoletto_${name} PROPERTIES
                         FAIL_REGULAR_EXPRESSION "FAIL:|ERROR: AddressSanitizer|ERROR: LeakSanitizer|runtime error:")
endfunction()

if(MULTITAP_BUILD_TESTS AND NOT EMSCRIPTEN)
    # The settings' rules (the name's cut, the default name, the old keys, the
    # pacing's plan): no GUI, no network.
    piccoletto_test(settings)
    # REMOTE PLAY's measured latency: plain numbers.
    piccoletto_test(stream_latency)
    # The beacon's public rooms: which ones this device can join, no network.
    piccoletto_test(public_rooms)
    # The page's bridge: the command and screen numbers the page's script has
    # against the program's.
    piccoletto_test(web_shell "${CMAKE_CURRENT_SOURCE_DIR}/src/ui/web_shell.h" "${CMAKE_CURRENT_SOURCE_DIR}/src/ui/screens.h"
                    "${CMAKE_CURRENT_SOURCE_DIR}/web/page/piccoletto-shell.js")
    # The UI text against the translations and the font (as piccolo's
    # piccolo_strings): a key not translated, a translation for a key that no
    # longer exists, a format that differs from English, a character the pixel
    # font can't draw.
    piccoletto_test(strings "${CMAKE_CURRENT_SOURCE_DIR}/lang" es)
    target_link_libraries(piccoletto_strings_test PRIVATE retroui_font)
endif()

# Linux only: it runs a beacon in the process (beacon_core), and
# multitap-net builds the beacon's server code only there (like its own
# net_beacon test).
if(MULTITAP_BUILD_TESTS AND NOT EMSCRIPTEN AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # src/net/hosts.* against a host in the same process over loopback (pairing,
    # connecting, discovery). Its scratch folder is emptied first.
    set(HOSTS_TEST_SCRATCH "${CMAKE_CURRENT_BINARY_DIR}/hosts_test")
    piccoletto_test(hosts "${HOSTS_TEST_SCRATCH}")
    target_link_libraries(piccoletto_hosts_test PRIVATE beacon_core)   # a beacon in the test (pair links)
    add_test(NAME piccoletto_hosts_clean COMMAND ${CMAKE_COMMAND} -E rm -rf "${HOSTS_TEST_SCRATCH}")
    set_tests_properties(piccoletto_hosts_clean PROPERTIES FIXTURES_SETUP hosts_scratch)
    set_tests_properties(piccoletto_hosts PROPERTIES
                         FIXTURES_REQUIRED hosts_scratch
                         TIMEOUT 300)   # about a minute when well; a hang must not hold CI
    # A public STREAM room from the host to this device, through the real
    # `beacon` binary (the test starts it): the list, the ping, the join.
    if(TARGET beacon AND TARGET frontend_download)
        piccoletto_test(public_join $<TARGET_FILE:beacon> "${CMAKE_CURRENT_BINARY_DIR}/public_join_test")
        add_dependencies(piccoletto_public_join_test beacon)
        set_tests_properties(piccoletto_public_join PROPERTIES TIMEOUT 120)
    endif()
endif()
