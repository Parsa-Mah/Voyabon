# End-to-end project scaffolding gate (Phase 10 P10.2).
#
# Runs `voyabon init` into an isolated work directory, then validates, checks,
# and simulates the scaffolded project. Also asserts a second init into the
# same directory fails with a structured error instead of overwriting.
#
# Required environment variables:
#   INIT_CLI  absolute path to the built voyabon CLI
#   INIT_WORK writable scratch directory

set(cli "$ENV{INIT_CLI}")
set(work "$ENV{INIT_WORK}")

if(cli STREQUAL "" OR work STREQUAL "")
    message(FATAL_ERROR "INIT_CLI and INIT_WORK are required")
endif()
if(NOT EXISTS "${cli}")
    message(FATAL_ERROR "required binary not found: ${cli}")
endif()

file(REMOVE_RECURSE "${work}")
file(MAKE_DIRECTORY "${work}")
set(projectDir "${work}/demo")

execute_process(
    COMMAND "${cli}" init "${projectDir}" --name "InitGate"
    WORKING_DIRECTORY "${work}"
    RESULT_VARIABLE initResult
    OUTPUT_VARIABLE initOutput
    ERROR_VARIABLE initError)
if(NOT initResult EQUAL 0)
    message(FATAL_ERROR "voyabon init failed (${initResult}):\n${initError}\n${initOutput}")
endif()
string(JSON initValid GET "${initOutput}" valid)
string(JSON initWithName GET "${initOutput}" name)
if(NOT initValid OR NOT initWithName STREQUAL "InitGate")
    message(FATAL_ERROR "unexpected voyabon init output: ${initOutput}")
endif()
foreach(relative IN ITEMS project.json match_config.json duel.json cards/strike.json
                         decks/starter.json)
    if(NOT EXISTS "${projectDir}/${relative}")
        message(FATAL_ERROR "voyabon init did not create ${relative}")
    endif()
endforeach()

execute_process(
    COMMAND "${cli}" validate "${projectDir}"
    WORKING_DIRECTORY "${work}"
    RESULT_VARIABLE validateResult
    OUTPUT_VARIABLE validateOutput
    ERROR_VARIABLE validateError)
if(NOT validateResult EQUAL 0)
    message(FATAL_ERROR "validate failed (${validateResult}):\n${validateError}\n${validateOutput}")
endif()
string(JSON validateValid GET "${validateOutput}" valid)
if(NOT validateValid)
    message(FATAL_ERROR "scaffolded project did not validate: ${validateOutput}")
endif()

execute_process(
    COMMAND "${cli}" check "${projectDir}"
    WORKING_DIRECTORY "${work}"
    RESULT_VARIABLE checkResult
    OUTPUT_VARIABLE checkOutput
    ERROR_VARIABLE checkError)
if(NOT checkResult EQUAL 0)
    message(FATAL_ERROR "check failed (${checkResult}):\n${checkError}\n${checkOutput}")
endif()
string(JSON checkOk GET "${checkOutput}" ok)
if(NOT checkOk)
    message(FATAL_ERROR "scaffolded project did not pass check: ${checkOutput}")
endif()

execute_process(
    COMMAND "${cli}" simulate "${projectDir}" --matches 2 --jobs 1
    WORKING_DIRECTORY "${work}"
    RESULT_VARIABLE simulateResult
    OUTPUT_VARIABLE simulateOutput
    ERROR_VARIABLE simulateError)
if(NOT simulateResult EQUAL 0)
    message(FATAL_ERROR "simulate failed (${simulateResult}):\n${simulateError}\n${simulateOutput}")
endif()
string(JSON simulateValid GET "${simulateOutput}" valid)
string(JSON simulateMatches GET "${simulateOutput}" matches)
string(JSON simulateOk GET "${simulateOutput}" ok)
if(NOT simulateValid OR NOT simulateMatches EQUAL 2 OR NOT simulateOk)
    message(FATAL_ERROR "unexpected simulate output: ${simulateOutput}")
endif()

execute_process(
    COMMAND "${cli}" init "${projectDir}"
    WORKING_DIRECTORY "${work}"
    RESULT_VARIABLE againResult
    OUTPUT_VARIABLE againOutput
    ERROR_VARIABLE againError)
if(againResult EQUAL 0)
    message(FATAL_ERROR "second voyabon init overwrote an existing project: ${againOutput}")
endif()
string(FIND "${againOutput}" "\"code\": \"already-exists\"" existsPos)
if(existsPos EQUAL -1)
    message(FATAL_ERROR "second init did not report a structured already-exists error:\n${againOutput}")
endif()

message(STATUS "INIT GATE PASS: ${projectDir}")
