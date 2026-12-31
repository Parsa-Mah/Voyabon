# Voyabon 2D Renderer - Phase 8 Plan

**Status:** see [`status.md`](status.md) for current phase state, test/artifact counts, open audit
items, and deferred external checks. Phase 8a M8.0-M8.4, the headless/play-scene libraries, the
optional SDL_GPU backend and shader artifacts, GUI/player integration, and the M8.5 mobile
profile/Android Gradle/SDLActivity/APK path (native and debug APK compile verified locally,
including offline) are delivered; the bounded Phase 13 P13.1 G-05 Play-interaction slice
(EV-153), Phase 14 G-05 runtime UI (EV-154: custom runtime UI toolkit, menus, HUD, settings,
deck select), Phase 15 G-06 player persistence/meta progression (EV-157/EV-158: runtime UI
profile/campaign/collection screens), Phase 17 G-09 AI opponent depth (EV-160/EV-161:
deterministic difficulty/personality/archetype settings rows and seat-1 AI auto-play), and
Phase 18 G-08 meta formats (EV-162/EV-163: headless engine/API/CLI/service only, no renderer or
UI changes), Phase 19 G-16 player tutorial/onboarding (EV-166/EV-167: shared runtime UI
Tutorial screen, first-run menu hint, guided practice coach, optional profile completion), and
Phase 20 G-24 Git LFS asset storage migration (EV-168/EV-169: no renderer or UI changes; binary
media assets moved to Git LFS, compiled shader artifacts stay plain Git) are
complete. Phase 8b (runtime, scene, authoring, including G-10/G-11) is active (EV-170;
milestones M8b.0-M8b.5; previously deferred by EV-157). M8b.0 is complete (EV-172:
`voyabon-runtime` + `voyabon-runtime-render2d`, 31 M8b.0 runtime tests, runtime fuzz target;
M8b.1 complete (EV-173), M8b.2-M8b.5 not started). Phase 8b system research is recorded in EV-171 in
[`2d-runtime.md`](2d-runtime.md) and [`ai-first-research.md`](ai-first-research.md); M8b.0
implementation details are in [`2d-runtime.md`](2d-runtime.md) §4.11/EV-172.
Hosted Windows DXBC/macOS MSL shader smoke is confirmed green on virtual/software-backed
devices (EV-151); Windows D3D12 hardware-GPU renderer smoke/swapchain/benchmark is recorded on
AMD Radeon 8050S (EV-152), and interactive GUI/player hardware validation is recorded on the
same Windows D3D12 hardware (EV-155); Linux hardware Vulkan validation,
tier-2 shaped lights/shadows/lightmaps/post, the iOS Xcode build, and on-device mobile validation
are deferred or pending and are not claimed. Decisions are recorded in
[`AIWorkflow.md`](AIWorkflow.md)
(EV-68/EV-95/EV-96/EV-128..EV-139/EV-141/EV-152..EV-161/EV-166/EV-167/EV-168/EV-169/EV-170/EV-171/EV-172).
This document is the
technical plan behind the Phase 8 section of [`roadmap.md`](roadmap.md); it records researched
decisions so a future agent does not have to rediscover them.

Related documents:

- [`roadmap.md`](roadmap.md) - Phase 8 phase-level plan, milestones, and exit criteria.
- [`mobile.md`](mobile.md) - M8.5 mobile decisions, delivered slices, build path, and deferred work.
- [`engine-design.md`](engine-design.md) - current engine architecture and the 2D engine section.
- [`AIHelper.md`](../AIHelper.md) - compact project knowledge base.
- [`AIWorkflow.md`](AIWorkflow.md) - decision log (this plan is EV-68).

---

## 1. Purpose and scope

Phase 8 extends Voyabon beyond card games. The first activatable slice, **Phase 8a**, is a
GPU-accelerated 2D renderer that can render pixel art and "Paper2D-ish" layered sprites and can serve
as the game-content renderer in the Play workspace. The rest of Phase 8, **Phase 8b** (active,
EV-170; M8b.0 complete EV-172, M8b.1 complete EV-173, M8b.2-M8b.5 not started), adds the general 2D runtime,
scene/authoring model, physics, audio, animation, tilemaps, standalone runtime player, and
G-10/G-11 tools.

The renderer is not a second simulation system. It consumes a read-only presentation snapshot and
never mutates `core`/`duel` state. ImGui remains the editor UI; the new renderer owns game content,
not editor chrome.

"Main renderer" in this plan means:

> The renderer used by the Play workspace and the standalone player for 2D game content,
> replacing the SDL_Renderer-based game view (completed in M8.3). Dear ImGui continues to render
> the editor.

Replacing ImGui with a custom UI renderer is explicitly out of scope. A small custom runtime UI
toolkit (Phase 14, EV-154) is game-content UI drawn into the Play scene's `DrawList`; it does not
replace ImGui editor chrome (see section 18).

---

## 2. Research basis

The plan is based on public engine documentation and a small independent SDL3 experiment; no engine
source code, branded identifiers, or style conventions are copied. The Unreal study constraint from
EV-17 applies: workflow, layout, component connections, and rendering approach only.

### 2.1 Unity (URP / 2D Renderer)

Unity's frame is culling -> rendering -> post-processing. The Scriptable Render Pipeline exposes
those stages to C#. URP's 2D Renderer is a dedicated path with sorting layers, transparency sort
axes, optional depth/stencil, 2D light and shadow textures, optional post-processing, and a Pixel
Perfect Camera. The SRP Batcher reduces CPU state changes via persistent material constant buffers;
it does not itself merge draw calls. Sprite atlases remain the main draw-call lever.

Lesson: treat 2D as its own renderer path with sorting, atlases, optional lighting, and a
pixel-perfect camera.

### 2.2 Unreal Engine

Unreal uses game, render, and RHI threads; the render thread builds GPU work, the RHI thread
translates it, and the GPU executes it. The Render Dependency Graph records passes and resources
into a graph, then compiles and executes it with transient-resource aliasing, pass culling, and
parallel command recording.

Paper2D does not add a separate 2D renderer. A sprite is a texture-mapped planar mesh (two
triangles) with a material, normally unlit masked, with lit/unlit and opaque/masked/translucent
variants and an orthographic camera. It inherits the 3D renderer's flexibility and cost.

Lesson: "Paper2D-ish" is a quad plus a material plus an orthographic camera. A dedicated 2D renderer
can provide the same look with far less machinery.

### 2.3 Godot

Godot's scene system talks to a high-level RenderingServer; 2D canvas items become draw commands,
then a dedicated canvas renderer submits them to RenderingDevice (Vulkan/D3D12/Metal) or the OpenGL/
GLES3 compatibility path. 2D and 3D use separate buffers; 2D is LDR sRGB with no depth in the normal
path. All rendering methods feature 2D batching. The Mobile renderer uses 32-bit color and subpasses
to reduce bandwidth on tile-based mobile GPUs.

Godot's classic batching documentation explains the durable rules: painter's order, batch breaks on
texture/material/primitive changes, non-overlapping item reordering, vertex baking, atlases, and
light scissoring.

Lesson: a dedicated 2D canvas renderer over a thin GPU abstraction, with painter's order and
aggressive batching, is a proven architecture.

### 2.4 Other engines

- **Bevy** extracts render data into a render world, batches sprites by texture within z-levels, and
  opportunistically batches across z-levels. Its later path adds GPU preprocessing and indirect draws.
- **Cocos2d-x** auto-batches sprites sharing an atlas/material and recommends keeping draw calls
  under roughly 50. Its mobile guidance warns that transparency overdraw and alpha test/discard can
  break hidden-surface removal.
- **Defold** uses a render script with predicates, painter's order, and batching when texture,
  material, and shader constants match.
- **The Cold Bytes SDL3 experiment** renders a pixel-art game into a 480x270 offscreen target and
  upscales it. It compared CPU quad batching, vertex pulling, and compute sprite generation:
  vertex pulling was best at 100,000 sprites, but CPU batching was adequate for normal 2D counts and
  much simpler.
- **SDL3's GPU API** is an explicit modern API over Vulkan/D3D12/Metal. It favors few render passes,
  minimal state changes, resource caching, storage buffers for large data, and culling. iOS uses
  Metal; Android is Vulkan-only. Vulkan coverage is broad on modern devices (>85% of active phones,
  81.5% support the 2025 Vulkan profile, >50% of new Unity games use Vulkan, nearly 100% of Android
  14+ devices provide Vulkan 1.1), but feature profiles and low-end drivers still vary. SDL_GPU has
  no WebGPU backend.
- **Godot 4.6** overhauled its 2D renderer to reduce GPU batching cost, reporting 1.1x-7x speedups in
  GPU-bound scenes. This reinforces the batching/fill-rate-first design rather than a compute-first
  renderer.

### 2.5 Distilled requirements

1. A presentation-only render pipeline, decoupled from the deterministic simulation.
2. A flat draw list and painter's-order sorting.
3. Aggressive batching with texture atlases.
4. A low-resolution target for pixel art, with nearest-neighbor integer upscaling.
5. Optional Paper2D-style materials and 2D lighting in quality tiers.
6. A thin GPU backend boundary; SDL_GPU first, with a headless backend for tests.
7. Mobile budgets: few passes, RGBA8, no HDR/MSAA by default, low overdraw, simple shaders.
8. Headless testability of sorting, batching, camera math, and atlas UVs.

### 2.6 2026 validation (EV-70)

The plan was re-checked against late-2026 practice:

- SDL 3.4.22 is the current stable (2026-12-01); SDL 3.6 is not released. SDL_GPU still has no
  WebGPU backend.
- ImGui's SDL_GPU3 backend is `ImGui_ImplSDLGPU3_Init`/`NewFrame`/`PrepareDrawData`/
  `RenderDrawData`; `PrepareDrawData` is mandatory before the render pass, and `ImTextureID` is
  `SDL_GPUTexture*` since 1.92.2.
- `SDL_shadercross` is Zlib-licensed, provides an offline CLI, and depends on SPIRV-Cross plus
  DXIL/DXBC tooling.
- Godot 4.6's 2D renderer overhaul (1.1x-7x GPU-bound) validates the batching-first plan.
- Android Vulkan coverage is broad on modern devices but feature profiles vary; the GLES3/bgfx
  decision remains at activation.
- The WSL probe found DRM render nodes and Mesa Vulkan ICDs, but no `vulkaninfo`; a real SDL_GPU
  device probe is still required.

---

## 3. Non-goals (at Phase 8a)

- A 3D renderer, 3D lighting, or general-purpose PBR.
- A full ECS/scene/actor model before the renderer exists. The first renderer consumes a flat
  `DrawList`; the scene model can feed it later.
- Replacing Dear ImGui as the editor UI.
- Networking, real-time collaboration, hosted CI, or a general scripting runtime.
- Physics, audio, animation, particles, and tilemaps in the first renderer slice.
- Sealed/encrypted storage for 2D objects (Phase 6 decides that; the renderer only consumes data).
- Compute-first sprite generation, HDR, MSAA, or complex post-processing as defaults.
- A pixel-perfect guarantee for arbitrary fractional window scales. Integer scaling plus letterbox
  is the crisp path; fractional smoothing is a separate rendering mode.

---

## 4. Architecture

### 4.1 Boundaries

```
DuelState / future scene (deterministic, headless)
        |
        |  read-only presentation snapshot; interpolated floats are allowed here
        v
voyabon::render2d::DrawList
  sprites, quads, text, lights, camera, layer/order/y-sort
        |
        |  cull -> stable sort -> batch into vertex/index buffers
        v
voyabon::render2d::Renderer2D
        |
        |  explicit ordered passes; no back-channel into game state
        v
voyabon::render2d::GpuDevice
  +-- SdlGpuDevice (Vulkan / D3D12 / Metal)
  +-- NullDevice (headless tests)
  +-- optional future Gles3Device / bgfx adapter
        |
        v
swapchain texture (Play/player) or offscreen texture shown by ImGui (editor)
```

Rules:

- `voyabon-render2d` is presentation-only; it never mutates project, card, deck, or duel state.
- Public renderer headers do not expose SDL types. `GpuDevice` owns opaque handles.
- The renderer does not link ImGui. Callers decide whether the output goes to a window or an ImGui
  image.
- No new dependency is added without the pinned `URL_HASH` and license process.

### 4.2 Module layout (M8.1 headless core delivered)

```
src/render2d/
  include/voyabon/render2d/
    types.hpp          // Color, Rect, Vec2, Mat3, handles
    draw_list.hpp      // SpriteDraw, QuadDraw, TextDraw, LightDraw, DrawList, draw-item kinds
    camera.hpp         // virtual resolution, zoom, rotation, pixel-perfect snapping
    atlas.hpp          // page/region ids, source rect, pivot, trim, PPU, nine-slice metadata
    composite_layout.hpp // integer scale, centered letterbox, fractional nearest fallback, DPI
    font.hpp           // BitmapFont/Glyph interface + embedded deterministic pixel font
    batcher.hpp        // Vertex, Batch, BatchData, BatchStats, QuadBatcher
    gpu_device.hpp     // backend boundary: textures (RGBA8/ASTC4x4), pipelines, scene/composite passes
    null_device.hpp    // headless command capture + deterministic vertex/index hashes
    paper.hpp          // M8.4 paper profile: materials/lighting settings, quality tiers, prepareLighting
    mobile.hpp         // M8.5 mobile profile/safe-area/touch mapping/ASTC policy/lifecycle (SDL-free)
    renderer.hpp       // Renderer2D facade
    sdlgpu_device.hpp  // optional SDL_GPU backend PIMPL (no SDL types exposed)
  src/
    draw_list.cpp
    camera.cpp
    atlas.cpp
    composite_layout.cpp
    font.cpp
    batcher.cpp
    mobile.cpp
    paper.cpp
    renderer.cpp
    backend_null.cpp
    backend_sdlgpu.cpp // M8.2 Section D / M8.4: optional SDL_GPU backend, paper pipelines
    gpu_smoke.cpp      // M8.2 Section D/F / M8.4: opt-in scene/paper smoke + --benchmark/--swapchain
    spike_main.cpp     // M8.0 diagnostic executable
  shaders/
    sprite.vert.hlsl / sprite.frag.hlsl
    masked.frag.hlsl / lit.frag.hlsl // M8.4 paper materials
    composite.vert.hlsl / composite.frag.hlsl
    generate.sh / shaders.hashes
    compiled/          // committed SPIR-V, DXBC, DXIL, and MSL artifacts
src/gui/include/voyabon/gui/card_composer.hpp // headless CardRenderPlan/composeCard (voyabon-gui-visuals)
src/gui/src/
  asset_textures.hpp/.cpp // AssetTextureCache over GpuDevice (stb_image upload + native texture id, M8.3)
  play_view.hpp/.cpp      // M8.3 PlayView: offscreen render2d scene target, layout/click/hit helpers
  window.cpp              // M8.3 SDL_GPU + ImGui SDL_GPU3 bootstrap (shared SdlGpuDevice, no SDL_Renderer)
src/play/
  include/voyabon/play_scene.hpp       // Section E: image cache, card adapter, Play snapshot/scene, hits
  include/voyabon/play_interaction.hpp // headless picker choices/state + shared hit routing (EV-153)
  include/voyabon/play_ui.hpp          // runtime UI screen/deck/settings model + routing (EV-154)
  include/voyabon/runtime_ui.hpp       // deterministic design-space runtime UI toolkit (EV-154)
  src/asset_texture_cache.cpp          // ImageTextureCache (stb_image decode + GpuDevice upload, mtime cache)
  src/card_plan_draw_list.cpp          // CardRenderPlan -> DrawList (rects/images/nine-slice/text)
  src/play_interaction.cpp             // legal choices/labels, PlayPicker flow, hidden-target paging
  src/play_scene.cpp                   // capturePlayScene + buildPlayScene (read-only table/HUD/screens/picker)
  src/play_ui.cpp                      // runtime UI state transitions, deck config, labels/paging
  src/runtime_ui.cpp                   // UiTheme/UiLayout/UiCanvas widgets + deterministic hit regions
  src/text_layout.hpp/.cpp             // bitmap-font wrapping/alignment/truncation helpers
  src/draw_util.hpp                    // internal quad/outline helpers
```

