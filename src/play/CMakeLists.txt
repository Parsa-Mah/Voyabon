# voyabon-play-scene - read-only Play presentation layer (Phase 8a M8.2 Section E).
#
# Bridges project image assets, the headless card composer (gui::CardRenderPlan),
# and the duel snapshot to render2d::DrawList records. SDL-free; the optional
# SDL_GPU backend and windowed preview live in voyabon-render2d-sdlgpu and the
# player executable.
add_library(voyabon-play-scene STATIC
    src/asset_texture_cache.cpp
    src/card_plan_draw_list.cpp
    src/play_interaction.cpp
    src/play_scene.cpp
    src/text_layout.cpp)

target_include_directories(voyabon-play-scene PUBLIC include)

target_link_libraries(voyabon-play-scene PUBLIC
    voyabon-render2d
    voyabon-gui-visuals)

target_link_libraries(voyabon-play-scene PRIVATE voyabon-stb)
