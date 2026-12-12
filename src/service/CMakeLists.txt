# voyabon-service - authenticated local JSON-RPC service over the typed API.
# Static library (transport, tokens, audit, dispatch) plus the foreground
# executable (binary name "voyabon-service").
if(WIN32)
    message(FATAL_ERROR
        "voyabon-service currently requires POSIX sockets; Windows transport is not implemented")
endif()
add_library(voyabon-service STATIC
    src/approval.cpp
    src/asset_locks.cpp
    src/audit.cpp
    src/client.cpp
    src/code_mode.cpp
    src/content_diff.cpp
    src/diff.cpp
    src/dispatch.cpp
    src/document_history.cpp
    src/handoff.cpp
    src/internal.cpp
    src/mcp_http.cpp
    src/object_view.cpp
    src/project_objects.cpp
    src/project_seal.cpp
    src/server.cpp
    src/tokens.cpp
    src/vault_store.cpp
)

target_include_directories(voyabon-service PUBLIC include)

target_link_libraries(voyabon-service PUBLIC voyabon-api
    PRIVATE voyabon-code voyabon-mcp voyabon-skills voyabon-vault voyabon-platform
    Threads::Threads)

add_executable(voyabon-service-server src/main.cpp)

target_link_libraries(voyabon-service-server PRIVATE voyabon-service voyabon-platform)

set_target_properties(voyabon-service-server PROPERTIES OUTPUT_NAME "voyabon-service")
