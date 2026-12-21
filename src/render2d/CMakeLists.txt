# voyabon-render2d - Phase 8a 2D renderer (activated by EV-95).
#
# M8.1 is the headless library: draw list, camera, atlas metadata, CPU quad
# batcher, Renderer2D facade, and NullDevice. It deliberately has no SDL
# dependency; M8.2 adds an optional SDL-linked backend target so the headless
# core and tests stay SDL-free.
add_library(voyabon-render2d STATIC
    src/atlas.cpp
    src/backend_null.cpp
    src/batcher.cpp
    src/camera.cpp
    src/composite_layout.cpp
    src/draw_list.cpp
    src/font.cpp
    src/mobile.cpp
    src/paper.cpp
    src/renderer.cpp)

target_include_directories(voyabon-render2d PUBLIC include)

# M8.0 is a standalone SDL_GPU/ImGui spike: device + swapchain, an offscreen
# low-resolution RGBA8 target, and a nearest-sampled ImGui composite. It is a
# diagnostic executable, not the renderer library, and needs both the GUI
# option (ImGui) and the SDL_GPU renderer option (AUD-P2-02). Dear ImGui ships
# no root CMakeLists.txt, so the spike compiles the core + SDL3 backends it
# needs directly (the same approach as voyabon-gui).
if(VOYABON_BUILD_GUI AND VOYABON_BUILD_RENDER2D_SDLGPU)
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
endif()

# M8.2 Section C/D: optional SDL_GPU backend. Shader artifacts under
# shaders/compiled are committed with checked hashes; the embedder turns them
# into C++ byte arrays at build time so the library has no runtime file I/O.
if(VOYABON_BUILD_RENDER2D_SDLGPU)
    set(VOYABON_RENDER2D_SHADERS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/shaders")
    set(VOYABON_RENDER2D_SHADER_DATA
        "${CMAKE_CURRENT_BINARY_DIR}/generated/render2d_shaders.hpp")
    set(VOYABON_RENDER2D_SHADER_ARTIFACTS
        compiled/composite.frag.dxbc
        compiled/composite.frag.dxil
        compiled/composite.frag.msl
        compiled/composite.frag.spv
        compiled/composite.vert.dxbc
        compiled/composite.vert.dxil
        compiled/composite.vert.msl
        compiled/composite.vert.spv
        compiled/sprite.frag.dxbc
        compiled/sprite.frag.dxil
        compiled/sprite.frag.msl
        compiled/sprite.frag.spv
        compiled/sprite.vert.dxbc
        compiled/sprite.vert.dxil
        compiled/sprite.vert.msl
        compiled/sprite.vert.spv
        compiled/masked.frag.dxbc
        compiled/masked.frag.dxil
        compiled/masked.frag.msl
        compiled/masked.frag.spv
        compiled/lit.frag.dxbc
        compiled/lit.frag.dxil
        compiled/lit.frag.msl
        compiled/lit.frag.spv)
    set(VOYABON_RENDER2D_SHADER_DEPENDS
        "${CMAKE_SOURCE_DIR}/cmake/embed-render2d-shaders.cmake")
    foreach(shader_artifact IN LISTS VOYABON_RENDER2D_SHADER_ARTIFACTS)
        list(APPEND VOYABON_RENDER2D_SHADER_DEPENDS
            "${VOYABON_RENDER2D_SHADERS_DIR}/${shader_artifact}")
    endforeach()

    add_custom_command(
        OUTPUT "${VOYABON_RENDER2D_SHADER_DATA}"
        COMMAND "${CMAKE_COMMAND}"
                "-DVOYABON_SHADER_DIR=${VOYABON_RENDER2D_SHADERS_DIR}"
                "-DVOYABON_OUTPUT_FILE=${VOYABON_RENDER2D_SHADER_DATA}"
                -P "${CMAKE_SOURCE_DIR}/cmake/embed-render2d-shaders.cmake"
        DEPENDS ${VOYABON_RENDER2D_SHADER_DEPENDS}
        COMMENT "Embedding render2d shader artifacts"
        VERBATIM)

    add_library(voyabon-render2d-sdlgpu STATIC
        src/backend_sdlgpu.cpp
        "${VOYABON_RENDER2D_SHADER_DATA}")
    target_include_directories(voyabon-render2d-sdlgpu
        PUBLIC include
        PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
    target_link_libraries(voyabon-render2d-sdlgpu
        PUBLIC voyabon-render2d
        PRIVATE SDL3::SDL3)

    add_executable(voyabon-render2d-gpu-smoke
        src/gpu_smoke.cpp)
    target_link_libraries(voyabon-render2d-gpu-smoke
        PRIVATE voyabon-render2d-sdlgpu SDL3::SDL3)
endif()
