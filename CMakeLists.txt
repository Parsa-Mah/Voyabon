cmake_minimum_required(VERSION 3.24)

project(voyabon VERSION 1.0.0 LANGUAGES C CXX)

include(GNUInstallDirs)

# ------------------------------------------------------------------
# Component selection (Phase 9 P9.1). The engine/MCP subset builds without
# libsodium or the POSIX service/CLI/GUI, which is the Windows engine gate.
# Defaults preserve the full release build.
# ------------------------------------------------------------------
option(VOYABON_BUILD_SERVICE "Build the local service executable (requires the vault)" ON)
option(VOYABON_BUILD_VAULT "Build voyabon-vault (requires libsodium)" ON)
option(VOYABON_BUILD_CLI "Build the voyabon CLI (requires the service)" ON)
option(VOYABON_BUILD_GUI "Build the SDL3 GUI (requires the service)" ON)
option(VOYABON_BUILD_PLAYER "Build the lightweight standalone player" ON)
option(VOYABON_BUILD_TESTS "Build test targets (disable for mobile cross-builds)" ON)
option(VOYABON_BUILD_RENDER2D_SDLGPU "Build the optional SDL_GPU 2D renderer backend" ON)
option(VOYABON_RENDER2D_GPU_TESTS "Register the opt-in SDL_GPU smoke test in ctest (requires a GPU)" OFF)
if(VOYABON_BUILD_SERVICE AND NOT VOYABON_BUILD_VAULT)
    message(STATUS "VOYABON_BUILD_SERVICE=ON: forcing VOYABON_BUILD_VAULT=ON")
    set(VOYABON_BUILD_VAULT ON CACHE BOOL "" FORCE)
endif()
if(NOT VOYABON_BUILD_SERVICE AND (VOYABON_BUILD_CLI OR VOYABON_BUILD_GUI))
    message(STATUS "VOYABON_BUILD_SERVICE=OFF: disabling the CLI and GUI")
    set(VOYABON_BUILD_CLI OFF CACHE BOOL "" FORCE)
    set(VOYABON_BUILD_GUI OFF CACHE BOOL "" FORCE)
endif()

# AUD-P2-02: SDL3/ImGui are only fetched for targets that use them. The
# optional SDL_GPU renderer backend and the M8.0 spike have no consumer unless
# the GUI, player, or opt-in GPU tests are enabled, so a true headless
# configure must not download or build SDL3/ImGui. The normal-variable shadow
# keeps the cache option intact if the GUI/player is enabled again later.
if(VOYABON_BUILD_RENDER2D_SDLGPU AND
   NOT (VOYABON_BUILD_GUI OR VOYABON_BUILD_PLAYER OR
        (VOYABON_BUILD_TESTS AND VOYABON_RENDER2D_GPU_TESTS)))
    message(STATUS "No GUI/player/GPU-test consumer: skipping the SDL_GPU renderer backend")
    set(VOYABON_BUILD_RENDER2D_SDLGPU OFF)
endif()
set(VOYABON_NEEDS_SDL3 OFF)
if(VOYABON_BUILD_GUI OR VOYABON_BUILD_PLAYER OR VOYABON_BUILD_RENDER2D_SDLGPU)
    set(VOYABON_NEEDS_SDL3 ON)
endif()

# ------------------------------------------------------------------
# Global settings - C++23, deterministic core, no floats in game state
# ------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Build-type default below applies to SINGLE-CONFIG generators only.
# The default VS generator (multi-config) ignores CMAKE_BUILD_TYPE; build and test
# with an explicit configuration instead:
#   cmake --build build --config Release
#   ctest --test-dir build -C Release --output-on-failure
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# Warnings and encoding - strict but not pedantic-hostile. `/utf-8` keeps narrow
# string literals and source files byte-identical to the other platforms, and
# `/Zc:__cplusplus` reports the real language version. The presets must not
# replace CMAKE_CXX_FLAGS: the MSVC defaults supply `/EHsc`, without which
# caught exceptions abort the process.
if(MSVC)
    add_compile_options(/W4 /permissive- /utf-8)
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/Zc:__cplusplus>)
else()
    add_compile_options(-Wall -Wextra -pedantic)
endif()

# ------------------------------------------------------------------
# Dependencies (pinned, trusted sources only)
# FetchContent downloads at configure time; requires network access.
# If the network is unavailable, vendor these manually into third_party/.
# ------------------------------------------------------------------
include(FetchContent)
include(ExternalProject)

