# voyabon-dsl - minimal declarative card DSL (M6b).
# Compiles cards/*.dsl authoring sources into canonical cards/*.json files.
add_library(voyabon-dsl STATIC
    src/dsl.cpp
)

target_include_directories(voyabon-dsl PUBLIC include)

target_link_libraries(voyabon-dsl PUBLIC voyabon-core PRIVATE voyabon-platform)
