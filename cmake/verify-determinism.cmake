# verify-determinism.cmake - portable equivalent of verify-determinism.sh.
#
# Builds the CLI twice with different optimization levels and compares every
# fixed-seed output byte-for-byte through tests/cross_build_determinism.cmake.
# An optional clang++ build and an optional external binary (for a second
# machine/architecture) extend the gate when available.
#
# Usage:
#   cmake -P cmake/verify-determinism.cmake
#   VOYABON_SECOND_CLI_BIN=/path/to/voyabon cmake -P cmake/verify-determinism.cmake
cmake_minimum_required(VERSION 3.24)

get_filename_component(VOYABON_SOURCE_DIR "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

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

set(VOYABON_O0_BUILD "${VOYABON_SOURCE_DIR}/build-det-o0")
set(VOYABON_O2_BUILD "${VOYABON_SOURCE_DIR}/build-det-o2")
set(VOYABON_CLANG_BUILD "${VOYABON_SOURCE_DIR}/build-det-clang")
set(VOYABON_PROJECT "${VOYABON_SOURCE_DIR}/projects/cardforge")
set(VOYABON_GATE "${VOYABON_SOURCE_DIR}/tests/cross_build_determinism.cmake")
set(VOYABON_O0_BIN "${VOYABON_O0_BUILD}/src/cli/voyabon")
set(VOYABON_O2_BIN "${VOYABON_O2_BUILD}/src/cli/voyabon")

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

function(voyabon_configure_and_build directory label)
    math(EXPR argument_count "${ARGC} - 2")
    if(argument_count GREATER 0)
        math(EXPR last_argument "${ARGC} - 1")
        foreach(index RANGE 2 ${last_argument})
            list(APPEND extra "${ARGV${index}}")
        endforeach()
    endif()
    message(STATUS ">>> Configuring ${label} (${directory})")
    voyabon_run("${VOYABON_CMAKE}" -S "${VOYABON_SOURCE_DIR}" -B "${directory}"
                -G "${VOYABON_GENERATOR}" ${extra})
    message(STATUS ">>> Building ${label} (voyabon-cli)")
    voyabon_run("${VOYABON_CMAKE}" --build "${directory}" --target voyabon-cli)
endfunction()

function(voyabon_compare first second label)
    message(STATUS ">>> Comparing ${label}")
    execute_process(
        COMMAND "${VOYABON_CMAKE}" -E env
                "CLI_BIN_A=${first}"
                "CLI_BIN_B=${second}"
                "CLI_PROJECT=${VOYABON_PROJECT}"
                "${VOYABON_CMAKE}" -P "${VOYABON_GATE}"
        WORKING_DIRECTORY "${VOYABON_SOURCE_DIR}"
        RESULT_VARIABLE result
        COMMAND_ECHO STDOUT)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "determinism comparison failed (${result}): ${label}")
    endif()
endfunction()

voyabon_configure_and_build("${VOYABON_O0_BUILD}" "-O0 (Debug)" -DCMAKE_BUILD_TYPE=Debug)
voyabon_configure_and_build("${VOYABON_O2_BUILD}" "-O2 (RelWithDebInfo)"
                            -DCMAKE_BUILD_TYPE=RelWithDebInfo)
voyabon_compare("${VOYABON_O0_BIN}" "${VOYABON_O2_BIN}" "-O0 vs -O2")

find_program(VOYABON_CLANGXX clang++)
if(VOYABON_CLANGXX)
    voyabon_configure_and_build("${VOYABON_CLANG_BUILD}" "clang++ -O2"
                                -DCMAKE_BUILD_TYPE=RelWithDebInfo
                                "-DCMAKE_CXX_COMPILER=${VOYABON_CLANGXX}")
    voyabon_compare("${VOYABON_O2_BIN}" "${VOYABON_CLANG_BUILD}/src/cli/voyabon"
                    "g++ vs clang++")
else()
    message(STATUS ">>> SKIP second compiler: clang++ not found on PATH")
endif()

set(VOYABON_SECOND_CLI_BIN "${VOYABON_SECOND_CLI_BIN}")
if(VOYABON_SECOND_CLI_BIN STREQUAL "" AND DEFINED ENV{VOYABON_SECOND_CLI_BIN})
    set(VOYABON_SECOND_CLI_BIN "$ENV{VOYABON_SECOND_CLI_BIN}")
endif()
if(NOT VOYABON_SECOND_CLI_BIN STREQUAL "")
    voyabon_compare("${VOYABON_O2_BIN}" "${VOYABON_SECOND_CLI_BIN}"
                    "host -O2 vs external binary")
else()
    message(STATUS ">>> SKIP external/architecture check: VOYABON_SECOND_CLI_BIN not set")
endif()

message(STATUS ">>> VERIFIED: cross-build determinism gate green")
