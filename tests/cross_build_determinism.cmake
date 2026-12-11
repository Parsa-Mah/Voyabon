# Cross-build determinism gate (Q-03).
#
# Compares two independently built `voyabon` binaries (for example -O0 vs -O2,
# or g++ vs clang++) and asserts their output is byte-identical. This proves the
# determinism contract survives the compiler/optimizer, not just repeated runs
# of the same binary (the existing *-determinism gates cover that case).
#
# Commands compared:
#   validate, schema, run, check --no-compile, simulate, balance, sensitivity,
#   matchup, index, code sdk/search, merge, history, archive (log bytes too),
#   replay (seek from the archived log)
#
# The `simulate` throughput line goes to stderr (wall-clock) and is ignored;
# only stdout is compared. Archive log paths are normalized out of stdout, and
# the two JSONL logs themselves are compared byte-for-byte.
#
# Required environment variables:
#   CLI_BIN_A    - absolute path to the first built voyabon binary
#   CLI_BIN_B    - absolute path to the second built voyabon binary
#   CLI_PROJECT  - absolute path to the project tree to exercise

set(binA "$ENV{CLI_BIN_A}")
set(binB "$ENV{CLI_BIN_B}")
set(project "$ENV{CLI_PROJECT}")

if(NOT binA OR NOT binB OR NOT project)
    message(FATAL_ERROR
        "usage: set CLI_BIN_A, CLI_BIN_B and CLI_PROJECT environment variables")
endif()
if(NOT EXISTS "${binA}")
    message(FATAL_ERROR "first voyabon binary not found at ${binA}")
endif()
if(NOT EXISTS "${binB}")
    message(FATAL_ERROR "second voyabon binary not found at ${binB}")
endif()
if(NOT EXISTS "${project}")
    message(FATAL_ERROR "project path not found at ${project}")
endif()

file(REMOVE_RECURSE "${CMAKE_CURRENT_BINARY_DIR}/cross-build-gate")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/cross-build-gate")

# Runs the same command through both binaries and asserts exit code 0 and
# byte-identical stdout.
function(run_both label)
    execute_process(
        COMMAND "${binA}" ${ARGN}
        RESULT_VARIABLE resultA
        OUTPUT_VARIABLE outputA
        ERROR_VARIABLE errorA)
    execute_process(
        COMMAND "${binB}" ${ARGN}
        RESULT_VARIABLE resultB
        OUTPUT_VARIABLE outputB
        ERROR_VARIABLE errorB)

    if(NOT resultA EQUAL 0)
        message(FATAL_ERROR "${label}: binary A exited ${resultA}: ${errorA}\noutput: ${outputA}")
    endif()
    if(NOT resultB EQUAL 0)
        message(FATAL_ERROR "${label}: binary B exited ${resultB}: ${errorB}\noutput: ${outputB}")
    endif()
    if(NOT outputA STREQUAL outputB)
        message(FATAL_ERROR
            "${label}: output differs between builds:\n--- A ---\n${outputA}\n--- B ---\n${outputB}")
    endif()
    message(STATUS "  ${label}: identical")
endfunction()

run_both(validate validate "${project}")
run_both(schema schema)
run_both(run run "${project}")
run_both(check check "${project}" --no-compile)
run_both(simulate simulate "${project}" --matches 8 --jobs 2)
run_both(balance balance "${project}" --matches 8 --jobs 2)
run_both(sensitivity sensitivity "${project}" --matches 2 --jobs 2)
run_both(matchup matchup "${project}" --matches 2 --jobs 2)
run_both(index index "${project}")
run_both(code-sdk code sdk --format js)
run_both(code-search code search "${project}" --query "card" --kinds methods --limit 5)

# Local three-way JSON merge: no service, deterministic merged JSON.
set(mergeBase "${CMAKE_CURRENT_BINARY_DIR}/cross-build-gate/merge-base.json")
set(mergeLocal "${CMAKE_CURRENT_BINARY_DIR}/cross-build-gate/merge-local.json")
set(mergeRemote "${CMAKE_CURRENT_BINARY_DIR}/cross-build-gate/merge-remote.json")
file(WRITE "${mergeBase}" "{\"a\":1,\"b\":2}\n")
file(WRITE "${mergeLocal}" "{\"a\":10,\"b\":2}\n")
file(WRITE "${mergeRemote}" "{\"a\":1,\"b\":20}\n")
run_both(merge merge "${project}" --base "${mergeBase}" --local "${mergeLocal}"
         --remote "${mergeRemote}")
