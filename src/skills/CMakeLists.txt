# voyabon-skills - Agent Skills discovery/parsing (P5.5).
# Read-only teaching content; no API, service, or GUI dependency.
add_library(voyabon-skills STATIC
    src/skills.cpp
)

target_include_directories(voyabon-skills PUBLIC include)

target_link_libraries(voyabon-skills PUBLIC nlohmann_json::nlohmann_json
    PRIVATE voyabon-core voyabon-platform)
