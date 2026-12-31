# voyabon-runtime - Phase 8b M8b.0 headless deterministic 2D runtime (EV-172).
#
# SDL-free; links voyabon-core only. The read-only render2d bridge lives in a
# separate small target (voyabon-runtime-render2d) so the runtime itself never
# depends on presentation/render types.
add_library(voyabon-runtime STATIC
    src/entity.cpp
    src/fixed_math.cpp
    src/input.cpp
    src/runtime.cpp
    src/scene_document.cpp
    src/transform.cpp
)

target_include_directories(voyabon-runtime PUBLIC include)
target_link_libraries(voyabon-runtime PUBLIC voyabon-core)

add_library(voyabon-runtime-render2d STATIC
    src/render2d_bridge.cpp
)

target_include_directories(voyabon-runtime-render2d PUBLIC include)
target_link_libraries(voyabon-runtime-render2d PUBLIC voyabon-runtime voyabon-render2d)
