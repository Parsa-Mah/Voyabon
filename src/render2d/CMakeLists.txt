# voyabon-render2d - Phase 8a 2D renderer (activated by EV-95).
#
# M8.0 is a standalone SDL_GPU/ImGui spike: device + swapchain, an offscreen
# low-resolution RGBA8 target, and a nearest-sampled ImGui composite. It is a
# diagnostic executable, not the renderer library; the headless draw-list,
# camera, batcher, and GpuDevice boundary arrive in M8.1. Dear ImGui ships no
# root CMakeLists.txt, so the spike compiles the core + SDL3 backends it needs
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
