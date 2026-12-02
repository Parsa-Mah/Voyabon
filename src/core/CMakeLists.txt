# voyabon-core - deterministic engine core (headless)
add_library(voyabon-core STATIC
    src/engine_state.cpp
)

target_include_directories(voyabon-core PUBLIC include)

target_link_libraries(voyabon-core PUBLIC nlohmann_json::nlohmann_json)
