# CLI determinism gate (Milestone 3).
# Runs the built `voyabon` binary twice for `validate` and `run` against the
# CardForge project and asserts:
#   - both invocations exit 0
#   - both outputs are byte-identical (stable JSON key order, no clocks/timestamps)
#   - both outputs report `"valid": true` (a silently-broken CLI would fail this)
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

function(run_twice cmd)
    # Both invocations must exit 0 and produce byte-identical output.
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
        message(FATAL_ERROR "voyabon ${cmd} exited ${result1} on first run: ${error1}")
    endif()
    if(NOT result2 EQUAL 0)
        message(FATAL_ERROR "voyabon ${cmd} exited ${result2} on second run: ${error2}")
    endif()
    if(NOT output1 STREQUAL output2)
        message(FATAL_ERROR "voyabon ${cmd} output differs across runs:\n--- first ---\n${output1}\n--- second ---\n${output2}")
    endif()
    if(NOT output1 MATCHES "\"valid\": true")
        message(FATAL_ERROR "voyabon ${cmd} output does not report \"valid\": true:\n${output1}")
    endif()
endfunction()

run_twice(validate)
run_twice(run)

message(STATUS "CLI determinism gate PASS: validate + run byte-identical across runs (both valid)")
