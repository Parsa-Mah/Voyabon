# voyabon-runtime - Phase 8b M8b.0/M8b.1 headless deterministic 2D runtime
# (EV-172/EV-173).
#
# SDL-free; links voyabon-core only. The read-only render2d bridge lives in a
# separate small target (voyabon-runtime-render2d) so the runtime itself never
# depends on presentation/render types; the optional SDL3 audio adapter is a
# separate conditional target (voyabon-runtime-audio-sdl).
add_library(voyabon-runtime STATIC
    src/asset_documents.cpp
    src/audio.cpp
    src/components.cpp
    src/entity.cpp
    src/fixed_math.cpp
    src/input.cpp
    src/physics.cpp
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

# Optional SDL3 windowed audio adapter (M8b.1). Only built when SDL3 is fetched
# (GUI/player/SDL_GPU consumers); voyabon-runtime itself stays SDL-free.
if(TARGET SDL3::SDL3)
    add_library(voyabon-runtime-audio-sdl STATIC
        src/sdl_audio_backend.cpp
    )
    target_include_directories(voyabon-runtime-audio-sdl PUBLIC include)
    target_link_libraries(voyabon-runtime-audio-sdl PUBLIC voyabon-runtime SDL3::SDL3)
endif()
