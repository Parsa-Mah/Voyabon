# CLI determinism gate (Milestone 3/4).
# Runs the built `voyabon` binary twice for every subcommand against the
# CardForge project and asserts:
#   - both invocations exit 0
#   - both outputs are byte-identical (stable JSON key order, no clocks/timestamps)
#   - both outputs report `"valid": true` (a silently-broken CLI would fail this)
# For `archive` the two runs write to the same project but to different log
# paths, so the log path is normalized out of the output before comparison.
#
# Required environment variables:
#   CLI_BIN     - absolute path to the built voyabon binary
#   CLI_PROJECT - absolute path to the project tree to validate/run

set(binary "$ENV{CLI_BIN}")
set(project "$ENV{CLI_PROJECT}")

if(NOT binary OR NOT project)
    message(FATAL_ERROR "usage: set CLI_BIN and CLI_PROJECT environment variables before running")
endif()

if(NOT EXISTS "${binary}")
    message(FATAL_ERROR "voyabon binary not found at ${binary} - did you build with --config Release?")
endif()

if(NOT EXISTS "${project}")
    message(FATAL_ERROR "project path not found at ${project}")
endif()

# Fresh, isolated logs per gate run so the archive duplicate-guard (same
# match_id from the same seed) never refuses an earlier good run.
file(REMOVE_RECURSE "${CMAKE_CURRENT_BINARY_DIR}/gate")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/gate")
set(log1 "${CMAKE_CURRENT_BINARY_DIR}/gate/determinism-a.jsonl")
set(log2 "${CMAKE_CURRENT_BINARY_DIR}/gate/determinism-b.jsonl")

# Runs `binary <cmd> <project>` twice and asserts byte-identical stdout.
function(run_twice cmd)
    execute_process(
        COMMAND "${binary}" ${cmd} "${project}"
        RESULT_VARIABLE result1
        OUTPUT_VARIABLE output1
        ERROR_VARIABLE error1)
    execute_process(
        COMMAND "${binary}" ${cmd} "${project}"
        RESULT_VARIABLE result2
        OUTPUT_VARIABLE output2
        ERROR_VARIABLE error2)

    if(NOT result1 EQUAL 0)
        message(FATAL_ERROR "voyabon ${cmd} exited ${result1} on first run: ${error1}\noutput: ${output1}")
    endif()
    if(NOT result2 EQUAL 0)
        message(FATAL_ERROR "voyabon ${cmd} exited ${result2} on second run: ${error2}\noutput: ${output2}")
    endif()
    if(NOT output1 STREQUAL output2)
        message(FATAL_ERROR "voyabon ${cmd} output differs across runs:\n--- first ---\n${output1}\n--- second ---\n${output2}")
    endif()
    if(NOT output1 MATCHES "\"valid\": true")
        message(FATAL_ERROR "voyabon ${cmd} output does not report \"valid\": true:\n${output1}")
    endif()
endfunction()

# Runs `binary archive <project> --log <log>` with two fresh logs.
function(run_twice_archive)
    execute_process(
        COMMAND "${binary}" archive "${project}" --log "${log1}"
        RESULT_VARIABLE result1
        OUTPUT_VARIABLE output1
        ERROR_VARIABLE error1)
    execute_process(
        COMMAND "${binary}" archive "${project}" --log "${log2}"
        RESULT_VARIABLE result2
        OUTPUT_VARIABLE output2
        ERROR_VARIABLE error2)

    if(NOT result1 EQUAL 0)
        message(FATAL_ERROR "voyabon archive exited ${result1} on first run: ${error1}\noutput: ${output1}")
    endif()
    if(NOT result2 EQUAL 0)
        message(FATAL_ERROR "voyabon archive exited ${result2} on second run: ${error2}\noutput: ${output2}")
    endif()
    string(REPLACE "${log1}" "<LOG>" normalized1 "${output1}")
    string(REPLACE "${log2}" "<LOG>" normalized2 "${output2}")
    if(NOT normalized1 STREQUAL normalized2)
        message(FATAL_ERROR "voyabon archive output differs across runs:\n--- first ---\n${output1}\n--- second ---\n${output2}")
    endif()
    if(NOT normalized1 MATCHES "\"valid\": true")
        message(FATAL_ERROR "voyabon archive output does not report \"valid\": true:\n${output1}")
    endif()
endfunction()

run_twice(validate)
run_twice(run)
run_twice_archive()

# Schema export: a static document (no "valid" field), so compare bytes only.
execute_process(
    COMMAND "${binary}" schema
    RESULT_VARIABLE schemaResult1
    OUTPUT_VARIABLE schemaOutput1
    ERROR_VARIABLE schemaError1)
execute_process(
    COMMAND "${binary}" schema
    RESULT_VARIABLE schemaResult2
    OUTPUT_VARIABLE schemaOutput2
    ERROR_VARIABLE schemaError2)
