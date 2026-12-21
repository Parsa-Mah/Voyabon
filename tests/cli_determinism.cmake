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
run_twice(index)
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

# Local three-way JSON merge: deterministic output and a clean merge.
set(mergeBase "${CMAKE_CURRENT_BINARY_DIR}/gate/merge-base.json")
set(mergeLocal "${CMAKE_CURRENT_BINARY_DIR}/gate/merge-local.json")
set(mergeRemote "${CMAKE_CURRENT_BINARY_DIR}/gate/merge-remote.json")
file(WRITE "${mergeBase}" "{\"a\":1,\"b\":2}\n")
file(WRITE "${mergeLocal}" "{\"a\":10,\"b\":2}\n")
file(WRITE "${mergeRemote}" "{\"a\":1,\"b\":20}\n")
execute_process(
    COMMAND "${binary}" merge "${project}" --base "${mergeBase}" --local "${mergeLocal}"
            --remote "${mergeRemote}"
    RESULT_VARIABLE mergeResult1
    OUTPUT_VARIABLE mergeOutput1
    ERROR_VARIABLE mergeError1)
execute_process(
    COMMAND "${binary}" merge "${project}" --base "${mergeBase}" --local "${mergeLocal}"
            --remote "${mergeRemote}"
    RESULT_VARIABLE mergeResult2
    OUTPUT_VARIABLE mergeOutput2
    ERROR_VARIABLE mergeError2)
if(NOT mergeResult1 EQUAL 0)
    message(FATAL_ERROR "voyabon merge exited ${mergeResult1} on first run: ${mergeError1}\noutput: ${mergeOutput1}")
endif()
if(NOT mergeResult2 EQUAL 0)
    message(FATAL_ERROR "voyabon merge exited ${mergeResult2} on second run: ${mergeError2}\noutput: ${mergeOutput2}")
endif()
if(NOT mergeOutput1 STREQUAL mergeOutput2)
    message(FATAL_ERROR "voyabon merge output differs across runs:\n--- first ---\n${mergeOutput1}\n--- second ---\n${mergeOutput2}")
endif()
if(NOT mergeOutput1 MATCHES "\"clean\": true")
    message(FATAL_ERROR "voyabon merge output is not clean:\n${mergeOutput1}")
endif()
file(REMOVE "${mergeBase}" "${mergeLocal}" "${mergeRemote}")

# Audit-backed document history: local mode over an isolated fixture is
# deterministic and reports the etag chain.
set(historyAudit "${CMAKE_CURRENT_BINARY_DIR}/gate/history-audit.jsonl")
file(WRITE "${historyAudit}"
    "{\"seq\":1,\"method\":\"card.create\",\"decision\":\"allowed\",\"outcome\":\"ok\",\"token_name\":\"artist\",\"token_role\":\"artist\",\"change\":\"create\",\"document\":\"cards/spark.json\",\"etag\":\"0xa\"}\n"
    "{\"seq\":2,\"method\":\"card.update\",\"decision\":\"allowed\",\"outcome\":\"ok\",\"token_name\":\"designer\",\"token_role\":\"designer\",\"change\":\"update\",\"document\":\"cards/spark.json\",\"etag\":\"0xb\"}\n")
execute_process(
    COMMAND "${binary}" history "${project}" --audit-log "${historyAudit}"
            --path cards/spark.json
    RESULT_VARIABLE historyResult1
    OUTPUT_VARIABLE historyOutput1
    ERROR_VARIABLE historyError1)
execute_process(
    COMMAND "${binary}" history "${project}" --audit-log "${historyAudit}"
            --path cards/spark.json
    RESULT_VARIABLE historyResult2
    OUTPUT_VARIABLE historyOutput2
    ERROR_VARIABLE historyError2)
if(NOT historyResult1 EQUAL 0)
    message(FATAL_ERROR "voyabon history exited ${historyResult1} on first run: ${historyError1}\noutput: ${historyOutput1}")
endif()
if(NOT historyResult2 EQUAL 0)
    message(FATAL_ERROR "voyabon history exited ${historyResult2} on second run: ${historyError2}\noutput: ${historyOutput2}")
endif()
if(NOT historyOutput1 STREQUAL historyOutput2)
    message(FATAL_ERROR "voyabon history output differs across runs:\n--- first ---\n${historyOutput1}\n--- second ---\n${historyOutput2}")
endif()
if(NOT historyOutput1 MATCHES "\"count\": 2")
    message(FATAL_ERROR "voyabon history output does not report 2 entries:\n${historyOutput1}")
endif()
if(NOT historyOutput1 MATCHES "\"previous_etag\": \"0xa\"")
    message(FATAL_ERROR "voyabon history output has no etag chain:\n${historyOutput1}")
endif()
file(REMOVE "${historyAudit}")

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
if(NOT output1 MATCHES "\"eliminated\": 8")
    message(FATAL_ERROR "voyabon simulate did not report 8 eliminated matches\n${output1}")
