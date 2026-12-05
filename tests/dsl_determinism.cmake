# DSL determinism gate (Milestone 6b).
# Copies the CardForge project into an isolated build directory, then compiles
# it twice with `voyabon compile` and asserts:
#   - both invocations exit 0
#   - both stdout streams are byte-identical (stable JSON key order, no clocks)
#   - both runs report "valid": true
#   - every generated cards/*.json file is byte-identical across runs
#   - the compiled project still validates through the core loader
#
# The source project is never modified (it is copied first).
#
# Required environment variables:
#   DSL_BIN     - absolute path to the built voyabon binary
#   DSL_PROJECT - absolute path to the project tree containing cards/*.dsl

set(binary "$ENV{DSL_BIN}")
set(project "$ENV{DSL_PROJECT}")

if(NOT binary OR NOT project)
    message(FATAL_ERROR "usage: set DSL_BIN and DSL_PROJECT environment variables before running")
endif()

if(NOT EXISTS "${binary}")
    message(FATAL_ERROR "voyabon binary not found at ${binary}")
endif()

if(NOT EXISTS "${project}")
    message(FATAL_ERROR "project path not found at ${project}")
endif()

set(gateDir "${CMAKE_CURRENT_BINARY_DIR}/dsl-gate")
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

# Remove pre-existing card JSON only where a .dsl source exists, so the gate
# proves the DSL actually generates those canonical files. JSON-only cards
# (authored through the IDE) are left intact because decks may reference them.
file(GLOB dslSources "${copy}/cards/*.dsl")
foreach(dslSource ${dslSources})
    get_filename_component(cardStem "${dslSource}" NAME_WE)
    set(cardJson "${copy}/cards/${cardStem}.json")
    if(EXISTS "${cardJson}")
        file(REMOVE "${cardJson}")
    endif()
endforeach()

# Compile the copied project once.
execute_process(
    COMMAND "${binary}" compile "${copy}"
    RESULT_VARIABLE compileResult1
    OUTPUT_VARIABLE output1
    ERROR_VARIABLE error1)
if(NOT compileResult1 EQUAL 0)
    message(FATAL_ERROR "voyabon compile exited ${compileResult1} on first run: ${error1}\noutput: ${output1}")
endif()
if(NOT output1 MATCHES "\"valid\": true")
    message(FATAL_ERROR "voyabon compile output does not report \"valid\": true:\n${output1}")
endif()

# Snapshot every generated card JSON (sorted for a stable comparison).
file(GLOB cardFiles "${copy}/cards/*.json")
list(SORT cardFiles)
if(cardFiles STREQUAL "")
    message(FATAL_ERROR "compile produced no cards/*.json files in ${copy}")
endif()

set(index 0)
foreach(cardFile ${cardFiles})
    math(EXPR index "${index}+1")
    file(READ "${cardFile}" content)
    set(snapshot_${index} "${content}")
endforeach()

# Compile a second time and compare stdout + every generated file.
execute_process(
    COMMAND "${binary}" compile "${copy}"
    RESULT_VARIABLE compileResult2
    OUTPUT_VARIABLE output2
    ERROR_VARIABLE error2)
if(NOT compileResult2 EQUAL 0)
    message(FATAL_ERROR "voyabon compile exited ${compileResult2} on second run: ${error2}\noutput: ${output2}")
endif()
if(NOT output1 STREQUAL output2)
    message(FATAL_ERROR "voyabon compile output differs across runs:\n--- first ---\n${output1}\n--- second ---\n${output2}")
endif()

set(index 0)
foreach(cardFile ${cardFiles})
    math(EXPR index "${index}+1")
    file(READ "${cardFile}" content)
    if(NOT snapshot_${index} STREQUAL "${content}")
        message(FATAL_ERROR "compiled card file differs across runs: ${cardFile}\n--- first ---\n${snapshot_${index}}\n--- second ---\n${content}")
    endif()
endforeach()

# The showcase DSL source must produce the showcase Fireball card.
set(fireball "${copy}/cards/fireball.json")
if(NOT EXISTS "${fireball}")
    message(FATAL_ERROR "expected compiled card file not found: ${fireball}")
endif()
file(READ "${fireball}" fireballJson)
if(NOT fireballJson MATCHES "\"id\": \"fireball\"")
    message(FATAL_ERROR "compiled fireball.json has the wrong id:\n${fireballJson}")
endif()
if(NOT fireballJson MATCHES "\"amount\": 6")
    message(FATAL_ERROR "compiled fireball.json has the wrong damage amount:\n${fireballJson}")
endif()

# The compiled JSON must still load through the canonical core validator.
execute_process(
    COMMAND "${binary}" validate "${copy}"
    RESULT_VARIABLE validateResult
    OUTPUT_VARIABLE validateOutput
    ERROR_VARIABLE validateError)
if(NOT validateResult EQUAL 0)
    message(FATAL_ERROR "voyabon validate exited ${validateResult} after compile: ${validateError}\noutput: ${validateOutput}")
endif()
if(NOT validateOutput MATCHES "\"valid\": true")
    message(FATAL_ERROR "compiled project does not validate:\n${validateOutput}")
endif()

message(STATUS "DSL determinism gate PASS: compile output + generated cards byte-identical across runs; project validates")