if(NOT schemaResult1 EQUAL 0)
    message(FATAL_ERROR "voyabon schema exited ${schemaResult1} on first run: ${schemaError1}")
endif()
if(NOT schemaResult2 EQUAL 0)
    message(FATAL_ERROR "voyabon schema exited ${schemaResult2} on second run: ${schemaError2}")
endif()
if(NOT schemaOutput1 STREQUAL schemaOutput2)
    message(FATAL_ERROR "voyabon schema output differs across runs")
endif()
string(FIND "${schemaOutput1}" "\"$defs\"" schemaDefsPos)
if(schemaDefsPos EQUAL -1)
    message(FATAL_ERROR "voyabon schema output has no $defs bundle:\n${schemaOutput1}")
endif()

# Simulate: stdout is deterministic (timing lives on stderr).
execute_process(
    COMMAND "${binary}" simulate "${project}" --matches 8 --jobs 2
    RESULT_VARIABLE simResult1
    OUTPUT_VARIABLE output1
    ERROR_VARIABLE error1)
execute_process(
    COMMAND "${binary}" simulate "${project}" --matches 8 --jobs 2
    RESULT_VARIABLE simResult2
    OUTPUT_VARIABLE output2
    ERROR_VARIABLE error2)
if(NOT simResult1 EQUAL 0)
    message(FATAL_ERROR "voyabon simulate exited ${simResult1} on first run: ${error1}\noutput: ${output1}")
endif()
if(NOT simResult2 EQUAL 0)
    message(FATAL_ERROR "voyabon simulate exited ${simResult2} on second run: ${error2}\noutput: ${output2}")
endif()
if(NOT output1 STREQUAL output2)
    message(FATAL_ERROR "voyabon simulate output differs across runs:\n--- first ---\n${output1}\n--- second ---\n${output2}")
endif()
if(NOT output1 MATCHES "\"valid\": true")
    message(FATAL_ERROR "voyabon simulate output does not report valid: true\n${output1}")
endif()

# Replay: archive a dedicated log, extract the match id, seek twice - the
# seek output must be byte-identical across runs.
set(replayLog "${CMAKE_CURRENT_BINARY_DIR}/gate/replay-seek.jsonl")
execute_process(
    COMMAND "${binary}" archive "${project}" --log "${replayLog}"
    RESULT_VARIABLE archiveResult
    OUTPUT_VARIABLE archiveOutput
    ERROR_VARIABLE archiveError)
if(NOT archiveResult EQUAL 0)
    message(FATAL_ERROR "voyabon archive (replay setup) exited ${archiveResult}: ${archiveError}\noutput: ${archiveOutput}")
endif()
string(REGEX MATCH "\"match_id\": \"[^\"]+\"" matchIdMatch "${archiveOutput}")
string(REGEX REPLACE "\"match_id\": \"([^\"]+)\"" "\\1" matchId "${matchIdMatch}")
if(NOT matchId STREQUAL "")
    # Seek at tick 4 (mid-match, no checkpoint at 8 yet) - the byte-identity
    # check compares the full state JSON across runs.
    execute_process(
        COMMAND "${binary}" replay "${replayLog}" --project "${project}" --match "${matchId}" --to-tick 4
        RESULT_VARIABLE replayResult1
        OUTPUT_VARIABLE replayOutput1
        ERROR_VARIABLE replayError1)
    execute_process(
        COMMAND "${binary}" replay "${replayLog}" --project "${project}" --match "${matchId}" --to-tick 4
        RESULT_VARIABLE replayResult2
        OUTPUT_VARIABLE replayOutput2
        ERROR_VARIABLE replayError2)
    if(NOT replayResult1 EQUAL 0)
        message(FATAL_ERROR "voyabon replay exited ${replayResult1} on first run: ${replayError1}\noutput: ${replayOutput1}")
    endif()
    if(NOT replayResult2 EQUAL 0)
        message(FATAL_ERROR "voyabon replay exited ${replayResult2} on second run: ${replayError2}\noutput: ${replayOutput2}")
    endif()
    if(NOT replayOutput1 STREQUAL replayOutput2)
        message(FATAL_ERROR "voyabon replay output differs across runs:\n--- first ---\n${replayOutput1}\n--- second ---\n${replayOutput2}")
    endif()
    if(NOT replayOutput1 MATCHES "\"valid\": true")
        message(FATAL_ERROR "voyabon replay output does not report valid: true\n${replayOutput1}")
    endif()
    file(REMOVE "${replayLog}")
else()
    message(FATAL_ERROR "could not extract match_id from archive output:\n${archiveOutput}")
endif()

file(REMOVE "${log1}" "${log2}")

message(STATUS "CLI determinism gate PASS: validate + schema + run + archive + simulate + replay byte-identical across runs")