endif()
if(output1 MATCHES "\"timeout\"")
    message(FATAL_ERROR "voyabon simulate reported a timeout result\n${output1}")
endif()

# Balance report: stdout and the exported report file are deterministic.
execute_process(
    COMMAND "${binary}" balance "${project}" --matches 4 --jobs 2
    RESULT_VARIABLE balanceResult1
    OUTPUT_VARIABLE balanceOutput1
    ERROR_VARIABLE balanceError1)
execute_process(
    COMMAND "${binary}" balance "${project}" --matches 4 --jobs 2
    RESULT_VARIABLE balanceResult2
    OUTPUT_VARIABLE balanceOutput2
    ERROR_VARIABLE balanceError2)
if(NOT balanceResult1 EQUAL 0)
    message(FATAL_ERROR "voyabon balance exited ${balanceResult1} on first run: ${balanceError1}\noutput: ${balanceOutput1}")
endif()
if(NOT balanceResult2 EQUAL 0)
    message(FATAL_ERROR "voyabon balance exited ${balanceResult2} on second run: ${balanceError2}\noutput: ${balanceOutput2}")
endif()
if(NOT balanceOutput1 STREQUAL balanceOutput2)
    message(FATAL_ERROR "voyabon balance output differs across runs:\n--- first ---\n${balanceOutput1}\n--- second ---\n${balanceOutput2}")
endif()
if(NOT balanceOutput1 MATCHES "\"matches\": 4")
    message(FATAL_ERROR "voyabon balance output does not report 4 matches\n${balanceOutput1}")
endif()

set(balanceReport1 "${CMAKE_CURRENT_BINARY_DIR}/gate/balance-1.json")
set(balanceReport2 "${CMAKE_CURRENT_BINARY_DIR}/gate/balance-2.json")
execute_process(
    COMMAND "${binary}" balance "${project}" --matches 4 --jobs 2 --report "${balanceReport1}"
    RESULT_VARIABLE balanceWriteResult1
    OUTPUT_VARIABLE balanceWriteOutput1
    ERROR_VARIABLE balanceWriteError1)
execute_process(
    COMMAND "${binary}" balance "${project}" --matches 4 --jobs 2 --report "${balanceReport2}"
    RESULT_VARIABLE balanceWriteResult2
    OUTPUT_VARIABLE balanceWriteOutput2
    ERROR_VARIABLE balanceWriteError2)
if(NOT balanceWriteResult1 EQUAL 0 OR NOT balanceWriteResult2 EQUAL 0)
    message(FATAL_ERROR "voyabon balance --report failed: ${balanceWriteError1} ${balanceWriteError2}")
endif()
file(SHA256 "${balanceReport1}" balanceHash1)
file(SHA256 "${balanceReport2}" balanceHash2)
if(NOT balanceHash1 STREQUAL balanceHash2)
    message(FATAL_ERROR "voyabon balance report files differ across runs")
endif()
file(REMOVE "${balanceReport1}" "${balanceReport2}")

# One-card sensitivity: stdout is deterministic and reports variants.
execute_process(
    COMMAND "${binary}" sensitivity "${project}" --matches 2 --jobs 2
    RESULT_VARIABLE sensitivityResult1
    OUTPUT_VARIABLE sensitivityOutput1
    ERROR_VARIABLE sensitivityError1)
execute_process(
    COMMAND "${binary}" sensitivity "${project}" --matches 2 --jobs 2
    RESULT_VARIABLE sensitivityResult2
    OUTPUT_VARIABLE sensitivityOutput2
    ERROR_VARIABLE sensitivityError2)
if(NOT sensitivityResult1 EQUAL 0)
    message(FATAL_ERROR "voyabon sensitivity exited ${sensitivityResult1} on first run: ${sensitivityError1}\noutput: ${sensitivityOutput1}")
endif()
if(NOT sensitivityResult2 EQUAL 0)
    message(FATAL_ERROR "voyabon sensitivity exited ${sensitivityResult2} on second run: ${sensitivityError2}\noutput: ${sensitivityOutput2}")
endif()
if(NOT sensitivityOutput1 STREQUAL sensitivityOutput2)
    message(FATAL_ERROR "voyabon sensitivity output differs across runs:\n--- first ---\n${sensitivityOutput1}\n--- second ---\n${sensitivityOutput2}")
endif()
if(NOT sensitivityOutput1 MATCHES "\"variants\": [1-9]")
    message(FATAL_ERROR "voyabon sensitivity output has no variants\n${sensitivityOutput1}")
endif()

# Matchup matrix: stdout and the exported report file are deterministic.
execute_process(
    COMMAND "${binary}" matchup "${project}" --matches 1 --jobs 2
    RESULT_VARIABLE matchupResult1
    OUTPUT_VARIABLE matchupOutput1
    ERROR_VARIABLE matchupError1)
execute_process(
    COMMAND "${binary}" matchup "${project}" --matches 1 --jobs 2
    RESULT_VARIABLE matchupResult2
    OUTPUT_VARIABLE matchupOutput2
    ERROR_VARIABLE matchupError2)
