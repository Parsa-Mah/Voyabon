# voyabon-player - lightweight standalone player over the deterministic duel loop.
#
# The headless model (voyabon-player-core) owns loading, rules-API play state,
# and the deterministic smoke/checksum path. The executable adds only the SDL3
# minimal play view; it does not link the service, vault, MCP, or ImGui.
add_library(voyabon-player-core STATIC
    src/player_model.cpp
    src/player_profile.cpp
)

target_include_directories(voyabon-player-core PUBLIC include)

target_link_libraries(voyabon-player-core PUBLIC
    voyabon-core
    voyabon-duel
    voyabon-replay
    voyabon-platform)

if(ANDROID)
    # SDLActivity resolves SDL_main from libmain.so on Android (M8.5 build path).
    add_library(voyabon-player SHARED
        src/main.cpp
        src/render2d_view.cpp)
    set_target_properties(voyabon-player PROPERTIES OUTPUT_NAME "main")
else()
    add_executable(voyabon-player
        src/main.cpp
        src/render2d_view.cpp)
endif()

target_link_libraries(voyabon-player PRIVATE
    voyabon-player-core
    SDL3::SDL3)

# M8.2 Section E / M8.3: the direct-swapchain SDL_GPU render2d view is the only
# windowed player view. Builds with VOYABON_BUILD_RENDER2D_SDLGPU=OFF compile
# a clear stub and keep headless --smoke working.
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