# nlohmann/json - single-header JSON library (MIT license).
# Used for project files and state serialization. Schema validation is done in our own code.
FetchContent_Declare(nlohmann_json
    URL https://github.com/nlohmann/json/archive/refs/tags/v3.11.3.tar.gz
    URL_HASH SHA256=0d8ef5af7f9794e3263480193c491549b2ba6cc74bb018906202ada498a79406
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(nlohmann_json)

# GoogleTest - test framework for determinism and validation tests (BSD-2-Clause license).
FetchContent_Declare(googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.tar.gz
    URL_HASH SHA256=7b42b4d6ed48810c5362c265a17faebe90dc2373c885e5216439d37927f02926
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)  # tests are build-tree only
FetchContent_MakeAvailable(googletest)

# Dear ImGui - immediate-mode GUI for the M6 viewport/editor (MIT license).
# Post-v1.0 Phase 2 uses the docking branch for the multi-panel editor; pin the
# commit (not the floating branch) and verify the archive by SHA256.
# Upstream ships no root CMakeLists.txt, so we populate the sources and compile
# its core + SDL3 backends directly into the voyabon-gui target. Only the GUI
# (and its headless interaction test) uses ImGui; headless builds skip it.
if(POLICY CMP0169)
    cmake_policy(SET CMP0169 OLD)  # FetchContent_Populate - upstream has no CMakeLists.txt
endif()
if(VOYABON_BUILD_GUI)
FetchContent_Declare(imgui
    URL https://github.com/ocornut/imgui/archive/5635ee045a44345c42ab906d341018a3123568a6.tar.gz
    URL_HASH SHA256=9864066ec9f07d75e779a6f75ce4237ce27d4f4df195b553b3731bd07d36c1db
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_GetProperties(imgui)
if(NOT imgui_POPULATED)
    FetchContent_Populate(imgui)
endif()
endif()  # VOYABON_BUILD_GUI

# SDL3 - windowing and input for the viewport (zlib license). Desktop builds
# link a static SDL; Android needs the shared SDL3 library for the Java
# SDLActivity glue (M8.5 mobile build path). Upstream tests/examples/install
# are already off for subprojects. Only fetched when a GUI, player, or SDL_GPU
# renderer consumer is enabled (AUD-P2-02).
if(VOYABON_NEEDS_SDL3)
if(ANDROID)
    set(SDL_SHARED ON CACHE BOOL "" FORCE)
    set(SDL_STATIC OFF CACHE BOOL "" FORCE)
else()
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
endif()
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
FetchContent_Declare(sdl3
    URL https://github.com/libsdl-org/SDL/archive/refs/tags/release-3.4.22.tar.gz
    URL_HASH SHA256=57f2e10625fcc9190e3393d1c28dc9162e86c72414c50fff679d3e3c3519c349
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(sdl3)
endif()  # VOYABON_NEEDS_SDL3

# stb - single-header image decode/encode utilities (public domain / MIT).
# Phase 3 asset pipeline: probe imported card art and generate thumbnails.
# Upstream ships no CMakeLists.txt, so expose it as an interface target and
# compile the implementation in voyabon-api (src/api/src/stb_impl.cpp).
FetchContent_Declare(stb
    URL https://github.com/nothings/stb/archive/6b5799bae8a1fe3792691ef4b72ae26434c3e799.tar.gz
    URL_HASH SHA256=87e9ecd2d2e0cb8fa35bf5a93ea6ca3999595ea4f0a4738ed1aac0a34cbd4da9
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_GetProperties(stb)
if(NOT stb_POPULATED)
    FetchContent_Populate(stb)
endif()
add_library(voyabon-stb INTERFACE)
target_include_directories(voyabon-stb INTERFACE "${stb_SOURCE_DIR}")

# QuickJS-ng - embeddable JavaScript engine for server-side code mode (P5.6).
# MIT license. Upstream's CMakeLists.txt adds global compile definitions and
# options, so compile the library sources directly instead of using
# FetchContent_MakeAvailable. The runtime is capability-bound: Voyabon injects
# every host function and never exposes the std/os modules, filesystem, or
# network.
FetchContent_Declare(quickjs_ng
    URL https://github.com/quickjs-ng/quickjs/archive/refs/tags/v0.18.0.tar.gz
    URL_HASH SHA256=28bcd89aa3683fd2a946537e5ce3f11cc46b5cbf3383c7561aaef3df5ff9f1dd
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_GetProperties(quickjs_ng)
if(NOT quickjs_ng_POPULATED)
    FetchContent_Populate(quickjs_ng)
endif()
add_library(voyabon-quickjs STATIC
    "${quickjs_ng_SOURCE_DIR}/dtoa.c"
    "${quickjs_ng_SOURCE_DIR}/libregexp.c"
    "${quickjs_ng_SOURCE_DIR}/libunicode.c"
    "${quickjs_ng_SOURCE_DIR}/quickjs.c")
set_target_properties(voyabon-quickjs PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS ON)
target_include_directories(voyabon-quickjs PUBLIC "${quickjs_ng_SOURCE_DIR}")
target_compile_definitions(voyabon-quickjs PRIVATE _GNU_SOURCE)
if(MSVC)
    target_compile_definitions(voyabon-quickjs PRIVATE
        WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0601)
    target_compile_options(voyabon-quickjs PRIVATE /w)
else()
    target_compile_options(voyabon-quickjs PRIVATE -funsigned-char -w)
endif()
find_package(Threads REQUIRED)
if(UNIX)
    target_link_libraries(voyabon-quickjs PUBLIC m ${CMAKE_DL_LIBS} Threads::Threads)
else()
    target_link_libraries(voyabon-quickjs PUBLIC Threads::Threads)
endif()

# libsodium - ISC-licensed crypto primitives for the Phase 6 vault
# (XChaCha20-Poly1305, Argon2id, secure zeroization). On Unix the pinned
# autotools release is built with ExternalProject. On Windows (Phase 9) the
# pinned official MSVC archive is fetched and verified unless the caller points
# VOYABON_SODIUM_ROOT at a prebuilt static prefix. Skipped entirely when the
# vault is disabled.
if(VOYABON_BUILD_VAULT)
set(VOYABON_SODIUM_ROOT "" CACHE PATH
    "Prebuilt libsodium prefix for non-autotools platforms (Phase 9)")
set(VOYABON_SODIUM_EXTERNAL OFF)

if(VOYABON_SODIUM_ROOT)
    set(VOYABON_SODIUM_PREFIX "${VOYABON_SODIUM_ROOT}")
    if(NOT EXISTS "${VOYABON_SODIUM_PREFIX}/include/sodium.h")
        message(FATAL_ERROR
            "VOYABON_SODIUM_ROOT does not contain include/sodium.h: ${VOYABON_SODIUM_PREFIX}")
    endif()
elseif(UNIX)
    set(VOYABON_SODIUM_EXTERNAL ON)
    FetchContent_Declare(libsodium
        URL https://github.com/jedisct1/libsodium/releases/download/1.0.22-RELEASE/libsodium-1.0.22.tar.gz
        URL_HASH SHA256=adbdd8f16149e81ac6078a03aca6fc03b592b89ef7b5ed83841c086191be3349
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_GetProperties(libsodium)
    if(NOT libsodium_POPULATED)
        FetchContent_Populate(libsodium)
    endif()

    set(VOYABON_SODIUM_SOURCE "${libsodium_SOURCE_DIR}")
    if(NOT EXISTS "${VOYABON_SODIUM_SOURCE}/configure")
        # Some archive layouts keep a single top-level directory.
        set(VOYABON_SODIUM_SOURCE "${libsodium_SOURCE_DIR}/libsodium-1.0.22")
    endif()
    set(VOYABON_SODIUM_PREFIX "${CMAKE_BINARY_DIR}/libsodium-prefix")
    set(VOYABON_SODIUM_BUILD "${CMAKE_BINARY_DIR}/libsodium-build")

    # The autotools configure script does not inherit CMake's Apple platform
    # settings. Keep the static archive at the same deployment target as the
    # rest of the build so linking a macOS 14+ app does not pull in a newer
    # minimum version.
    set(VOYABON_SODIUM_CONFIGURE_ENV)
    if(APPLE AND CMAKE_OSX_DEPLOYMENT_TARGET)
        set(VOYABON_SODIUM_CONFIGURE_ENV
            "${CMAKE_COMMAND}" -E env
            "MACOSX_DEPLOYMENT_TARGET=${CMAKE_OSX_DEPLOYMENT_TARGET}")
    endif()

    ExternalProject_Add(voyabon-libsodium-external
        PREFIX "${CMAKE_BINARY_DIR}/libsodium-external"
        SOURCE_DIR "${VOYABON_SODIUM_SOURCE}"
        BINARY_DIR "${VOYABON_SODIUM_BUILD}"
        INSTALL_DIR "${VOYABON_SODIUM_PREFIX}"
        DOWNLOAD_COMMAND ""
        UPDATE_COMMAND ""
        CONFIGURE_COMMAND
            ${VOYABON_SODIUM_CONFIGURE_ENV}
            "${VOYABON_SODIUM_SOURCE}/configure"
            "--prefix=${VOYABON_SODIUM_PREFIX}"
            --disable-shared
            --enable-static
            --with-pic
            --disable-dependency-tracking
        BUILD_COMMAND make
        INSTALL_COMMAND make install
        BUILD_BYPRODUCTS "${VOYABON_SODIUM_PREFIX}/lib/libsodium.a"
        USES_TERMINAL_CONFIGURE TRUE
        USES_TERMINAL_BUILD TRUE
        USES_TERMINAL_INSTALL TRUE)
elseif(WIN32)
    # Official MSVC archive (libsodium 1.0.22): static /MT library plus headers.
    # The prebuilt binaries target the MSVC ABI, so a MinGW build must still
    # provide its own prefix through VOYABON_SODIUM_ROOT.
    if(NOT MSVC AND NOT (CMAKE_CXX_COMPILER_ID MATCHES "Clang" AND
                         CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC"))
        message(FATAL_ERROR
            "Set VOYABON_SODIUM_ROOT to a MinGW-compatible libsodium prefix")
    endif()
    if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
        message(FATAL_ERROR
            "The pinned libsodium MSVC archive is x64-only; set VOYABON_SODIUM_ROOT")
    endif()
    FetchContent_Declare(libsodium_msvc
        URL https://github.com/jedisct1/libsodium/releases/download/1.0.22-RELEASE/libsodium-1.0.22-msvc.zip
        URL_HASH SHA256=3e03a726fac4bc09cb61d8f29d658ef7a5eca0811de59082130414f7ca2e4279
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_GetProperties(libsodium_msvc)
    if(NOT libsodium_msvc_POPULATED)
        FetchContent_Populate(libsodium_msvc)
    endif()
    set(VOYABON_SODIUM_PREFIX "${libsodium_msvc_SOURCE_DIR}")
    if(EXISTS "${VOYABON_SODIUM_PREFIX}/libsodium/include/sodium.h")
        set(VOYABON_SODIUM_PREFIX "${VOYABON_SODIUM_PREFIX}/libsodium")
    endif()
    set(VOYABON_SODIUM_LIBRARY
        "${VOYABON_SODIUM_PREFIX}/x64/Release/v143/static/libsodium.lib")
    set(VOYABON_SODIUM_INCLUDE "${VOYABON_SODIUM_PREFIX}/include")
else()
    message(FATAL_ERROR
        "Set VOYABON_SODIUM_ROOT to a prebuilt libsodium prefix on this platform "
        "(Windows Phase 9 uses a pinned static /MT archive)")
endif()

if(NOT DEFINED VOYABON_SODIUM_INCLUDE)
    set(VOYABON_SODIUM_INCLUDE "${VOYABON_SODIUM_PREFIX}/include")
endif()
if(NOT DEFINED VOYABON_SODIUM_LIBRARY)
    if(WIN32)
        set(VOYABON_SODIUM_LIBRARY "${VOYABON_SODIUM_PREFIX}/lib/libsodium.lib")
    else()
        set(VOYABON_SODIUM_LIBRARY "${VOYABON_SODIUM_PREFIX}/lib/libsodium.a")
    endif()
endif()
if(VOYABON_SODIUM_EXTERNAL)
    # CMake validates imported include directories during generation. The
    # ExternalProject installs the headers here during the build, so create the
    # directory up front to make a clean configure valid.
    file(MAKE_DIRECTORY "${VOYABON_SODIUM_INCLUDE}")
endif()
if(VOYABON_SODIUM_EXTERNAL)
    # The autotools ExternalProject produces the library during the build, so
    # it cannot exist at configure time. voyabon-vault depends on the external
    # target (src/vault/CMakeLists.txt), which orders the build correctly.
elseif(NOT EXISTS "${VOYABON_SODIUM_LIBRARY}")
    message(FATAL_ERROR "libsodium library not found: ${VOYABON_SODIUM_LIBRARY}")
endif()

add_library(voyabon-sodium UNKNOWN IMPORTED)
set_target_properties(voyabon-sodium PROPERTIES
    IMPORTED_LOCATION "${VOYABON_SODIUM_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${VOYABON_SODIUM_INCLUDE}")
if(WIN32)
    set_target_properties(voyabon-sodium PROPERTIES
        INTERFACE_LINK_LIBRARIES advapi32
        INTERFACE_COMPILE_DEFINITIONS SODIUM_STATIC)
endif()
endif()  # VOYABON_BUILD_VAULT

# ------------------------------------------------------------------
# Optional sanitizers (Q-01). Applied to first-party targets only: the
# FetchContent dependencies above are built with the normal toolchain, which
# keeps the sanitizer builds fast and avoids instrumenting third-party code.
# ASan+UBSan and TSan must never share a build directory.
#   cmake -B build-asan -G Ninja -DVOYABON_SANITIZE=address,undefined
#   cmake -B build-tsan -G Ninja -DVOYABON_SANITIZE=thread
# ------------------------------------------------------------------
set(VOYABON_SANITIZE "" CACHE STRING
    "Sanitizer list for first-party targets (address,undefined | thread | empty)")
if(VOYABON_SANITIZE)
    if(MSVC)
        message(FATAL_ERROR "VOYABON_SANITIZE is only supported with GCC/Clang")
    endif()
    add_compile_options(
        -fsanitize=${VOYABON_SANITIZE}
        -fno-omit-frame-pointer
        -g
        -fno-sanitize-recover=all)
    add_link_options(-fsanitize=${VOYABON_SANITIZE})
endif()

enable_testing()

# ------------------------------------------------------------------
# Subdirectories - module stack:
#   voyabon-platform (static lib, internal portability layer - Phase 9)
#   voyabon-core (static lib, headless deterministic core)
#   voyabon-duel (static lib, CardForge duel game layer)
#   voyabon-replay (static lib, replay & simulation backend)
#   voyabon-balance (static lib, headless deck/balance analysis - Phase 4)
#   voyabon-vault (static lib, encrypted object store primitives - Phase 6)
#   voyabon-dsl  (static lib, minimal card DSL compiler - M6b)
#   voyabon-lsp  (static lib, card DSL language server - P5.4)
#   voyabon-skills (static lib, Agent Skills discovery/parsing - P5.5)
#   voyabon-eval (static lib, transcript-based agent evals - P5.5)
#   voyabon-code (static lib, generated SDK + capability-bound code mode - P5.6)
#   voyabon-agent (static lib, build-play-read-fix loop - M6c)
#   voyabon-api  (static lib, typed service layer shared by clients)
#   voyabon-editor (static lib, headless document/command foundation)
#   voyabon-mcp  (static lib + stdio executable "voyabon-mcp", M5)
#   voyabon-service (static lib + local service executable, Phase 5)
#   voyabon-cli  (executable "voyabon", headless runner)
#   voyabon-gui  (executable, viewport - M6a: render + play mode + diagnostics)
# ------------------------------------------------------------------
add_subdirectory(src/platform)
add_subdirectory(src/core)
add_subdirectory(src/duel)
add_subdirectory(src/replay)
add_subdirectory(src/balance)
if(VOYABON_BUILD_VAULT)
    add_subdirectory(src/vault)
endif()
add_subdirectory(src/dsl)
add_subdirectory(src/lsp)
add_subdirectory(src/skills)
add_subdirectory(src/eval)
add_subdirectory(src/code)
add_subdirectory(src/agent)
add_subdirectory(src/api)
add_subdirectory(src/editor)
add_subdirectory(src/render2d)
add_subdirectory(src/runtime)
add_subdirectory(src/mcp)
if(VOYABON_BUILD_SERVICE)
    add_subdirectory(src/service)
endif()
if(VOYABON_BUILD_CLI)
    add_subdirectory(src/cli)
endif()
# The GUI directory always contributes the headless card visual composer
# (voyabon-gui-visuals); the editor executable is gated inside it.
add_subdirectory(src/gui)
add_subdirectory(src/play)
if(VOYABON_BUILD_PLAYER)
    add_subdirectory(src/player)
endif()
if(VOYABON_BUILD_TESTS)
    add_subdirectory(tests)
endif()

# ------------------------------------------------------------------
# Developer formatting (Q-04). These targets are opt-in and are not part
# of the ctest gate; they only exist when clang-format is installed.
#   cmake --build build --target format
#   cmake --build build --target format-check
# ------------------------------------------------------------------
find_program(VOYABON_CLANG_FORMAT_EXECUTABLE
    NAMES clang-format clang-format-18 clang-format-17 clang-format-16
          clang-format-15)
if(VOYABON_CLANG_FORMAT_EXECUTABLE)
    file(GLOB_RECURSE VOYABON_FORMAT_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/*.hpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp")
    add_custom_target(format
        COMMAND "${VOYABON_CLANG_FORMAT_EXECUTABLE}" -i ${VOYABON_FORMAT_SOURCES}
        COMMENT "Formatting C++ sources with clang-format"
        VERBATIM)
    add_custom_target(format-check
        COMMAND "${VOYABON_CLANG_FORMAT_EXECUTABLE}" --dry-run --Werror
                ${VOYABON_FORMAT_SOURCES}
        COMMENT "Checking C++ formatting with clang-format"
        VERBATIM)
else()
    message(STATUS "clang-format not found: format/format-check targets unavailable")
endif()

# ------------------------------------------------------------------
# Install and packaging (Q-05). The installed runtime is the enabled
# executables plus the CardForge showcase and the license bundle:
#   cmake --install build --prefix <prefix>
#   cpack --config build/CPackConfig.cmake -G TGZ
# ------------------------------------------------------------------
set(VOYABON_RUNTIME_TARGETS voyabon-mcp-server)
if(VOYABON_BUILD_SERVICE)
    list(APPEND VOYABON_RUNTIME_TARGETS voyabon-service-server)
endif()
if(VOYABON_BUILD_CLI)
    list(APPEND VOYABON_RUNTIME_TARGETS voyabon-cli)
endif()
if(VOYABON_BUILD_GUI AND NOT APPLE)
    list(APPEND VOYABON_RUNTIME_TARGETS voyabon-gui)
endif()
if(VOYABON_BUILD_PLAYER)
    list(APPEND VOYABON_RUNTIME_TARGETS voyabon-player)
endif()
install(TARGETS ${VOYABON_RUNTIME_TARGETS}
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}" COMPONENT Runtime)
if(APPLE AND VOYABON_BUILD_GUI)
    install(TARGETS voyabon-gui BUNDLE DESTINATION . COMPONENT Runtime)
endif()

# P9.3: ship release PDBs next to the Windows executables. The full MSVC preset
# enables ProgramDatabase debug info and /DEBUG in Release, so every runtime
# target produces a PDB; other configurations skip the PDB install.
if(MSVC AND CMAKE_MSVC_DEBUG_INFORMATION_FORMAT STREQUAL "ProgramDatabase")
    foreach(voyabon_target IN LISTS VOYABON_RUNTIME_TARGETS)
        install(FILES "$<TARGET_PDB_FILE:${voyabon_target}>"
            DESTINATION "${CMAKE_INSTALL_BINDIR}" COMPONENT Runtime OPTIONAL)
    endforeach()
endif()

install(DIRECTORY projects/cardforge
    DESTINATION "${CMAKE_INSTALL_DATADIR}/voyabon/projects" COMPONENT Runtime)

install(FILES README.md LICENSE THIRD_PARTY_NOTICES.md AIHelper.md AGENTS.md llms.txt
    RELEASE_NOTES.md CONTRIBUTING.md SECURITY.md SUPPORT.md
    DESTINATION "${CMAKE_INSTALL_DOCDIR}" COMPONENT Runtime)
install(DIRECTORY documents/
    DESTINATION "${CMAKE_INSTALL_DOCDIR}/documents" COMPONENT Runtime)
install(DIRECTORY skills/
    DESTINATION "${CMAKE_INSTALL_DOCDIR}/skills" COMPONENT Runtime)
install(DIRECTORY evals/
    DESTINATION "${CMAKE_INSTALL_DOCDIR}/evals" COMPONENT Runtime)
install(DIRECTORY LICENSES/
    DESTINATION "${CMAKE_INSTALL_DOCDIR}/licenses" COMPONENT Runtime)
if(UNIX AND NOT APPLE AND VOYABON_BUILD_GUI)
    install(FILES packaging/linux/org.voyabon.Voyabon.desktop
        DESTINATION "${CMAKE_INSTALL_DATADIR}/applications" COMPONENT Runtime)
    install(FILES packaging/linux/org.voyabon.Voyabon.metainfo.xml
        DESTINATION "${CMAKE_INSTALL_DATADIR}/metainfo" COMPONENT Runtime)
    install(FILES packaging/linux/org.voyabon.Voyabon.svg
        DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps"
        COMPONENT Runtime)
    # AppStream compose in the Flatpak SDK does not read SVG icons; ship a
    # 128x128 PNG alongside the scalable SVG for Flatpak/AppStream metadata.
    install(FILES packaging/linux/org.voyabon.Voyabon.png
        DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/128x128/apps"
        COMPONENT Runtime)
endif()
set(CPACK_COMPONENTS_ALL Runtime)
set(CPACK_COMPONENTS_GROUPING ALL_COMPONENTS_IN_ONE)

# Windows (P9.3): ZIP always, NSIS when makensis is available. macOS (P9.5):
# TGZ plus a DragNDrop DMG when hdiutil is available. Linux (P9.6): TGZ always,
# plus DEB/RPM when the CPack tools are available. The Linux packages use a
# /usr prefix; the AppImage is built separately from an install tree by
# packaging/linux/build-appimage.sh.
set(VOYABON_LINUX_PACKAGE OFF)
if(WIN32)
    set(CPACK_GENERATOR "ZIP")
    find_program(VOYABON_MAKENSIS_EXECUTABLE NAMES makensis)
    if(VOYABON_MAKENSIS_EXECUTABLE)
        list(APPEND CPACK_GENERATOR "NSIS")
        set(CPACK_NSIS_DISPLAY_NAME "Voyabon")
        set(CPACK_NSIS_PACKAGE_NAME "Voyabon")
        set(CPACK_NSIS_INSTALL_ROOT "$PROGRAMFILES64")
        set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
        set(CPACK_NSIS_MODIFY_PATH OFF)
        set(CPACK_PACKAGE_EXECUTABLES
            "voyabon-gui;Voyabon Editor"
            "voyabon;Voyabon CLI")
        set(CPACK_CREATE_DESKTOP_LINKS "voyabon-gui")
    else()
        message(STATUS "makensis not found: NSIS package disabled (ZIP remains)")
    endif()
elseif(APPLE)
    set(CPACK_GENERATOR "TGZ")
    find_program(VOYABON_HDIUTIL_EXECUTABLE NAMES hdiutil)
    if(VOYABON_HDIUTIL_EXECUTABLE)
        list(APPEND CPACK_GENERATOR "DragNDrop")
        set(CPACK_DMG_VOLUME_NAME "Voyabon")
        set(CPACK_DMG_FORMAT "UDZO")
    else()
        message(STATUS "hdiutil not found: DMG packaging disabled (TGZ remains)")
    endif()
else()
    set(VOYABON_LINUX_PACKAGE ON)
    set(CPACK_GENERATOR "TGZ")
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$")
        set(VOYABON_LINUX_DEB_ARCH "amd64")
        set(VOYABON_LINUX_RPM_ARCH "x86_64")
    elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64)$")
        set(VOYABON_LINUX_DEB_ARCH "arm64")
        set(VOYABON_LINUX_RPM_ARCH "aarch64")
    else()
        set(VOYABON_LINUX_DEB_ARCH "${CMAKE_SYSTEM_PROCESSOR}")
        set(VOYABON_LINUX_RPM_ARCH "${CMAKE_SYSTEM_PROCESSOR}")
    endif()
    find_program(VOYABON_DPKG_DEB_EXECUTABLE NAMES dpkg-deb)
    if(VOYABON_DPKG_DEB_EXECUTABLE)
        list(APPEND CPACK_GENERATOR "DEB")
        set(CPACK_DEBIAN_PACKAGE_NAME "voyabon")
        set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "${VOYABON_LINUX_DEB_ARCH}")
        set(CPACK_DEBIAN_PACKAGE_SECTION "devel")
        set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")
        set(CPACK_DEBIAN_PACKAGE_MAINTAINER
            "Voyabon <https://github.com/Parsa-Mah/Voyabon>")
        set(CPACK_DEBIAN_PACKAGE_HOMEPAGE "https://github.com/Parsa-Mah/Voyabon")
        set(CPACK_DEBIAN_PACKAGE_DESCRIPTION
            "AI-native deterministic card-game engine, CLI, service, MCP server, and viewport\n Includes the CardForge showcase project, agent skills, evals, and license bundle.")
        # The DEB depends only on glibc (libm/libdl/libpthread are part of libc6);
        # libsodium, libstdc++, libgcc, SDL3, and QuickJS are static. Do not use
        # dpkg-shlibdeps here: the manylinux container has no Debian package
        # database. The glibc baseline comes from the preset (2.28 for
        # manylinux) or the host ldd version for local Linux builds.
        set(VOYABON_LINUX_GLIBC_MIN "" CACHE STRING
            "Minimum glibc version advertised by Linux DEB/RPM packages (empty = detect host)")
        if(VOYABON_LINUX_GLIBC_MIN STREQUAL "")
            execute_process(
                COMMAND ldd --version
                OUTPUT_VARIABLE _voyabon_ldd_version
                ERROR_QUIET
                OUTPUT_STRIP_TRAILING_WHITESPACE)
            string(REGEX MATCH "[0-9]+\\.[0-9]+(\\.[0-9]+)?" _voyabon_host_glibc
                "${_voyabon_ldd_version}")
            if(_voyabon_host_glibc STREQUAL "")
                set(_voyabon_host_glibc "2.28")
                message(WARNING
                    "Could not detect host glibc version; assuming 2.28 for DEB depends")
            endif()
            set(VOYABON_LINUX_GLIBC_MIN "${_voyabon_host_glibc}")
        endif()
        message(STATUS "Linux DEB/RPM glibc baseline: ${VOYABON_LINUX_GLIBC_MIN}")
        set(CPACK_DEBIAN_PACKAGE_DEPENDS
            "libc6 (>= ${VOYABON_LINUX_GLIBC_MIN})")
        set(CPACK_DEBIAN_FILE_NAME
            "voyabon_${PROJECT_VERSION}_${VOYABON_LINUX_DEB_ARCH}.deb")
    else()
        message(STATUS "dpkg-deb not found: DEB package disabled (TGZ remains)")
    endif()
    find_program(VOYABON_RPMBUILD_EXECUTABLE NAMES rpmbuild)
    if(VOYABON_RPMBUILD_EXECUTABLE)
        list(APPEND CPACK_GENERATOR "RPM")
        set(CPACK_RPM_PACKAGE_NAME "voyabon")
        set(CPACK_RPM_PACKAGE_ARCHITECTURE "${VOYABON_LINUX_RPM_ARCH}")
        set(CPACK_RPM_PACKAGE_RELEASE 1)
        set(CPACK_RPM_PACKAGE_SUMMARY
            "AI-native deterministic card-game engine, CLI, service, MCP server, and viewport")
        set(CPACK_RPM_PACKAGE_DESCRIPTION
            "AI-native deterministic card-game engine, CLI, service, MCP server, and viewport. Includes the CardForge showcase project, agent skills, evals, and license bundle.")
        set(CPACK_RPM_PACKAGE_LICENSE "Apache-2.0 AND MIT AND ISC AND Zlib")
        set(CPACK_RPM_PACKAGE_URL "https://github.com/Parsa-Mah/Voyabon")
        set(CPACK_RPM_PACKAGE_GROUP "Development/Tools")
        set(CPACK_RPM_PACKAGE_AUTOREQ ON)
        # Do not own standard shared desktop directories; Fedora's filesystem
        # package already owns them and RPM rejects the file conflict.
        set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION
            "/usr/share/applications"
            "/usr/share/metainfo"
            "/usr/share/icons"
            "/usr/share/icons/hicolor"
            "/usr/share/icons/hicolor/scalable"
            "/usr/share/icons/hicolor/scalable/apps"
            "/usr/share/icons/hicolor/128x128"
            "/usr/share/icons/hicolor/128x128/apps")
        set(CPACK_RPM_FILE_NAME
            "voyabon-${PROJECT_VERSION}-1.${VOYABON_LINUX_RPM_ARCH}.rpm")
    else()
        message(STATUS "rpmbuild not found: RPM package disabled (TGZ remains)")
    endif()
endif()
set(CPACK_PACKAGE_NAME "voyabon")
set(CPACK_PACKAGE_VENDOR "Voyabon")
set(CPACK_PACKAGE_CONTACT "https://github.com/Parsa-Mah/Voyabon")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY
    "AI-native deterministic card-game engine, CLI, service, MCP server, and viewport")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_FILE_NAME
    "voyabon-${PROJECT_VERSION}-${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")
set(CPACK_PACKAGING_INSTALL_PREFIX "/")
if(VOYABON_LINUX_PACKAGE)
    set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
endif()
set(CPACK_PACKAGE_CHECKSUM "SHA256")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
set(CPACK_RESOURCE_FILE_README "${CMAKE_CURRENT_SOURCE_DIR}/README.md")
set(CPACK_SOURCE_GENERATOR "TGZ")
set(CPACK_SOURCE_PACKAGE_FILE_NAME "voyabon-${PROJECT_VERSION}-src")
set(CPACK_SOURCE_IGNORE_FILES
    "/build[^/]*/"
    "/[.]git/"
    "/[.]opencode/"
    ".*~$")
include(CPack)
