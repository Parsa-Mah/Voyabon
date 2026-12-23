# voyabon-gui - headless card visual composer plus the optional viewport.
#
# The card composer (CardRenderPlan + composeCard) is headless and shared with
# the Play scene producer/player, so it lives in `voyabon-gui-visuals` and is
# always configured. The Dear ImGui + SDL3 editor executable is built only when
# VOYABON_BUILD_GUI is enabled. Dear ImGui ships no root CMakeLists.txt, so its
# core + SDL3 backends are compiled directly into the executable target (the
# approach documented by Dear ImGui).
add_library(voyabon-gui-visuals STATIC
    src/card_composer.cpp)
target_include_directories(voyabon-gui-visuals PUBLIC include)
target_link_libraries(voyabon-gui-visuals PUBLIC voyabon-api)

if(NOT VOYABON_BUILD_GUI)
    return()
endif()

if(NOT VOYABON_BUILD_RENDER2D_SDLGPU)
    message(FATAL_ERROR
        "voyabon-gui (M8.3) requires VOYABON_BUILD_RENDER2D_SDLGPU=ON")
endif()

# voyabon-gui - viewport (Dear ImGui + SDL_GPU) - M6a/M8.3: render + play mode.
#
# The viewport is a human-facing viewer over the same deterministic core: it
# reads DuelState and writes only through the duel rules API. D-08 splits the
# former single main.cpp by responsibility: project loading (project_io),
# viewport state/rules boundary (viewport), rendering (render), headless smoke
# check (smoke), and the SDL/ImGui bootstrap (window).
add_executable(voyabon-gui
    src/main.cpp
    src/project_io.cpp
    src/viewport.cpp
    src/render.cpp
    src/render_ai_ops.cpp
    src/render_assets.cpp
    src/render_code.cpp
    src/render_console_balance.cpp
    src/render_panels.cpp
    src/render_project.cpp
    src/render_templates.cpp
    src/card_view.cpp
    src/editor_model.cpp
    src/ai_ops.cpp
    src/asset_browser.cpp
    src/asset_fonts.cpp
    src/asset_textures.cpp
    src/balance_dashboard.cpp
    src/code_workspace.cpp
    src/replay_viewer.cpp
    src/template_editor.cpp
    src/smoke.cpp
    src/play_view.cpp
    src/window.cpp)

target_include_directories(voyabon-gui PRIVATE
    "${imgui_SOURCE_DIR}"
    "${imgui_SOURCE_DIR}/backends"
    "${imgui_SOURCE_DIR}/misc/cpp")

target_sources(voyabon-gui PRIVATE
    "${imgui_SOURCE_DIR}/imgui.cpp"
    "${imgui_SOURCE_DIR}/imgui_draw.cpp"
    "${imgui_SOURCE_DIR}/imgui_tables.cpp"
    "${imgui_SOURCE_DIR}/imgui_widgets.cpp"
    "${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_sdlgpu3.cpp")

target_link_libraries(voyabon-gui PRIVATE
    voyabon-core
    voyabon-duel
    voyabon-agent
    voyabon-balance
    voyabon-api
    voyabon-editor
    voyabon-eval
    voyabon-gui-visuals
    voyabon-lsp
    voyabon-play-scene
    voyabon-render2d
    voyabon-render2d-sdlgpu
    voyabon-service-client
    voyabon-skills
    voyabon-stb
    voyabon-platform
    SDL3::SDL3
    Threads::Threads
)

# Windows (P9.3): ship as a windowed application driven by SDL3's WinMain and
# embed the shared runtime manifest (per-monitor-v2 DPI, long paths, UTF-8
# active code page). SDL3 implements WinMain in SDL_main.h, so main.cpp is a
# GUI-subsystem binary on Windows. Other platforms keep the console entry point
# so `--smoke` output stays visible.
if(WIN32)
    set_target_properties(voyabon-gui PROPERTIES WIN32_EXECUTABLE TRUE)
    if(MSVC OR CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC")
        target_link_options(voyabon-gui PRIVATE
            "/MANIFESTINPUT:${CMAKE_SOURCE_DIR}/cmake/windows/voyabon.manifest")
    endif()
endif()

# macOS (P9.5): package the editor as a real .app bundle so Finder/LaunchServices
# treat it as an application. The custom Info.plist adds the deployment target
# and high-DPI metadata the CMake default template omits. Ad-hoc signing and
# DMG packaging are handled by cmake/verify-macos-package.cmake.
if(APPLE)
    set_target_properties(voyabon-gui PROPERTIES
        MACOSX_BUNDLE TRUE
        OUTPUT_NAME "Voyabon"
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/cmake/macos/Info.plist.in"
        MACOSX_BUNDLE_BUNDLE_NAME "Voyabon"
        MACOSX_BUNDLE_GUI_IDENTIFIER "com.voyabon.editor"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}")
endif()
