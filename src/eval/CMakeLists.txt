# voyabon-eval - transcript-based agent evals (P5.5).
# Read-only: it never executes mutations or agent code.
add_library(voyabon-eval STATIC
    src/eval.cpp
)

target_include_directories(voyabon-eval PUBLIC include)

target_link_libraries(voyabon-eval PUBLIC voyabon-mcp voyabon-skills
    nlohmann_json::nlohmann_json)
