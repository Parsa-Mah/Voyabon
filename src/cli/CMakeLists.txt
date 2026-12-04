# voyabon-cli - headless runner (binary name "voyabon")
add_executable(voyabon-cli src/main.cpp)

target_link_libraries(voyabon-cli PRIVATE voyabon-core voyabon-duel voyabon-replay voyabon-dsl voyabon-agent)

set_target_properties(voyabon-cli PROPERTIES OUTPUT_NAME "voyabon")
