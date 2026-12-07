# MCP determinism gate (Milestone 5).
# Runs the built `voyabon-mcp` binary twice over a fixed stdin script
# (initialize -> notifications/initialized -> tools/list -> tools/call
# run_simulation) and asserts:
#   - both invocations exit 0
#   - both stdout streams are byte-identical (stable JSON key order, no clocks)
#   - both stdout streams carry ONLY single-line JSON-RPC messages
#   - both audit logs are byte-identical (same seq/tool/decision/result_ok)
#
# Required environment variables:
#   MCP_BIN     - absolute path to the built voyabon-mcp binary
#   MCP_PROJECT - absolute path to the project tree (used read-only)

set(binary "$ENV{MCP_BIN}")
set(project "$ENV{MCP_PROJECT}")

if(NOT binary OR NOT project)
    message(FATAL_ERROR "usage: set MCP_BIN and MCP_PROJECT environment variables before running")
endif()

if(NOT EXISTS "${binary}")
    message(FATAL_ERROR "voyabon-mcp binary not found at ${binary} - did you build?")
endif()

if(NOT EXISTS "${project}")
    message(FATAL_ERROR "project path not found at ${project}")
endif()

# Fresh, isolated gate directory per run.
set(gateDir "${CMAKE_CURRENT_BINARY_DIR}/mcp-gate")
file(REMOVE_RECURSE "${gateDir}")
file(MAKE_DIRECTORY "${gateDir}")

# Fixed stdin script: initialize -> initialized -> tools/list -> tools/call.
# stdout lines must be deterministic across runs for the same session inputs.
set(stdinFile "${gateDir}/stdin.txt")
file(WRITE "${stdinFile}"
"{\"jsonrpc\":\"2.0\",\"id\":100,\"method\":\"server/discover\",\"params\":{\"_meta\":{\"io.modelcontextprotocol/protocolVersion\":\"2026-07-28\",\"io.modelcontextprotocol/clientCapabilities\":{}}}}\n"
"{\"jsonrpc\":\"2.0\",\"id\":101,\"method\":\"tools/list\",\"params\":{\"_meta\":{\"io.modelcontextprotocol/protocolVersion\":\"2026-07-28\",\"io.modelcontextprotocol/clientCapabilities\":{}}}}\n"
"{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\",\"params\":{\"protocolVersion\":\"2025-06-18\",\"capabilities\":{},\"clientInfo\":{\"name\":\"gate\",\"version\":\"0.1.0\"}}}\n"
"{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}\n"
"{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/list\"}\n"
"{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/call\",\"params\":{\"name\":\"run_simulation\",\"arguments\":{\"projectPath\":\"${project}\",\"matches\":8,\"jobs\":1}}}\n"
"{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"tools/call\",\"params\":{\"name\":\"get_project_schema\",\"arguments\":{\"kind\":\"all\"}}}\n")

set(auditA "${gateDir}/audit-a.jsonl")
set(auditB "${gateDir}/audit-b.jsonl")

# Run the server once for each audit log; assert exit 0 and byte-identical stdout.
function(run_mcp logPath outVar errVar)
    execute_process(
        COMMAND "${binary}" --audit-log "${logPath}"
        INPUT_FILE "${stdinFile}"
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err
        RESULT_VARIABLE result
        WORKING_DIRECTORY "${gateDir}")
    set(${outVar} "${out}" PARENT_SCOPE)
    message(STATUS "exit code ${result} for ${logPath}")
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "voyabon-mcp exited ${result} (audit log ${logPath}):\n${err}\noutput:\n${out}")
    endif()
endfunction()

run_mcp("${auditA}" stdoutA errA)
run_mcp("${auditB}" stdoutB errB)

# --- assert byte-identical stdout -----------------------------------------
if(NOT stdoutA STREQUAL stdoutB)
    message(FATAL_ERROR "voyabon-mcp stdout differs across runs:\n--- first ---\n${stdoutA}\n--- second ---\n${stdoutB}")
endif()

# --- assert every stdout line is single-line JSON-RPC ----------------------
string(REPLACE "\n" ";" stdoutLines "${stdoutA}")
foreach(line ${stdoutLines})
    if(NOT line MATCHES "\"jsonrpc\":\"2.0\"")
        message(FATAL_ERROR "stdout line is not a JSON-RPC message: ${line}")
    endif()
endforeach()

# --- assert audit logs are byte-identical ----------------------------------
file(READ "${auditA}" auditAText)
file(READ "${auditB}" auditBText)
if(NOT auditAText STREQUAL auditBText)
    message(FATAL_ERROR "voyabon-mcp audit logs differ across runs:\n--- first ---\n${auditAText}\n--- second ---\n${auditBText}")
endif()

# The session must have produced at least one audited tool call.
if(NOT auditAText MATCHES "\"tool\":\"run_simulation\"")
    message(FATAL_ERROR "audit log does not record the run_simulation tool call:\n${auditAText}")
endif()

message(STATUS "voyabon-mcp gate: stdout byte-identical, audit log byte-identical, exit 0")
