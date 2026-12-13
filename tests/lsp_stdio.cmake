# voyabon-lsp stdio gate (P5.4) - drives the installed CLI command through a
# real Content-Length framed session: initialize, didOpen with an invalid DSL
# buffer, hover, shutdown, exit. Verifies diagnostics and hover reach the
# client and that the process exits 0 after shutdown.
set(LSP_BIN "$ENV{LSP_BIN}")
set(LSP_PROJECT "$ENV{LSP_PROJECT}")

if(NOT LSP_BIN OR NOT LSP_PROJECT)
    message(FATAL_ERROR "LSP_BIN and LSP_PROJECT environment variables are required")
endif()

set(root_uri "file://${LSP_PROJECT}")
set(document_uri "file://${LSP_PROJECT}/cards/fireball.dsl")

string(CONFIGURE [=[
{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"rootUri":"@root_uri@","capabilities":{}}}
]=] msg_initialize @ONLY)

set(msg_initialized [=[
{"jsonrpc":"2.0","method":"initialized","params":{}}
]=])

string(CONFIGURE [=[
{"jsonrpc":"2.0","method":"textDocument/didOpen","params":{"textDocument":{"uri":"@document_uri@","languageId":"voyabon-dsl","version":1,"text":"card fireball\ncost nope\n"}}}
]=] msg_open @ONLY)

set(msg_hover [=[
{"jsonrpc":"2.0","id":2,"method":"textDocument/hover","params":{"textDocument":{"uri":"@document_uri@"},"position":{"line":1,"character":1}}}
]=])
string(CONFIGURE "${msg_hover}" msg_hover @ONLY)

set(msg_completion [=[
{"jsonrpc":"2.0","id":3,"method":"textDocument/completion","params":{"textDocument":{"uri":"@document_uri@"},"position":{"line":0,"character":0}}}
]=])
string(CONFIGURE "${msg_completion}" msg_completion @ONLY)

set(msg_shutdown [=[
{"jsonrpc":"2.0","id":4,"method":"shutdown"}
]=])

set(msg_exit [=[
{"jsonrpc":"2.0","method":"exit"}
]=])

set(framed "")
foreach(message IN ITEMS ${msg_initialize} ${msg_initialized} ${msg_open} ${msg_hover}
        ${msg_completion} ${msg_shutdown} ${msg_exit})
    # Strip the trailing newline from the literal so the framed body contains
    # no raw newlines: CMake's file(WRITE) translates "\n" to CRLF on Windows,
    # and a translated body would no longer match Content-Length.
    string(STRIP "${message}" message)
    string(LENGTH "${message}" length)
    # LF framing is accepted by the parser and becomes CRLF on Windows through
    # file(WRITE)'s text-mode translation.
    string(APPEND framed "Content-Length: ${length}\n\n${message}")
endforeach()

set(input_file "${CMAKE_CURRENT_BINARY_DIR}/lsp-stdio-input.jsonrpc")
file(WRITE "${input_file}" "${framed}")

execute_process(
    COMMAND "${LSP_BIN}" lsp --project "${LSP_PROJECT}"
    INPUT_FILE "${input_file}"
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
    RESULT_VARIABLE result
    TIMEOUT 30)

if(NOT result EQUAL 0)
    message(FATAL_ERROR "voyabon lsp exited ${result}; stderr: ${error}")
endif()

foreach(needle "serverInfo" "textDocument/publishDiagnostics" "invalid-argument"
        "cost <integer>" "\"isIncomplete\":false")
    string(FIND "${output}" "${needle}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "missing '${needle}' in LSP output: ${output}")
    endif()
endforeach()

if(NOT error STREQUAL "")
    message(FATAL_ERROR "voyabon lsp wrote to stderr: ${error}")
endif()
