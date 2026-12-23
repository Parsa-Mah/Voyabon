# voyabon-core - deterministic engine core (headless)
add_library(voyabon-core STATIC
    src/error_record.cpp
    src/fixed_point.cpp
    src/hash.cpp
    src/loader.cpp
    src/project.cpp
    src/rng.cpp
    src/rules.cpp
    src/schema.cpp
    src/types.cpp
    src/util.cpp
)

target_include_directories(voyabon-core PUBLIC include)

target_compile_definitions(voyabon-core PUBLIC VOYABON_ENGINE_VERSION="${PROJECT_VERSION}")

target_link_libraries(voyabon-core PUBLIC nlohmann_json::nlohmann_json PRIVATE voyabon-platform)
