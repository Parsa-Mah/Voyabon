# verify-status.cmake - canonical project status and test-count generator/check.
#
# documents/status.json is the single machine-readable source for current phase
# status, test counts, open audit items, and deferred external checks.
# documents/status.md is generated from it and linked by the current-status docs.
#
# Usage:
#   cmake -P cmake/verify-status.cmake
#   cmake -DVOYABON_WRITE_STATUS=ON -P cmake/verify-status.cmake
#   cmake -DVOYABON_BUILD_DIR=build-release -P cmake/verify-status.cmake
#   cmake -DVOYABON_CTEST=/path/to/ctest -P cmake/verify-status.cmake
#
# The check fails when:
# - status.json is invalid or an unsupported format version;
# - generated Markdown is stale;
# - source-derived GoogleTest/artifact counts disagree with status.json;
# - the canonical default Linux full build's CTest count disagrees;
# - a current-status document stops linking to status.md.
#
# CTest count validation runs for the canonical default Linux full build (the
# 70-test suite recorded in status.json). Platform/subset builds have different
# active test counts; their status check prints an explicit skip note instead
# of reporting a false mismatch. Set VOYABON_REQUIRE_CTEST=ON to make a missing
# or non-canonical build tree an error (used by build-integrated checks).
cmake_minimum_required(VERSION 3.24)

