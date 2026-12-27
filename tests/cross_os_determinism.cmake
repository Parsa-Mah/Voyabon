# Cross-OS determinism manifest (Phase 9 P9.8).
#
# Runs the release CLI, the stdio MCP server, the deterministic service manifest,
# and (when supplied) the GUI headless smoke over a fixed, read-only set of
# inputs and writes one SHA256 per output. A second OS (or architecture) runs
# the same script and `tests/compare_cross_os_manifests.cmake` compares the
# manifests. This automates the EV-100 manual Windows-vs-Linux fixed-seed
# comparison and (EV-159) also compares Linux x86_64 against macOS arm64.
#
# Path discipline: every command runs from the repository root with relative
# paths, so path echoes (archive/replay logs, check/compile reports) are
# identical on every OS. Internally generated paths are serialized with
# generic separators by the producers. The manifest contains only labels and
# hashes; it must not contain OS, user, or workspace names.
#
# Required variables (or environment variables with the same names):
#   CROSS_OS_CLI_BIN      absolute path to the built voyabon CLI
#   CROSS_OS_MCP_BIN      absolute path to the built voyabon-mcp server
# Optional:
#   CROSS_OS_GUI_BIN      absolute path to the built voyabon-gui binary (on
#                         macOS, Voyabon.app/Contents/MacOS/Voyabon); when
#                         provided, the GUI headless smoke JSON is hashed too
#   CROSS_OS_MANIFEST     manifest output path (default: build-cross-os-gate/manifest.txt)
#   CROSS_OS_OUTPUT_DIR   captured-output directory (default: build-cross-os-gate/outputs)
#
# Usage:
#   cmake -DCROSS_OS_CLI_BIN=... -DCROSS_OS_MCP_BIN=... -DCROSS_OS_GUI_BIN=... \
#         -DCROSS_OS_MANIFEST=cross-os-linux.txt \
#         -P tests/cross_os_determinism.cmake
cmake_minimum_required(VERSION 3.24)

get_filename_component(sourceDir "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

function(voyabon_arg name)
    if(NOT "${${name}}" STREQUAL "")
        return()
    endif()
    if(DEFINED ENV{${name}} AND NOT "$ENV{${name}}" STREQUAL "")
        set(${name} "$ENV{${name}}" PARENT_SCOPE)
    endif()
endfunction()

voyabon_arg(CROSS_OS_CLI_BIN)
voyabon_arg(CROSS_OS_MCP_BIN)
voyabon_arg(CROSS_OS_GUI_BIN)
voyabon_arg(CROSS_OS_MANIFEST)
voyabon_arg(CROSS_OS_OUTPUT_DIR)

set(cliBin "${CROSS_OS_CLI_BIN}")
set(mcpBin "${CROSS_OS_MCP_BIN}")
set(guiBin "${CROSS_OS_GUI_BIN}")
set(gateDir "build-cross-os-gate")
set(gatePath "${sourceDir}/${gateDir}")

if(cliBin STREQUAL "")
    message(FATAL_ERROR "CROSS_OS_CLI_BIN is required")
endif()
if(mcpBin STREQUAL "")
    message(FATAL_ERROR "CROSS_OS_MCP_BIN is required")
endif()
if(NOT EXISTS "${cliBin}")
    message(FATAL_ERROR "voyabon CLI not found at ${cliBin}")
endif()
if(NOT EXISTS "${mcpBin}")
    message(FATAL_ERROR "voyabon-mcp not found at ${mcpBin}")
endif()
if(NOT guiBin STREQUAL "" AND NOT EXISTS "${guiBin}")
    message(FATAL_ERROR "voyabon-gui not found at ${guiBin}")
endif()

if(CROSS_OS_MANIFEST STREQUAL "")
    set(CROSS_OS_MANIFEST "${gatePath}/manifest.txt")
endif()
if(CROSS_OS_OUTPUT_DIR STREQUAL "")
    set(CROSS_OS_OUTPUT_DIR "${gatePath}/outputs")
endif()

file(REMOVE_RECURSE "${gatePath}")
file(MAKE_DIRECTORY "${gatePath}")
file(MAKE_DIRECTORY "${CROSS_OS_OUTPUT_DIR}")
get_filename_component(manifestDir "${CROSS_OS_MANIFEST}" DIRECTORY)
if(NOT manifestDir STREQUAL "")
    file(MAKE_DIRECTORY "${manifestDir}")
endif()

set(manifest "# voyabon cross-OS manifest v1\n")
set(lastOutput "")

# Runs the CLI and records one hash for its stdout.
macro(record_run label)
    execute_process(
        COMMAND "${cliBin}" ${ARGN}
        WORKING_DIRECTORY "${sourceDir}"
        RESULT_VARIABLE result
        OUTPUT_VARIABLE output
        ERROR_VARIABLE error)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR
            "${label}: voyabon exited ${result}\narguments: ${ARGN}\nstderr:\n${error}\nstdout:\n${output}")
    endif()
    set(outputFile "${CROSS_OS_OUTPUT_DIR}/${label}.txt")
    # Hash the captured bytes directly: a debug copy written by CMake must not
    # influence the comparison if the host translates line endings.
    string(SHA256 hash "${output}")
    file(WRITE "${outputFile}" "${output}")
    string(APPEND manifest "${label} ${hash}\n")
    set(lastOutput "${output}")
