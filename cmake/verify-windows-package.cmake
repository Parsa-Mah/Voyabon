# Windows install/package smoke gate (P9.3).
#
# Usage (from a Developer shell after a Release build):
#   cmake -DVOYABON_BUILD_DIR=<build-dir> -P cmake/verify-windows-package.cmake
#
# Installs into <build-dir>/_package-smoke/install, runs the installed CLI, GUI
# smoke, and MCP help paths, then builds a ZIP (and NSIS when makensis is
# available) and checks the archive layout. Set -DVOYABON_EXPECT_PDBS=ON for
# the MSVC release gate.

if(NOT VOYABON_BUILD_DIR)
    message(FATAL_ERROR "VOYABON_BUILD_DIR is required")
endif()
if(NOT EXISTS "${VOYABON_BUILD_DIR}/CPackConfig.cmake")
    message(FATAL_ERROR "no CPackConfig.cmake under ${VOYABON_BUILD_DIR}")
endif()

set(_root "${VOYABON_BUILD_DIR}/_package-smoke")
set(_prefix "${_root}/install")
set(_dist "${_root}/dist")
file(REMOVE_RECURSE "${_root}")
file(MAKE_DIRECTORY "${_dist}")

set(_config_args)
if(EXISTS "${VOYABON_BUILD_DIR}/CMakeCache.txt")
    file(STRINGS "${VOYABON_BUILD_DIR}/CMakeCache.txt" _generator_line
        REGEX "^CMAKE_GENERATOR:INTERNAL=")
    if(_generator_line MATCHES "Visual Studio")
        list(APPEND _config_args --config Release)
    endif()
endif()

message(STATUS "Installing into ${_prefix}")
execute_process(
    COMMAND "${CMAKE_COMMAND}" --install "${VOYABON_BUILD_DIR}" --prefix "${_prefix}"
            ${_config_args}
    RESULT_VARIABLE _install_result
    OUTPUT_VARIABLE _install_output
    ERROR_VARIABLE _install_error)
if(NOT _install_result EQUAL 0)
    message(FATAL_ERROR
        "install failed (${_install_result}):\n${_install_output}\n${_install_error}")
endif()

set(_bin "${_prefix}/bin")
foreach(_name voyabon voyabon-gui voyabon-mcp voyabon-service voyabon-player)
    if(NOT EXISTS "${_bin}/${_name}.exe")
        message(FATAL_ERROR "installed ${_name}.exe is missing")
    endif()
endforeach()

if(VOYABON_EXPECT_PDBS)
    foreach(_name voyabon voyabon-gui voyabon-mcp voyabon-service voyabon-player)
        if(NOT EXISTS "${_bin}/${_name}.pdb")
            message(FATAL_ERROR "installed ${_name}.pdb is missing")
        endif()
    endforeach()
endif()

file(GLOB_RECURSE _project_files "${_prefix}/*/project.json")
set(_cardforge_project "")
foreach(_candidate IN LISTS _project_files)
    if(_candidate MATCHES "/cardforge/project[.]json$")
        set(_cardforge_project "${_candidate}")
        break()
    endif()
endforeach()
if(_cardforge_project STREQUAL "")
    message(FATAL_ERROR "the installed CardForge project is missing")
endif()
get_filename_component(_cardforge_project "${_cardforge_project}" DIRECTORY)

message(STATUS "Smoke: voyabon --help")
execute_process(COMMAND "${_bin}/voyabon.exe" --help
    RESULT_VARIABLE _cli_help
    OUTPUT_VARIABLE _cli_help_out
    ERROR_VARIABLE _cli_help_err)
if(NOT _cli_help EQUAL 0)
    message(FATAL_ERROR "voyabon --help failed (${_cli_help}): ${_cli_help_err}")
endif()

message(STATUS "Smoke: voyabon check (installed CardForge)")
execute_process(COMMAND "${_bin}/voyabon.exe" check "${_cardforge_project}"
    RESULT_VARIABLE _cli_check
    OUTPUT_VARIABLE _cli_check_out
    ERROR_VARIABLE _cli_check_err)
if(NOT _cli_check EQUAL 0)
    message(FATAL_ERROR
        "voyabon check failed (${_cli_check}):\n${_cli_check_out}\n${_cli_check_err}")
endif()

message(STATUS "Smoke: voyabon-gui --smoke")
execute_process(COMMAND "${_bin}/voyabon-gui.exe" "${_cardforge_project}" --smoke
    RESULT_VARIABLE _gui_smoke
    OUTPUT_VARIABLE _gui_out
    ERROR_VARIABLE _gui_err)
if(NOT _gui_smoke EQUAL 0)
    message(FATAL_ERROR "voyabon-gui --smoke failed (${_gui_smoke}):\n${_gui_out}\n${_gui_err}")
endif()

