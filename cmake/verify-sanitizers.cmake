# verify-sanitizers.cmake - portable equivalent of verify-sanitizers.sh.
#
# Builds and tests the ASan+UBSan and TSan configurations. The sanitizer flags
# are defined for GCC/Clang hosts. Windows ASan is intentionally not part of
# Phase 9 (EV-119): MSVC ASan requires the dynamic CRT (/MD or /MDd), while the
# Windows release line and pinned libsodium archive use static /MT; Windows
# coverage relies on the full ctest + package smoke gates. The sanitizer test
# run disables ASLR through setarch when available because TSan is incompatible
# with high-entropy ASLR.
#
# Usage:
#   cmake -P cmake/verify-sanitizers.cmake
cmake_minimum_required(VERSION 3.24)

get_filename_component(VOYABON_SOURCE_DIR "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

if(WIN32)
    message(FATAL_ERROR
        "Windows/MSVC ASan is not part of Phase 9 (EV-119): MSVC ASan requires the dynamic CRT, "
        "while the Windows release line and pinned libsodium archive use static /MT")
endif()
if(NOT DEFINED VOYABON_BUILD_ASAN OR VOYABON_BUILD_ASAN STREQUAL "")
    set(VOYABON_BUILD_ASAN "${VOYABON_SOURCE_DIR}/build-asan")
endif()
if(NOT DEFINED VOYABON_BUILD_TSAN OR VOYABON_BUILD_TSAN STREQUAL "")
    set(VOYABON_BUILD_TSAN "${VOYABON_SOURCE_DIR}/build-tsan")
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

message(STATUS ">>> [1/2] Configuring ASan+UBSan build (build-asan)")
voyabon_run("${VOYABON_CMAKE}" -S "${VOYABON_SOURCE_DIR}" -B "${VOYABON_BUILD_ASAN}"
            -G "${VOYABON_GENERATOR}" -DVOYABON_SANITIZE=address,undefined)
message(STATUS ">>> [1/2] Building ASan+UBSan")
voyabon_run("${VOYABON_CMAKE}" --build "${VOYABON_BUILD_ASAN}")
message(STATUS ">>> [1/2] Testing ASan+UBSan")
voyabon_run("${VOYABON_CTEST}" --test-dir "${VOYABON_BUILD_ASAN}" --output-on-failure)

message(STATUS ">>> [2/2] Configuring TSan build (build-tsan)")
voyabon_run("${VOYABON_CMAKE}" -S "${VOYABON_SOURCE_DIR}" -B "${VOYABON_BUILD_TSAN}"
            -G "${VOYABON_GENERATOR}" -DVOYABON_SANITIZE=thread)
message(STATUS ">>> [2/2] Building TSan")
voyabon_run("${VOYABON_CMAKE}" --build "${VOYABON_BUILD_TSAN}")

find_program(VOYABON_SETARCH setarch)
if(VOYABON_SETARCH)
    message(STATUS ">>> [2/2] Testing TSan (ASLR disabled via setarch -R)")
    voyabon_run("${VOYABON_SETARCH}" "${CMAKE_HOST_SYSTEM_PROCESSOR}" -R
                "${VOYABON_CTEST}" --test-dir "${VOYABON_BUILD_TSAN}"
                --output-on-failure)
else()
    message(STATUS ">>> [2/2] Testing TSan")
    voyabon_run("${VOYABON_CTEST}" --test-dir "${VOYABON_BUILD_TSAN}"
                --output-on-failure)
endif()

message(STATUS ">>> VERIFIED: ASan+UBSan and TSan builds + tests green")