The `voyabon-render2d` static library and its `NullDevice` tests are SDL-free. The optional
`voyabon-render2d-sdlgpu` target links SDL3 behind the `GpuDevice` boundary, embeds the committed
shader artifacts at build time, and is controlled by `VOYABON_BUILD_RENDER2D_SDLGPU` (default ON;
automatically skipped when no GUI, player, or opt-in GPU-test consumer is enabled, and SDL3/ImGui
are fetched only for their consumers — AUD-P2-02/EV-140). `voyabon-render2d-spike` remains a
separate M8.0 diagnostic executable, built only when both `VOYABON_BUILD_GUI` and
`VOYABON_BUILD_RENDER2D_SDLGPU` are enabled. `voyabon-gui-visuals`
holds the headless card composer shared by the GUI and Play scene. The SDL-free
`voyabon-play-scene` target (M8.2 Section E) bridges project image assets, `gui::CardRenderPlan`,
a read-only `PlaySceneSnapshot`, and `render2d::DrawList`; since M8.3 (EV-133) `voyabon-player`
presents it through `SdlGpuDevice` + `Renderer2D` on the window swapchain as its only windowed
view, and the GUI Play workspace renders it into an offscreen texture shown in an ImGui image
(`PlayView`). The GUI uses `SDL_GPU` + `ImGui_ImplSDL_GPU3` with a `GpuDevice`-backed
`AssetTextureCache`; there is no `SDL_Renderer` fallback. Paper tier (M8.4) is delivered locally
(EV-134; section 16): `paper.hpp`/`paper.cpp`, `masked.frag`/`lit.frag` artifacts, material-aware
pipeline selection, fragment lighting uniforms, and paper smoke checks. The mobile-path slices
(M8.5, EV-135; Android wrapper + APK staging EV-136; Android native build + debug APK compile
verified EV-138; section 17 and [`mobile.md`](mobile.md)) add SDL-free mobile presentation
helpers, ASTC4x4 sampled-texture support, player lifecycle/touch/safe-area wiring, the Android
NDK preset foundation, the Gradle/SDLActivity wrapper + APK packaging script, and a verified
Android arm64 native build + debug APK compile; the APK has not been installed/run on a
device/emulator, iOS build and on-device validation do not exist yet (all deferred to a later
date by EV-139), and Phase 8b M8b.0 is delivered (EV-172: `voyabon-runtime` +
`voyabon-runtime-render2d`) while M8b.1 is complete (EV-173) and M8b.2-M8b.5 are not started (active, EV-170; previously
deferred by EV-157). The hidden-window swapchain path is validated on WSL
X11/llvmpipe (EV-132) and the windowed GUI/player were launch-smoked on WSL X11/llvmpipe (EV-133);
a Windows D3D12 hardware-GPU run records the smoke, hidden-window swapchain, and offscreen
benchmark on AMD Radeon 8050S (EV-152; 0.28-0.48 ms/frame for 1,000-2,000 sprites), and
interactive GUI/player hardware validation is recorded on the same Windows D3D12 hardware
(EV-155). Linux hardware Vulkan validation remains pending and is not
claimed; hosted Windows DXBC and macOS MSL `--expect-format` shader smoke is confirmed green on
virtual/software-backed devices (EV-151).

### 4.3 Data flow

1. The simulation or editor produces a read-only presentation snapshot (for example `play::PlaySceneSnapshot`) for a frame.
2. A caller builds a `DrawList`: sprites, quads, text, lights, camera, and layers.
3. The renderer culls off-screen items, sorts in painter's order, and batches compatible runs.
4. The batcher writes vertices/indices into a dynamic buffer for the frame.
5. `Renderer2D` records the ordered passes into a `GpuDevice` command buffer.
6. The result is the swapchain (Play/player) or an offscreen texture sampled by ImGui (editor).
7. The renderer never writes back into the snapshot or game state.

Interpolation is a render-only concern. The deterministic state remains plain integer; the renderer
may use floats for positions, animation blend, camera smoothing, and lighting.

### 4.4 Frame passes

| Pass | Required | Target | Format | Notes |
|---|---|---|---|---|
| Shadow | Optional | Small shadow texture | R8/RGBA8 | Future tier-2 quality work; not used by M8.4, skip on mobile |
| Light accumulation | Optional | Half/quarter-res texture | RGBA8 | Future tier-2 shaped lights/lightmap; M8.4 uses forward lighting in the sprite pass |
| Main scene | Always | Low-res scene target | RGBA8 sRGB | Sprites, quads, text, tilemaps |
| Post | Optional | Low-res scene target | RGBA8 | CRT/vignette/bloom; off by default on mobile |
| Composite | Always | Swapchain | Swapchain format | Nearest upscale, integer scale, letterbox |
| UI | Always | Swapchain | Swapchain format | ImGui editor or game UI at native resolution |

Mobile baseline: main scene + composite + UI (two scene-related passes plus UI). Do not read the
swapchain mid-frame or add full-screen passes without measuring. SDL_GPU wants few render passes and
few target changes.

---

## 5. Renderer design

### 5.1 Draw list

The draw list is deliberately flat. It is not an ECS.

```cpp
struct SpriteDraw {
    TextureHandle texture;
    Rect source;          // atlas region in pixels
    Rect destination;     // or transform + size
    Vec2 origin;          // normalized pivot
    float rotation;
    Color tint;
    std::uint32_t layer;
    std::uint32_t order;
    bool ySort;
    MaterialId material;  // unlit, masked, lit, translucent
};

struct TextDraw {
    FontHandle font;
    std::string text;
    Vec2 position;
    Color color;
    std::uint32_t layer;
    std::uint32_t order;
};

struct LightDraw {
    LightKind kind;       // point, spot, global, sprite, freeform (tier-dependent)
    Vec2 position;
    float radius;
    Color color;
    float intensity;
};
```

`DrawList` methods are allocation-light: `reserve`/`clear` reuse vectors, sprite records avoid
per-draw strings, and text is the only record that owns a `std::string`. A future scene/actor layer
can emit the same records. M8.1 implements `SpriteDraw` with `textureSize` and `sourceInset` so UV
normalization and half-texel inset are explicit; `TextDraw` glyph batching arrives in M8.2
Checkpoint 1, and lights feed the later light-accumulation pass rather than the sprite batch stream.

### 5.2 Sorting and culling

Implemented M8.1 sort key:

```
(layer, order, ySortDepth)
```

- Painter's order is preserved. Transparent 2D is back-to-front unless a profile deliberately uses
  depth.
- Texture, material, and blend are **batch-compatibility** keys, not reordering keys. Grouping
  equal-layer/equal-order sprites by texture would change overlap results; overlap-aware reordering
  is deferred. Only consecutive compatible draws batch.
- Cull by camera bounds and the sprite's rotated world AABB. Trim transparent sprite borders to
  reduce overdraw later; text culling uses the embedded font metrics (EV-129).
- `ySort` is for top-down/isometric scenes; it is a profile option, not the default for card layouts.
  Non-y-sorted items on the same layer/order draw before y-sorted items; y-sorted sprites and quads
  compare their bottom edge, y-sorted text compares `position.y`, and equal depths keep insertion
  order.
- Stable sort is required: equal keys keep insertion order for deterministic command streams.
  M8.1 uses `std::stable_sort` over an index vector, preserving the authored order of the draw list.

### 5.3 Batching

MVP: **CPU quad batching** (implemented in M8.1).

- Four vertices and six indices per quad.
- One `BatchData` vertex/index stream per frame, uploaded to one dynamic buffer pair in the
  SDL_GPU backend (M8.2 Checkpoint 2).
- 32-bit indices so a batch can exceed 16K quads.
- Upload once per frame; avoid per-sprite buffer creation.
- Target: under 50 draw calls; under 20 for a typical card/pixel-art scene.
- One atlas per material class where possible.

Why not compute-first: mobile compute support is less consistent, and CPU batching is simpler,
deterministic, and testable. At 1,000 sprites the vertex data is tiny (roughly 128 KB plus indices).

Later: **vertex pulling/instancing** using a structured buffer and 4-vertex instanced draws. This is
the planned next step if sprite counts reach tens of thousands or CPU batching becomes a bottleneck.
The Cold Bytes experiment found vertex pulling the best overall compromise at 100,000 sprites; compute
sprite generation was close but used more memory and added a compute dependency.

### 5.4 Atlas and sprite metadata

- Deterministic atlas packing in the asset pipeline, not ad hoc at runtime.
- 1-2 px padding plus edge extrusion; inset UVs by half a texel to stop bleeding.
- Clamp sampler, point filtering, no mipmaps for pixel art.
- Store source rect, pivot, trim rect, pixels-per-unit, nine-slice, and animation frames. M8.1
  implements page/region ids, source rect, pivot, trim, PPU, nine-slice validation, and the
  half-texel `uvRect` helper; deterministic packing and the document schema are library-level in `voyabon-runtime` (EV-173); project asset-pipeline wiring and cache-page materialization remain M8b.2.
- Atlas pages are derived caches (like thumbnails), Git-ignored and regenerable.
- Sprite/atlas/animation definitions are typed project documents with schema, ETags, and reference
  guards. M8.1 decides the project-relative directories: `sprites/`, `atlases/`, and `animations/`
  (one document per entity, following the existing document conventions). The typed schema and
  asset-pipeline adapters are Phase 8b M8b.2 work (Phase 8b active by EV-170; M8b.1 documents/packing are library-level in EV-173, project API wiring not implemented yet); no bundled
  `sprites/` project documents exist yet; library-level typed sprite/atlas/animation documents and deterministic packing are delivered in EV-173.
- Asset sidecars stay import metadata; they are not a second sprite-document format.

### 5.5 Text and shapes

- Game text starts with bitmap font atlases for pixel fonts.
- M8.2 Checkpoint 1 (EV-129) delivers the bitmap-font interface (`BitmapFont`/`Glyph`), an embedded
  deterministic 5x7 ASCII pixel font (8x8 cells, 128x48 atlas, advance 6, line height 8), and
  `TextDraw` glyph-quad batching with newline/tab/UTF-8 fallback handling and font-metric culling.
  The embedded atlas uses the reserved `kEmbeddedPixelFontTexture` handle; the SDL_GPU backend
  (EV-130) uploads it as a sampled texture and binds it for text batches.
- MSDF is the later option for scalable/rotated text; it adds shader complexity and is not required
  for the first card/Play viewport.
- Editor text remains ImGui.
- Rectangles, rounded rects, lines, and simple polygons are quad/SDF draws; no general vector
  rasterizer in Phase 8a.

### 5.6 Camera and pixel-perfect mode

`Camera2D` supports:

- Virtual resolution (480x270, 640x360, or project-defined).
- Position, zoom, rotation, and optional y-sort axis.
- Pixels-per-unit (PPU) for world-space card/scene placement.
- Pixel-perfect mode: snap camera and sprite positions to the virtual pixel grid, integer scale,
  letterbox/pillarbox. EV-129 implements this in the headless layer: `Camera2D::snappedPosition()`
  snaps translation to 1/zoom, `Camera2D::snapScreen()` rounds virtual-screen points, and the batcher
  snaps axis-aligned sprite/quad/text edges to whole virtual pixels while rotated sprites keep their
  shape and snap the pivot translation. `CompositeLayout` computes integer scale, centered
  floor-pixel letterbox/pillarbox offsets, physical-pixel DPI conversion, and the fractional
  nearest-sampled fallback below virtual resolution.
- Rotation-at-low-resolution mode: draw into the low-res target, then upscale, so pixels stay square.
- Smooth mode: native-resolution rendering with nearest filtering for games that prefer subpixel
  motion. This is a profile choice, not a global default.

On phones, the game renders at the virtual resolution and UI renders at native resolution.

### 5.7 Paper2D-ish profile

Paper mode is a profile of the same renderer, not a separate engine:

- Orthographic camera; sprites are quads in a layered world.
- Material variants: unlit, masked/cutout, lit, translucent (implemented in M8.4, EV-134; see
  section 16 for the exact material/shader behavior).
- Optional normal maps and a small number of forward 2D lights (M8.4: Point and Global lights,
  capped by quality tier; Spot/Sprite/Freeform remain future work).
- Optional depth/y-sort for layers and characters (existing painter's-order `layer`/`order`/
  `ySort` path; M8.4 adds no depth attachment or extra pass).
- Paper cutout shadows, parallax layers, and baked ambient occlusion (future content/tier work).
- Quality tier may add shaped light/shadow textures and post-processing (future tier-2 work; not
  implemented in M8.4).

Material guidance:

- **Masked/cutout** gives hard paper edges and no blending cost, but `discard` can defeat early-Z/HSR
  on some mobile GPUs. Measure cutout vs blended variants.
- **Translucent** is for soft shadows, glass, and effects; keep transparent overdraw low.
- **Lit** uses normal maps only where the art needs it; do not force normal maps on every sprite.

### 5.8 Lighting tiers

| Tier | Technique | Cost | Use |
|---|---|---|---|
| 0 | Baked lighting/AO in sprites, vertex colors, or lightmaps | Lowest | Mobile default, static backgrounds |
| 1 | Forward normal-mapped sprites with N lights (for example 4-8) | Medium | Paper tier on desktop/mid-range mobile |
| 2 | Screen-space lightmap with hard/soft shadow geometry; optional shaped lights | Highest | Quality tier, desktop, stylized lighting |
| 3 (optional) | Screen-space 2D light fields (per-pixel directional probes) | Medium-high, MRT | Later high-quality tier |

