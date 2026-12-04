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
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(nlohmann_json)

# GoogleTest - test framework for determinism and validation tests (BSD-2-Clause license).
FetchContent_Declare(googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

enable_testing()

# ------------------------------------------------------------------
# Subdirectories - module stack:
#   voyabon-core (static lib, headless deterministic core)
#   voyabon-duel (static lib, CardForge duel game layer)
#   voyabon-replay (static lib, replay & simulation backend)
#   voyabon-mcp  (static lib + stdio executable "voyabon-mcp", M5)
#   voyabon-cli  (executable "voyabon", headless runner)
#   voyabon-gui  (executable, viewport - M6, stub for now)
# ------------------------------------------------------------------
add_subdirectory(src/core)
add_subdirectory(src/duel)
add_subdirectory(src/replay)
add_subdirectory(src/mcp)
add_subdirectory(src/cli)
add_subdirectory(src/gui)
add_subdirectory(tests)
