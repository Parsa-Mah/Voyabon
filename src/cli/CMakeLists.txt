# voyabon-cli - headless runner (binary name "voyabon") over the typed API.
add_executable(voyabon-cli
    src/main.cpp
    src/cli_ai.cpp
    src/cli_assets.cpp
    src/cli_collab.cpp
    src/cli_common.cpp
    src/cli_project.cpp
    src/cli_service.cpp
    src/cli_usage.cpp)

target_link_libraries(voyabon-cli PRIVATE voyabon-api voyabon-service-client voyabon-lsp
    voyabon-eval voyabon-skills voyabon-code voyabon-platform)

set_target_properties(voyabon-cli PROPERTIES OUTPUT_NAME "voyabon")

# Windows (P9.3): embed the shared runtime manifest (long paths, UTF-8 active
# code page, per-monitor DPI for any future use). The CLI stays a console
# application; argv is reconstructed as UTF-8 by voyabon-platform.
if(WIN32 AND (MSVC OR CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC"))
    target_link_options(voyabon-cli PRIVATE
        "/MANIFESTINPUT:${CMAKE_SOURCE_DIR}/cmake/windows/voyabon.manifest")
endif()