Start at tier 0/1. Tier 2 is only justified when the art direction requires shaped spot/sprite lights
or dynamic shadows. Prefer the screen-space lightmap + shadow geometry over a full deferred 2D
G-buffer, because alpha-blended sprites are central to a card/paper art style. Light fields are a
later option, not the baseline. Do not build a Unity-style light-texture system before the simpler
tiers are proven. M8.4 (EV-134) implements tiers 0/1 behavior in the existing two-pass renderer:
`QualityTier::Low` disables forward lights (0 lights), `Medium` caps forward Point/Global lights at
4, and `High` caps them at 8; the shadow/lightmap tier-2 pass is deliberately not implemented yet.

---

## 6. GPU backend

### 6.1 SDL_GPU

SDL_GPU is the first backend because:

- SDL3 is already a pinned dependency and owns the window/input layer.
- One API covers Vulkan, D3D12, and Metal.
- The pinned Dear ImGui commit already contains the SDL_GPU3 backend.
- It is a thin, explicit API: device, command buffer, render pass, pipeline, buffer, texture,
  sampler, transfer buffer. That matches a small 2D renderer.

The backend must follow SDL_GPU's performance rules: few render passes, few state changes, cached
resources, one upload per frame, storage buffers for large data, and culling. Use the `cycle` flag
correctly for per-frame resources.

Shader formats: SPIR-V for Vulkan, DXBC/DXIL for D3D12, and MSL/METALLIB for Metal. ImGui's
SDL_GPU3 backend uses DXBC on D3D12 and MSL/METALLIB on Apple, so a Windows build must accept DXBC
(not only DXIL) for broad device support. Use `SDL_shadercross` (Zlib) to translate SPIR-V/HLSL to
DXBC/DXIL/SPIR-V/MSL/HLSL; compile offline with its CLI and ship generated artifacts. EV-130
commits HLSL sources plus SPIR-V, DXBC, DXIL, and MSL outputs under `src/render2d/shaders/` with
SHA256 hashes; EV-134 adds the `masked.frag` and `lit.frag` sources/artifacts (6 sources + 24
compiled files = 30 manifest entries). The MSL source is selected by `SDL_GetGPUShaderFormats()`
for Metal (no
precompiled METALLIB is generated on Linux because the Metal compiler is unavailable there). The
pinned SDL_shadercross commit, DXC/vkd3d/SPIRV-Cross generation-time tools, and license/notice
updates are recorded in section 14.0 and `LICENSES/sdl-shadercross.txt`. EV-132 adds
`--expect-format` to the GPU smoke plus Windows DXBC and macOS MSL smoke steps in the hosted
workflows; local smoke verified SPIR-V on lavapipe and the hidden-window swapchain path on WSL
X11/llvmpipe. Hosted DXBC/MSL confirmation is green in hosted runs 51924710136/51924710118 at
`39fa580` (EV-151, virtual/software-backed devices); a Windows D3D12 hardware-GPU run is recorded
in EV-152 (AMD Radeon 8050S, DXBC). Linux hardware Vulkan remains open. SDL 3.4.22 is the current stable; do not chase the unreleased 3.6
for Phase 8a.

Texture formats: the SDL 3.4.22 header exposes BC and ASTC formats; no ETC2 formats were present.
Use RGBA8 by default for pixel art, ASTC after visual testing where compression is needed, and BC on
desktop where appropriate.

### 6.2 ImGui migration

M8.3 (EV-133) replaced the old `SDL_CreateRenderer` + `ImGui_ImplSDLRenderer3` GUI with:

- `SDL_GPUDevice` + claimed window + swapchain.
- `ImGui_ImplSDL3_InitForSDLGPU(window)` and `ImGui_ImplSDLGPU3_Init(...)`.
- `ImGui_ImplSDLGPU3_PrepareDrawData(...)` before the ImGui render pass (mandatory).
- `SDL_GPUTexture*` as the ImGui texture identifier (since ImGui 1.92.2), with a GPU sampler cache.
- `AssetTextureCache` migrated from `SDL_Texture*` to `SDL_GPUTexture*`.

The pinned ImGui commit already contains `backends/imgui_impl_sdlgpu3.h/.cpp` and
`ImGui_ImplSDL3_InitForSDLGPU`, so this did not require an ImGui bump. M8.3 changed the CMake
backend list, migrated `AssetTextureCache` to `GpuDevice`/`SDL_GPUTexture` native ids, and moved
the Play workspace game content to the render2d offscreen `PlayView`.

### 6.3 Editor vs game presentation

Two presentation modes share the renderer:

- **Editor:** render the game scene into an offscreen texture; display it with `ImGui::Image`. The
  editor shell, panels, text input, and docking stay on ImGui.
- **Play/player:** composite the game scene directly to the swapchain, then draw the game UI (and
  optionally an ImGui debug overlay).

This avoids readback, keeps the editor usable, and lets the standalone player reuse the same
renderer.

### 6.4 Optional GLES3 or bgfx fallback

SDL_GPU is Vulkan-only on Android. Vulkan availability is broad on modern devices (>85% of active
phones; 81.5% support the 2025 Vulkan profile; nearly 100% of Android 14+ devices provide Vulkan
1.1), but older/low-end devices and optional feature profiles still vary. If broad low-end Android
or web coverage is a hard requirement, Phase 8a must add either:

- a GLES3 backend behind `GpuDevice`, or
- a bgfx adapter (bgfx supports D3D11/12, Metal, Vulkan, OpenGL ES 3, WebGL 2, and WebGPU).

SDL_GPU remains the default because it is already in the dependency graph. The fallback is a product
decision, not a runtime detail; record it at activation.

---

## 7. Integration with the current project

### 7.1 Play workspace and editor

- Play workspace: render the duel/card table with `render2d`; keep editor panels on ImGui.
- Editor viewport: render `render2d` to a texture and show it in an ImGui image.
- Existing `render.*` remains the ImGui panel/action layer; it does not own game rendering after
  integration.
- The renderer remains read-only; card/deck/template mutations continue through the typed API.

### 7.2 Card rendering reuse

`gui::CardRenderPlan` already produces ordered `Rect`/`Text`/`Image` primitives with nine-slice,
corner radius, alignment, and diagnostics. It is a natural first producer for `DrawList`:

- Editor preview can stay on ImGui initially.
- Play mode consumes the same plan through `render2d` via the M8.2 Section E adapter
  (`play::appendCardPlan`) in `voyabon-play-scene`, so layout is shared with the Play scene builder
  and the `voyabon-player --render2d` preview.
- The adapter renders the plan background, rects, cover/contain images, 3x3 nine-slice images, and
  wrapped/aligned/`maxLines` text through the embedded 5x7 pixel font; missing textures become
  placeholder outlines with stable diagnostics. Custom font assets and `cornerRadius`/circular
  badges fall back to the embedded pixel font and square quads respectively in M8.2 (the locked
  shader set has no shape/SDF pass); document that until a shared font/shape path exists.

### 7.3 Asset pipeline extension

Reuse the existing asset pipeline and API conventions:

- Imported image/font binaries and `.meta.json` sidecars stay as they are.
- Add typed sprite/atlas/animation documents with schema, ETags, reference guards, and API/CLI/MCP
  adapters.
- Generate atlas pages deterministically and cache them under `assets/.cache/atlases/` (Git-ignored).
- Extend reference guards so sprites/atlases cannot be deleted while cards/templates/scenes use them.
- Keep one mutation path: the typed API.

### 7.4 Determinism

- No floating-point values enter `core`/`duel` state.
- The renderer consumes a snapshot; it cannot change simulation outcomes.
- Renderer-only tests may use floats; gameplay tests remain integer (no floats).
- The renderer must not be required for headless simulation, replay, balance, or MCP paths.

---

## 8. Mobile strategy

### 8.1 Budget

| Item | Target |
|---|---|
| Internal game resolution | 480x270 or 640x360 |
| UI resolution | Native |
| Core render passes | 2 (scene + composite), plus UI |
| Draw calls | Under 50; ideally under 20 |
| Sprites | 1,000-2,000 typical; 10,000 possible with batching |
| Color format | RGBA8 sRGB; no HDR by default |
| MSAA | Off |
| Mipmaps | Off for pixel-art sprites |
| Atlases | 1-2 pages, 2048x2048 or smaller |
| Frame rate | 60 FPS target; 30 FPS fallback |
| Post-processing | Off by default; quality tier only |

A 480x270 target is about 130k pixels, roughly 16x fewer than 1080p. That is the single largest
mobile win. One thousand sprites is only 4,000 vertices and 6,000 indices; an atlas turns them into a
handful of draw calls.

### 8.2 Tile-based GPU rules

Most mobile GPUs are tile-based (TBR/TBDR). Keep load/store operations accurate, avoid unnecessary
framebuffer reads, and keep passes few. Avoid full-screen transparent layers and unnecessary effects;
overdraw is the main fill-rate cost. Alpha test/discard can break hidden-surface removal on some
tilers, so measure cutout and blended variants rather than assuming either is free. Unity's mobile
guidance and Cocos2d-x's optimization guide both call out overdraw and alpha-test costs.

### 8.3 Platform caveats

- **iOS:** SDL_GPU uses Metal; this is the best-supported mobile path.
- **Android:** SDL_GPU uses Vulkan only. Vulkan is available on >85% of active phones and nearly all
  Android 14+ devices (Vulkan 1.1), but feature profiles and low-end drivers vary. Relax optional
  Vulkan features for wider coverage, but do not claim universal support; M8.5 (EV-135) decided to
  stay SDL_GPU-only with no GLES3/bgfx fallback and to revisit only with measured coverage.
- **WSL:** the 2026-12-07 probe found `/dev/dri/card0` + `renderD128` and Mesa Vulkan ICDs
  (`virtio`, `lvp`, `intel`, `radeon`, `nouveau`, `gfxstream`), but `vulkaninfo` is not installed.
  The SDL_GPU offscreen and hidden-window swapchain paths were later validated on WSL llvmpipe
  software Vulkan (EV-95/EV-132); Linux hardware Vulkan remains pending and is not claimed.
- **Web:** SDL's FAQ currently says the GPU API does not support the web; web export (G-21) is in
  product scope (EV-156) but unscheduled, so a separate backend decision is still required before
  it can become a target.
- **Build:** the Android NDK/Gradle + SDL3 path is delivered and compile-verified locally
  (EV-135/EV-136/EV-138; APK not installed/launched); iOS still needs Xcode + Metal. Remaining
  Android/iOS on-device validation is deferred to a later date after substantial project work
  (EV-139). These are platform work items, not renderer-only work.

### 8.4 Quality tiers

- **Low:** pixel mode, unlit or baked lighting, 480x270, no post, forward lights disabled (0);
  `kDefaultMobileQualityTier` for the mobile profile (EV-135).
- **Medium:** 640x360 or 1x paper mode, forward up to 4 Point/Global lights, normal maps, no
  shadows (M8.4 default).
- **High:** 960x540 mobile internal resolution (EV-135), forward up to 8 Point/Global lights; shaped
  lights/shadows, lightmaps, and post-processing remain future tier-2 work (not in M8.4).

Tiers are configuration, not separate renderers. M8.4 exposes `QualityTier` +
`LightingSettings` through `RenderOptions::lighting` and reports the chosen tier/caps in
`RenderStats::lighting`.

---

## 9. Testing

- Headless unit tests: camera math, sorting stability, culling, batching, atlas UVs, nine-slice,
  integer scaling/letterbox, material selection. M8.1 delivers camera/atlas/sort/cull/batch tests,
  including 1,000-sprite one-batch and alternating-texture batch-break cases. EV-129 adds
  `CompositeLayout` common/odd/high-DPI/downscale/invalid cases, pixel snapping, embedded font
  metrics/atlas/fallback, and text batching/newline/tab/culling tests. EV-132 adds the
  1,000/2,000-sprite draw-call budgets (typical 4 draws < 20; 40-layer worst case 40 < 50), a
  pinned 2,000-sprite vertex/index snapshot (`0x2726dba3a4d30ee9` / `0xddae5ce10a844725`), and a
  60-frame 2,000-sprite CPU frame-budget guard (42 render2d tests total). EV-134 adds 8 paper-tier
  cases for 50 render2d tests total: quality-tier defaults/caps, distinct material batch keys, Lit
  normal-map batch keys, point/global light conversion, invalid/unsupported light filtering,
  captured scene lighting descriptor, invalid lighting rejection, and a deterministic paper scene
  snapshot (`0xc2a0374330999f05` / `0xf21d0ef71a9ccaa5`).
- `NullDevice` command capture: assert pass order, draw count, pipeline/blend state, buffer uploads,
  and no state leaks. M8.1 captures the frame, batches, vertices/indices, and deterministic hashes;
  EV-129 adds captured scene/composite pass descriptors, texture/pipeline lifecycle checks, and
  invalid resource/pass-sequence checks; EV-132 asserts the typical/worst-case draw-call counters
  and captured batch stream on the 2,000-sprite scenes.
- Deterministic batch snapshots: same draw list -> same vertices/indices/order across builds. M8.1
  pins FNV-1a snapshots of the 1,000-sprite vertex/index streams and rebuilds them twice; EV-129
  pins a text-scene vertex/index snapshot and rebuilds it twice; EV-132 pins the 2,000-sprite
  tableau snapshot and rebuilds it twice.
- Optional software rasterizer: small golden-image tests for sorting, atlas bleeding, and nine-slice.
- GPU smoke: EV-130 adds `voyabon-render2d-gpu-smoke`, an opt-in headless (no window) SDL_GPU
  smoke that renders a deterministic scene through `Renderer2D` (sprites, atlas seam/bleed, bitmap
  text, alpha/additive/opaque blend modes, 96x60 scale-3 output, 100x60 pillarbox, 96x64 letterbox,
  and a 16x10 scene-target resize), downloads pixels, and asserts crisp edges/colors/bars. It is
  labeled `gpu` in ctest only when configured with `-DVOYABON_RENDER2D_GPU_TESTS=ON`, so the
  default headless gate needs no GPU. A committed-hash test (`voyabon-render2d-shaders`) verifies
  all shader sources/artifacts without a GPU. M8.0's `voyabon-render2d-spike --verify` remains the
  original ImGui composite spike. EV-131 adds `voyabon-play-scene-tests` (6 cases): PNG cache
  decode/upload/invalidation/clear through `NullDevice`, card-plan nine-slice/cover/contain/text
  wrap/alignment/truncation/missing-texture diagnostics, read-only snapshot capture and playability
  against `getLegalActions()`, deterministic fallback Play scene composition with `Renderer2D`
  integer-scale render and hit targets, and template nine-slice card composition with fallback
  diagnostics. EV-132 adds `--expect-format` (CI asserts DXBC on Windows and MSL on macOS),
  `--swapchain` (hidden 640x360 window, three swapchain frames; validated locally on WSL
  X11/llvmpipe on 2026-12-18), and `--benchmark` (1,000/2,000-sprite offscreen scenes at 1280x720,
  draw-call budgets asserted, local frame-time/FPS printed without a frame-rate assertion). EV-134
  adds the default paper smoke scene to `voyabon-render2d-gpu-smoke`: masked/cutout alpha discard
  with opaque blend, translucent alpha blending, point-light falloff, normal-map directional
  response (light-facing vs light-away), global light, ambient-only fallback, and `QualityTier::Low`
  disabling forward lights; verified on WSL llvmpipe SPIR-V (`gpu.paper.hash=1ebfb3e235f77d94`).
  Local llvmpipe benchmark output is informational only (llvmpipe validates correctness, not
  hardware performance); `--benchmark` and `--swapchain` are not part of the default headless gate.
