# MCP transport hardening gate (Phase 3, EV-46).
#
# Runs the built `voyabon-mcp` over a fixed stdin script with a small
# --max-message-bytes cap and asserts:
#   - an oversized line is rejected with JSON-RPC parse error (-32700)
#   - malformed JSON is rejected with -32700
#   - the server keeps serving after both failures (initialize + ping succeed)
#   - stdout carries only single-line JSON-RPC messages
#
# Required environment variables:
#   MCP_BIN     - absolute path to the built voyabon-mcp binary
#   MCP_PROJECT - absolute path to a valid project tree (unused here, but keeps
#                 the gate's environment consistent with the other MCP gates)

set(binary "$ENV{MCP_BIN}")
set(project "$ENV{MCP_PROJECT}")

if(NOT binary OR NOT project)
    message(FATAL_ERROR "usage: set MCP_BIN and MCP_PROJECT environment variables")
endif()
if(NOT EXISTS "${binary}")
    message(FATAL_ERROR "voyabon-mcp binary not found at ${binary}")
endif()
if(NOT EXISTS "${project}")
    message(FATAL_ERROR "project path not found at ${project}")
endif()

set(gateDir "${CMAKE_CURRENT_BINARY_DIR}/mcp-transport-gate")
file(REMOVE_RECURSE "${gateDir}")
file(MAKE_DIRECTORY "${gateDir}")

# 600 bytes > the 512-byte cap; the following messages are small and valid.
string(REPEAT "x" 600 oversizedLine)
set(stdinFile "${gateDir}/stdin.txt")
file(WRITE "${stdinFile}"
    "${oversizedLine}\n"
    "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\",\"params\":{}}\n"
    "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"ping\"}\n"
    "not-json\n")

execute_process(
    COMMAND "${binary}" --no-audit --max-message-bytes 512
    INPUT_FILE "${stdinFile}"
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
    RESULT_VARIABLE result
    WORKING_DIRECTORY "${gateDir}")

if(NOT result EQUAL 0)
    message(FATAL_ERROR "voyabon-mcp exited ${result}: ${error}\noutput:\n${output}")
endif()

string(REPLACE "\n" ";" lines "${output}")
list(REMOVE_ITEM lines "")
list(LENGTH lines lineCount)
if(NOT lineCount EQUAL 4)
    message(FATAL_ERROR "expected 4 responses (oversized, initialize, ping, malformed), got ${lineCount}:\n${output}")
endif()

list(GET lines 0 line0)
list(GET lines 1 line1)
list(GET lines 2 line2)
list(GET lines 3 line3)

if(NOT line0 MATCHES "-32700" OR NOT line0 MATCHES "exceeds")
    message(FATAL_ERROR "oversized line was not rejected with a size parse error:\n${line0}")
endif()
if(NOT line1 MATCHES "protocolVersion")
    message(FATAL_ERROR "initialize did not succeed after the oversized line:\n${line1}")
endif()
if(NOT line2 MATCHES "\"result\"")
    message(FATAL_ERROR "ping did not succeed after the oversized line:\n${line2}")
endif()
if(NOT line3 MATCHES "-32700")
    message(FATAL_ERROR "malformed JSON was not rejected with -32700:\n${line3}")
endif()

foreach(line ${lines})
    if(NOT line MATCHES "\"jsonrpc\":\"2.0\"")
        message(FATAL_ERROR "stdout line is not a JSON-RPC message: ${line}")
    endif()
endforeach()

message(STATUS "MCP transport gate PASS: oversized + malformed lines rejected, server recovered")
