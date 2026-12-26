# voyabon-play-scene - read-only Play presentation layer (Phase 8a M8.2 Section E).
#
# Bridges project image assets, the headless card composer (gui::CardRenderPlan),
# a read-only duel snapshot, and the runtime UI toolkit (Phase 14 P14.1/P14.2)
# to render2d::DrawList records. Nothing in this module mutates project, card,
# deck, or duel state; all actions stay in the typed API / duel rules layer.
add_library(voyabon-play-scene STATIC
    src/asset_texture_cache.cpp
    src/card_plan_draw_list.cpp
    src/play_interaction.cpp
    src/play_scene.cpp
    src/play_ui.cpp
    src/runtime_ui.cpp
    src/text_layout.cpp)

target_include_directories(voyabon-play-scene PUBLIC include)

target_link_libraries(voyabon-play-scene PUBLIC
    voyabon-render2d
    voyabon-gui-visuals)

target_link_libraries(voyabon-play-scene PRIVATE voyabon-stb)
