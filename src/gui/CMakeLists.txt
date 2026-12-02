# voyabon-gui - viewport (Dear ImGui + SDL3) - M6, stub for now
add_executable(voyabon-gui src/main.cpp)

target_link_libraries(voyabon-gui PRIVATE voyabon-core)