- On-device: RenderDoc, Arm Performance Studio, Xcode Metal debugger; record budgets and device
  coverage at activation.
- Existing gates: `ctest`, sanitizers, determinism, format-check, and install must stay green.

The local gate remains the guard and the default headless suite never requires a display; the
`windows-full` job in `.github/workflows/windows-engine.yml` and the `macos-arm64` workflow add
explicit DXBC/MSL shader smoke steps (EV-132), confirmed green in hosted runs
51924710136/51924710118 at `39fa580` (EV-151; virtual/software-backed devices).

---

## 10. Milestones

### Phase 8a - renderer foundation

| Milestone | Deliverable | Exit criterion |
|---|---|---|
| M8.0 spike | **Delivered 2026-12-12 (EV-95):** SDL_GPU device/swapchain, ImGui SDL_GPU3 backend, one textured quad, offscreen target + nearest composite, pixel readback (`voyabon-render2d-spike`) | WSL verified on llvmpipe software Vulkan; the spike executable's real-GPU run is still pending (EV-152 validated the M8.2 GPU smoke/swapchain/benchmark on Windows D3D12 hardware); backend limits documented in EV-95 |
| M8.1 headless core | **Delivered 2026-12-12 (EV-96):** `DrawList`, `Camera2D`, atlas metadata, stable sort/cull, CPU quad batcher, `NullDevice`, `Renderer2D`, and 26 headless tests (`voyabon-render2d`, no SDL) | Deterministic batch snapshots and 1,000 sprites in one batch verified; exit criterion met |
| M8.2 pixel renderer | **Delivered locally 2026-12-18 (EV-128 plan; Sections A-F delivered EV-129..EV-132; hosted Windows DXBC/macOS MSL shader smoke confirmed EV-151; Windows D3D12 hardware-GPU smoke/swapchain/benchmark recorded EV-152):** low-res RGBA8 target, nearest composite, integer scale/letterbox, committed sprite/text/composite shader artifacts (SPIR-V, DXBC, DXIL, MSL) selected via `SDL_GetGPUShaderFormats`, optional SDL_GPU backend (`voyabon-render2d-sdlgpu`), opt-in lavapipe scene smoke, `voyabon-play-scene` asset cache/card adapter/read-only Play scene builder, `voyabon-player --render2d` direct-swapchain preview with fallback, headless 1,000/2,000-sprite draw-call/performance budgets, local hidden-window swapchain smoke, and Windows DXBC/macOS MSL smoke steps wired in hosted CI. Windows D3D12 hardware run on AMD Radeon 8050S records 0.28-0.48 ms/frame offscreen for 1,000-2,000 sprites (60 FPS headroom); interactive GUI/player hardware validation is recorded on the same Windows D3D12 hardware (EV-155); Linux hardware Vulkan validation remains pending; editor embedding is M8.3 | Crisp pixel art at common window sizes verified on llvmpipe SPIR-V and Windows D3D12 hardware (EV-152; matching hashes); 4 draw calls typical / 40 worst case at 2,000 sprites; offscreen hardware benchmark shows 60 FPS headroom (EV-152) while interactive/vsync-capped 60 FPS and Linux hardware remain unmeasured; Windows/macOS shader paths confirmed in hosted runs (EV-151) |
| M8.3 editor integration | **Delivered locally 2026-12-18 (EV-133):** GUI moves to SDL_GPU + ImGui SDL_GPU3, `GpuDevice`-backed `AssetTextureCache` with native texture ids, SDL-free `PlayView` offscreen render2d scene shown in ImGui (nearest sampling, click hit routing through the rules API), and `voyabon-player` uses the direct-swapchain render2d view as its only windowed view (no SDL_Renderer fallback). 68/68 ctest (640 GoogleTest cases; 2 play-view tests); WSL X11/llvmpipe launch smoke only; hosted confirmation green (EV-151); EV-152 validated the render2d GPU smoke/swapchain on Windows D3D12 hardware and EV-155 recorded interactive GUI/player hardware validation on the same hardware | Existing editor workflows and smoke/interaction gates pass; local headless/launch gates green |
| M8.4 paper tier | **Delivered locally 2026-12-18 (EV-134):** `paper.hpp` profile (`QualityTier`, `LightingSettings`, `LightingDesc`, `LightingStats`, `prepareLighting`); masked/unlit/lit/translucent material paths; optional normal maps (`SpriteDraw::normalTexture`, shared UV layout, flat fallback); Point/Global forward lights capped at 0/4/8 by tier; new `masked.frag`/`lit.frag` artifacts; 8 new headless tests (50 render2d total); paper smoke checks verified on llvmpipe SPIR-V; optional depth/y-sort remains the existing painter's-order path; tier-2 shapes/shadows/lightmaps remain future; M8.5 mobile slices delivered later (EV-135/EV-136/EV-138) | Documented paper profile; Low/Medium/High quality tiers; no new render pass or mobile-build regression; hosted shader smoke confirmed (EV-151); paper scene/hash validated on Windows D3D12 hardware (EV-152); interactive GUI/player hardware validation recorded on Windows D3D12 hardware (EV-155); Linux hardware validation pending |
| M8.5 mobile | **First slice delivered locally 2026-12-18 (EV-135):** SDL-free mobile profile/safe-area/touch/lifecycle and ASTC4x4/RGBA8 policy (`mobile.hpp`), `GpuDevice::supportsTextureFormat` + sampled-only ASTC upload, `RenderOptions::safeArea` + `releaseSceneTarget()`, platform android/ios identity, player event-watch lifecycle + finger tap + safe-area + fullscreen/Android `libmain.so` + SDL_main, `android-arm64-release` NDK preset/toolchain foundation, 8 mobile + 1 platform tests; **Android Gradle/SDLActivity wrapper + APK packaging/staging script delivered locally 2026-12-18 (EV-136):** `packaging/android/app/` (`VoyabonActivity` extracts `assets/voyabon/` to internal files and passes the path to `SDL_main`), `packaging/android/build-apk.sh` (SDL android-project copy, wrapper overlay, jniLibs, asset staging, Gradle debug APK, `--stage-only`), `voyabon-android-packaging` staging gate (70/70 ctest, 657 GoogleTest); **real Android arm64 native build + debug Gradle APK compile verified locally 2026-12-21 (EV-138):** Temurin JDK 21 + SDK 35 + NDK r27c + Gradle 8.12/AGP 8.9.1, arm64 `libSDL3.so`/`libmain.so` + `VoyabonActivity` compiled into a 53 MB debug APK (`org.voyabon.player`, minSdk 26/target 35, Vulkan required; `randomBytes()` uses `/dev/urandom` on Android API 26), APK not installed/launched; **deferred to a later date after substantial project work (EV-139):** iOS Xcode project/build, APK install/launch + on-device smoke/profiling, ASTC GPU validation, 60 FPS/device coverage | Agreed target devices meet 60 FPS or documented fallback; coverage documented (not yet measured; deferred external checks) |

### Phase 8b - runtime, scene, authoring

**Status:** active (EV-170, 2026-12-31; M8b.0 complete EV-172, M8b.1 complete EV-173, M8b.2-M8b.5 not started;
previously deferred beyond the 1.1 schedule by EV-157, scheduled for 1.1 by EV-156). Includes the
runtime-dependent gaps G-10 (live hot-reload/tuning loop) and G-11 (runtime profiler/frame
debugger). Milestones are in the table below and summarized in section 19; fixed exit criteria
are in [`roadmap.md`](roadmap.md) Phase 8b.

| Milestone | Deliverable | Exit criterion |
|---|---|---|
| M8b.0 headless scene/runtime core | **Complete (EV-172):** SDL-free `voyabon-runtime` entity/component world, transform hierarchy, scenes/prefabs (canonical JSON format 1), fixed-step loop, seeded RNG, input actions, read-only render2d snapshot adapter; separate SDL-free `voyabon-runtime-render2d`; 31 runtime tests (49 total after M8b.1) + runtime scene/prefab fuzz target; see `2d-runtime.md` §4.11 | Deterministic state checksums, tick-batching invariance, no float gameplay state, headless tests (met) |
| M8b.1 runtime systems | **Complete (EV-173):** action-event dispatch, fixed-point 2D collision/physics (`PhysicsWorld`, sequential impulses, queries/raycast), typed sprites/atlases/animations with deterministic atlas packing/cache-path derivation, animation playback/events, embedded tilemap component, CPU particles, audio command boundary (`NullAudioBackend` + optional SDL3 adapter), reference guards; 49 runtime tests + second runtime fuzz target; see `2d-runtime.md` §4.12 | Headless tests/fuzz for each system; no runtime dependency in headless build (met) |
| M8b.2 authoring | **Not started:** typed API/schema/ETag/package/sealed/CLI/MCP/service/GUI support for scene/prefab/2D assets; GUI hierarchy, inspector, asset browser, viewport/gizmos, play-in-editor | Scene/prefab authorable end-to-end only through the typed API/document layer; headless editor tests |
| M8b.3 standalone runtime | **Not started:** standalone runtime executable (runtime + render2d + platform, no ImGui) for packaged scene projects, deterministic headless smoke, packaging/install/CI wiring | Windowed packaged scene run via render2d/SDL_GPU, deterministic smoke, install smoke green |
| M8b.4 G-10/G-11 | **Not started:** validated live hot-reload/tuning for running matches/scenes; bounded profiler/frame debugger headless snapshot + editor panel | Reload/reject behavior deterministic and non-corrupting; timing never enters game state/checksums |
| M8b.5 validation/docs | **Not started:** headless tests/fuzz, full gates, docs/status sync | `./verify.sh`, sanitizers, determinism, install/package, formatting, `git diff --check` green; no `projects/` edits |

Full Phase 8b exit criteria are fixed at activation in EV-170 and recorded in
[`roadmap.md`](roadmap.md) Phase 8b; at minimum scenes/prefabs are authorable end-to-end, the
runtime supports the listed systems, play-in-editor and the standalone runtime work, G-10/G-11
are delivered, and the API/security/asset boundaries are preserved.

---

## 11. Risks and open decisions

| Risk / decision | Why it matters | Planned response |
|---|---|---|
| ImGui/SDL_GPU migration | Touches all editor rendering and texture handling | M8.0 spike delivered (WSL software Vulkan); M8.3 migration delivered locally (EV-133; shared SDL_GPU device, GPU asset textures, PlayView ImGui image, direct-swapchain player); hosted builds/shader smoke confirmed (EV-151); EV-152 validated the render2d GPU smoke/swapchain/benchmark on Windows D3D12 hardware; EV-155 recorded interactive GUI/player hardware validation on the same hardware |
| SDL_GPU Android coverage | Vulkan is broad on modern devices, but feature profiles and low-end drivers vary | Modern Vulkan + Metal first; M8.5 (EV-135) decided to stay SDL_GPU-only with no GLES3/bgfx fallback; revisit only with measured coverage and an explicit EV |
| Shader toolchain | SPIR-V/DXBC/DXIL/MSL/METALLIB must be produced reliably; ImGui's SDL_GPU3 backend uses DXBC on D3D12 | EV-130 commits pinned-SDL_shadercross SPIR-V/DXBC/DXIL/MSL artifacts with checked hashes and generation script; MSL is selected for Metal; EV-132 adds `--expect-format` smoke steps for Windows DXBC and macOS MSL in hosted CI (confirmed green in hosted runs 51924710136/51924710118 at `39fa580`, EV-151) |
| Atlas pipeline | Batching depends on deterministic, bleed-free atlases | Metadata and UV inset in M8.1; deterministic packer, padding/extrusion validation, cache-path derivation, and tests delivered library-level in `voyabon-runtime` (EV-173); project asset-pipeline wiring/cache writes remain M8b.2 |
| Mobile fill rate | Overdraw and passes dominate 2D mobile cost | Low-res target, batching, no HDR/MSAA by default, quality tiers |
| Scope creep | Phase 8 is large; card product is primary | Phase 8a limited to renderer foundation (M8.0/M8.1, M8.2 Sections A-F, M8.3, M8.4, and the first M8.5 slice delivered locally, EV-129..EV-135; Android wrapper/staging EV-136 and Android arm64 native build + debug APK compile verification EV-138); Phase 10 (1.0 completion, EV-111) is complete (EV-127); remaining M8.5 iOS/on-device validation is deferred to a later date after substantial project work (EV-139); Phase 8b (including G-10/G-11) is active (EV-170; milestones M8b.0-M8b.5; M8b.0 complete EV-172, M8b.1 complete EV-173, M8b.2-M8b.5 not started) with fixed exit criteria; Phase 8a's remaining limits stay recorded |
| WSL Vulkan | The primary dev environment may not expose a usable hardware Vulkan device | M8.0 runs on llvmpipe software Vulkan; hardware ICD was unavailable in this session; EV-132 validates the hidden-window swapchain path on WSL X11/llvmpipe; EV-152 validates hardware GPU smoke/swapchain/benchmark on Windows D3D12 (AMD Radeon 8050S), while Linux hardware Vulkan remains open |
| Linux Vulkan compatibility (EV-128) | SDL_GPU has no OpenGL backend; a Linux box without a Vulkan ICD cannot create a device | Target SDL_GPU's baseline Vulkan feature set only (no Roadmap-2026/optional features; RGBA8, nearest, two passes); lavapipe smoke + headless `NullDevice`; M8.3 removed the SDL_Renderer GUI/player paths, so `SDL_CreateGPUDevice` failure reports a clear error instead of a hidden fallback |
| No GPU CI | Visual/GPU regressions may escape headless tests | `NullDevice` + deterministic batch snapshots delivered in M8.1; EV-130 adds the opt-in `voyabon-render2d-gpu-smoke` with pixel readback (verified on llvmpipe SPIR-V); EV-132 adds headless draw-call/performance budgets, local `--benchmark`/`--swapchain` checks, and Windows DXBC/macOS MSL hosted smoke steps (confirmed green in hosted runs 51924710136/51924710118 at `39fa580`, EV-151); EV-134 adds paper material/lighting smoke checks and 8 headless paper tests; a Windows D3D12 hardware offscreen benchmark is recorded (EV-152), while interactive/on-device performance remains unverified |