get_filename_component(VOYABON_SOURCE_DIR "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
if(NOT DEFINED VOYABON_BUILD_DIR OR VOYABON_BUILD_DIR STREQUAL "")
    set(VOYABON_BUILD_DIR "${VOYABON_SOURCE_DIR}/build")
endif()
if(DEFINED VOYABON_CTEST AND NOT VOYABON_CTEST STREQUAL "")
    set(voyabon_ctest "${VOYABON_CTEST}")
elseif(DEFINED ENV{CTEST} AND NOT "$ENV{CTEST}" STREQUAL "")
    set(voyabon_ctest "$ENV{CTEST}")
else()
    set(voyabon_ctest "${CMAKE_CTEST_COMMAND}")
endif()

set(status_json_path "${VOYABON_SOURCE_DIR}/documents/status.json")
set(status_md_path "${VOYABON_SOURCE_DIR}/documents/status.md")

if(NOT EXISTS "${status_json_path}")
    message(FATAL_ERROR "missing canonical status source: ${status_json_path}")
endif()
file(READ "${status_json_path}" status_json)

function(voyabon_json_string out)
    string(JSON value GET "${status_json}" ${ARGN})
    set(${out} "${value}" PARENT_SCOPE)
endfunction()

message(STATUS ">>> Checking canonical status source and generated status")

set(errors "")
string(JSON json_format ERROR_VARIABLE json_error GET "${status_json}" format_version)
if(NOT json_error STREQUAL "" AND NOT json_error STREQUAL "NOTFOUND")
    message(FATAL_ERROR
        "status check failed:\n  documents/status.json is not valid JSON: ${json_error}")
endif()
if(NOT json_format STREQUAL "1")
    message(FATAL_ERROR
        "status check failed:\n  unsupported documents/status.json format_version '${json_format}' (expected 1)")
endif()

# Count GoogleTest case declarations in a source file.
function(voyabon_count_gtest_file file out)
    file(STRINGS "${file}" lines)
    set(count 0)
    foreach(line IN LISTS lines)
        if(line MATCHES "^[ \t]*(TEST|TEST_F|TEST_P|TYPED_TEST|TYPED_TEST_P)\\(")
            math(EXPR count "${count} + 1")
        endif()
    endforeach()
    set(${out} "${count}" PARENT_SCOPE)
endfunction()

function(voyabon_count_gtest_glob pattern out)
    file(GLOB files "${pattern}")
    set(total 0)
    foreach(file IN LISTS files)
        voyabon_count_gtest_file("${file}" count)
        math(EXPR total "${total} + ${count}")
    endforeach()
    set(${out} "${total}" PARENT_SCOPE)
endfunction()

function(voyabon_expect_section_value section label key actual)
    string(JSON expected ERROR_VARIABLE json_error GET "${status_json}" ${section} ${key})
    if(NOT json_error STREQUAL "" AND NOT json_error STREQUAL "NOTFOUND")
        set(message "  ${label}: missing/invalid status.json field ${section}.${key}: ${json_error}\n")
        set(errors "${errors}${message}" PARENT_SCOPE)
        return()
    endif()
    if(NOT "${expected}" STREQUAL "${actual}")
        set(message
            "  ${label}: status.json has ${expected}, source/build has ${actual}\n")
        set(errors "${errors}${message}" PARENT_SCOPE)
    endif()
endfunction()

# Source-derived counts (available on every host with the repository).
voyabon_count_gtest_glob("${VOYABON_SOURCE_DIR}/tests/*.cpp" gtest_total)
voyabon_count_gtest_file("${VOYABON_SOURCE_DIR}/tests/render2d_test.cpp" gtest_render2d)
voyabon_count_gtest_file("${VOYABON_SOURCE_DIR}/tests/mobile_test.cpp" gtest_mobile)
voyabon_count_gtest_file("${VOYABON_SOURCE_DIR}/tests/platform_test.cpp" gtest_platform)
voyabon_count_gtest_file("${VOYABON_SOURCE_DIR}/tests/fuzz_test.cpp" gtest_fuzz)

voyabon_expect_section_value("tests" "GoogleTest cases" googletest_cases "${gtest_total}")
voyabon_expect_section_value("tests" "render2d tests" render2d "${gtest_render2d}")
voyabon_expect_section_value("tests" "mobile tests" mobile "${gtest_mobile}")
voyabon_expect_section_value("tests" "platform tests" platform "${gtest_platform}")
voyabon_expect_section_value("tests" "fuzz targets" fuzz_targets "${gtest_fuzz}")

# Source-derived artifact counts.
file(STRINGS "${VOYABON_SOURCE_DIR}/src/render2d/shaders/shaders.hashes" shader_lines)
list(LENGTH shader_lines shader_artifacts)
file(GLOB skill_files "${VOYABON_SOURCE_DIR}/skills/*/SKILL.md")
list(LENGTH skill_files shipped_skills)
file(READ "${VOYABON_SOURCE_DIR}/evals/cardforge-baseline.json" eval_json)
string(JSON eval_tasks ERROR_VARIABLE eval_error LENGTH "${eval_json}" tasks)
if(NOT eval_error STREQUAL "" AND NOT eval_error STREQUAL "NOTFOUND")
    set(errors "${errors}  could not read tasks from evals/cardforge-baseline.json: ${eval_error}\n")
    set(eval_tasks "-1")
endif()
file(READ "${VOYABON_SOURCE_DIR}/src/replay/include/voyabon/replay.hpp" replay_header)
if(replay_header MATCHES "kReplayFormatVersion = ([0-9]+)")
    set(replay_format "${CMAKE_MATCH_1}")
else()
    set(replay_format "-1")
endif()
file(READ "${VOYABON_SOURCE_DIR}/src/core/include/voyabon/project.hpp" project_header)
if(project_header MATCHES "kProjectFormatVersion = ([0-9]+)")
    set(project_format "${CMAKE_MATCH_1}")
else()
    set(project_format "-1")
endif()
# Cross-OS manifest: fixed CLI/MCP/GUI entries plus one per CardForge DSL card
# (the GUI smoke entry is included, matching status.json's "with GUI smoke").
file(READ "${VOYABON_SOURCE_DIR}/tests/cross_os_determinism.cmake" manifest_script)
string(REGEX MATCHALL "record_run\\(" manifest_runs "${manifest_script}")
string(REGEX MATCHALL "record_file\\(" manifest_files "${manifest_script}")
string(REGEX MATCHALL "string\\(APPEND manifest \"(mcp-stdout|gui-smoke)" manifest_appends "${manifest_script}")
list(LENGTH manifest_runs manifest_run_count)
list(LENGTH manifest_files manifest_file_count)
list(LENGTH manifest_appends manifest_append_count)
file(GLOB card_dsl_files LIST_DIRECTORIES false "${VOYABON_SOURCE_DIR}/projects/cardforge/cards/*.dsl")
list(LENGTH card_dsl_files card_dsl_count)
math(EXPR cross_os_manifest_outputs
     "${manifest_run_count} + ${manifest_file_count} + ${manifest_append_count} + ${card_dsl_count}")

voyabon_expect_section_value("artifacts" "shader artifacts" shader_artifacts "${shader_artifacts}")
voyabon_expect_section_value("artifacts" "shipped Agent Skills" shipped_skills "${shipped_skills}")
voyabon_expect_section_value("artifacts" "CardForge baseline eval tasks" cardforge_eval_tasks "${eval_tasks}")
voyabon_expect_section_value("artifacts" "replay format" replay_format "${replay_format}")
voyabon_expect_section_value("artifacts" "project format" project_format "${project_format}")
voyabon_expect_section_value("artifacts" "cross-OS manifest outputs" cross_os_manifest_outputs
                             "${cross_os_manifest_outputs}")

# CTest-derived count for the canonical default Linux full build. Other
# platform/subset build trees have different test counts (e.g. Windows skips
# UNIX-only shell gates), so they are reported as skipped rather than compared.
set(ctest_summary "")
set(ctest_checked FALSE)
if(EXISTS "${VOYABON_BUILD_DIR}/CTestTestfile.cmake")
    set(canonical_ctest_build FALSE)
    if(EXISTS "${VOYABON_BUILD_DIR}/CMakeCache.txt")
        file(READ "${VOYABON_BUILD_DIR}/CMakeCache.txt" build_cache)
        file(GLOB system_files "${VOYABON_BUILD_DIR}/CMakeFiles/*/CMakeSystem.cmake")
        set(build_is_linux FALSE)
        foreach(system_file IN LISTS system_files)
            file(READ "${system_file}" system_content)
            if(system_content MATCHES "set\\(CMAKE_SYSTEM_NAME \"Linux\"\\)")
                set(build_is_linux TRUE)
                break()
            endif()
        endforeach()
        set(canonical_ctest_build "${build_is_linux}")
        foreach(option
                VOYABON_BUILD_TESTS
                VOYABON_BUILD_CLI
                VOYABON_BUILD_GUI
                VOYABON_BUILD_PLAYER
                VOYABON_BUILD_SERVICE
                VOYABON_BUILD_VAULT
                VOYABON_BUILD_RENDER2D_SDLGPU)
            if(NOT build_cache MATCHES "${option}:BOOL=ON")
                set(canonical_ctest_build FALSE)
            endif()
        endforeach()
        if(NOT build_cache MATCHES "VOYABON_RENDER2D_GPU_TESTS:BOOL=OFF")
            set(canonical_ctest_build FALSE)
        endif()
    endif()

    if(canonical_ctest_build)
        if(voyabon_ctest STREQUAL "" OR voyabon_ctest MATCHES "NOTFOUND$")
            set(errors "${errors}  CTest executable is unavailable for the canonical build check\n")
        else()
            execute_process(
                COMMAND "${voyabon_ctest}" --test-dir "${VOYABON_BUILD_DIR}" -N
                RESULT_VARIABLE ctest_result
                OUTPUT_VARIABLE ctest_output
                ERROR_VARIABLE ctest_error)
            if(ctest_result EQUAL 0 AND ctest_output MATCHES "Total Tests: ([0-9]+)")
                voyabon_expect_section_value("tests" "ctest tests" ctest "${CMAKE_MATCH_1}")
                set(ctest_summary ", ctest ${CMAKE_MATCH_1}")
                set(ctest_checked TRUE)
            else()
                set(errors "${errors}  could not count ctest tests in ${VOYABON_BUILD_DIR}: ${ctest_error}\n")
            endif()
        endif()
    else()
        message(STATUS
            "STATUS CHECK NOTE: CTest count check skipped for non-canonical/subset build tree: ${VOYABON_BUILD_DIR}")
    endif()
elseif(VOYABON_REQUIRE_CTEST)
    set(errors
        "${errors}  CTest count check required but no configured build tree exists at ${VOYABON_BUILD_DIR}\n")
else()
    message(STATUS
        "STATUS CHECK NOTE: CTest count check skipped (no configured build tree at ${VOYABON_BUILD_DIR})")
endif()

# Array values used in generated Markdown.
string(JSON phase_count LENGTH "${status_json}" phases)
string(JSON open_count LENGTH "${status_json}" open_audit_items)
string(JSON deferred_count LENGTH "${status_json}" deferred_external_checks)

voyabon_json_string(release_tag release tag)
voyabon_json_string(release_framing release framing)
voyabon_json_string(latest_decision latest_decision)
voyabon_json_string(active_phase active_phase)
voyabon_json_string(platform_breadth platform_breadth)
voyabon_json_string(current current)

set(generated "")
string(APPEND generated
    "<!-- Generated from documents/status.json by cmake/verify-status.cmake; do not edit by hand. -->\n")
string(APPEND generated "# Voyabon status\n\n")
string(APPEND generated "${current}\n\n")
string(APPEND generated "This file is the human-readable view of the canonical machine-readable status\n")
string(APPEND generated "source [`status.json`](status.json). Current-status documents link here instead of\n")
string(APPEND generated "repeating status paragraphs and test counts.\n\n")
string(APPEND generated "| Field | Current value |\n|---|---|\n")
string(APPEND generated "| Release | ${release_tag} (${release_framing}) |\n")
string(APPEND generated "| Active phase | ${active_phase} |\n")
string(APPEND generated "| Latest decision | ${latest_decision} |\n")
string(APPEND generated "| Platform breadth | ${platform_breadth} |\n\n")

string(APPEND generated "## Phases\n\n| Phase | Status |\n|---|---|\n")
if(phase_count GREATER 0)
    math(EXPR phase_last "${phase_count} - 1")
    foreach(index RANGE 0 ${phase_last})
        string(JSON phase_name GET "${status_json}" phases ${index} name)
        string(JSON phase_status GET "${status_json}" phases ${index} status)
        string(APPEND generated "| ${phase_name} | ${phase_status} |\n")
    endforeach()
endif()
string(APPEND generated "\n")

string(APPEND generated "## Tests and artifacts\n\n| Metric | Value |\n|---|---|\n")
set(test_keys
    ctest googletest_cases render2d mobile platform fuzz_targets)
set(test_labels
    "ctest tests (default Linux full build)" "GoogleTest cases" "render2d tests" "mobile tests"
    "platform tests" "fuzz targets")
list(LENGTH test_keys key_count)
math(EXPR key_last "${key_count} - 1")
foreach(index RANGE 0 ${key_last})
    list(GET test_keys ${index} key)
    list(GET test_labels ${index} label)
    string(JSON value GET "${status_json}" tests ${key})
    string(APPEND generated "| ${label} | ${value} |\n")
endforeach()
set(artifact_keys
    shader_artifacts shipped_skills cardforge_eval_tasks replay_format project_format
    cross_os_manifest_outputs)
set(artifact_labels
    "shader artifacts" "shipped Agent Skills" "CardForge baseline eval tasks" "replay format"
    "project format" "cross-OS manifest outputs (with GUI smoke)")
list(LENGTH artifact_keys artifact_count)
math(EXPR artifact_last "${artifact_count} - 1")
foreach(index RANGE 0 ${artifact_last})
    list(GET artifact_keys ${index} key)
    list(GET artifact_labels ${index} label)
    string(JSON value GET "${status_json}" artifacts ${key})
    string(APPEND generated "| ${label} | ${value} |\n")
endforeach()
string(APPEND generated "\n")

string(APPEND generated "## Open audit items\n\n")
if(open_count EQUAL 0)
    string(APPEND generated "- None\n")
else()
    math(EXPR open_last "${open_count} - 1")
    foreach(index RANGE 0 ${open_last})
        string(JSON item GET "${status_json}" open_audit_items ${index})
        string(APPEND generated "- ${item}\n")
    endforeach()
endif()
string(APPEND generated "\n")

string(APPEND generated "## Deferred external checks\n\n")
if(deferred_count EQUAL 0)
    string(APPEND generated "- None\n")
else()
    math(EXPR deferred_last "${deferred_count} - 1")
    foreach(index RANGE 0 ${deferred_last})
        string(JSON item GET "${status_json}" deferred_external_checks ${index})
        string(APPEND generated "- ${item}\n")
    endforeach()
endif()
string(APPEND generated "\n")

string(APPEND generated "## Related\n\n")
string(APPEND generated "- [Roadmap](roadmap.md) - future-only phase plan and exit criteria\n")
string(APPEND generated "- [Known issues](known-issues.md) - verified state, limits, and audit backlog\n")
string(APPEND generated "- [Platforms](platforms.md) - support matrix, toolchains, and distribution\n")
string(APPEND generated "- [Release notes](../RELEASE_NOTES.md) - ${release_tag} release record\n")
string(APPEND generated "- [AI workflow log](AIWorkflow.md) - append-only decisions and evidence\n")

if(VOYABON_WRITE_STATUS)
    file(WRITE "${status_md_path}" "${generated}")
    message(STATUS "wrote ${status_md_path}")
else()
    if(NOT EXISTS "${status_md_path}")
        set(errors "${errors}  missing generated status document: ${status_md_path}\n")
    else()
        file(READ "${status_md_path}" existing)
        string(REPLACE "\r\n" "\n" existing "${existing}")
        if(NOT existing STREQUAL generated)
            set(errors
                "${errors}  documents/status.md is stale; regenerate with: cmake -DVOYABON_WRITE_STATUS=ON -P cmake/verify-status.cmake\n")
        endif()
    endif()
endif()

# Every current-status document must contain a real Markdown link to the single source.
set(status_docs
    "AIHelper.md"
    "AGENTS.md"
    "README.md"
    "CONTRIBUTING.md"
    "SUPPORT.md"
    "RELEASE_NOTES.md"
    "llms.txt"
    "documents/roadmap.md"
    "documents/known-issues.md"
    "documents/engine-design.md"
    "documents/gap-register.md"
    "documents/AIWorkflow.md"
    "documents/platforms.md"
    "documents/mobile.md"
    "documents/2d-renderer.md"
    "documents/ai-context.md"
    "documents/collaboration.md"
    "documents/googlebook.md")
foreach(doc IN LISTS status_docs)
    set(path "${VOYABON_SOURCE_DIR}/${doc}")
    if(NOT EXISTS "${path}")
        set(errors "${errors}  missing current-status document: ${doc}\n")
        continue()
    endif()
    file(READ "${path}" content)
    string(REGEX MATCH "\\]\\((documents/)?status\\.md\\)" status_link "${content}")
    if(status_link STREQUAL "")
        set(errors
            "${errors}  ${doc} does not link to the canonical status document (status.md)\n")
    endif()
endforeach()

if(NOT errors STREQUAL "")
    message(FATAL_ERROR "status check failed:\n${errors}")
endif()

message(STATUS
    "STATUS CHECK PASS: ${gtest_total} GoogleTest cases${ctest_summary}, render2d "
    "${gtest_render2d}, mobile ${gtest_mobile}, platform ${gtest_platform}, fuzz ${gtest_fuzz}")
if(NOT ctest_checked)
    message(STATUS "STATUS CHECK NOTE: canonical CTest count was not re-checked in this invocation")
endif()
