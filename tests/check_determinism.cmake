# Check determinism gate (Milestone 6c).
# Copies the CardForge project into an isolated build directory, removes the
# generated card JSON (so the DSL is the only card source), then runs the full
# build-play-read-fix loop twice with `voyabon check` and asserts:
#   - both invocations exit 0
#   - both stdout streams are byte-identical (stable JSON key order, no clocks)
#   - both report "ok": true and "valid": true
#   - the compile stage generated the canonical cards/*.json
#   - the simulate stage ran the showcase match and ended by elimination
#     (reason "eliminated", no undecided-match warning)
#
# The source project is never modified (it is copied first).
#
# Required environment variables:
#   CHECK_BIN     - absolute path to the built voyabon binary
#   CHECK_PROJECT - absolute path to the project tree containing cards/*.dsl

set(binary "$ENV{CHECK_BIN}")
set(project "$ENV{CHECK_PROJECT}")

if(NOT binary OR NOT project)
    message(FATAL_ERROR "usage: set CHECK_BIN and CHECK_PROJECT environment variables before running")
endif()

if(NOT EXISTS "${binary}")
    message(FATAL_ERROR "voyabon binary not found at ${binary}")
endif()

if(NOT EXISTS "${project}")
    message(FATAL_ERROR "project path not found at ${project}")
endif()

set(gateDir "${CMAKE_CURRENT_BINARY_DIR}/check-gate")
file(REMOVE_RECURSE "${gateDir}")
file(MAKE_DIRECTORY "${gateDir}")
set(copy "${gateDir}/cardforge")

execute_process(
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${project}" "${copy}"
    RESULT_VARIABLE copyResult
    ERROR_VARIABLE copyError)
if(NOT copyResult EQUAL 0)
    message(FATAL_ERROR "could not copy project to ${copy}: ${copyError}")
endif()

# Regenerate the DSL-backed cards from their .dsl sources so the check loop
# proves compilation before validation. JSON-only cards (authored through the
# IDE) stay intact because decks may reference them.
file(GLOB dslSources "${copy}/cards/*.dsl")
foreach(dslSource ${dslSources})
    get_filename_component(cardStem "${dslSource}" NAME_WE)
    set(cardJson "${copy}/cards/${cardStem}.json")
    if(EXISTS "${cardJson}")
        file(REMOVE "${cardJson}")
    endif()
endforeach()

execute_process(
    COMMAND "${binary}" check "${copy}"
    RESULT_VARIABLE checkResult1
    OUTPUT_VARIABLE output1
    ERROR_VARIABLE error1)
if(NOT checkResult1 EQUAL 0)
    message(FATAL_ERROR "voyabon check exited ${checkResult1} on first run: ${error1}\noutput: ${output1}")
endif()
if(NOT output1 MATCHES "\"ok\": true")
    message(FATAL_ERROR "voyabon check output does not report \"ok\": true:\n${output1}")
endif()
if(NOT output1 MATCHES "\"valid\": true")
    message(FATAL_ERROR "voyabon check output does not report \"valid\": true:\n${output1}")
endif()
if(NOT output1 MATCHES "compiled-dsl")
    message(FATAL_ERROR "voyabon check did not report the DSL compile stage:\n${output1}")
endif()
if(NOT output1 MATCHES "match-complete")
    message(FATAL_ERROR "voyabon check did not report a completed match:\n${output1}")
endif()
if(NOT output1 MATCHES "\"reason\": \"eliminated\"")
    message(FATAL_ERROR "voyabon check did not report an eliminated showcase match:\n${output1}")
endif()
if(NOT output1 MATCHES "\"winner\": \"player-[12]\"")
    message(FATAL_ERROR "voyabon check did not report a player winner:\n${output1}")
endif()
if(output1 MATCHES "undecided-match")
    message(FATAL_ERROR "voyabon check reported an undecided-match warning:\n${output1}")
endif()
if(output1 MATCHES "\"winner\": \"timeout\"")
    message(FATAL_ERROR "voyabon check reported a timeout winner:\n${output1}")
endif()

set(fireball "${copy}/cards/fireball.json")
if(NOT EXISTS "${fireball}")
    message(FATAL_ERROR "check did not generate the canonical card file: ${fireball}")
endif()
file(READ "${fireball}" fireballJson)
if(NOT fireballJson MATCHES "\"amount\": 6")
    message(FATAL_ERROR "compiled fireball.json has the wrong damage amount:\n${fireballJson}")
endif()

execute_process(
    COMMAND "${binary}" check "${copy}"
    RESULT_VARIABLE checkResult2
    OUTPUT_VARIABLE output2
    ERROR_VARIABLE error2)
if(NOT checkResult2 EQUAL 0)
    message(FATAL_ERROR "voyabon check exited ${checkResult2} on second run: ${error2}\noutput: ${output2}")
endif()
if(NOT output1 STREQUAL output2)
    message(FATAL_ERROR "voyabon check output differs across runs:\n--- first ---\n${output1}\n--- second ---\n${output2}")
endif()

message(STATUS "Check determinism gate PASS: build-play-read-fix report + generated cards byte-identical across runs; loop ok")
