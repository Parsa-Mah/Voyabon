cmake_minimum_required(VERSION 3.20)

project(voyabon VERSION 0.1.0 LANGUAGES CXX)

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

# Warnings - strict but not pedantic-hostile
if(MSVC)
    add_compile_options(/W4 /permissive-)
else()
    add_compile_options(-Wall -Wextra -pedantic)
endif()

# ------------------------------------------------------------------
# Dependencies (pinned, trusted sources only)
# FetchContent downloads at configure time; requires network access.
# If the network is unavailable, vendor these manually into third_party/.
# ------------------------------------------------------------------
include(FetchContent)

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
FetchContent_MakeAvailable(googletest)

# Dear ImGui - immediate-mode GUI for the M6 viewport/editor (MIT license).
# Upstream ships no root CMakeLists.txt, so we populate the sources and compile
# its core + SDL3 backends directly into the voyabon-gui target (the approach
# documented by Dear ImGui).
if(POLICY CMP0169)
    cmake_policy(SET CMP0169 OLD)  # FetchContent_Populate - upstream has no CMakeLists.txt
endif()
FetchContent_Declare(imgui
    URL https://github.com/ocornut/imgui/archive/refs/tags/v1.93.1.tar.gz
    URL_HASH SHA256=ab054563b427b32d3096a1bd975813d355aaabecfeb537f13cfda9d1dedfe2af
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_GetProperties(imgui)
if(NOT imgui_POPULATED)
    FetchContent_Populate(imgui)
endif()

# SDL3 - windowing and input for the viewport (zlib license). Static build;
# the upstream tests/examples/install are already off for subprojects.
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
FetchContent_Declare(sdl3
    URL https://github.com/libsdl-org/SDL/archive/refs/tags/release-3.4.22.tar.gz
    URL_HASH SHA256=57f2e10625fcc9190e3393d1c28dc9162e86c72414c50fff679d3e3c3519c349
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(sdl3)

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
#   voyabon-core (static lib, headless deterministic core)
#   voyabon-duel (static lib, CardForge duel game layer)
#   voyabon-replay (static lib, replay & simulation backend)
#   voyabon-mcp  (static lib + stdio executable "voyabon-mcp", M5)
#   voyabon-dsl  (static lib, minimal card DSL compiler - M6b)
#   voyabon-agent (static lib, build-play-read-fix loop - M6c)
#   voyabon-cli  (executable "voyabon", headless runner)
#   voyabon-gui  (executable, viewport - M6a: render + play mode + diagnostics)
# ------------------------------------------------------------------
add_subdirectory(src/core)
add_subdirectory(src/duel)
add_subdirectory(src/replay)
add_subdirectory(src/mcp)
add_subdirectory(src/dsl)
add_subdirectory(src/agent)
add_subdirectory(src/cli)
add_subdirectory(src/gui)
add_subdirectory(tests)