file(REMOVE "${mergeBase}" "${mergeLocal}" "${mergeRemote}")

# Audit-backed document history: content-free output from a fixed log.
set(historyAudit "${CMAKE_CURRENT_BINARY_DIR}/cross-build-gate/history-audit.jsonl")
file(WRITE "${historyAudit}"
    "{\"seq\":1,\"method\":\"card.create\",\"decision\":\"allowed\",\"outcome\":\"ok\",\"token_name\":\"artist\",\"token_role\":\"artist\",\"change\":\"create\",\"document\":\"cards/spark.json\",\"etag\":\"0xa\"}\n"
    "{\"seq\":2,\"method\":\"card.update\",\"decision\":\"allowed\",\"outcome\":\"ok\",\"token_name\":\"designer\",\"token_role\":\"designer\",\"change\":\"update\",\"document\":\"cards/spark.json\",\"etag\":\"0xb\"}\n")
run_both(history history "${project}" --audit-log "${historyAudit}"
         --path cards/spark.json)
file(REMOVE "${historyAudit}")

# Archive: the two builds write separate logs (same content expected); the log
# path appears in stdout, so normalize it before comparing.
set(logA "${CMAKE_CURRENT_BINARY_DIR}/cross-build-gate/archive-a.jsonl")
set(logB "${CMAKE_CURRENT_BINARY_DIR}/cross-build-gate/archive-b.jsonl")

execute_process(
    COMMAND "${binA}" archive "${project}" --log "${logA}"
    RESULT_VARIABLE archiveResultA
    OUTPUT_VARIABLE archiveOutputA
    ERROR_VARIABLE archiveErrorA)
execute_process(
    COMMAND "${binB}" archive "${project}" --log "${logB}"
    RESULT_VARIABLE archiveResultB
    OUTPUT_VARIABLE archiveOutputB
    ERROR_VARIABLE archiveErrorB)

if(NOT archiveResultA EQUAL 0)
    message(FATAL_ERROR "archive: binary A exited ${archiveResultA}: ${archiveErrorA}")
endif()
if(NOT archiveResultB EQUAL 0)
    message(FATAL_ERROR "archive: binary B exited ${archiveResultB}: ${archiveErrorB}")
endif()

string(REPLACE "${logA}" "<LOG>" normalizedA "${archiveOutputA}")
string(REPLACE "${logB}" "<LOG>" normalizedB "${archiveOutputB}")
if(NOT normalizedA STREQUAL normalizedB)
    message(FATAL_ERROR
        "archive: output differs between builds:\n--- A ---\n${archiveOutputA}\n--- B ---\n${archiveOutputB}")
endif()

file(READ "${logA}" logContentsA)
file(READ "${logB}" logContentsB)
if(NOT logContentsA STREQUAL logContentsB)
    message(FATAL_ERROR "archive: JSONL logs differ between builds")
endif()
message(STATUS "  archive: identical (stdout + JSONL log)")

# Replay the log written by build A through both builds and compare the state.
string(REGEX MATCH "\"match_id\": \"[^\"]+\"" matchIdMatch "${archiveOutputA}")
string(REGEX REPLACE "\"match_id\": \"([^\"]+)\"" "\\1" matchId "${matchIdMatch}")
if(matchId STREQUAL "")
    message(FATAL_ERROR "could not extract match_id from archive output:\n${archiveOutputA}")
endif()
run_both(replay replay "${logA}" --project "${project}" --match "${matchId}" --to-tick 4)
run_both(replay-verify replay-verify "${logA}" --project "${project}" --match "${matchId}")
run_both(replay-diff replay-diff "${logA}" "${logA}" --project "${project}"
    --match-a "${matchId}" --match-b "${matchId}")

file(REMOVE "${logA}" "${logB}")

message(STATUS "CROSS-BUILD DETERMINISM PASS: ${binA} and ${binB} produced identical output")
