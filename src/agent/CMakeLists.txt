# voyabon-agent - in-process build-play-read-fix loop (M6c).
# Compiles DSL sources, validates the project + duel config, runs one headless
# match and returns structured diagnostics. Used by `voyabon check` and the
# viewport diagnostics pane.
add_library(voyabon-agent STATIC
    src/agent.cpp
)

target_include_directories(voyabon-agent PUBLIC include)

target_link_libraries(voyabon-agent PUBLIC voyabon-core voyabon-duel voyabon-dsl)