if(NOT matchupResult1 EQUAL 0)
    message(FATAL_ERROR "voyabon matchup exited ${matchupResult1} on first run: ${matchupError1}\noutput: ${matchupOutput1}")
endif()
if(NOT matchupResult2 EQUAL 0)
    message(FATAL_ERROR "voyabon matchup exited ${matchupResult2} on second run: ${matchupError2}\noutput: ${matchupOutput2}")
endif()
if(NOT matchupOutput1 STREQUAL matchupOutput2)
    message(FATAL_ERROR "voyabon matchup output differs across runs:\n--- first ---\n${matchupOutput1}\n--- second ---\n${matchupOutput2}")
endif()
if(NOT matchupOutput1 MATCHES "\"total_matches\": 2")
    message(FATAL_ERROR "voyabon matchup output does not report 2 matches\n${matchupOutput1}")
endif()

set(matchupReport1 "${CMAKE_CURRENT_BINARY_DIR}/gate/matchup-1.json")
set(matchupReport2 "${CMAKE_CURRENT_BINARY_DIR}/gate/matchup-2.json")
execute_process(
    COMMAND "${binary}" matchup "${project}" --matches 1 --jobs 2 --report "${matchupReport1}"
    RESULT_VARIABLE matchupWriteResult1
    OUTPUT_VARIABLE matchupWriteOutput1
    ERROR_VARIABLE matchupWriteError1)
execute_process(
    COMMAND "${binary}" matchup "${project}" --matches 1 --jobs 2 --report "${matchupReport2}"
    RESULT_VARIABLE matchupWriteResult2
    OUTPUT_VARIABLE matchupWriteOutput2
    ERROR_VARIABLE matchupWriteError2)
if(NOT matchupWriteResult1 EQUAL 0 OR NOT matchupWriteResult2 EQUAL 0)
    message(FATAL_ERROR "voyabon matchup --report failed: ${matchupWriteError1} ${matchupWriteError2}")
endif()
file(SHA256 "${matchupReport1}" matchupHash1)
file(SHA256 "${matchupReport2}" matchupHash2)
if(NOT matchupHash1 STREQUAL matchupHash2)
    message(FATAL_ERROR "voyabon matchup report files differ across runs")
endif()
file(REMOVE "${matchupReport1}" "${matchupReport2}")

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

    # Q-14: checksum verification and divergence output are deterministic too.
    execute_process(
        COMMAND "${binary}" replay-verify "${replayLog}" --project "${project}"
        RESULT_VARIABLE verifyResult1
        OUTPUT_VARIABLE verifyOutput1
        ERROR_VARIABLE verifyError1)
    execute_process(
        COMMAND "${binary}" replay-verify "${replayLog}" --project "${project}"
        RESULT_VARIABLE verifyResult2
        OUTPUT_VARIABLE verifyOutput2
        ERROR_VARIABLE verifyError2)
    if(NOT verifyResult1 EQUAL 0 OR NOT verifyResult2 EQUAL 0)
        message(FATAL_ERROR "voyabon replay-verify failed: ${verifyError1} ${verifyError2}")
    endif()
    if(NOT verifyOutput1 STREQUAL verifyOutput2)
        message(FATAL_ERROR "voyabon replay-verify output differs across runs")
    endif()
    if(NOT verifyOutput1 MATCHES "\"checksum_verified\": true")
        message(FATAL_ERROR "voyabon replay-verify did not verify checksums\n${verifyOutput1}")
    endif()

    execute_process(
        COMMAND "${binary}" replay-diff "${replayLog}" "${replayLog}" --project "${project}"
        RESULT_VARIABLE diffResult1
        OUTPUT_VARIABLE diffOutput1
        ERROR_VARIABLE diffError1)
    execute_process(
        COMMAND "${binary}" replay-diff "${replayLog}" "${replayLog}" --project "${project}"
        RESULT_VARIABLE diffResult2
        OUTPUT_VARIABLE diffOutput2
        ERROR_VARIABLE diffError2)
    if(NOT diffResult1 EQUAL 0 OR NOT diffResult2 EQUAL 0)
        message(FATAL_ERROR "voyabon replay-diff failed: ${diffError1} ${diffError2}")
    endif()
    if(NOT diffOutput1 STREQUAL diffOutput2)
        message(FATAL_ERROR "voyabon replay-diff output differs across runs")
    endif()
    if(NOT diffOutput1 MATCHES "\"reason\": \"none\"")
        message(FATAL_ERROR "voyabon replay-diff did not report reason none\n${diffOutput1}")
    endif()
    file(REMOVE "${replayLog}")
else()
    message(FATAL_ERROR "could not extract match_id from archive output:\n${archiveOutput}")
endif()

file(REMOVE "${log1}" "${log2}")

message(STATUS "CLI determinism gate PASS: validate + schema + run + index + archive + simulate + balance + sensitivity + matchup + merge + history + replay byte-identical across runs")