endmacro()

# Records one hash for a generated file (report, replay log, audit log).
macro(record_file label path)
    if(NOT EXISTS "${sourceDir}/${path}")
        message(FATAL_ERROR "${label}: expected generated file ${path}")
    endif()
    file(SHA256 "${sourceDir}/${path}" hash)
    string(APPEND manifest "${label} ${hash}\n")
endmacro()

set(project "projects/cardforge")

# Project and schema surfaces.
record_run(cli-validate validate "${project}")
record_run(cli-schema schema)
record_run(cli-run run "${project}")
record_run(cli-check check "${project}" --no-compile)
record_run(cli-index index "${project}")
record_run(cli-assets asset list "${project}")
record_run(cli-templates template list "${project}")

# DSL compiler: compile a copy so the repository project stays read-only. Remove
# only the JSON files that have a .dsl source, so the hashes below cover
# compiler output rather than checkout line endings; JSON-only cards stay.
file(COPY "${sourceDir}/${project}/" DESTINATION "${gatePath}/project")
file(GLOB dslSources LIST_DIRECTORIES false "${gatePath}/project/cards/*.dsl")
list(SORT dslSources)
foreach(dslSource IN LISTS dslSources)
    get_filename_component(cardStem "${dslSource}" NAME_WE)
    set(cardJson "${gatePath}/project/cards/${cardStem}.json")
    if(EXISTS "${cardJson}")
        file(REMOVE "${cardJson}")
    endif()
endforeach()
record_run(cli-compile compile "${gateDir}/project")
foreach(dslSource IN LISTS dslSources)
    get_filename_component(cardStem "${dslSource}" NAME_WE)
    set(cardFile "${gatePath}/project/cards/${cardStem}.json")
    if(NOT EXISTS "${cardFile}")
        message(FATAL_ERROR "compile did not generate ${cardFile}")
    endif()
    file(SHA256 "${cardFile}" cardHash)
    string(APPEND manifest "file-cards-${cardStem}.json ${cardHash}\n")
endforeach()

# Simulation and balance surfaces.
record_run(cli-simulate simulate "${project}" --matches 8 --jobs 2)
record_run(cli-balance balance "${project}" --matches 8 --jobs 2
           --report "${gateDir}/balance.json")
record_file(report-balance "${gateDir}/balance.json")
record_run(cli-sensitivity sensitivity "${project}" --matches 2 --jobs 2)
record_run(cli-matchup matchup "${project}" --matches 2 --jobs 2
           --report "${gateDir}/matchup.json")
record_file(report-matchup "${gateDir}/matchup.json")

# Code mode, merge, and history adapters.
record_run(cli-code-sdk code sdk --format js)
record_run(cli-code-search code search "${project}" --query card --kinds methods --limit 5)
record_run(cli-service-manifest service manifest)

file(WRITE "${gatePath}/merge-base.json" "{\"a\":1,\"b\":2}\n")
file(WRITE "${gatePath}/merge-local.json" "{\"a\":10,\"b\":2}\n")
file(WRITE "${gatePath}/merge-remote.json" "{\"a\":1,\"b\":20}\n")
record_run(cli-merge merge "${project}"
           --base "${gateDir}/merge-base.json"
           --local "${gateDir}/merge-local.json"
           --remote "${gateDir}/merge-remote.json")

file(WRITE "${gatePath}/history-audit.jsonl"
    "{\"seq\":1,\"method\":\"card.create\",\"decision\":\"allowed\",\"outcome\":\"ok\",\"token_name\":\"artist\",\"token_role\":\"artist\",\"change\":\"create\",\"document\":\"cards/spark.json\",\"etag\":\"0xa\"}\n"
    "{\"seq\":2,\"method\":\"card.update\",\"decision\":\"allowed\",\"outcome\":\"ok\",\"token_name\":\"designer\",\"token_role\":\"designer\",\"change\":\"update\",\"document\":\"cards/spark.json\",\"etag\":\"0xb\"}\n")
record_run(cli-history history "${project}" --audit-log "${gateDir}/history-audit.jsonl"
           --path cards/spark.json)

# Replay pipeline: archive once, then seek/verify/diff through the same log.
record_run(cli-archive archive "${project}" --log "${gateDir}/archive.jsonl")
record_file(log-archive "${gateDir}/archive.jsonl")
string(REGEX MATCH "\"match_id\": \"([^\"]+)\"" matchIdMatch "${lastOutput}")
set(matchId "${CMAKE_MATCH_1}")
if(matchId STREQUAL "")
    message(FATAL_ERROR "could not extract match_id from archive output:\n${lastOutput}")
