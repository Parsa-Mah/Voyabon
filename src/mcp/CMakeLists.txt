# voyabon-mcp - MCP server (M5) with curated tools over the typed API.
# Static library with the protocol-agnostic server core, plus the stdio
# transport executable (binary name "voyabon-mcp").
add_library(voyabon-mcp STATIC
    src/mcp.cpp
    src/tools.cpp
)

target_include_directories(voyabon-mcp PUBLIC include)

target_link_libraries(voyabon-mcp PUBLIC voyabon-api voyabon-skills
    PRIVATE voyabon-platform Threads::Threads)

add_executable(voyabon-mcp-server src/main.cpp)

target_link_libraries(voyabon-mcp-server PRIVATE voyabon-mcp voyabon-platform)

set_target_properties(voyabon-mcp-server PROPERTIES OUTPUT_NAME "voyabon-mcp")