message(STATUS "Smoke: voyabon-mcp --help")
execute_process(COMMAND "${_bin}/voyabon-mcp.exe" --help
    RESULT_VARIABLE _mcp_help
    OUTPUT_VARIABLE _mcp_out
    ERROR_VARIABLE _mcp_err)
if(NOT _mcp_help EQUAL 0)
    message(FATAL_ERROR "voyabon-mcp --help failed (${_mcp_help}): ${_mcp_err}")
endif()

message(STATUS "Smoke: voyabon build + packaged player --smoke")
set(_player_work "${_root}/player-work")
file(REMOVE_RECURSE "${_player_work}")
file(MAKE_DIRECTORY "${_player_work}")
execute_process(
    COMMAND "${_bin}/voyabon.exe" build "${_cardforge_project}"
            --player "${_bin}/voyabon-player.exe"
    WORKING_DIRECTORY "${_player_work}"
    RESULT_VARIABLE _player_build
    OUTPUT_VARIABLE _player_build_out
    ERROR_VARIABLE _player_build_err)
if(NOT _player_build EQUAL 0)
    message(FATAL_ERROR
        "voyabon build failed (${_player_build}):\n${_player_build_out}\n${_player_build_err}")
endif()
set(_player_package "${_player_work}/build/cardforge")
foreach(_required "build-manifest.json" "project/project.json" "bin/voyabon-player.exe")
    if(NOT EXISTS "${_player_package}/${_required}")
        message(FATAL_ERROR "player package is missing ${_required}")
    endif()
endforeach()
execute_process(
    COMMAND "${_player_package}/bin/voyabon-player.exe" "${_player_package}" --smoke
    RESULT_VARIABLE _player_smoke
    OUTPUT_VARIABLE _player_out
    ERROR_VARIABLE _player_err)
if(NOT _player_smoke EQUAL 0 OR NOT _player_out MATCHES "\"ok\": true")
    message(FATAL_ERROR
        "packaged player --smoke failed (${_player_smoke}):\n${_player_out}\n${_player_err}")
endif()

get_filename_component(_cmake_bin "${CMAKE_COMMAND}" DIRECTORY)
set(_cpack "${_cmake_bin}/cpack.exe")
if(NOT EXISTS "${_cpack}")
    set(_cpack "cpack")
endif()

set(_generators ZIP)
if(VOYABON_MAKENSIS)
    set(_makensis "${VOYABON_MAKENSIS}")
else()
    find_program(_makensis NAMES makensis)
endif()
if(_makensis)
    list(APPEND _generators NSIS)
else()
    message(STATUS "makensis not found: skipping the NSIS package")
endif()

message(STATUS "Packaging: ${_generators}")
execute_process(
    COMMAND "${_cpack}" --config "${VOYABON_BUILD_DIR}/CPackConfig.cmake"
            -G "${_generators}" -B "${_dist}"
    RESULT_VARIABLE _cpack_result
    OUTPUT_VARIABLE _cpack_output
    ERROR_VARIABLE _cpack_error)
if(NOT _cpack_result EQUAL 0)
    message(FATAL_ERROR "cpack failed (${_cpack_result}):\n${_cpack_output}\n${_cpack_error}")
endif()

file(GLOB _zips "${_dist}/*.zip")
list(LENGTH _zips _zip_count)
if(_zip_count EQUAL 0)
    message(FATAL_ERROR "cpack did not produce a ZIP archive")
endif()
list(GET _zips 0 _zip)
execute_process(COMMAND "${CMAKE_COMMAND}" -E tar tf "${_zip}"
    RESULT_VARIABLE _tar_result
    OUTPUT_VARIABLE _zip_entries
    ERROR_VARIABLE _tar_error)
if(NOT _tar_result EQUAL 0)
    message(FATAL_ERROR "cannot list ${_zip}: ${_tar_error}")
endif()
foreach(_needle "bin/voyabon.exe" "bin/voyabon-gui.exe" "bin/voyabon-mcp.exe"
        "bin/voyabon-service.exe" "bin/voyabon-player.exe")
    string(FIND "${_zip_entries}" "${_needle}" _found)
    if(_found EQUAL -1)
        message(FATAL_ERROR "ZIP is missing ${_needle}")
    endif()
endforeach()
if(VOYABON_EXPECT_PDBS)
    foreach(_pdb "bin/voyabon.pdb" "bin/voyabon-player.pdb")
        string(FIND "${_zip_entries}" "${_pdb}" _pdb_found)
        if(_pdb_found EQUAL -1)
            message(FATAL_ERROR "ZIP is missing ${_pdb}")
        endif()
    endforeach()
endif()

if(_makensis)
    file(GLOB _installers "${_dist}/*.exe")
    list(LENGTH _installers _installer_count)
    if(_installer_count EQUAL 0)
        message(FATAL_ERROR "NSIS did not produce an installer")
    endif()
    list(GET _installers 0 _installer)
    message(STATUS "NSIS installer: ${_installer}")
endif()

message(STATUS "Windows package gate PASS: ${_zip}")
