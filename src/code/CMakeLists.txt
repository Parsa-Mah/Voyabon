# voyabon-code - generated SDK, manifest/docs search, and code-mode runtime (P5.6).
# The QuickJS prototype is linked privately; the public header exposes only the
# CodeRuntime boundary, so a hardened WASM/Deno runtime can replace it later.
add_library(voyabon-code STATIC
    src/catalog.cpp
    src/quickjs_runtime.cpp
)

target_include_directories(voyabon-code PUBLIC include)

target_link_libraries(voyabon-code
    PUBLIC nlohmann_json::nlohmann_json
    PRIVATE voyabon-quickjs)