Open decisions (answered at activation by EV-95):

1. "Main renderer" means **game content only**; ImGui remains the editor UI.
2. Desktop/WSL first with **SDL_GPU**; the mobile GLES3/bgfx fallback was decided at **M8.5**
   (EV-135): stay SDL_GPU-only (Vulkan Android, Metal iOS), no GLES3/bgfx fallback.
3. Lighting starts at **tier 0/1** (baked plus forward normal-mapped sprites); light/shadow textures
   stay optional paper-tier work.
4. Sprite/atlas/animation document paths are decided in **M8.1**: `sprites/`, `atlases/`, and
   `animations/`. Library-level typed sprite/atlas/animation documents, deterministic packing,
   and reference guards are delivered in `voyabon-runtime` (EV-173); typed API/schema project
   wiring and asset-pipeline adapters remain M8b.2 work; no bundled `sprites/` project documents
   exist yet.
5. The first integration renders game content **offscreen into an ImGui image**; direct swapchain
   presentation stays for Play/player.

---

## 12. Sources

Research sources used for this plan (public documentation; no code copied):

- Unity render pipelines: https://docs.unity3d.com/Manual/render-pipelines-overview.html
- Unity 2D Renderer asset: https://docs.unity.com/en-us/engine/6000.0/manual/unity2d/2d-urp/2drenderer-data-overview
- Unity 2D lighting stages: https://docs.unity3d.com/Manual/urp/Lights-2D-intro.html
- Unity SRP Batcher: https://docs.unity3d.com/Manual/SRPBatcher.html
- Unity Pixel Perfect Camera: https://docs.unity.com/en-us/engine/6000.0/manual/unity2d/2d-urp/2d-pixelperfect/configure
- Unity sprite import settings: https://docs.unity3d.com/Manual/texture-type-sprite.html
- Unreal Render Dependency Graph: https://dev.epicgames.com/documentation/en-us/unreal-engine/render-dependency-graph-in-unreal-engine
- Unreal parallel rendering: https://dev.epicgames.com/documentation/en-us/unreal-engine/parallel-rendering-overview-for-unreal-engine
- Unreal Paper2D sprites: https://docs.unrealengine.com/5.2/en-US/paper-2d-sprites-in-unreal-engine/
- Unreal Paper2D sprite materials: https://dev.epicgames.com/documentation/unreal-engine/paper-2d-sprite-material-in-unreal-engine
- Godot internal rendering architecture: https://docs.godotengine.org/en/stable/engine_details/architecture/internal_rendering_architecture.html
- Godot classic 2D batching: https://docs.godotengine.org/en/3.5/tutorials/performance/batching.html
- Godot 2D antialiasing: https://docs.godotengine.org/en/stable/tutorials/2d/2d_antialiasing.html
- Bevy sprite batching: https://bevy.org/news/bevy-0-6/
- Cocos2d-x graphics optimization: https://docs.cocos2d-x.org/cocos2d-x/v3/en/advanced_topics/optimizing.html
- Defold render pipeline: https://defold.com/manuals/render/
- Cold Bytes 2D sprite pipeline: https://www.coldbytesgames.com/blog/sprite_pipeline/
- SDL3 GPU API: https://wiki.libsdl.org/SDL3/CategoryGPU
- SDL3 development FAQ: https://wiki.libsdl.org/SDL3/FAQDevelopment
- SDL 3.4.22 GPU header: https://github.com/libsdl-org/SDL/blob/release-3.4.22/include/SDL3/SDL_gpu.h
- Dear ImGui SDL_GPU3 backend: https://github.com/ocornut/imgui/blob/5635ee045a44345c42ab906d341018a3123568a6/backends/imgui_impl_sdlgpu3.h
- SDL_shadercross: https://github.com/libsdl-org/SDL_shadercross
- Vulkan mobile rendering approaches: https://docs.vulkan.org/tutorial/latest/Building_a_Simple_Engine/Mobile_Development/04_rendering_approaches.html
- Unity mobile performance optimization: https://unity.com/blog/games/optimize-your-mobile-game-performance-expert-tips-on-graphics-and-assets
- Arm mobile best practices: https://developer.arm.com/community/arm-community-blogs/b/mobile-graphics-and-gaming-blog/posts/p2-best-practices-mobile-game-development
- bgfx backends: https://github.com/bkaradzic/bgfx
- SDL 3.4.22 release notes: https://github.com/libsdl-org/SDL/releases/tag/release-3.4.22
- Dear ImGui SDL_GPU3 backend header: https://github.com/ocornut/imgui/blob/master/backends/imgui_impl_sdlgpu3.h
- Godot 4.6 beta 1 (2D renderer overhaul): https://godotengine.org/article/dev-snapshot-godot-4-6-beta-1/
- Vulkan on Android (Vulkanised 2026): https://www.vulkan.org/user/pages/09.events/vulkanised-2026/1200-Ian-Elliot-Vulkan%20on%20Android.pptx.pdf
- Android Vulkan profiles: https://developer.android.com/games/develop/vulkan/native-engine-support
- Inferred Shading: GPU-Guided Neural Rendering (arXiv:2612.25612, 2026-12-15): https://arxiv.org/abs/2612.25612
- Real-time Rendering with a Neural Irradiance Volume (arXiv:2602.12949, Eurographics 2026): https://arxiv.org/abs/2602.12949
- Patch-Based Generalized Neural Texture Upscaling (arXiv:2611.07289, 2026-11-05): https://arxiv.org/abs/2611.07289
- Architecting the Next Generation of Asynchronous, Distributed GPUs for the AI Era (arXiv:2608.22602, 2026-08-23): https://arxiv.org/abs/2608.22602
- Godot 4.6 dev snapshot 5 (2D renderer overhaul): https://godotengine.org/article/dev-snapshot-godot-4-6-dev-5/
- Godot CPU-side rendering optimization article (2026-09-15): https://godotengine.org/article/rendering-cpu-optimizations/
- SIGGRAPH 2026 Advances in Real-Time Rendering in Games course: https://advances.realtimerendering.com/s2026/index.html
- Mesa 26.0.0 release notes (2026-02-11): https://docs.mesa3d.org/relnotes/26.0.0.html
- Mesa 26.2.0 release notes (2026-08-05): https://docs.mesa3d.org/relnotes/26.2.0.html
- SDL3 GPU API targets issue (OpenGL backend not planned): https://github.com/libsdl-org/SDL/issues/13292
- Vulkan Roadmap 2026 profile explainer: https://deepraster.com/articles/vulkan-roadmap-2026-explained/

---

## 13. Activation checklist

Activated 2026-12-12 by EV-95:

1. Phase 8 activation gate confirmed: Phases 1-7 are stable, and the explicit user decision is
   recorded.
2. `EV-95` activates Phase 8a and names the approved slice (M8.0-M8.5).
3. "Main renderer" scope confirmed: game content only; ImGui remains the editor UI.
4. Mobile coverage: desktop/WSL first; the GLES3/bgfx fallback is decided at M8.5.
5. Paper lighting: tier 0/1 first; light/shadow textures remain optional paper-tier work.
6. M8.0 WSL/desktop probe run: Vulkan device, swapchain, offscreen target, nearest composite, and
   pixel readback verified on **llvmpipe software Vulkan**; a hardware-GPU run was still pending at
   activation (the M8.2 GPU smoke/swapchain/benchmark later ran on Windows D3D12 hardware, EV-152).
7. Docs were updated at activation, again when M8.1 landed (EV-96), when the M8.2 research and
   six-section plan were recorded (EV-128), when M8.2 Checkpoint 1 (Sections A+B) landed
   (EV-129, 2026-12-17), when Checkpoint 2 (Sections C+D) landed (EV-130, 2026-12-18), when
   Checkpoint 3 Section E landed (EV-131, 2026-12-18), when Section F landed (EV-132,
   2026-12-18), when M8.3 landed (EV-133, 2026-12-18), when M8.4 paper tier landed (EV-134,
   2026-12-18), and when the first M8.5 mobile slice landed (EV-135, 2026-12-18). Update them
   again as later milestones land; do not claim implementation before it exists.

---

## 14. M8.2 implementation plan (EV-128; Sections A-F delivered EV-129..EV-132)

Recorded 2026-12-17 after research and user approval; see EV-128 in
[`AIWorkflow.md`](AIWorkflow.md) for full research notes. Checkpoint 1 (Sections A+B) is delivered
(EV-129); Checkpoint 2 (Sections C+D) is delivered (EV-130); Checkpoint 3 Section E is delivered
(EV-131); Section F is delivered in EV-132 (2026-12-18). M8.2 Sections A-F are implemented and
locally validated on llvmpipe SPIR-V; hosted Windows DXBC/macOS MSL shader smoke is confirmed in
EV-151; Windows D3D12 hardware-GPU renderer smoke/swapchain/benchmark is recorded in EV-152 and
interactive GUI/player hardware validation is recorded on Windows D3D12 hardware (EV-155), while
Linux hardware Vulkan validation remains pending and is not
claimed. Section 15 records the M8.3
editor integration delivered in EV-133; section 16 records the M8.4 paper tier delivered locally in
EV-134; section 17 records the first M8.5 mobile-path slice delivered in EV-135 and the Android
arm64 native build + debug APK compile verified in EV-138, with iOS build and on-device
validation deferred to a later date by EV-139). Phase 8b M8b.0 (EV-172) and M8b.1 (EV-173) are delivered; M8b.2-M8b.5
are not started (active, EV-170). The
Play scene producer, the
direct-swapchain player view, and the editor `PlayView` exist and are headless-tested; the
hidden-window swapchain path is validated locally on llvmpipe and on Windows D3D12 hardware
(EV-152), interactive GUI/player runtime validation is recorded on Windows D3D12 hardware
(EV-155), and Linux hardware Vulkan validation is not claimed.

### 14.0 Section A preflight and locked decisions (EV-129, 2026-12-17)

- **Preflight device (WSL Linux, 2026-12-17):** `voyabon-render2d-spike --probe` and `--verify`
  selected SDL_GPU driver `vulkan`, device `llvmpipe (LLVM 22.1.2, 256 bits)`, driver name
  `llvmpipe`, driver version `26.2.4`, shader formats `spirv` only. `/dev/dri/renderD128` is exposed
  but the hardware freedreno/TU ICD fails with `VK_ERROR_INCOMPATIBLE_DRIVER`, so software Vulkan
  (lavapipe/llvmpipe) is the available device. `--verify` rendered and read back the green center
  pixel (`gpu.verify.center=0,255,0`, `gpu.verify.ok=true`) at 480x270 and 320x180. A hardware-GPU
  run was pending at this preflight; the M8.2 GPU smoke/swapchain/benchmark later ran on Windows
  D3D12 hardware in EV-152.
- **Scene target format locked:** `R8G8B8A8_UNORM` (`TextureFormat::RGBA8`) over sRGB for
  pixel-art blending and ImGui compatibility; no HDR, MSAA, or mipmaps.
- **Shader source/toolchain/pinning locked:** two HLSL shader pairs (sprite: pos/UV/color-tint,
  one sampled texture; composite: letterboxed fullscreen triangle with nearest sample), compiled
  offline by the pinned SDL_shadercross CLI to SPIR-V (Vulkan), DXBC and DXIL (D3D12), and
  MSL/METALLIB (Metal), committed with checked hashes and selected via `SDL_GetGPUShaderFormats`.
  SDL_shadercross is pinned to commit `2397ead46af80e99ee859d07738b06075d93f930`
  (`https://github.com/libsdl-org/SDL_shadercross/archive/2397ead46af80e99ee859d07738b06075d93f930.tar.gz`,
  SHA256 `f4264ecdde501f082e01a6bdaad910251643b93b8f695f948be04d167733e839`, Zlib license; no tagged
  release was published at preflight). Section C (EV-130) adds the notice/license entries
  (`LICENSES/sdl-shadercross.txt`) and generation script; no runtime shader compiler dependency
  is added. The delivered Metal artifact is MSL source (SDL_GPU's Metal backend compiles MSL
  directly and SDL_shadercross emits MSL; no precompiled METALLIB is produced on Linux). Local
  generation used DXC 1.10.2611 for DXIL and vkd3d 2.2 for DXBC; these are build-time-only tools
  and are not linked into Voyabon.
- **Letterbox/DPI rules locked:** use physical output pixels (logical size times `dpiScale`, rounded
  to nearest) when the output is at least the virtual resolution: scale is the integer minimum of
  `floor(output/virtual)` per axis, centered with floor-pixel offsets; below the virtual resolution
  use a fractional nearest-sampled downscale that fills the limiting axis with exact integer aspect
  math and marks `downscaled`. Invalid sizes/scales produce an invalid layout.
- **Fallback policy locked:** keep the existing `SDL_Renderer` GUI/player path until M8.3; the
  SDL_GPU backend reports a clear error when `SDL_CreateGPUDevice` (or swapchain claim/setup)
  fails and callers keep the existing path. No hidden software fallback inside the SDL_GPU backend.
- **Play presentation boundary locked:** read-only `ViewportState`/duel snapshot -> Play
  card/table scene producer -> `render2d::DrawList` -> `Renderer2D`; direct-swapchain presentation
  is for Play preview/player. The renderer never mutates project/card/deck/duel state and adds no
  second mutation path; editor offscreen-to-ImGui embedding remains M8.3.

**Scope boundary:** M8.2 delivers the low-res pixel renderer backend, bitmap text, and a read-only
Play card/table scene producer with a direct-swapchain Play preview/demo path. Full editor migration
to SDL_GPU + ImGui SDL_GPU3 (replacing `SDL_Renderer`, `AssetTextureCache`, and ImGui texture IDs)
remains M8.3.

**Linux-compatible baseline:** SDL_GPU is Vulkan-only on Linux (its backends are DX12/Metal/Vulkan;
SDL has no OpenGL GPU backend). Stay within SDL_GPU's baseline Vulkan feature set: no optional
extensions, ray tracing, mesh shaders, descriptor buffers, dynamic-rendering requirements, or
Vulkan Roadmap 2026 profile dependency. Use RGBA8 scene output (no HDR/MSAA/mipmaps), nearest
sampling, and two passes (scene + composite). Keep `voyabon-render2d` core SDL-free with the
SDL-linked backend as a separate optional target; `NullDevice` tests stay headless and GPU smoke is
opt-in on lavapipe (hardware where available). Keep the existing `SDL_Renderer` path as fallback
until M8.3 and report a clear error if `SDL_CreateGPUDevice` fails. No neural rendering or
upscaling in M8.2; recent papers (arXiv:2602.12949, 2611.07289, 2612.25612) target 3D/ML hardware
and would blur pixel art or add model/runtime dependencies.