endif()
record_run(cli-replay replay "${gateDir}/archive.jsonl" --project "${project}"
           --match "${matchId}" --to-tick 4)
record_run(cli-replay-verify replay-verify "${gateDir}/archive.jsonl" --project "${project}")
record_run(cli-replay-diff replay-diff "${gateDir}/archive.jsonl" "${gateDir}/archive.jsonl"
           --project "${project}")

# AI teaching surfaces (skills/eval adapters are deterministic JSON).
record_run(cli-skills skills list)
record_run(cli-eval-list eval list evals/cardforge-baseline.json)
record_run(cli-eval-run eval run evals/cardforge-baseline.json
           --transcripts evals/transcripts)

# MCP stdio session: modern discover + tools/list, legacy initialize/tools/list,
# a fixed-seed simulation, and the schema tool.
file(WRITE "${gatePath}/mcp-stdin.txt"
    "{\"jsonrpc\":\"2.0\",\"id\":100,\"method\":\"server/discover\",\"params\":{\"_meta\":{\"io.modelcontextprotocol/protocolVersion\":\"2026-07-28\",\"io.modelcontextprotocol/clientCapabilities\":{}}}}\n"
    "{\"jsonrpc\":\"2.0\",\"id\":101,\"method\":\"tools/list\",\"params\":{\"_meta\":{\"io.modelcontextprotocol/protocolVersion\":\"2026-07-28\",\"io.modelcontextprotocol/clientCapabilities\":{}}}}\n"
    "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\",\"params\":{\"protocolVersion\":\"2025-06-18\",\"capabilities\":{},\"clientInfo\":{\"name\":\"cross-os-gate\",\"version\":\"0.1.0\"}}}\n"
    "{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}\n"
    "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/list\"}\n"
    "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/call\",\"params\":{\"name\":\"run_simulation\",\"arguments\":{\"projectPath\":\"${project}\",\"matches\":8,\"jobs\":1}}}\n"
    "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"tools/call\",\"params\":{\"name\":\"get_project_schema\",\"arguments\":{\"kind\":\"all\"}}}\n")
execute_process(
    COMMAND "${mcpBin}" --audit-log "${gateDir}/mcp-audit.jsonl"
    INPUT_FILE "${gatePath}/mcp-stdin.txt"
    WORKING_DIRECTORY "${sourceDir}"
    RESULT_VARIABLE mcpResult
    OUTPUT_VARIABLE mcpOutput
    ERROR_VARIABLE mcpError)
if(NOT mcpResult EQUAL 0)
    message(FATAL_ERROR "mcp: voyabon-mcp exited ${mcpResult}\nstderr:\n${mcpError}\nstdout:\n${mcpOutput}")
endif()
set(mcpOutputFile "${CROSS_OS_OUTPUT_DIR}/mcp-stdout.txt")
# Hash the captured bytes, not the debug copy (see record_run).
string(SHA256 mcpHash "${mcpOutput}")
file(WRITE "${mcpOutputFile}" "${mcpOutput}")
string(APPEND manifest "mcp-stdout ${mcpHash}\n")
record_file(mcp-audit "${gateDir}/mcp-audit.jsonl")

# GUI headless smoke: the `--smoke` path prints a fixed-seed JSON result
# without initializing a display or GPU device. Hash it when the GUI binary is
# available so the cross-OS gate covers the GUI binary's deterministic core
# wiring as well as the CLI/MCP surfaces.
if(NOT guiBin STREQUAL "")
    execute_process(
        COMMAND "${guiBin}" "${project}" --smoke
        WORKING_DIRECTORY "${sourceDir}"
        RESULT_VARIABLE guiResult
        OUTPUT_VARIABLE guiOutput
        ERROR_VARIABLE guiError)
    if(NOT guiResult EQUAL 0)
        message(FATAL_ERROR
            "gui-smoke: voyabon-gui exited ${guiResult}\nstderr:\n${guiError}\nstdout:\n${guiOutput}")
    endif()
    string(SHA256 guiHash "${guiOutput}")
    file(WRITE "${CROSS_OS_OUTPUT_DIR}/gui-smoke.txt" "${guiOutput}")
    string(APPEND manifest "gui-smoke ${guiHash}\n")
endif()

file(WRITE "${CROSS_OS_MANIFEST}" "${manifest}")
string(REPLACE "\n" ";" manifestLines "${manifest}")
list(FILTER manifestLines EXCLUDE REGEX "^#")
list(FILTER manifestLines EXCLUDE REGEX "^$")
list(LENGTH manifestLines manifestChecks)
message(STATUS
    "CROSS-OS MANIFEST PASS: ${manifestChecks} outputs hashed -> ${CROSS_OS_MANIFEST}")
