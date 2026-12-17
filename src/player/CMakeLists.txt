# voyabon-player - lightweight standalone player over the deterministic duel loop.
#
# The headless model (voyabon-player-core) owns loading, rules-API play state,
# and the deterministic smoke/checksum path. The executable adds only the SDL3
# minimal play view; it does not link the service, vault, MCP, or ImGui.
add_library(voyabon-player-core STATIC
    src/player_model.cpp
)

target_include_directories(voyabon-player-core PUBLIC include)

target_link_libraries(voyabon-player-core PUBLIC
    voyabon-core
    voyabon-duel
    voyabon-replay
    voyabon-platform)

add_executable(voyabon-player
    src/main.cpp
    src/render2d_view.cpp
    src/view.cpp)

target_link_libraries(voyabon-player PRIVATE
    voyabon-player-core
    voyabon-stb
    SDL3::SDL3)

# Optional M8.2 Section E direct-swapchain preview/player path. The existing
# SDL_Renderer view stays available as the default/fallback (until M8.3), and
# builds with VOYABON_BUILD_RENDER2D_SDLGPU=OFF compile a clear stub.
if(TARGET voyabon-render2d-sdlgpu)
    target_compile_definitions(voyabon-player PRIVATE VOYABON_PLAYER_RENDER2D=1)
    target_link_libraries(voyabon-player PRIVATE
        voyabon-play-scene
        voyabon-render2d-sdlgpu)
endif()

if(WIN32 AND (MSVC OR CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC"))
    target_link_options(voyabon-player PRIVATE
        "/MANIFESTINPUT:${CMAKE_SOURCE_DIR}/cmake/windows/voyabon.manifest")
endif()
