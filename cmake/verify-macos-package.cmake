# verify-macos-package.cmake - P9.5 bundle, ad-hoc signature, and DMG smoke.
#
# Signs the build-tree Voyabon.app ad-hoc, installs the runtime, runs the
# installed CLI and headless GUI smoke, builds the TGZ and DragNDrop DMG,
# mounts the DMG, verifies the packaged signature, and runs the packaged GUI
# smoke before detaching.
#
# Usage:
#   cmake -DVOYABON_BUILD_DIR=build-presets/macos-arm64-release \
#         -P cmake/verify-macos-package.cmake

cmake_minimum_required(VERSION 3.24)

get_filename_component(VOYABON_SOURCE_DIR "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

if(NOT DEFINED VOYABON_BUILD_DIR OR VOYABON_BUILD_DIR STREQUAL "")
    set(VOYABON_BUILD_DIR "${VOYABON_SOURCE_DIR}/build-presets/macos-arm64-release")
endif()
if(NOT DEFINED VOYABON_PROJECT OR VOYABON_PROJECT STREQUAL "")
    set(VOYABON_PROJECT "${VOYABON_SOURCE_DIR}/projects/cardforge")
endif()

function(voyabon_run)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE result)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "command failed (${result}): ${ARGN}")
    endif()
endfunction()



find_program(VOYABON_CODESIGN_EXECUTABLE NAMES codesign REQUIRED)
find_program(VOYABON_HDIUTIL_EXECUTABLE NAMES hdiutil REQUIRED)
find_program(VOYABON_CPACK_EXECUTABLE NAMES cpack REQUIRED)

set(smoke "${VOYABON_BUILD_DIR}/_package-smoke")
file(REMOVE_RECURSE "${smoke}")
file(MAKE_DIRECTORY "${smoke}/dist" "${smoke}/install" "${smoke}/mnt")

set(bundle "${VOYABON_BUILD_DIR}/src/gui/Voyabon.app")
if(NOT EXISTS "${bundle}")
    message(FATAL_ERROR "macOS bundle not found: ${bundle}")
endif()

message(STATUS ">>> Ad-hoc signing the build-tree bundle")
voyabon_run("${VOYABON_CODESIGN_EXECUTABLE}" --force --deep --sign - "${bundle}")
voyabon_run("${VOYABON_CODESIGN_EXECUTABLE}" --verify --deep --strict "${bundle}")

message(STATUS ">>> Installing the runtime")
voyabon_run("${CMAKE_COMMAND}" --install "${VOYABON_BUILD_DIR}" --prefix "${smoke}/install")

set(installedBundle "${smoke}/install/Voyabon.app")
set(installedGui "${installedBundle}/Contents/MacOS/Voyabon")
set(installedCli "${smoke}/install/bin/voyabon")
set(installedPlayer "${smoke}/install/bin/voyabon-player")
foreach(required IN ITEMS "${installedGui}" "${installedCli}" "${installedPlayer}")
    if(NOT EXISTS "${required}")
        message(FATAL_ERROR "installed file missing: ${required}")
    endif()
endforeach()
voyabon_run("${VOYABON_CODESIGN_EXECUTABLE}" --verify --deep --strict "${installedBundle}")
voyabon_run("${installedCli}" --help)
voyabon_run("${installedGui}" "${VOYABON_PROJECT}" --smoke)

message(STATUS ">>> Packaging and smoking the player package")
set(playerWork "${smoke}/player-work")
file(REMOVE_RECURSE "${playerWork}")
file(MAKE_DIRECTORY "${playerWork}")
voyabon_run("${CMAKE_COMMAND}" -E chdir "${playerWork}"
    "${installedCli}" build "${VOYABON_PROJECT}" --player "${installedPlayer}")
set(playerPackage "${playerWork}/build/cardforge")
foreach(required IN ITEMS
        "${playerPackage}/build-manifest.json"
        "${playerPackage}/project/project.json"
        "${playerPackage}/bin/voyabon-player")
    if(NOT EXISTS "${required}")
        message(FATAL_ERROR "player package is missing: ${required}")
    endif()
endforeach()
voyabon_run("${playerPackage}/bin/voyabon-player" "${playerPackage}" --smoke)