**Sections (large task; three checkpoints):**

- **A - Preflight and locked decisions (small; delivered EV-129):** run
  `voyabon-render2d-spike --probe/--verify` on the available device (hardware if usable, otherwise
  lavapipe) and record driver/shader formats; lock shader source/toolchain/pinning, scene target
  format (`R8G8B8A8_UNORM` proposed over sRGB for pixel-art blending and ImGui compatibility),
  letterbox/DPI rules, fallback policy, and the Play presentation boundary. Results are in section
  14.0.
- **B - Headless pixel pipeline, text batching, and device boundary (medium; no SDL; delivered
  EV-129):** `CompositeLayout` for integer scale, centered letterbox/pillarbox, physical-pixel DPI
  handling, and nearest fallback below virtual resolution, with tests for common, odd, and
  high-DPI sizes; camera/sprite pixel snapping; bitmap-font interface and `TextDraw` -> glyph-quad
  batching using an embedded deterministic pixel font with updated stats/snapshots; extend
  `GpuDevice`/`Renderer2D`/`NullDevice` for texture resources, pipelines, and scene/composite
  passes while public headers stay SDL-free.
- **C - Shader sources and cross-compiled artifacts (medium; delivered EV-130):** sprite
  (pos/UV/color-tint, one sampled texture, vertex viewport uniform) and composite (fullscreen
  triangle, nearest scene sample) HLSL pairs in `src/render2d/shaders/`; SDL_shadercross pinned to
  commit `2397ead4` + SHA256, Zlib notice in `THIRD_PARTY_NOTICES.md` and
  `LICENSES/sdl-shadercross.txt`; `generate.sh` reproducible offline generation using the pinned
  CLI (with DXC/vkd3d/SPIRV-Cross local generation tools) and committed `compiled/` SPIR-V,
  DXBC, DXIL, and MSL artifacts; `shaders.hashes` verified by the `voyabon-render2d-shaders` ctest;
  embedded at build time and selected with `SDL_GetGPUShaderFormats()`. MSL source is the Metal
  artifact (SDL_GPU Metal compiles it; no precompiled METALLIB on Linux). Runtime verification on
  Windows DXBC and macOS MSL is wired as `--expect-format` hosted smoke steps in EV-132 (confirmed
  green in hosted runs 51924710136/51924710118 at `39fa580`, EV-151).
- **D - SDL_GPU backend and pixel composite (large; delivered EV-130):** optional SDL-linked
  `voyabon-render2d-sdlgpu` target (`backend_sdlgpu.cpp` + SDL-free PIMPL
  `sdlgpu_device.hpp`); device factory, attach/detach window and swapchain helper, RGBA8 offscreen
  target create/resize, `TextureHandle` registry/upload, white fallback + embedded font atlas
  upload, nearest+clamp sampler, cached graphics pipelines per material/blend/target format,
  dynamic vertex/index + staging transfer buffers with `cycle` and fence-based readback;
  scene pass -> sprite pipeline -> indexed batches -> composite pass to swapchain or offscreen
  target with integer letterbox; `voyabon-render2d-gpu-smoke` renders a deterministic scene
  (sprites, atlas seam/bleed, bitmap text, alpha/additive/opaque blends, 96x60/100x60/96x64
  letterbox sizes, 16x10 scene-target resize), downloads pixels, and asserts edges/colors/bars on
  llvmpipe SPIR-V; labeled `gpu` in ctest only with `VOYABON_RENDER2D_GPU_TESTS=ON` (headless
  gate needs no GPU). The window swapchain path is implemented; at delivery time its runtime
  check and hardware-GPU verification were pending (EV-132 validated it on WSL X11/llvmpipe;
  EV-152 on Windows D3D12 hardware).
