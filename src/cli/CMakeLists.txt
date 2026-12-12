# voyabon-cli - headless runner (binary name "voyabon") over the typed API.
add_executable(voyabon-cli src/main.cpp)

target_link_libraries(voyabon-cli PRIVATE voyabon-api voyabon-service voyabon-lsp
    voyabon-eval voyabon-skills voyabon-code voyabon-platform)

set_target_properties(voyabon-cli PROPERTIES OUTPUT_NAME "voyabon")
