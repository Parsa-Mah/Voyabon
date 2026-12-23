# verify.cmake - portable equivalent of verify.sh (Phase 9, P9.0).
#
# Configures, builds, and runs the full ctest gate with the host toolchain.
# Works from any working directory and on every CMake host; the shell script is
# a thin wrapper for the WSL/Linux workflow.
#
# Usage:
#   cmake -P cmake/verify.cmake
#   cmake -DVOYABON_BUILD_DIR=build-release -P cmake/verify.cmake
#
# Override the toolchain with VOYABON_CMAKE / VOYABON_CTEST (absolute paths or
# names resolved through PATH).
cmake_minimum_required(VERSION 3.24)

get_filename_component(VOYABON_SOURCE_DIR "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

if(NOT DEFINED VOYABON_BUILD_DIR OR VOYABON_BUILD_DIR STREQUAL "")
    set(VOYABON_BUILD_DIR "${VOYABON_SOURCE_DIR}/build")
endif()
if(NOT DEFINED VOYABON_GENERATOR OR VOYABON_GENERATOR STREQUAL "")
    set(VOYABON_GENERATOR "Ninja")
endif()
if(NOT DEFINED VOYABON_CMAKE OR VOYABON_CMAKE STREQUAL "")
    if(DEFINED ENV{CMAKE} AND NOT "$ENV{CMAKE}" STREQUAL "")
        set(VOYABON_CMAKE "$ENV{CMAKE}")
    else()
        set(VOYABON_CMAKE "${CMAKE_COMMAND}")
    endif()
endif()
if(NOT DEFINED VOYABON_CTEST OR VOYABON_CTEST STREQUAL "")
    if(DEFINED ENV{CTEST} AND NOT "$ENV{CTEST}" STREQUAL "")
        set(VOYABON_CTEST "$ENV{CTEST}")
    else()
        set(VOYABON_CTEST "${CMAKE_CTEST_COMMAND}")
    endif()
endif()

function(voyabon_run)
    execute_process(
        COMMAND ${ARGN}
        WORKING_DIRECTORY "${VOYABON_SOURCE_DIR}"
        RESULT_VARIABLE result
        COMMAND_ECHO STDOUT)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "command failed (${result}): ${ARGN}")
    endif()
endfunction()

message(STATUS ">>> Configuring (${VOYABON_GENERATOR})")
voyabon_run("${VOYABON_CMAKE}" -S "${VOYABON_SOURCE_DIR}" -B "${VOYABON_BUILD_DIR}"
            -G "${VOYABON_GENERATOR}")

message(STATUS ">>> Building")
voyabon_run("${VOYABON_CMAKE}" --build "${VOYABON_BUILD_DIR}")

message(STATUS ">>> Running tests - ctest is the single gate before feature work")
voyabon_run("${VOYABON_CTEST}" --test-dir "${VOYABON_BUILD_DIR}"
            --output-on-failure)

message(STATUS ">>> Checking documentation and CI links")
voyabon_run("${VOYABON_CMAKE}" -P "${VOYABON_SOURCE_DIR}/cmake/verify-docs-links.cmake")

message(STATUS ">>> Checking canonical status and test counts")
voyabon_run("${VOYABON_CMAKE}"
            "-DVOYABON_BUILD_DIR=${VOYABON_BUILD_DIR}"
            "-DVOYABON_CTEST=${VOYABON_CTEST}"
            -P "${VOYABON_SOURCE_DIR}/cmake/verify-status.cmake")

message(STATUS ">>> VERIFIED: build + tests + docs/status/CI checks green")