message(STATUS ">>> Building TGZ and DragNDrop DMG")
# Run each generator separately: a quoted "TGZ;DragNDrop" argument is split by
# CMake's list handling before execute_process sees it, which silently drops
# the second generator.
voyabon_run("${VOYABON_CPACK_EXECUTABLE}"
    --config "${VOYABON_BUILD_DIR}/CPackConfig.cmake"
    -G TGZ
    -B "${smoke}/dist")
voyabon_run("${VOYABON_CPACK_EXECUTABLE}"
    --config "${VOYABON_BUILD_DIR}/CPackConfig.cmake"
    -G DragNDrop
    -B "${smoke}/dist")

file(GLOB tarballs "${smoke}/dist/*.tar.gz")
file(GLOB images "${smoke}/dist/*.dmg")
if(NOT tarballs)
    message(FATAL_ERROR "no TGZ package was produced")
endif()
if(NOT images)
    message(FATAL_ERROR "no DMG package was produced")
endif()
list(GET tarballs 0 tarball)
list(GET images 0 image)

message(STATUS ">>> Checking the TGZ layout")
execute_process(
    COMMAND "${CMAKE_COMMAND}" -E tar tf "${tarball}"
    OUTPUT_VARIABLE tarListing
    RESULT_VARIABLE tarListResult)
if(NOT tarListResult EQUAL 0)
    message(FATAL_ERROR "cannot list the TGZ package (${tarListResult})")
endif()
message(STATUS ">>> TGZ listing:\n${tarListing}")
# Archive generators include a top-level directory (the package file name) by
# default, so the layout is <top>/Voyabon.app and <top>/bin/voyabon.
string(FIND "${tarListing}" "/Voyabon.app/Contents/MacOS/Voyabon" appIndex)
if(appIndex EQUAL -1)
    message(FATAL_ERROR "the TGZ contains no Voyabon.app executable")
endif()
string(FIND "${tarListing}" "/bin/voyabon\n" cliIndex)
if(cliIndex EQUAL -1)
    message(FATAL_ERROR "the TGZ contains no bin/voyabon")
endif()
string(FIND "${tarListing}" "/bin/voyabon-player\n" playerIndex)
if(playerIndex EQUAL -1)
    message(FATAL_ERROR "the TGZ contains no bin/voyabon-player")
endif()

message(STATUS ">>> Mounting and checking the DMG")
voyabon_run("${VOYABON_HDIUTIL_EXECUTABLE}" attach "${image}" -nobrowse -readonly
    -mountpoint "${smoke}/mnt")

file(GLOB mountedApps "${smoke}/mnt/*.app")
set(mountedError 0)
if(NOT mountedApps)
    message(STATUS "DMG mount root: ${smoke}/mnt")
    file(GLOB mountedEntries "${smoke}/mnt/*")
    message(STATUS "DMG entries: ${mountedEntries}")
    set(mountedError 1)
else()
    list(GET mountedApps 0 mountedBundle)
    file(GLOB mountedExecutables "${mountedBundle}/Contents/MacOS/*")
    if(NOT mountedExecutables)
        set(mountedError 1)
    else()
        list(GET mountedExecutables 0 mountedGui)
        execute_process(
            COMMAND "${VOYABON_CODESIGN_EXECUTABLE}" --verify --deep --strict "${mountedBundle}"
            RESULT_VARIABLE signatureResult)
        if(NOT signatureResult EQUAL 0)
            set(mountedError 1)
        else()
            execute_process(
                COMMAND "${mountedGui}" "${VOYABON_PROJECT}" --smoke
                RESULT_VARIABLE smokeResult)
            if(NOT smokeResult EQUAL 0)
                set(mountedError 1)
            endif()
        endif()
    endif()
endif()

execute_process(
    COMMAND "${VOYABON_HDIUTIL_EXECUTABLE}" detach "${smoke}/mnt" -force
    RESULT_VARIABLE detachResult)
if(NOT detachResult EQUAL 0)
    message(FATAL_ERROR "cannot detach the mounted DMG (${detachResult})")
endif()
if(mountedError)
    message(FATAL_ERROR "packaged DMG app failed its signature or smoke check")
endif()

message(STATUS ">>> PACKAGES: ${tarball} ${image}")
