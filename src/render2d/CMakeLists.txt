# voyabon-render2d - Phase 8a 2D renderer (activated by EV-95).
#
# M8.1 is the headless library: draw list, camera, atlas metadata, CPU quad
# batcher, Renderer2D facade, and NullDevice. It deliberately has no SDL
# dependency; the SDL_GPU backend and pixel pass arrive in M8.2.
add_library(voyabon-render2d STATIC
    src/atlas.cpp
    src/backend_null.cpp
    src/batcher.cpp
    src/camera.cpp
    src/composite_layout.cpp
    src/draw_list.cpp
    src/font.cpp
    src/renderer.cpp)

target_include_directories(voyabon-render2d PUBLIC include)

# M8.0 is a standalone SDL_GPU/ImGui spike: device + swapchain, an offscreen
# low-resolution RGBA8 target, and a nearest-sampled ImGui composite. It is a
# diagnostic executable, not the renderer library. Dear ImGui ships no root
# CMakeLists.txt, so the spike compiles the core + SDL3 backends it needs
# directly (the same approach as voyabon-gui).
add_executable(voyabon-render2d-spike
    src/spike_main.cpp)

target_include_directories(voyabon-render2d-spike PRIVATE
    "${imgui_SOURCE_DIR}"
    "${imgui_SOURCE_DIR}/backends")

target_sources(voyabon-render2d-spike PRIVATE
    "${imgui_SOURCE_DIR}/imgui.cpp"
    "${imgui_SOURCE_DIR}/imgui_draw.cpp"
    "${imgui_SOURCE_DIR}/imgui_tables.cpp"
    "${imgui_SOURCE_DIR}/imgui_widgets.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_sdlgpu3.cpp")

target_link_libraries(voyabon-render2d-spike PRIVATE
    SDL3::SDL3)