- **E - Bitmap font/asset textures and Play cards/table scene (medium-large; delivered EV-131):**
  embedded deterministic pixel font atlas; upload project image assets; adapter from
  `gui::CardRenderPlan` -> `render2d::DrawList` (rects, images, nine-slice/corners, text glyphs)
  and a read-only Play table/card scene builder from `ViewportState`/duel snapshot; present via
  direct-swapchain Play preview/demo (and/or player view) without touching the typed API mutation
  path. Delivered as the SDL-free `voyabon-play-scene` library (`ImageTextureCache` via stb_image +
  `GpuDevice` with mtime invalidation/clear; `capturePlayScene(project, duel)` +
  `buildPlayScene` 640x360 design contain-scaled into the virtual target, player panels/HP/mana
  bars/outcome line, composed template cards via `gui::CardRenderPlan` or built-in fallback cards,
  playable dim/highlight overlays, End Turn button, and expanded hit targets (card/EndTurn,
  board entity cards with HP badges, mode/target picker buttons, modal panel blockers and
  hidden-target paging via the shared `playSceneHitAt`/`routePlaySceneHit` plus EV-153
  `play_interaction` model; EV-154 adds runtime UI toolkit screens/HUD hits, section 18;
  read-only guarantees), the shared `voyabon-gui-visuals` card composer, and the opt-in
  `voyabon-player --render2d` view (`SdlGpuDevice` + `Renderer2D` direct swapchain; clicks routed
  through the shared `legalActions`/`applyPlayerAction`, picker and runtime-UI hit routing; a
  GPU/window failure or `VOYABON_BUILD_RENDER2D_SDLGPU=OFF` prints a clear error and exits 1 —
  no SDL_Renderer fallback since M8.3). The adapter renders
  background/rects, cover/contain images, 3x3 nine-slice, and wrapped/aligned/`maxLines` embedded-
  font text with missing-texture outline diagnostics; custom font assets use the embedded pixel
  fallback and `cornerRadius`/circular badges draw square until a later shape/font path. Six
  headless `voyabon-play-scene` tests plus the ctest gate (68/68 after M8.3/M8.4) validate the
  cache/adapter/snapshot/scene (the direct-swapchain path shares the attach/composite swapchain
  flow validated by the EV-132 smoke, was launch-smoked on WSL X11/llvmpipe in EV-133, and has
  interactive hardware validation recorded on Windows D3D12 hardware in EV-155).
- **F - Validation, performance, cross-platform shader verification, docs (medium; delivered
  EV-132, 2026-12-18):** full `./verify.sh`, clang-format on changed files (the repo-wide
  `format-check` target still reports pre-existing drift in unrelated files under clang-format
  21), `git diff --check`, sanitizers, determinism; extended headless render2d tests (42 cases
  total: typical 1,000/2,000-sprite scene
  at 4 draw calls < 20, 40-layer worst case at 40 draw calls < 50, pinned 2,000-sprite snapshot
  hashes, and a 60-frame 2,000-sprite CPU frame-budget guard). `voyabon-render2d-gpu-smoke` gains
  `--expect-format` (CI asserts `dxbc` on Windows and `msl` on macOS), `--swapchain` (hidden
  640x360 window rendered through the real swapchain; validated on WSL X11/llvmpipe), and
  `--benchmark` (1,000/2,000-sprite offscreen scenes at 1280x720; draw-call budgets asserted;
  local llvmpipe timing recorded ~4.3-5.3 ms/frame across the three scenes, informational only
  because llvmpipe validates correctness rather than hardware performance). The hosted
  `windows-full` job in `.github/workflows/windows-engine.yml` and the `macos-arm64` workflow add
  explicit DXBC/MSL smoke steps; they are confirmed green in hosted runs 51924710136/51924710118
  at `39fa580` (EV-151). No deterministic scene-smoke JSON was added: the CPU batch
  snapshots are already pinned in the headless tests that run on every OS, GPU readback hashes are
  driver-dependent, and the 35-check cross-OS manifest is unchanged. No dependency/license change
  (SDL_shadercross/`LICENSES/` unchanged). `2d-renderer.md`, `roadmap.md`, status docs, and
  `AIWorkflow.md` are updated and `AIHelper.md` refreshed via `maintain-aihelper`.

**Checkpoints:** (1) Section A+B; (2) Section C+D; (3) Section E+F. Each checkpoint leaves the tree
green. Checkpoint 1 is delivered (EV-129, 2026-12-17); Checkpoint 2 is delivered (EV-130,
2026-12-18); Checkpoint 3 Section E is delivered (EV-131, 2026-12-18) and Section F is delivered
(EV-132, 2026-12-18).

## 15. M8.3 editor integration (EV-133; delivered locally 2026-12-18)

The M8.2 fallback policy kept `SDL_Renderer` for the GUI and player until M8.3. EV-133 replaces
those paths with SDL_GPU:

- **Shared device:** `SdlGpuDevice` remains the owner of the `SDL_GPUDevice` and now exposes
  `nativeDevice()` plus `GpuDevice::nativeTextureId(TextureHandle)` (default 0; `SdlGpuDevice`
  returns the `SDL_GPUTexture*` value). The GUI shares that device with ImGui and `render2d`.
- **GUI:** `voyabon-gui` builds `imgui_impl_sdlgpu3.cpp` (not `imgui_impl_sdlrenderer3.cpp`),
  initializes `ImGui_ImplSDL3_InitForSDLGPU` + `ImGui_ImplSDLGPU3_Init`, claims the window with
  SDR/vsync swapchain parameters, and calls `ImGui_ImplSDLGPU3_PrepareDrawData` before its
  swapchain render pass. `VOYABON_BUILD_GUI=ON` now requires `VOYABON_BUILD_RENDER2D_SDLGPU=ON`;
  GPU/window/swapchain failures print a clear error instead of falling back.
- **Asset textures:** `AssetTextureCache` is device-agnostic over `render2d::GpuDevice`
  (`TextureHandle` + `nativeId`, stb_image decode, mtime invalidation, destroy on reload/clear/
  destruction); GUI asset thumbnails and card previews pass the native id as `ImTextureID`.
  Headless tests use `NullDevice`.
- **Play workspace (`PlayView`):** `src/gui/src/play_view.*` owns a 640x360 offscreen RGBA8
  `SampledRenderTarget`, `Renderer2D`, and `play::ImageTextureCache`. Each frame the Duel/Play
  panel builds the read-only snapshot/scene, renders it through `Renderer2D` into the offscreen
  target, draws it with nearest sampling, and routes clicks on the scene's hit targets through
  `duel::getLegalActions` / `applyDuelAction`. Integer pixel-perfect image scaling, click mapping,
  and topmost hit lookup are pure helpers covered by headless tests. ImGui remains the editor
  chrome, action log, End turn/Restart controls, and card preview; the previous ImGui hand-card
  and player-panel game drawing was removed.
- **Direct Play (`voyabon-player`):** the direct-swapchain render2d view is now the only windowed
  player view; the old `SDL_Renderer` `view.cpp` was deleted. `--render2d` remains accepted as a
  compatibility flag; GPU/window failure or `VOYABON_BUILD_RENDER2D_SDLGPU=OFF` prints a clear
  error and exits 1. Headless `--smoke` and packaging are unchanged.
- **Validation:** local `./verify.sh` (68/68 ctest, 640 GoogleTest cases), `./verify-sanitizers.sh`,
  `./verify-determinism.sh`, `./verify-install.sh`, and `voyabon-render2d-gpu-smoke` /
  `--swapchain` are green. Windowed `voyabon-gui --play` and `voyabon-player` were launch-smoked
  on WSL X11/llvmpipe (ran until a 6 s timeout; only the expected freedreno ICD probe messages);
  this is a liveness check, not an interactive hardware pass. Hosted Windows/macOS builds and the
  EV-132 DXBC/MSL smoke steps are confirmed green in EV-151; the renderer GPU
  smoke/swapchain/benchmark later ran on Windows D3D12 hardware (EV-152), and interactive
  GUI/player hardware validation is recorded on Windows D3D12 hardware (EV-155), while Linux
  hardware Vulkan validation remains pending.

## 16. M8.4 paper tier (EV-134; delivered locally 2026-12-18)

M8.4 adds the paper-tier profile to the existing renderer and SDL_GPU backend. It keeps the
baseline two passes (scene + composite), adds no new dependency or license entry, and reuses the
pinned SDL_shadercross toolchain (`2397ead4`) for the two new fragment shaders. The renderer stays
presentation-only and SDL-free in its public headers.

### 16.1 Materials (`MaterialId`)

| Material | Fragment shader | Behavior |
|---|---|---|
| `Unlit` | `sprite.frag` | `albedo * tint`; no normal-map or light sampling. |
| `Translucent` | `sprite.frag` | Same unlit shader math as `Unlit`, designated for soft alpha-blended content (use `BlendMode::Alpha`/`Additive`); material remains part of the batch/pipeline key, so it stays distinct from `Unlit`. |
| `Masked` | `masked.frag` | Samples `albedo * tint`, discards when `sample.a * tint.a < 0.5` (`kMaskedAlphaCutoff`), otherwise emits the unlit color. Use `BlendMode::Opaque` for hard cutout edges. |
| `Lit` | `lit.frag` | Samples albedo and its optional normal map (same UV layout; flat-normal fallback when `normalTexture` is invalid), then applies `ambient + sum(active lights)` to RGB while keeping alpha = `sample.a * tint.a`. |

- `SpriteDraw::normalTexture` is optional and only read by `Lit`; non-`Lit` materials ignore it in
  both rendering and batch compatibility. `Batch::normalTexture` carries it to the backend and
  batch compatibility is `(texture, normalTexture, material, blend)`, so blending adjacent
  same-material sprites still batch together.
- Normal maps are RGBA8, encoded tangent-space normals with x right, y down, z out of screen:
  `rgb = normal * 0.5 + 0.5`, alpha ignored. The backend binds a 1x1 flat-normal fallback
  `(128, 128, 255, 255)` when no normal map is supplied. Normal maps share the albedo UV layout
  (align normal pages to albedo atlases); an independent normal source rect is future work.
- Material selection is baked into cached graphics pipelines per `(kind, material, blend, target
  format)`; no per-draw pipeline creation or CPU branching occurs.

### 16.2 Forward lighting

- `LightDraw` records in `DrawList::lights()` remain the input. M8.4 supports `LightKind::Point`
  and `LightKind::Global`; `Spot`, `Sprite`, and `Freeform` are reserved for later quality tiers
  and are ignored (counted in `LightingStats::ignoredLightCount`). Invalid lights (non-finite or
  negative intensity; point lights with non-finite position/radius or radius <= 0) are also
  ignored.
- `prepareLighting(list, camera, settings, stats)` validates records, converts point-light world
  positions to virtual-screen pixels with `camera.worldToScreen()`, caps active lights by quality
  tier in list order, and packs `LightingDesc` for `ScenePassDesc::lighting`; valid lights past the
  cap are dropped and counted in `droppedLightCount`. `RenderStats::lighting` reports quality tier,
  input/active/dropped/ignored counts, and whether forward lighting is enabled.
- Lit fragment formula in screen pixels:
  - `albedo = sampledTexture * tint`; `n = normalize(normalSample.rgb * 2 - 1)` (flat normal when
    no map is supplied).
  - `lighting = ambientColor.rgb`.
  - For a point light: `toLight = lightScreen - fragmentScreen`, `dist = |toLight|`,
    `attenuation = saturate(1 - dist / max(radius, 0.0001))^2`, direction = normalized `toLight`
    with z = 1 (`normalize(float3(direction, 1))`), `ndotl = saturate(dot(n, lightDirection))`,
    then `lighting += color.rgb * intensity * attenuation * ndotl`.
  - For a global light: `lighting += color.rgb * intensity` (position and radius ignored).
  - Final color is `saturate(albedo.rgb * lighting)` with alpha = `albedo.a * tint.a`. The shader
    early-outs the light loop when `LightingDesc::enabled` is false (quality Low or no active
    lights), leaving ambient-only shading.
- `LightingSettings` lives in `RenderOptions::lighting` with defaults
  `QualityTier::Medium` and `ambientColor = Color::rgba(64, 64, 64, 255)`
  (`kDefaultAmbientLight`). Unlit/Masked/Translucent sprites ignore ambient and lights. The
  backend pushes one 288-byte `LightingUniforms` fragment uniform buffer when a scene contains Lit
  batches; no extra pass or target is created.

### 16.3 Quality tiers

| Tier | `maxForwardLights` | Behavior |
|---|---|---|
| `Low` | 0 | Forward lighting disabled; Lit sprites render ambient-only; masked/translucent materials and no extra passes remain. |
| `Medium` (default) | 4 | Forward Point/Global lights up to 4 + normal maps + ambient. |
| `High` | 8 | Forward Point/Global lights up to 8 + normal maps + ambient. Shaped lights/shadows, screen-space lightmaps, and post-processing remain future tier-2 work and are not implemented in M8.4. |

Tiers are configuration passed through `RenderOptions::lighting`; the scene/app keeps one renderer
and one two-pass path. Optional depth/y-sort remains the existing painter's-order `layer`/`order`/
`ySort` sorting path (covered by the M8.1 tests); M8.4 adds no depth attachment and no third pass.

### 16.4 Files, artifacts, and tests

- New public header/source: `src/render2d/include/voyabon/render2d/paper.hpp` and
  `src/render2d/src/paper.cpp` (`QualityTier`, `LightingSettings`, `ForwardLight`, `LightingDesc`,
  `LightingStats`, `maxForwardLights`, `qualityTierName`, `prepareLighting`).
- New shaders: `masked.frag.hlsl` and `lit.frag.hlsl` with committed SPIR-V/DXBC/DXIL/MSL
  artifacts and hashes; the manifest now covers 30 files (6 sources + 24 compiled). `generate.sh`,
  `cmake/embed-render2d-shaders.cmake`, `src/render2d/CMakeLists.txt`, and
  `cmake/verify-render2d-shaders.cmake` include them.
- Backend (`src/render2d/src/backend_sdlgpu.cpp`): creates the masked/lit fragment shaders and a
  1x1 flat-normal fallback texture, selects fragment shaders by material, binds one or two
  fragment samplers, and pushes lighting uniforms for Lit batches.
- Headless tests (`tests/render2d_test.cpp`): 8 new cases (50 render2d tests total) cover quality
  tier defaults/caps, distinct paper-material batch keys, Lit normal-map batch keys, point/global
  light conversion, invalid/unsupported filtering, scene-pass lighting propagation, invalid
  lighting rejection, and a deterministic paper scene snapshot
  (`0xc2a0374330999f05` / `0xf21d0ef71a9ccaa5`).
- GPU smoke (`voyabon-render2d-gpu-smoke`) now includes a paper scene in the default run:
  masked cutout discard with opaque blend, translucent alpha blending, point-light falloff,
  normal-map directional response (light-facing vs light-away), global light, ambient-only fallback,
  and `QualityTier::Low` disabling forward lights. Verified locally on WSL llvmpipe SPIR-V
  (`gpu.paper.hash=1ebfb3e235f77d94`); the existing scene hashes are unchanged.

### 16.5 Validation and limits

- Local gates at EV-134: `./verify.sh` (68/68 ctest, 648 GoogleTest cases; render2d 50), docs/CI
  link check, `./verify-sanitizers.sh` (ASan+UBSan and TSan), `./verify-determinism.sh`,
  `./verify-install.sh`; `voyabon-render2d-gpu-smoke` plus `--swapchain` and `--benchmark` green
  on WSL llvmpipe SPIR-V with unchanged existing scene hashes (EV-135 keeps 657 cases with the
  mobile tests; EV-136 adds the bash staging gate for 70/70 ctest).
- Limits: tier-2 screen-space lightmaps/shadow geometry and post-processing are not implemented;
  Spot/Sprite/Freeform lights are ignored; normal maps share albedo UVs; masked cutoff is fixed at
  0.5 (`kMaskedAlphaCutoff`) rather than per-material configurable; library-level
  sprite/atlas/animation documents exist (EV-173) but project typed-API/asset-pipeline wiring is
  M8b.2 (paper data is still built by callers of `DrawList`); M8.5's slices add headless mobile
  helpers, build-path scaffolding, the Android Gradle/SDLActivity wrapper + APK staging script,
  and the EV-138 Android arm64 native build + debug APK compile verification (APK not
  installed/launched; no iOS build or on-device validation; section 17). Hosted Windows DXBC/macOS MSL
  shader smoke is confirmed in EV-151; the paper scene/hash and renderer GPU
  smoke/swapchain/benchmark were validated on Windows D3D12 hardware (EV-152), and interactive
  GUI/player hardware validation is recorded on Windows D3D12 hardware (EV-155), while Linux
  hardware Vulkan validation and on-device mobile validation
  remain pending and are not claimed.

## 17. M8.5 mobile path (first slice EV-135; Android wrapper + APK staging EV-136; Android native build + debug APK compile EV-138; 2026-12-21)

The mobile path starts with an SDL-free presentation core plus player-host wiring and build-path
scaffolding; EV-136 adds the Android Gradle/SDLActivity wrapper and APK packaging/staging script,
and EV-138 verifies the real Android arm64 native build and debug Gradle APK compile locally
(Temurin JDK 21, Android SDK 35, NDK r27c, Gradle 8.12/AGP 8.9.1; 53 MB debug APK; not
installed/launched). The iOS Xcode project/build, APK install/run, on-device profiling, and the
60 FPS/device-coverage measurements are deferred external checks (see [`mobile.md`](mobile.md)).

### 17.1 Decisions

- **Backend:** SDL_GPU only (Vulkan on Android, Metal on iOS); no GLES3/bgfx fallback in M8.5.
  Unsupported devices report a clear `SdlGpuDevice::create` error; revisiting the fallback needs an
  explicit user decision/EV.
- **Quality/resolution:** default `QualityTier::Low` (`kDefaultMobileQualityTier`); `mobileProfile`
  maps Low/Medium/High to 480x270 / 640x360 / 960x540 (portrait swaps width/height), forward-light
  caps 0/4/8, `postProcessing = false`, and the matching `LightingSettings`. No new render pass.
- **Textures:** RGBA8 remains universal; ASTC4x4 is optional sampled-only compression
  (`TextureFormat::ASTC4x4`, 4x4 blocks, 16 bytes/block, block-aligned dimensions).
  `selectMobileTextureFormat(astcSupported, preferAstc)` chooses ASTC4x4 only when supported and
  preferred. `GpuDevice::supportsTextureFormat` has an RGBA8-only default; `NullDevice` models
  both formats; `SdlGpuDevice` queries `SDL_GPUTextureSupportsFormat` and uploads compressed blocks
  through the shared texture path (sampled-only; render-target ASTC rejected). No ASTC asset
  cooking/import exists yet.
- **Safe area and input:** `SafeAreaInsets` are physical pixels; `safeAreaInsetsFromWindowRect`
  converts SDL's logical `SDL_GetWindowSafeArea` rect to physical insets; `safeAreaRect` and
  `computeMobileCompositeLayout` center/letterbox the virtual scene inside the safe area while
  preserving the full output size. `mapLogicalPointToVirtual` and `mapNormalizedPointToVirtual`
  map mouse logical points and SDL3 touch 0..1 coordinates through the same `CompositeLayout`.
- **Lifecycle:** thread-safe `MobileLifecycle` states `Foreground`/`Background`/`Terminated`;
  `renderAllowed()`, `terminated()`, `onWillEnterBackground()`, `onWillEnterForeground()` /
  `onDidEnterForeground()`, `onLowMemory()` + one-shot `consumeResourceRelease()`, and sticky
  `onTerminating()`. The player registers an `SDL_AddEventWatch` callback for
  `SDL_EVENT_TERMINATING`/`LOW_MEMORY`/`WILL|DID_ENTER_BACKGROUND`/`WILL|DID_ENTER_FOREGROUND`, skips
  rendering in background, clears `ImageTextureCache` + calls `Renderer2D::releaseSceneTarget()` on
  low-memory requests, and exits on termination.

### 17.2 Files and API

- `src/render2d/include/voyabon/render2d/mobile.hpp`, `src/render2d/src/mobile.cpp`: orientation and
  `MobileProfile`/`mobileProfile`, `SafeAreaInsets`, `safeAreaRect`,
  `safeAreaInsetsFromWindowRect`, `computeMobileCompositeLayout`, `mapLogicalPointToVirtual`,
  `mapNormalizedPointToVirtual`, `selectMobileTextureFormat`, and `MobileLifecycle`.
- `gpu_device.hpp`/`null_device.hpp`/`backend_null.cpp`/`sdlgpu_device.hpp`/`backend_sdlgpu.cpp`:
  `TextureFormat::ASTC4x4`, `textureFormatByteSize`/`textureFormatName`, `TextureDesc::valid`
  format check, `GpuDevice::supportsTextureFormat`, NullDevice ASTC validation/hashing, SDL_GPU
  format mapping/upload.
- `renderer.hpp`/`renderer.cpp`: `RenderOptions::safeArea` (valid safe-area layout, fallback to the
  regular layout otherwise) and `Renderer2D::releaseSceneTarget()`.
- `platform.hpp`/`platform_posix.cpp`/`platform_win32.cpp`: `targetPlatform()` returns `android`/
  `ios` on mobile builds; `isMobilePlatform()` helper.
- `src/player/src/render2d_view.cpp`/`main.cpp`/`CMakeLists.txt`: lifecycle event watch, loop
  pause/resource release/exit, finger-down tap routing, logical mouse mapping, safe-area query,
  fullscreen mobile window, Android `libmain.so` target with `OUTPUT_NAME main`, mobile
  `<SDL3/SDL_main.h>` include.
- `CMakePresets.json` (`android-arm64-release`), `cmake/toolchains/android-ndk.cmake`, root
  `CMakeLists.txt`: `VOYABON_BUILD_TESTS` (default ON; OFF in the mobile preset), shared SDL3 on
  Android, NDK toolchain wrapper with clear missing-NDK error.
- EV-136 adds `packaging/android/app/` (`build.gradle` template, manifest requiring Vulkan,
  `strings.xml`, and `VoyabonActivity.java` extending `SDLActivity` with lazy `assets/voyabon/`
  extraction into `getFilesDir()/voyabon` on `getArguments()`), `packaging/android/build-apk.sh`
  (SDL android-project copy, wrapper overlay, version substitution, `libSDL3.so`/`libmain.so`
  jniLibs copy, project/package asset staging with exclusions, optional Gradle `assembleDebug`, or
  `--stage-only`), and `tests/android_packaging.sh`.
- EV-138 adds the Android API 26 random-bytes guard in `src/platform/src/platform_posix.cpp`:
  `randomBytes()` only calls `getrandom()` on non-Android Linux and uses its existing
  `/dev/urandom` fallback on Android, where API 26 bionic does not declare `getrandom()`.

### 17.3 Tests and validation

- `tests/mobile_test.cpp` (8 GoogleTest cases, ctest `voyabon-mobile`): profile tiers/orientation,
  safe-area rect/insets, mobile composite layouts, logical/normalized input mapping, lifecycle
  transitions, ASTC/RGBA8 policy + NullDevice ASTC acceptance/rejection, Renderer2D safe-area
  fallback + scene target release, desktop host not mobile. `tests/platform_test.cpp` adds the
  portable target-identity case. `tests/android_packaging.sh` (ctest
  `voyabon-android-packaging`, EV-136) checks script syntax/usage/errors and project/package staging
  with fake native libs (Gradle wrapper/glue copy, wrapper overlay, version substitution,
  exclusions, manifest/Vulkan/Java assertions, host `bin/` exclusion for packages). Suite totals
  and focused counts are in [`status.md`](status.md).
- Local gates green: `./verify.sh` (current ctest count in [`status.md`](status.md)),
  `./verify-sanitizers.sh` (ASan+UBSan and TSan),
  `./verify-determinism.sh` (17 identical fixed-seed outputs), `./verify-install.sh`;
  `voyabon-render2d-gpu-smoke` on WSL llvmpipe SPIR-V unchanged; `voyabon-player --smoke` exit 0;
  `cmake --preset android-arm64-release` without an NDK fails with the expected clear error;
  `packaging/android/build-apk.sh --stage-only` stages with fake libs and its default path without
  an NDK fails clearly.
- EV-138 Android verification (host WSL Linux; official tools installed outside the repo under
  `$HOME/android-tools`): Temurin JDK 21.0.13.1+2, Android SDK cmdline-tools 19.0 with
  `platforms;android-35` + `build-tools;35.0.0`, NDK r27c (`27.2.12479018`, clang 18.0.3), Gradle
  8.12/AGP 8.9.1, CMake 4.2.3/Ninja 1.13.2. `cmake --preset android-arm64-release` + build produced
  arm64 `libSDL3.so` (11 MB) and `libmain.so` (43 MB) for Android 26; `build-apk.sh projects/cardforge`
  ran Gradle `assembleDebug` (33 tasks, 4m16s) and produced a 53 MB debug APK. `aapt2 dump badging`
  reports `org.voyabon.player` versionName `1.0.0`, minSdk 26, target/compileSdk 35, launchable
  `VoyabonActivity`, required Vulkan, native-code `arm64-v8a`; `apkanalyzer` shows `VoyabonActivity`
  in `classes.dex`; the APK contains `lib/arm64-v8a/{libSDL3.so,libmain.so}` and
  `assets/voyabon/`; `compileDebugJavaWithJavac` produced `VoyabonActivity.class`. Only non-fatal
  Java source/target 8 and NDK-toolchain CMake deprecation warnings. The APK was not installed or
  launched. `git diff --check` clean (whole-file clang-format dry-run on `platform_posix.cpp`
  still reports pre-existing unrelated drift).

### 17.4 Remaining (deferred external checks, not claimed)

- APK install/launch (EV-138 compile verified only); iOS Xcode project with the SDL3 xcframework
  and real Xcode build.
- On-device smoke (project/package load, touch Play cards/End turn, rotation/portrait, notch safe
  area, background/resume, low-memory cleanup, terminate), RenderDoc/Arm Performance Studio/Xcode
  Metal profiling, 60 FPS at 1080p output/480x270 internal and device-coverage measurements.
- ASTC asset cooking (KTX/packaging) and ASTC device validation; optional GLES3/bgfx revisit only
  if measured coverage demands a decision.

---

## 18. Runtime UI toolkit and screens (Phase 14, EV-154)

Phase 14 completes G-05 with a custom **runtime UI toolkit** for game-content UI: it is
presentation-only, SDL-free, deterministic, and drawn into `render2d::DrawList` records consumed
by `Renderer2D` exactly like the Play scene cards. It is not an editor UI toolkit; Dear ImGui
remains the editor UI (section 1).

**Files and API:**

- `src/play/include/voyabon/runtime_ui.hpp` / `src/play/src/runtime_ui.cpp` (`voyabon::ui`):
  `UiTheme` (Play-matched palette), `UiInsets`, `UiAlign`, `UiButtonState` (Normal/Selected/
  Disabled), `UiHitTarget` (virtual-pixel rect + widget id/value), `UiLayout::{inset, columns,
  rows}` design-space layout (640x360 mapped through scale/offset; invalid, non-finite,
  negative-gap, or overflowing inputs return zero-sized rects), and `UiCanvas::{map, panel,
  surface, bar, label, button}`. Labels and scene single-line truncation use the embedded bitmap
  font with single-line truncation (ASCII control/newline bytes become spaces) or word wrapping
  capped to the label height, horizontal alignment, and optional vertical centering; bars clamp fill fractions (NaN draws no
  fill); buttons draw themed states and emit a hit region only when enabled; non-finite
  scale/offset calls are ignored.
- `src/play/include/voyabon/play_ui.hpp` / `src/play/src/play_ui.cpp` (headless model):
  `PlayUiScreen` (`MainMenu`, `DeckSelect`, `Campaign`, `Collection`, `Settings`, `Tutorial`,
  `Playing`; default `Playing`), `PlayUiSettings` (`render2d::QualityTier` default Medium +
  `showHudHints` default true + `opponentAi` default `AiPolicy{}` normal/balanced/midrange;
  shared model defaults, persisted by the player profile including optional `settings.opponent_ai`
  in EV-158/EV-161 while GUI Play stays session-only), `PlayUiProgress`/`PlayUiStage`/
  `PlayUiCollectionEntry` (profile summary,
  stats, collection unlock state, campaign stage rows, locked deck ids, has-save/has-campaign,
  notice; empty defaults keep GUI Play on the original profile-less progress), `PlayUiState`
  (screen, `playerDeckId`, `opponentDeckId`, `deckPage`, `collectionPage`, `stagePage`, settings,
  progress, tutorial), `PlayUiTutorial` (`page`, `completed`, `active`, `step`) /
  `PlayUiTutorialStep` (`None`/`PlayCard`/`OpponentTurn`/`Finish`; EV-167), tutorial
  copy/state helpers (`tutorialPageTitle`/`tutorialPageBody`/`tutorialCoachText`,
  `beginPlayUiTutorialPractice`/`exitPlayUiTutorialPractice`/`finishPlayUiTutorialPractice`,
  `notePlayUiTutorialCardPlayed`/`notePlayUiTutorialEndTurn`/`notePlayUiTutorialHumanTurn`),
  `PlayUiControl` (including `DifficultyOption`/`PersonalityOption`/`ArchetypeOption` EV-161 and
  `OpenTutorial`/`TutorialPrevPage`/`TutorialNextPage`/`StartTutorialMatch`/`FinishTutorial`/
  `TutorialExit` EV-167) / `PlayUiEffect` (`StartMatch`, `StartTutorialMatch`,
  `StartCampaignStage`, `ContinueMatch`, `Quit`) / `PlayUiStep` (`stageId`) / `PlayUiKey` /
  `PlayUiKeyStep`, `initPlayUiState`, `applyPlayUiDecks` (valid unlocked selections only),
  `isDeckLocked`/`hasPlayableDeck`, `deckSummaryLabel`/`deckOptionLabel`, page-count/clamp
  helpers for decks/collection/campaign, `routePlayUiControl`, and `routePlayUiKey`.
- `play_scene.hpp/.cpp`: `PlaySceneSnapshot.decks` captures project deck card/sideboard counts;
  `PlaySceneOptions.ui` carries the runtime UI state; `PlaySceneHitKind::RuntimeUi` and
  `PlaySceneHitTarget::{uiControl, uiValue}` carry toolkit hits; `buildPlayScene` renders the
  MainMenu (Start Match/Continue/Tutorial/Deck Select/Campaign/Collection/Settings/Quit as
  provided by progress, Start disabled with no unlocked decks; compact button spacing for up to
  eight rows; first-run onboarding hint while tutorial incomplete, EV-167), DeckSelect (locked
  rows disabled with `[locked]`), Campaign (5 stages/page with completed/available/locked state,
  rewards and Play/Replay/Locked; rows without a playable deck show disabled `No Deck`),
  Collection (8 cards/page with unlocked/locked state), Settings, Tutorial (4 lesson pages with
  Prev/Next/Done/Start Practice/Back, page indicator, Start Practice disabled with no unlocked
  deck, EV-167), and the toolkit-based Playing HUD (wrapped player counts, Menu/End Turn/Pass
  Priority, match-over New Match disabled with no unlocked decks / Main Menu, and a tutorial
  coach bar `Tutorial: <step copy>` + Exit replacing the notice region while practice is active;
  notices such as AI failures take precedence and the coach bar/Exit is suppressed while a
  mode/target picker overlay is open so picker modal hits never overlap) (hand/board cards and
  EV-153 picker overlays unchanged).
- Adapters: GUI Play passes `ViewportState.playUi` through `PlayView::render`, routes
  `RuntimeUi` hits through `routePlayUiControl` (StartMatch -> `restart` using
  `applyPlayUiDecks`, committing Playing only on success; Quit -> Design workspace; profile-only
  effects are defensively ignored because GUI Play keeps default profile-less progress), gates
  EndTurn/picker hits on Playing and the human seat, and applies `settings.qualityTier` to
  `RenderOptions::lighting`. EV-161: GUI `applyDuelAction` rejects non-human-turn actions with
  `not-human-turn`, auto-plays seat 1 with
  `chooseAiAction(..., playUi.settings.opponentAi)` (4096-action cap with `ai-action-limit`) until
  the human seat is to act or the match ends, and the Play panel shows “waiting for the AI
  opponent” when seat 1 is pending. EV-167: GUI `StartTutorialMatch` calls `restart` then
  `beginPlayUiTutorialPractice` on success; GUI `applyDuelAction` advances the coach on human
  PlayCard/EndTurn, moves `OpponentTurn -> Finish` when control returns for the human main phase
  (stack empty, human active; response-window priority does not finish the step), and calls
  `finishPlayUiTutorialPractice` when the match ends; `restart` resets an active step to
  PlayCard and preserves session-only completion. `voyabon-player` adds EV-158 player persistence: on load it
  opens a `PlayerStore` at the
  default per-user data root or `--data-dir` (rejecting roots inside the project) for the
  per-project profile/saves while the project tree (including optional `campaign.json`) remains
  read-only, populates `PlayUiProgress` (stats/collection/stages/locked decks/Continue), persists
  settings, deck selections, and optional opponent AI policy, creates campaign/normal matches with
  locked-deck guards, runs `runOpponentAi` for seat 1 after start/Continue/human actions (human
  input accepted only on seat 0), autosaves the `autosave` slot after each action sequence/start,
  applies progression/reward notices on match end
  (keeping the autosave if the profile write fails), shows notices on
  Campaign/MainMenu/match-over/Playing HUD, restores Continue only for a loadable in-progress
  save, and keeps `--smoke` pure/deterministic. It ignores SDL key repeat, routes the same controls
  and `routePlayUiKey` (Escape/R; R restarts the current campaign stage only while on Playing),
  clears stale hit geometry on Escape/R/quit, stops processing queued input on quit, gates
  non-RuntimeUi hits on Playing, commits Playing only on match creation/restore success, and
  applies the quality tier to renderer lighting. Runtime Settings renders Quality, HUD hints, AI
  difficulty (Easy/Normal/Hard), AI personality (Aggressive/Balanced/Defensive), and AI archetype
  (Aggro/Midrange/Control) option rows; EV-161 tests cover the new controls and adapter AI.
  EV-167 adds the tutorial flow: the player seeds completion from the profile, starts tutorial
  practice from the Tutorial screen with selected decks, runs the same human/AI rules path, skips
  autosave and match stats during practice, completes on match end or Done (persisting optional
  `progression.tutorial_completed`, omitted at default), exits via TutorialExit/Menu/Escape without
  completing, and keeps tutorial practice across R restarts.

**Boundaries and limits:** no new dependency, no GPU resource ownership in the toolkit, no
project/duel/replay format or checksum change in the renderer/UI layer, and no second mutation
path (all plays/match starts still go through `duel::applyAction`/`duel::createDuel` via the
adapters; player profile/save JSON is player-local data written by `PlayerStore` on the candidate
side, never project documents; profile JSON has no checksum while match-save checksum/fingerprint
are FNV-1a 64 integrity checks, not authentication). Settings are persisted by the player profile
(GUI Play remains session-only and the Settings copy says so); deck select covers the first two
deck slots and disables/guards locked decks;
Campaign/Collection screens are read-only views over progress; the windowed player uses one
`autosave` slot (named slots exist in `PlayerStore`); runtime controls are mouse/touch-only
(player keyboard: Escape/R, key repeat ignored, Android Back not mapped yet); the current Play
scene uses unlit card/fallback quads, so the quality setting flows to renderer lighting settings
rather than changing the fallback table look. Headless coverage lives in
`tests/play_scene_test.cpp` (`RuntimeUiToolkit.*`, `RuntimeUi.*` including profile/campaign/
collection/locked-deck screens, EV-161 Settings option rows/routing, and EV-167 `RuntimeUi.Tutorial*`
lesson/coach/picker-layout tests), `tests/player_test.cpp`
(profile/store/save/campaign progression plus `ProfileOpponentAiDefaultsAndValidates`,
`ProfileTutorialCompletionDefaultsAndValidates`, and
`OpponentAiRunsDeterministicallyUntilHumanTurn`), `tests/duel_test.cpp` (`AiPolicy.*`),
`tests/package_test.cpp` (campaign package copy/validation), `tests/api_test.cpp`
(schema bundle), `tests/fuzz_test.cpp` (campaign loader and profile including `opponent_ai` and
`tutorial_completed`), `tests/play_view_test.cpp`
(`PlayView.RendersRuntimeUiScreensDeterministically`, including quality-tier lighting
propagation and Tutorial/practice rendering), and `tests/gui_shell_test.cpp`
(`PlayUiState.RestartUsesSelectedDecksAndPreservesScreen`,
`PlayUiState.TutorialPracticeAdvancesCoachAndCompletes`, and
`PlayPickerState.OpponentAiAutoPlaysAfterHumanAction`).

## 19. Phase 8b activation plan (EV-170, 2026-12-31; M8b.0 complete EV-172, M8b.1 complete EV-173)

Phase 8b (runtime, scene, and authoring, including G-10/G-11) is active by EV-170 with fixed exit
criteria recorded in [`roadmap.md`](roadmap.md) Phase 8b and milestones M8b.0-M8b.5 in section 10.
M8b.0 (EV-172) and M8b.1 (EV-173) are complete ([`2d-runtime.md`](2d-runtime.md) §4.11/§4.12);
Phase 8b system research is recorded in EV-171 (with AI-first/token research in
[`ai-first-research.md`](ai-first-research.md)); M8b.2-M8b.5 are not started. The activation locks these boundaries before implementation:

- **Headless deterministic runtime:** a new SDL-free `voyabon-runtime` library (working name) owns
  entity/component scenes, stable IDs, transform hierarchy, prefabs, fixed-step ticks, seeded RNG,
  input actions, collision/physics, animation, tilemaps, particles, and audio events/commands.
  Gameplay state uses integer/fixed-point math only; floats are limited to read-only presentation
  snapshots/interpolation, editor chrome, and timing/profiling. Identical content/seed/inputs
  produce identical state checksums, and advancing N ticks is invariant to frame batching.
- **Presentation boundary:** `voyabon-render2d` remains presentation-only (SDL-free public headers);
  the runtime emits a read-only snapshot that a bridge turns into `DrawList` records. Dear ImGui
  stays the editor UI; the Phase 14 runtime UI toolkit stays game-content UI.
- **One typed-API mutation path:** scene/prefab and sprite/atlas/animation documents are canonical
  plaintext JSON format 1 under `scenes/`, `prefabs/`, `sprites/`, `atlases/`, and `animations/`,
  added through `voyabon-api` with schema, ETags, atomic writes, reference guards, package/sealed
  support, and CLI/MCP/service/GUI adapters. Existing card-project/replay/duel formats and
  deterministic outputs stay unchanged.
- **No new dependency:** reuse pinned SDL3 3.4.22 for windowed input/GPU/audio behind engine
  boundaries (audio device adapter links SDL only in windowed consumers); deterministic 2D physics
  and audio event handling live in-project. Any future dependency still needs a pinned URL + SHA256
  `URL_HASH` and license/notice updates.
- **Scope and safety:** no edits under `projects/` (use temporary fixtures in tests); platform
  breadth stays frozen (EV-142) with no web/console target and EV-139 mobile validation still
  deferred; G-10 live hot-reload/tuning validates before applying and rejects invalid changes with
  structured diagnostics without corrupting state; G-11 profiler/frame-debugger timing never enters
  deterministic state or checksums.

Milestones M8b.0 (headless scene model + fixed-step runtime, complete EV-172), M8b.1 (runtime
systems + 2D asset documents, complete EV-173), M8b.2 (typed API + authoring/editor +
play-in-editor), M8b.3 (standalone runtime player + packaging), M8b.4 (G-10/G-11), and M8b.5
(validation/docs) are delivered in order with their own
evidence; until a milestone lands, it is not claimed implemented.
