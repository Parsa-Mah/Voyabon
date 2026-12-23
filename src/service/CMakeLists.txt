# voyabon-service-client - authenticated local JSON-RPC service client.
#
# The lightweight client library holds only the client-facing service surface
# (JSON-RPC Client, scopes/roles/token store, default paths, path policy,
# history reader, and the deterministic manifest). GUI and CLI link this target
# instead of the full server/vault/code-mode/MCP library (AUD-P2-01).
add_library(voyabon-service-client STATIC
    src/client.cpp
    src/history.cpp
    src/internal.cpp
    src/manifest.cpp
    src/paths.cpp
    src/tokens.cpp
)

target_include_directories(voyabon-service-client PUBLIC include)

target_link_libraries(voyabon-service-client
    PUBLIC voyabon-api
    PRIVATE voyabon-platform Threads::Threads)

# voyabon-service - server implementation over the typed API (transport,
# tokens, audit, dispatch, approvals, vault store, MCP HTTP, code mode).
add_library(voyabon-service STATIC
    src/approval.cpp
    src/asset_locks.cpp
    src/audit.cpp
    src/code_mode.cpp
    src/content_diff.cpp
    src/diff.cpp
    src/dispatch.cpp
    src/document_history.cpp
    src/handoff.cpp
    src/mcp_http.cpp
    src/mcp_http_teaching.cpp
    src/mcp_http_tools.cpp
    src/object_view.cpp
    src/project_objects.cpp
    src/project_seal.cpp
    src/server.cpp
    src/vault_store.cpp
    src/vault_store_objects.cpp
    src/vault_store_rotation.cpp
    src/vault_store_vault.cpp
)

target_include_directories(voyabon-service PUBLIC include)

target_link_libraries(voyabon-service PUBLIC voyabon-service-client voyabon-api
    PRIVATE voyabon-code voyabon-mcp voyabon-skills voyabon-vault voyabon-platform
    Threads::Threads)

add_executable(voyabon-service-server src/main.cpp)

target_link_libraries(voyabon-service-server PRIVATE voyabon-service voyabon-platform)

set_target_properties(voyabon-service-server PROPERTIES OUTPUT_NAME "voyabon-service")
