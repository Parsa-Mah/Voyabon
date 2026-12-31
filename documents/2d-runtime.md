# Voyabon 2D Runtime, Scene, and Authoring - Phase 8b Plan

**Status:** research phase recorded in EV-171 (2026-12-31); M8b.0 approved and delivered in
EV-172 (2026-12-31); M8b.1 approved and delivered in EV-173 (2026-12-31). Phase 8b remains active
by EV-170; M8b.2-M8b.5 are not started. Section 4 records the research and approved M8b.0/M8b.1
design (recommendations marked "proposed" were approved in EV-172/EV-173; exact delivered behavior
and deltas are in §4.11 and §4.12). Sections 5-7 remain research for later milestones (M8b.2+)
and do not claim implementation.

Research method: in-tree source/doc audit, general web and SearXNG searches, arXiv paper review,
GitHub repository/API survey with license inspection, and official engine/language documentation.
External projects are studied for concepts and design tradeoffs only; no external code, branded
identifiers, or style conventions are copied. Repositories with no clear license or a restrictive
license are reference-only (see the tables below).

Related documents:

- [`roadmap.md`](roadmap.md) - Phase 8b work items, fixed exit criteria, and dependencies.
- [`2d-renderer.md`](2d-renderer.md) - Phase 8a renderer and render2d presentation boundary.
- [`ai-first-research.md`](ai-first-research.md) - AI-first communication and token-efficiency
  research that constrains the authoring and API design below.
- [`engine-design.md`](engine-design.md) - architecture, typed API, and document contracts.
- [`AIWorkflow.md`](AIWorkflow.md) - EV-170 (Phase 8b activation), EV-171 (this research), and
  EV-172 (M8b.0 delivery).
- [`../AIHelper.md`](../AIHelper.md) - compact current-state map.

---

## 1. Purpose and scope

Phase 8b (EV-170) builds the deterministic 2D runtime, scene/authoring tier, standalone runtime
player, and G-10/G-11 tools on top of the Phase 8a renderer. This document covers research for:

- **M8b.0 (delivered EV-172):** headless `voyabon-runtime` scene model, stable IDs and deterministic
  iteration, transform hierarchy, scene/prefab JSON format 1, fixed-step runtime with RNG, input
  actions, and read-only presentation snapshot adapter.
- **M8b.1 (delivered EV-173):** action-event dispatch, deterministic fixed-point 2D
  collision/physics (`PhysicsWorld`, root-local transform contract, sequential-impulse solver),
  typed `sprites/`/`atlases/`/`animations/` format 1 documents with deterministic atlas packing
  and cache-path derivation, animation playback/events, tilemap component/snapshot bridge, CPU
  particles, audio command boundary (`NullAudioBackend` + optional SDL3 adapter), reference guards,
  headless tests and fuzz coverage.
- **M8b.2-M8b.5 (later):** typed API/authoring/editor integration, standalone runtime, G-10 hot
  reload/tuning, and G-11 profiler/frame debugger.
- Cross-cutting design constraints for AI-first authoring and token efficiency.

The EV-170 guardrails remain authoritative: deterministic integer/fixed-point gameplay state,
SDL-free headless runtime, presentation-only render2d, the typed API as the single mutation path,
no bundled `projects/` edits, no new dependency without the pinned-URL/SHA256/license process, and
frozen platform breadth.

---

## 2. What exists in-tree today (verified)

| Area | Current state | Implication for Phase 8b |
|---|---|---|
| Deterministic primitives (`src/core/`) | `Fixed` Q16.16 (checked add/sub/mul/div; `fromDecimal` rounds; `toString` rounds 4 decimals half away from zero; used by `voyabon-runtime` M8b.0 state, duel state remains plain integers), `SplitMix64` (with `state()` accessor), FNV-1a 64, JSON helpers, canonical sorted-key JSON via nlohmann, `isSafeFileId` | Adopted by M8b.0 runtime; use SplitMix64/FNV-1a for runtime RNG/checksums |
| Duel/replay (`src/duel/`, `src/replay/`) | Integer duel state, fixed-step tick, per-tick checksums, replay v7, checkpoints, `diagnose_replay` | Reuse the same determinism/checksum/replay discipline; do not touch duel rules or formats |
| Renderer (`src/render2d/`) | SDL-free `DrawList` (sprites/quads/text/lights), float presentation types, `Camera2D`, `NullDevice` deterministic hashes, `Renderer2D` | Runtime snapshot may use floats only at the presentation boundary; convert from fixed-point deterministically; keep DrawList builder separate from runtime state |
| Play/UI (`src/play/`) | Read-only `play_scene` snapshot/DrawList producer, `runtime_ui` toolkit, headless tests | Follow the snapshot + hit-target pattern; `play_scene` is card-specific, not the general runtime |
| Editor foundation (`src/editor/`) | Headless `DocumentSession` (tabs/dirty/ETag), `Command`/`CommandStack` (bounded undo/redo), ImGui-free | Scene authoring should use headless document/command models first, with GUI as an adapter |
| API (`src/api/`) | Typed `Client`, `describe()` manifest, canonical JSON writes, ETags, atomic bounded writes (4 MiB text/64 MiB binary), schema export bundle, package builder | New scene/prefab/2D docs follow existing conventions; M8b.0 model load/save is library-level, M8b.2 wires the typed API |
| Package/seal/reference scan | Package copies required `project.json`, `match_config.json`, `duel.json` plus optional `campaign.json` and `cards`/`decks`/`templates`/`assets` (skips `assets/.cache`); sealed set is `project.json`, `match_config.json`, `duel.json`, `campaign.json`, plus `cards`, `decks`, `templates`, `assets` (excluding `assets/.cache`); project index scans IDs/references | Add new docs additively to package/seal/index in M8b.2; keep existing project/duel/replay formats and outputs byte-identical |
| Tests/gates | 72 ctest, 870 GoogleTest cases (23 fuzz targets); headless tests by default; sanitizer/determinism/install gates; `voyabon-lfs-assets`; `voyabon-runtime-tests` (49 cases) plus runtime scene/prefab and M8b.1 asset/system fuzz targets in `voyabon-fuzz` (EV-172/EV-173) | Extend the cross-OS manifest and remaining runtime systems in M8b.2/M8b.5 |

Source anchors checked: `src/core/include/voyabon/fixed_point.hpp`, `types.hpp`, `rng.hpp`,
`hash.hpp`, `util.hpp`; `src/render2d/include/voyabon/render2d/draw_list.hpp`,
`types.hpp`, `camera.hpp`; `src/play/include/voyabon/play_scene.hpp`;
`src/editor/include/voyabon/editor.hpp`; `src/api/src/{api,cards,decks,index,package,internal.cpp}`;
`src/service/src/{project_seal,project_objects}.cpp`; `src/gui/src/editor_model.*`.

---

## 3. External project survey (concepts and licenses)

License facts below were checked from the repository API and/or the repository license files on
2026-12-31. License identifiers are reported as found; verify again before adopting any code.
**Adoption stance for all entries: reference-only for design study; no code copied. Adopting any
dependency or code requires the repo's pinned-URL+SHA256/license/notice process and a new EV.**

### 3.1 Deterministic simulation, fixed-point, and physics

| Project | License | Research value | Stance |
|---|---|---|---|
| [xpTURN/Klotho](https://github.com/xpTURN/Klotho) | Apache-2.0 | Deterministic rollback/lockstep framework; engine-agnostic core; 32.32 `FP64` fixed point; Xorshift128+; verified/predicted tick chains, snapshot/rollback, hash checks; ECS + physics | Study architecture/verification ladder; C# only |
| [renew-engine/renew](https://github.com/renew-engine/renew) | Apache-2.0 | Rust 2D/3D engine; Q47.16 fixed point on fixed timestep; bit-identical state across 5 targets in CI; JSON CLI + MCP; replay without GPU; physics, tile maps, animation, audio decoders | Closest full-scope peer; study verification matrix and API/replay ideas |
| [mrdav30/Gravitas](https://github.com/mrdav30/Gravitas) | MIT | Fixed-point 2D/3D physics; host owns fixed timestep; deterministic contact ordering/replay hashes, CCD; diagnostics | Study ordered spatial queries and replay hash design |
| [Bharath2/fx2d-physics-engine](https://github.com/Bharath2/fx2d-physics-engine) | BSD-3-Clause | C++20 deterministic 2D rigid bodies; SAT contacts, substepped XPBD, joints/motors; bitwise golden tests on Linux/macOS/Windows x86-64/ARM64 across GCC/Clang/MSVC; embeddable static lib | Study pipeline/SAT/XPBD and determinism test matrix (reference only) |
| [qiqian/ArcadeCollision](https://github.com/qiqian/ArcadeCollision) | MIT | Deterministic fixed-point 2D collision queries (shapes, manifolds, continuous casts, spatial queries); C#/C++ bit-parity; no rigid-body solver | Study quantized collision and sweep/cast design |
| [cathei/VolatilePhysics-FixedMath](https://github.com/cathei/VolatilePhysics-FixedMath) | zlib | Fixed-point fork of a networked 2D physics library; convex/circle shapes, discrete solve, raycasts, historical state; known gaps: no joints/CCD | Study stateless/safe-repositioning design and history queries |
| [Srekel/phyxed-2d](https://github.com/Srekel/phyxed-2d) | Public Domain / MIT (README) | Early fixed-point 2D physics engine; README collects classical references (SAT, clipping manifolds, sequential impulses, GJK) | Reference list only; incomplete |
| [smol-hu/plumb](https://github.com/smol-hu/plumb) | Apache-2.0 | Pure Q16.16 2D rigid bodies (rotating boxes/circles, Coulomb friction, stacking) with machine-checked overflow/panic/UB freedom, snapshot/restore, integer momentum proofs, 600-tick pyramid/5000-body demos | Key feasibility evidence for Q16.16 physics and explicit range/overflow invariants |
| [ext-sakamoro/ALICE-Physics](https://github.com/ext-sakamoro/ALICE-Physics) | Proprietary (README badge; LICENSE-Proprietary) | 128-bit fixed-point deterministic Rust physics; forkable snapshots, rollback, out-of-range detection, fixed-point rigid bodies/FEM/CFD | Reference-only; no code reuse (restrictive license) |
| [newton-physics/newton](https://github.com/newton-physics/newton) | Apache-2.0 | GPU physics determinism docs: sort contacts canonically after narrowphase, deterministic row reservation/solver ordering, tie-break with geometry fingerprints | Study canonical contact ordering and tie-breaking rules |
| [erincatto/box2d](https://github.com/erincatto/box2d) | MIT | Proven 2D rigid-body engine; determinism CI test hashes transforms/sleep steps; determinism article explains float traps (fast-math, FMA, trig) and threading-order hazards | Study algorithms/tests; float solver not copied; our state stays fixed-point |
| [slembcke/Chipmunk2D](https://github.com/slembcke/Chipmunk2D) | MIT | Lightweight 2D rigid-body library; shape/collision/solver concepts | Reference for shape/solver API completeness |
| [branc116/rigid-body-simulation-with-extended-position-based-dynamics](https://github.com/branc116/rigid-body-simulation-with-extended-position-based-dynamics) | Check before any reuse | Reimplementation of the Müller et al. XPBD rigid-body paper (contacts/joints) | Reference for XPBD implementation planning only |
| [patricklbell/xpbd](https://github.com/patricklbell/xpbd) | Check before any reuse | XPBD real-time physics library | Optional reference |

### 3.2 ECS, scenes, serialization, input, and tooling

| Project / source | License | Research value | Stance |
|---|---|---|---|
| [skypjack/entt](https://github.com/skypjack/entt) | MIT | Mature C++ ECS; sparse-set storage and views; iteration/storage order matters for determinism | Study storage/query API; no dependency planned |
| [SanderMertens/flecs](https://github.com/SanderMertens/flecs) | MIT (GitHub API reports NOASSERTION) | C/C++ ECS with archetype/table model, queries, relationships | Study relationship/hierarchy and storage tradeoffs |
| [bevyengine/bevy](https://github.com/bevyengine/bevy) | Apache-2.0 (GitHub API) | ECS tables vs sparse sets; query iteration order explicitly not guaranteed; reflected scene serialization (`.scn`/`.scn.ron`); hot reload | Study storage tradeoffs, scene/serialization, hot-reload semantics; deterministic code must sort explicitly |
| [godotengine/godot](https://github.com/godotengine/godot) | MIT | `.tscn` text scene format (five ordered sections, external/internal resources, UID strings, defaults omitted), `InputMap` actions/events/deadzones, sprite frames/animations, physics tick/interpolation docs | Study format/UX conventions; no code or branded names copied |
| [esengine/estella](https://github.com/esengine/estella) / [jmorton06/Lumos](https://github.com/jmorton06/Lumos) / [Arakuma-Studio/JasperEngine](https://github.com/Arakuma-Studio/JasperEngine) | Apache-2.0 / MIT / MIT | C++/web engines with scene/entity editors; check their editor/play-mode/asset patterns if needed | Optional broad survey; not required for M8b.0 |
| [mapeditor/tiled](https://github.com/mapeditor/tiled) | Tiled app GPL; `libtiled` BSD-2-Clause (see `COPYING`); JSON format docs | JSON map format: tile layers as GID arrays, finite vs infinite chunked maps, tileset/tile animation, object groups with shapes, layers/offsets | Study format concepts only; do not copy GPL source |
| [deepnight/ldtk](https://github.com/deepnight/ldtk) | MIT | JSON-first 2D level editor; project defs + levels + layers; entity instances/fields, IntGrid/AutoLayer/Tiles layers, JSON schema; external level files | Study JSON schema/editor model concepts |
| [megamarc/Tilengine](https://github.com/megamarc/Tilengine) | MPL-2.0 | 2D tilemap/sprite/palette engine with scanline raster effects | Optional tilemap engine reference |
| [CedricGuillemet/ImGuizmo](https://github.com/CedricGuillemet/ImGuizmo) | MIT | Immediate-mode transform gizmo for Dear ImGui | Study gizmo interaction/math; own implementation preferred, dependency optional |
| [jkuhlmann/gainput](https://github.com/jkuhlmann/gainput) | MIT (archived 2021) | Cross-platform input library: device buttons mapped to user buttons, remapping | Study input mapping/device abstraction; SDL3 is already our platform input |
| [Apokryphos/input_lib](https://github.com/Apokryphos/input_lib) | No license found | Action map/device concept | Reference only (no code reuse) |

### 3.3 Fixed-point/atlas/audio/profiler utilities

| Project | License | Research value | Stance |
|---|---|---|---|
| [MikeLankamp/fpm](https://github.com/MikeLankamp/fpm) | MIT | Header-only C++ fixed-point math; guarded float conversions; trig/log/pow/sqrt tradeoffs | Study trig/rounding/range design; no dependency planned |
| [arturbac/fixed_math](https://github.com/arturbac/fixed_math) | BSL-1.0 | C++23 fixed-point 48.16 library | Study 64-bit fixed-point and C++23 ergonomics |
| [chinedufn/rectangle-pack](https://github.com/chinedufn/rectangle-pack) | Apache-2.0 | Deterministic general rectangle/bin packer | Study deterministic tie-breaking/packing |
| [WoozyMasta/atlasforge](https://github.com/WoozyMasta/atlasforge) | MIT | Deterministic MaxRects 2D atlas packing with JSON metadata | Study MaxRects determinism/layout metadata |
| `stb_rect_pack.h`, `stb_vorbis.c` in pinned stb `6b5799ba` | Public domain / MIT | Already in the pinned stb source tree (currently only `stb_image`/`stb_image_write` are compiled/noticed); rectangle packing and Ogg Vorbis decoding available without a new dependency | Candidate in-project use; update `THIRD_PARTY_NOTICES.md` and tests if compiled |
| [mackron/miniaudio](https://github.com/mackron/miniaudio) | Public Domain or MIT-0 (dual) | Single-file audio device/decoder/mixer library | Optional alternative; new dependency if adopted |
| SDL3 (already pinned `3.4.22`) | zlib | `SDL_AudioStream`, logical devices, stream mixing, `SDL_LoadWAV`, uncompressed PCM; no built-in compressed decoders | Primary audio device boundary; no new dependency |
| [libsdl-org/SDL_mixer](https://github.com/libsdl-org/SDL_mixer) | zlib | SDL3_mixer: decoding many formats, mixing, DSP effects, positional audio; new library | Candidate only if compressed formats/mixing exceed in-project needs; would need pin/license update |
| [wolfpld/tracy](https://github.com/wolfpld/tracy) | BSD-3-Clause | Frame profiler with CPU/GPU scopes, locks, memory, trace export, remote GUI | Study profiling model; heavy separate GUI/tool, not planned as dependency |
| [Celtoys/Remotery](https://github.com/Celtoys/Remotery) | Apache-2.0 | Single-file realtime CPU/GPU profiler with remote web viewer | Optional reference; implement lightweight in-project profiler |
| [guillaumeblanc/ozz-animation](https://github.com/guillaumeblanc/ozz-animation) | MIT | Skeletal animation runtime/toolset | Not needed for sprite/property animation in Phase 8b; reference only |
| [EsotericSoftware/spine-runtimes](https://github.com/EsotericSoftware/spine-runtimes) | Spine Runtimes License Agreement (commercial/restrictive terms) | 2D skeletal animation runtimes | Not adopted; restrictive license and out of current scope |

### 3.4 Official documentation sources used

- Godot: `.tscn` file format (`_sources/engine_details/file_formats/tscn.rst.txt`), `InputMap`,
  `SpriteFrames`/`AnimatedSprite2D`, 2D physics interpolation, `CPUParticles2D`/particle materials,
  profiler.
- Unity manual: YAML prefab serialization (`PrefabInstance`, modification/override blocks,
  nested prefabs/variants), Input System action maps/control schemes, Frame Debugger, profiler.
- Open Engine prefabs docs (<https://openengine.dev/docs/assets/prefabs>): single-root prefab,
  instance reference + overrides, nesting/variants.
- Tiled JSON Map Format 1.12.2 (<https://doc.mapeditor.org/en/stable/reference/json-map-format/>);
  LDtk JSON docs (<https://ldtk.io/docs/game-dev/json-overview/> and deepnight/ldtk schema);
  Bevy scenes/query docs; EnTT/Flecs docs; SDL3 `SDL_audio.h` and `SDL3_mixer` docs; Box2D
  simulation/determinism docs; Newton determinism docs.
- `github.com` repository metadata and READMEs/licenses listed above.

---

## 4. M8b.0 research and approved design (implemented, EV-172)

### 4.1 Numeric model

**Evidence gathered:**

- Existing `core::Fixed` is Q16.16 (`int32` backing, range ±32768, resolution 1/65536, checked
  operations that return errors instead of wrapping, `mul`/`div` truncation toward zero),
  unused by production state at EV-171 research time and now used by `voyabon-runtime` (EV-172).
  Its tests pin rounding/overflow/division semantics; `toString` now rounds the 4 fractional
  digits half away from zero so canonical decimal strings round-trip without value drift.
- Fixed-point formats in surveyed projects vary: Q16.16 (`plumb`, proving rigid-body stacking and
  absence of overflow with range invariants), Q48.16/64-bit (`Photon Quantum` Q48.16, `renew`
  Q47.16, `arturbac/fixed_math`), 32.32 64-bit (`Klotho` FP64; Metaplay recommends F64 32.32 by
  default for range/precision), and 128-bit (`ALICE-Physics` proprietary). The tradeoff is range/
  precision versus multiplication cost and overflow handling.
- Box2D's 2024 determinism article notes floats can be deterministic if fast-math/FMA/trig/thread
  order are tightly controlled, but warns these are fragile; fixed-point remains the simpler
  cross-platform guarantee and matches Voyabon's no-float-in-state rule.
- `core::Fixed` already has a documented place "for future fractional state"; introducing a new
  numeric type would duplicate semantics and tests.

**Recommendation (proposed):**

- Use `core::Fixed` Q16.16 as the runtime's fractional scalar type for all gameplay state:
  positions/velocities/scales, camera-independent scene transforms, input axis values, timers
  expressed in ticks rather than floats, physics parameters after validation.
- Keep multiplication/division in 64-bit intermediates with checked overflow; define runtime
  failure behavior explicitly: validation rejects out-of-range authored values; system arithmetic
  returns a structured `runtime-overflow` error to the step caller rather than wrapping or
  silently clamping (mirrors `Fixed`/`plumb` invariants). No `float`/`double` in `voyabon-runtime`
  gameplay state or JSON documents.
- Validate all document numeric bounds at load (e.g., position/scale within a documented safe
  range) and bound entity/counters so checks are testable.
- Rotation: store as a Q16.16 angle in **turns** (`1.0` = full turn; normalized to `[0, 1)` on
  load/assignment), because it wraps trivially and maps to a binary-angle table. Provide a
  deterministic fixed-point sine/cosine (quarter-wave Q16.16 table with integer interpolation, or
  a fixed-iteration CORDIC implemented in-project; pin the choice with unit values such as
  90°/30°/45° and cross-compiler output). No `std::sin/cos` in runtime state or snapshots that
  affect state checksums.
- Document numeric fields in JSON as decimal strings parsed with `Fixed::fromDecimal` and rendered
  with existing canonical `Fixed::toString()` (4 fractional digits), rejecting JSON floating-point
  numbers. This preserves exact, byte-stable round-trips and avoids JSON parse of floats into
  state. (Integer counters remain JSON integers.)

Open alternative: Q32.32/Q48.16 (more precision/range, 64-bit storage, larger tools/JSON cost).
It is not recommended for M8b.0 because Q16.16 is already tested and no current 2D scene needs
coordinates outside ±32768; if physics profiling proves Q16.16 insufficient, change the runtime
numeric abstraction behind a versioned EV before M8b.1 rather than changing document bytes later.

### 4.2 World, entities, components, and deterministic iteration

**Evidence gathered:**

- Bevy query documentation states iteration order is not guaranteed; `bevy_ggrs` lists
  non-deterministic query iteration as a determinism pitfall; Unity DOTS discussions report the
  same and recommend stable IDs/sorted queries.
- Bevy's storage guidance: tables are cache-friendly for frequent queries but moving entities
  between archetypes copies data; sparse sets are better for frequent add/remove but slower to
  query. The 2026 paper "The Essence of Entity Component System" formalizes archetype ECS and
  compares data layouts in a tower-defense simulation, finding archetype cache efficiency good for
  frame stability, while emphasizing implementation-dependent semantics.
- Box2D and Newton determinism docs show ordering effects from pools, contacts, and parallel
  reductions; Box2D's own tests hash sleeping steps and transforms to catch ordering drift.
- The existing codebase uses plain data structs + deterministic sorted vectors/maps, not an ECS
  framework; Phase 8b exit criteria require deterministic iteration and stable IDs.

**Recommendation (proposed):**

- Start with a small, explicit **typed component registry** over typed sparse-set storage in
  `voyabon-runtime` (no third-party ECS):
  - `EntityId` is a monotonically increasing `uint32_t` assigned on spawn, never recycled within
    a runtime (optional free-list recycling is explicitly avoided so entity identity/order is
    stable across save/restore and replays). A separate `EntityKey` string (document-local ID or
    `instanceId/entityId` for prefab instances) is retained for stable references/debugging;
    runtime numeric IDs are a deterministic function of spawn/expansion order.
  - Components are C++ structs with explicit `toJSON`/`fromJSON` and a closed registry of
    supported names; adding a component requires code, schema, and tests (no reflection/scripts).
  - Typed component pools keyed by `EntityId`; world queries iterate results in **ascending
    `EntityId` order** (documented API contract), independent of storage layout. Systems never
    iterate raw hash maps. Internal caches use sorted vectors or ordered maps.
  - Spawn order during scene load is canonical: scene-owned entities sorted by document `id`,
    then prefab instances sorted by instance `id` with each prefab's entities sorted by prefab
    entity `id`; expansion order is documented and tested.
  - Systems mutate state through the world API; no component pointers survive structural
    changes. Bounds cap entity/component counts to keep memory/iteration bounded.
- Defer archetype ECS optimization until profiling shows query cost matters. If adopted later,
  its API must preserve the ascending-`EntityId` iteration contract and deterministic
  add/remove order; changing storage must not change state checksums or serialized bytes.
- Reserve structural change queues only if needed; M8b.0 may apply spawn/despawn immediately in a
  deterministic order after the tick system pass.

### 4.3 Transform hierarchy

**Evidence gathered:**

- Scene-graph references: world transform = parent world × local transform; parents must be
  resolved before children; local-first hierarchy (Godot 2D interpolation docs also interpolate
  local transforms then propagate to children).
- Existing `render2d::Mat3` uses rows/columns with `matrix * point`, `Camera2D` uses floats; we
  must not import floats into runtime state.

**Recommendation (proposed):**

- Component `Transform2D { position: Vec2Fixed, rotation_turns: Fixed, scale: Vec2Fixed }`
  (defaults `0,0 / 0 / 1,1`); hierarchy parent stored as an entity relationship (single parent,
  ordered children implicit by sorted EntityId; no child-order field in v1).
- World transform computed as `parentWorld * local` using fixed-point affine composition
  (`Mat2x3Fixed` with translation/rotation/scale; no shear). Resolve in deterministic
  parents-before-children order (topological/DFS by sorted roots and sorted child IDs) after
  mutations or on demand, with a dirty flag cache. Cycles, self-parenting, and missing parents are
  validation errors at load and rejected by runtime parent setters.
- Rotation interpolation/multiplication uses deterministic fixed-point trig as in §4.1. Tests pin
  exact world matrices/checksums for nested translation/rotation/scale, negative scale, deep
  chains, cycle rejection, and dirty-cache invalidation.

### 4.4 Scene/prefab format 1 (proposed)

Design influences: Godot `.tscn` (human-readable versioned text, ordered sections, UID/stable
IDs, defaults omitted), Unity YAML prefabs (instance references prefab + modification/override
list), Open Engine prefab docs (prefab = single root; instance = reference + overrides; nesting/
variants separate features), Bevy scenes (reflection-based serialization, human-readable vs
binary), and existing Voyabon conventions (`format_version`, safe lowercase IDs, canonical
sorted-key JSON via nlohmann, one document per entity, `cards|decks|templates/<id>.json`).

**Recommended paths:** `scenes/<id>.json`, `prefabs/<id>.json` (matching the Phase 8b locked
document paths). File schema kind names: `scene`, `prefab` (exported through the typed API in
M8b.2; model-level validation/schema helpers may live in `voyabon-runtime` in M8b.0).

**Scene format 1 sketch:**

```json
{
  "entities": [
    {
      "components": {
        "quad": {
          "blend": "alpha",
          "color": "#ffffff",
          "layer": 0,
          "material": "unlit",
          "order": 0,
          "size": { "x": "16.0000", "y": "16.0000" }
        },
        "transform": {
          "position": { "x": "0.0000", "y": "0.0000" },
          "rotation": "0.0000",
          "scale": { "x": "1.0000", "y": "1.0000" }
        }
      },
      "id": "root",
      "name": "Root"
    }
  ],
  "format_version": 1,
  "id": "main",
  "name": "Main Scene",
  "prefab_instances": [
    {
      "id": "crate_1",
      "overrides": [
        {
          "entity": "root",
          "path": "/transform/position/x",
          "value": "24.0000"
        }
      ],
      "parent": "root",
      "prefab": "crate"
    }
  ]
}
```

**Prefab format 1:** same header/entities shape, `kind`-independent (`prefabs/<id>.json`), with
**exactly one root entity** (an entity with no `parent`); all other entities form a tree under
it. Prefabs do not contain `prefab_instances` in format 1: nested prefabs/variants are deferred
and rejected with `unsupported-nested-prefab` (clear error; revisit with a format-version/EV
decision when authoring needs it). This keeps override resolution unambiguous and bounded.

**Rules (proposed):**

- Top-level required: `format_version` (integer `1`), `id` (safe id, lowercase `[a-z0-9._-]`, max
  64), `name` (bounded single-line display name), `entities` (array; scene may be empty; prefab
  non-empty with one root). `prefab_instances` optional array (scene only).
- Entity object: required `id` (unique safe id within its document; can be a stable authored id
  like `player`/`crate_body`), optional `name` (bounded display name; omitted when equal to `id`),
  optional `parent` (entity id in same document), optional `components` object. Unknown
  top-level/entity/component fields are rejected unless explicitly allowed? Follow existing
  schema convention `additionalProperties: true` vs strict loader: loaders validate known fields
  and reject unknown component names; recommend rejecting unknown component names and malformed
  structures, tolerating no extraneous behavior. (Decide strict `additionalProperties: false` for
  new docs in schema; existing schemas use true. Recommendation: strict on component registry and
  structural fields; unknown component names rejected.)
- Components in M8b.0: `transform` (optional; identity default; fields position/rotation/scale
  as decimal strings; rotation turns normalized canonical) and `quad` (optional minimal render
  primitive: `size` positive decimal strings, `color` `#RRGGBB`/`#RRGGBBAA`, `material` enum
  `unlit|masked|lit|translucent`, `blend` enum `alpha|additive|opaque`, `layer` uint32, `order`
  int32, `y_sort` bool; defaults omitted canonically). M8b.1 adds `sprite`/`animation`/collider/
  body/tilemap/particle/audio/etc. Unknown components are errors, not silently preserved.
- Prefab instance object: required `id` (safe instance id unique within scene/instance
  namespace; bounds), `prefab` (safe prefab document id reference; resolved/validated by the
  typed API in M8b.2, by a loader callback/model in M8b.0), optional `parent` (scene entity id
  that becomes parent of the prefab root; may be omitted for scene root), optional `overrides`
  array. Instance root keeps prefab root's local transform unless overridden; parent attachment
  composes with the prefab root's transform.
- Override object: required `entity` (prefab-local entity id), `path` (JSON Pointer-like path
  starting `/` into that entity's component tree, e.g. `/transform/position/x` or `/quad/color`),
  `value` (typed JSON scalar/object matching the existing field shape). Only existing
  components/fields may be overridden in format 1; adding/removing components or entities and
  reparenting internal entities are rejected. Overrides are applied in canonical order after
  prefab instantiation; duplicate `(entity,path)` entries and unknown targets/paths are
  validation errors (`invalid-override-path`, `unknown-override-target`, `duplicate-override`).
  Overrides remain overrides even if equal to the current prefab value (preserves author intent,
  as noted in prefab-override references). Prefab root `parent`/entity `parent` cannot be
  overridden through `path` (use instance `parent`).
- Canonical JSON: sorted object keys via nlohmann, 2-space indent + trailing newline (matching
  existing project documents), arrays in canonical order on save (entities by `id`, instances by
  `id`, overrides by `(entity, path)`), omitted default-valued optional fields, no timestamps,
  no floating-point numbers. Loader accepts any array order, rejects duplicate IDs, and
  serializer emits canonical order so `parse(dump(canonical)) == canonical` bytes.
- Bounds (initial proposal): max 4,096 entities per scene/prefab, 1,024 prefab instances per
  scene, depth 64, 4,096 overrides per instance, 64-char IDs, 256-byte display names, bounded
  component values; align with sealed-project file caps (4 MiB text write cap).
- Stable runtime identity: expanded prefab entities receive a stable key `instanceId/entityId`
  (or plain document entity id for scene-owned entities); runtime `EntityId` assignment follows
  the deterministic expansion order in §4.2. Snapshot/debug output includes both.

**Validation/error contract:** structured `core::ErrorRecord` codes (`missing-required-field`,
`invalid-type`, `unsupported-format-version`, `invalid-id`, `duplicate-id`, `unknown-prefab`,
`unknown-component`, `unknown-override-target`, `invalid-override-path`, `duplicate-override`,
`parent-cycle`, `prefab-cycle` later, `out-of-range`, `invalid-value`), with `field`/path context.
Deterministic error ordering (document order then canonical path). Model API load/save functions
return expected/error without touching the filesystem in M8b.0; M8b.2 wraps project IO/atomic
writes/ETags/package/sealed/adapters.

### 4.5 Fixed-step loop, scheduler, and state checksums

**Evidence gathered:**

- Glenn Fiedler's "Fix Your Timestep!" uses an accumulator to consume time in fixed `dt` steps,
  separates simulation from rendering, and warns about the spiral of death when catch-up steps
  are unbounded; interpolation blends previous/current states by the leftover fraction.
- Jakub Tomsu's fixed-timestep/input article recommends one fixed tick for gameplay+physics,
  polling input at tick time into a per-tick snapshot, a double-buffered previous/current state
  for interpolation, and notes using 64-bit integer nanoseconds avoids float accumulator drift.
- Godot 2D physics interpolation docs: physics tick default 60 Hz; interpolation uses local
  transforms in 2D; gameplay should run on physics ticks, not render frames.
- Existing Voyabon duel/replay uses a tick counter, per-tick checksums, and FNV-1a 64 as a
  deterministic identifier/checksum (not tamper-proof).

**Recommendation (proposed):**

- Define `kRuntimeTicksPerSecond = 60` as a compile-time constant for M8b.0 (same default as
  Godot/typical fixed-step); a tick is the atomic simulation step. Document/format changes if a
  configurable rate is ever needed. State stores `tickCount` (`uint64_t`), seeded `SplitMix64`
  state, entities/components, and pending input/action state as applicable.
- `World::step()` advances exactly one tick. Runtime API offers `step(InputFrame)` and
  `advance(count, InputFrame)`; `advance(n)` loops `step()` and is tested to produce identical
  checksums to n individual steps (tick-batching invariance). No real-time clock inside
  `voyabon-runtime`.
- Presentation/window adapters own real time: use an integer rational accumulator (avoid float
  drift): accumulate elapsed nanoseconds scaled by 60 (`scaled += elapsedNs * 60`), consume
  `1e9` per tick (`steps = scaled / 1e9`, `scaled %= 1e9`), clamp max steps per frame (e.g., 4 or
  8) to avoid the spiral of death, keep remainder for interpolation; leftover fraction is
  presentation-only. The adapter lives outside deterministic runtime state and is headless
  testable with synthetic elapsed values.
- System order is fixed and documented per tick (M8b.0: input snapshot/action state → runtime
  system passes in fixed order → transform resolution if dirty; M8b.1 inserts physics/animation/
  tilemap/particle systems at fixed phases). Systems are internal C++ registrations, not
  data-driven scripts; no public plugin/scripting system in Phase 8b.
- Seeded RNG: `SplitMix64` seeded from a runtime seed (initialized on scene start/creation;
  seed is recorded in state/checksum). All runtime randomness uses this stream or deterministic
  per-entity derived streams (documented derivation); never `std::random_device`/time.
- `stateChecksum()` hashes a canonical byte encoding of the complete deterministic state:
  schema/logic version, tick count, PRNG state, entity IDs/parents, component fields in canonical
  order, and any queued deterministic state. Tests pin golden checksums and compare across
  repeated runs, tick batching, save/restore, and (later) cross-compiler/architectures. Checksums
  are integrity/identity (FNV-1a 64), not security authentication.

### 4.6 Input-action mapping

**Evidence gathered:**

- Godot `InputMap` maps named actions to events, supports multiple events per action, an
  `InputEventAction` value, and a per-action deadzone (default 0.2).
- Unity Input System action maps group actions/control bindings/control schemes; input needs
  device-aware polling/edge handling. Jakub Tomsu's article notes input must be sampled at tick
  time (a per-tick input state rather than event queue in gameplay) to stay deterministic.
- Existing `play_interaction`/`play_ui` route pointer/key input into deterministic state
  transitions; SDL3 is the windowed input source and the windowed GUI/player adapters own OS
  input polling (`voyabon-platform` remains the filesystem/socket/process portability layer, not
  an input layer).

**Recommendation (proposed):**

- `voyabon-runtime` owns a headless input model: `InputControl` identifies device kind
  (`keyboard`, `mouse_button`, `mouse_axis`, `gamepad_button`, `gamepad_axis`, ...), device index,
  and control code (stable integers; windowed adapter maps SDL3 scancode/button/axis into these).
  Values are button bools or axis `Fixed` normalized to `[-1, 1]`.
- `ActionMap` defines named digital/axis actions (safe id names) with a bounded list of bindings
  (control + optional scale/sign + optional deadzone override). Per tick, an `InputFrame` (raw
  control values from adapter or test) is evaluated into action values deterministically:
  digital = any bound control pressed; axis = sum of scaled values clamped to `[-1,1]`, deadzone
  applied in fixed-point (`|v| <= dz` -> 0, else rescaled), deterministic rounding; multiple
  bindings evaluated in sorted binding order. `ActionState` tracks previous/current digital
  values for `pressed`/`released`/`held` edges, evaluated once per tick. No floats in action
  values/state.
- M8b.0 provides the in-memory model/evaluator and tests (bindings, deadzone, multiple controls,
  edge transitions across ticks, missing devices = neutral, determinism). **Persistence** of an
  input map as a project document is not part of the locked document-path set (`scenes/`,
  `prefabs/`, `sprites/`, `atlases/`, `animations/`); leave action maps programmatic in M8b.0 and
  decide a project document/rebinding design (likely with G-17 accessibility) under a new EV.
  No OS polling in `voyabon-runtime`; the SDL3 windowed adapter samples at tick boundaries so a
  tick sees one deterministic input frame.

### 4.7 Read-only presentation snapshot and render2d adapter

**Evidence gathered:**

- `render2d::DrawList` is per-frame presentation only; `QuadDraw` supports rect/color/layer/
  order/y-sort/material/blend, `SpriteDraw` adds texture/source/pivot/rotation; `NullDevice`
  captures deterministic hashes; `play_scene` builds a read-only snapshot from duel state and
  writes a DrawList without mutating game state.
- Floats are allowed in presentation; fixed-point `backing / 65536.0` conversion is exact for
  Q16.16 values within float's exact range and is never fed back into state.

**Recommendation (proposed):**

- `voyabon-runtime` exposes a `SceneSnapshot` value type: tick, interpolation alpha (optional
  presentation field), ordered drawable items containing resolved world transform (fixed-point
  or snapshot-float copy), `Quad`/future visual data, entity stable ID/numeric ID, and maybe
  camera-independent layer/order. Snapshot construction performs no mutation.
- A separate bridge (working target `voyabon-runtime-render2d`, or a clearly separated adapter
  target/module) converts snapshot items into `render2d::DrawList` records using a caller-supplied
  `render2d::Camera2D` in M8b.0 (camera component/authoring later). Convert fixed→float only here;
  use exact scale conversion; preserve deterministic item order (sorted entity ID, then
  layer/order semantics handled by DrawList). `Quad` items map to `QuadDraw`. World translation,
  scale, and rotation: `QuadDraw` is axis-aligned, so M8b.0 either uses unrotated quads (rotation
  component still simulated/tested in snapshot) or converts rotated quads to `SpriteDraw` with an
  invalid texture? Recommendation: keep `QuadDraw` for unrotated quads and document rotation
  support starts with M8b.1 sprites; snapshot still exposes rotation for future. Add a test
  locking this limitation.
- Tests feed snapshot + DrawList through `NullDevice`/`Renderer2D` and pin deterministic
  `DrawList`/vertex hashes; assert runtime state checksum unchanged before/after snapshot/build.
  No SDL/ImGui dependency in `voyabon-runtime` or the bridge.

### 4.8 Module/target layout (delivered; see §4.11)

```
src/runtime/
  include/voyabon/runtime/
    fixed_math.hpp        // runtime fixed-point helpers, angle/trig (or extend core Fixed)
    entity.hpp            // EntityId, component registry, World, deterministic queries
    transform.hpp         // Transform2D, hierarchy resolve/cache
    scene_document.hpp    // Scene/Prefab models, format 1 load/save/validation
    runtime.hpp           // SceneRuntime/step/advance/scheduler, seed, stateChecksum
    input.hpp             // InputFrame/ActionMap/ActionState
    snapshot.hpp          // read-only SceneSnapshot + drawable records
  src/                    // SDL-free implementation
  src/render2d_bridge.cpp // separate voyabon-runtime-render2d target
```

- Library target `voyabon-runtime` links `voyabon-core` only (no SDL, no ImGui, no render2d).
  The snapshot→DrawList adapter is a separate small target (working name
  `voyabon-runtime-render2d`) linking `voyabon-runtime` + `voyabon-render2d`; both are SDL-free
  and headless. Tests: `voyabon-runtime-tests` (models/checksums/validation/round-trips) and
  adapter tests (can live in same binary if target/link permits, or a second test target; adding a
  test target changes ctest count—record in status/EV).
- No changes to `voyabon-play-scene` or `voyabon-player` in M8b.0. M8b.1+ adds components and
  authoring; M8b.2 wires typed API/package/seal/editor/GUI; M8b.3 adds standalone runtime.

### 4.9 M8b.0 test plan (delivered, EV-172)

- Unit tests: Fixed/trig values (exact quarter-turn/period values, add/mul overflow errors),
  entity spawn/despawn/query order, component add/remove/round-trip, hierarchy cycles/missing
  parent, transform composition, prefab expansion/overrides (valid/invalid paths/duplicates),
  input action combination/deadzone/edges, step/advance batching invariance, seed determinism,
  state checksum contents/sensitivity, snapshot immutability, DrawList null-device hash.
- Golden byte tests: canonical scene/prefab JSON load→save byte-identical; explicit schema
  validation errors and deterministic ordering; malformed inputs fuzzed in `voyabon-fuzz` or a
  runtime fuzz target (new fuzz target changes status count—decide at implementation).
- Cross-compiler/architecture: compile runtime tests under existing sanitizer/determinism gates;
  consider adding a runtime checksum entry to the cross-OS manifest in M8b.5 (and ensure no
  floats in checksum path).
- Performance guardrails: entity/component iteration and transform resolve budgets for typical
  scenes (e.g., 1,000-2,000 entities) without brittle timing assertions; benchmark headless.

### 4.10 Open questions (approved in EV-172 for M8b.0 coding)

1. Confirm Q16.16 `core::Fixed` for runtime state and decimal-string canonical JSON fields
   (versus Q32.32/Q48.16 or integer backing fields).
2. Confirm rotation as Q16.16 turns + committed deterministic trig table/CORDIC (versus radians
   or another angle unit).
3. Confirm sparse-set typed pools + sorted EntityId queries (versus archetype ECS now).
4. Confirm the scene/prefab format 1 shape, especially non-nested prefabs in format 1 and
   override paths as JSON-Pointer-like strings into existing component fields.
5. Confirm the minimal M8b.0 `quad` component and snapshot bridge target split
   (`voyabon-runtime` + `voyabon-runtime-render2d`).
6. Confirm no input-map project document in M8b.0 (programmatic action map only).

All six recommendations were approved by the user instruction "lets do m8b.0" (recorded in EV-172).

### 4.11 M8b.0 implementation record (EV-172)

**Delivered files/targets:** `src/runtime/include/voyabon/runtime/{fixed_math,transform,entity,input,scene_document,snapshot,runtime,render2d_bridge}.hpp`; implementation under `src/runtime/src/`; CMake adds SDL-free `voyabon-runtime` (links `voyabon-core` only) and separate SDL-free `voyabon-runtime-render2d` (links `voyabon-runtime` + `voyabon-render2d`). Headless test target `voyabon-runtime-tests` (31 GoogleTest cases, ctest `voyabon-runtime`) covers fixed-point trig/rounding/overflow, world/stable IDs/sparse-set queries, transform hierarchy/cache/overflow, scene/prefab canonical JSON + validation codes + override canonicalization, prefab references/lookup-once validation/expansion/overrides/early entity-cap rejection, input frames/maps/edges/deadzones, step/advance batching invariance and atomic failed-tick rollback, seed/RNG/checksum sensitivity (incl. entity-ID allocator and action-map definitions), pinned golden checksum + `NullDevice` vertex/index hashes, fixed-step accumulator, snapshot immutability/ordering/zero-scale skip + render2d hashes, a 2,000-entity guardrail, and a malformed-document mutation loop. One deterministic `Fuzz` target (`RuntimeSceneAndPrefabDocuments`) was added to `voyabon-fuzz` (fuzz targets 21 -> 22) and also exercises `validateSceneReferences`/`expandScene`/`SceneRuntime::fromScene` with an in-memory prefab lookup on accepted documents. No `projects/` files, dependencies, API/package/seal/editor/GUI/play-scene/player code, or existing card/duel/replay/project formats changed.

**Implemented details and decisions:**
- **Numeric/trig:** `core::Fixed` Q16.16 decimal-string JSON fields (JSON floats rejected); canonical `toString` rounds 4 fractional digits half away from zero (so `"0.2"`/`"0.2556"`/`"0.9999"` and normalized rotations round-trip without value drift) and keeps the unique max backing parseable; rotation in normalized turns; committed 257-entry quarter-wave sine table with integer interpolation (exact quarter/period values, 45°/30°/60° within ±2 Q16.16 units); checked arithmetic returns `runtime-overflow`; document/runtime coordinate bound ±1024 whole units (sizes `(0, 1024]`). `core::SplitMix64` gained a read-only `state()` accessor for checksums.
- **World/hierarchy:** monotonic non-recycled `EntityId` (first ID 1; 4,096 alive cap; 65,536 ID ceiling), entity keys (max 129 bytes for `instanceId/entityId`), typed sparse-set `transform`/`quad` pools with ascending-`EntityId` query order, single-parent hierarchy (max depth 64) with cycle/self/missing-parent rejection, despawn clears children's parent links, rotation normalized on set, `Mat2x3Fixed` parent×local composition without shear, deterministic iterative root/child DFS and dirty-cache invalidation.
- **Scene/prefab format 1:** canonical dump sorts entities/instances by id and overrides by `(entity, path)`, 2-space indent + newline, omits default quad fields and optional/name-equal-to-id fields (empty entity name canonicalizes like omitted/id); `transform` always emits `position`/`rotation`/`scale`; override values canonicalize to their typed canonical form (decimal string/color/enum/integer/bool) so entity and override representations agree. Strict unknown top-level/entity/component/field rejection; closed M8b.0 components `transform`/`quad`; error codes include the planned codes plus `unknown-field`, `unknown-parent`, and `unknown-entity` (huge unsigned integers classify as `out-of-range`). Bounds: 4,096 entities/doc, 1,024 instances/scene, 4,096 overrides/instance, depth 64, 64-char safe ids, 256-byte UTF-8 single-line names, 4,096 expanded entities (checked cumulatively before materializing, so many instances of a large prefab reject early), expanded depth 64. Scene entity/instance ids share a namespace. Single-root non-nested prefabs reject `prefab_instances` with `unsupported-nested-prefab`. Prefab lookup is a callback: each referenced prefab is resolved once per validation/expansion call, validated as a prefab model (format/id/entities/single-root/components) once, and reused for reference checks and expansion; override error `field` paths use stable numeric instance/override document indices. Expansion order is scene entities sorted by id then instances sorted by id with each prefab's entities sorted by id; stable keys are document id or `instanceId/entityId`; overrides apply only to existing component fields in canonical `(entity, path)` order without mutating the prefab document. Parse-phase type/structure errors short-circuit model-level cross-field validation for that parse (deterministic error batch); callers fixing parse errors re-run validation (documented in `scene_document.hpp`).
- **Input:** programmatic `ActionMap` only (no project document); `InputFrame` has device kind/device index/code, button bools and normalized `[-1,1]` axis values; action names safe ids; 64 actions/16 bindings per action; deadzone `[0,1)`, binding scale non-zero in `[-8,8]`, optional per-binding deadzone override; bindings sorted canonically so evaluation is insertion-order independent. Digital actions are true when any scaled binding value is positive; axis actions apply deadzone+rescale per binding, multiply by signed scale, sum and clamp to `[-1,1]`. `ActionState` keeps previous/current values and `pressed`/`released`/`held` edges.
- **Runtime/step/checksum:** 60 Hz tick; tick order input/action state -> tick advance -> transform resolution if dirty; `step`/`advance` batching invariant; seeded SplitMix64 and explicit `nextRandomU64/U32`; FNV-1a 64 `stateChecksum()` hashes logic/schema version, initial seed, current RNG state, tick count, alive entities/keys/parents/components, and action state (not transform cache/presentation alpha); `FixedStepAccumulator` uses integer `elapsedNs * 60` with 1e9 units per tick, clamps steps per frame (default 4) and drops excess backlog while keeping the fractional remainder as Q16.16 alpha.
- **Snapshot/bridge:** `SceneSnapshot` carries tick, presentation interpolation alpha, and ascending-`EntityId` drawable items with fixed-point resolved world matrix, local rotation turns, key, and quad data; snapshot reads never change the checksum. `voyabon-runtime-render2d::buildDrawList` clears/sets the camera and converts fixed->float only there; unrotated quads map to `render2d::QuadDraw` (negative scale normalized, zero scale skipped; pinned `NullDevice` hashes); rotated world transforms are skipped in M8b.0 (documented limitation locked by test; rotation remains in the snapshot for M8b.1 sprites).

---

### 4.12 M8b.1 implementation record (EV-173)

- **Scope delivered:** `voyabon-runtime` now includes `components.hpp`, `asset_documents.hpp`,
  `physics.hpp`, `audio.hpp`, and an optional SDL3 adapter target
  (`voyabon-runtime-audio-sdl`, built only when SDL3 is fetched). The runtime library itself stays
  SDL-free and links `voyabon-core` only. Scene/prefab format 1 gains additive components
  `collider`, `body`, `sprite`, `animation`, `tilemap`, `particles`, and `audio_source`; existing
  transform/quad documents, overrides, and byte output stay unchanged.
- **Numeric/design decisions:** Q16.16 `core::Fixed` is retained (no numeric migration needed for
  the delivered bounds); the research-recommended sequential-impulse solver was selected over
  XPBD (no XPBD spike was needed for the M8b.1 acceptance scenarios). Physics bodies/colliders are
  root-entity/local-transform only in M8b.1 (no parent transform integration); colliders ignore
  transform scale. Dynamic bodies bound computed mass to `(0, 4096]` and inertia to `(0, 8192]`;
  values outside those fixed-point bounds fail with structured `out-of-range` errors. Tilemaps are
  embedded components in scenes/prefabs (the EV-170 locked document list is unchanged; no
  `tilemaps/`/`tilesets/` documents). Tile flip bits are validated/decoded and carried in the
  snapshot; `render2d::SpriteDraw` has no flip field yet, so flipping is not rendered in M8b.1.
- **Input/physics:** `SceneRuntime::step` tick order is input/action state + sorted
  `ActionEvent`s (digital `pressed`/`released`, axis `changed`) -> physics integration/broadphase/
  narrowphase/sequential-impulse solve with fixed iteration/substep counts and warm-start cache ->
  transform resolution -> animation -> particles -> audio command emission. Physics supports
  static/kinematic/dynamic bodies, box/OBB/circle shapes, layer/mask filtering, gravity/velocity/
  angular velocity, friction/restitution/density, contact manifolds with warm-start impulses,
  deterministic sweep-and-prune broadphase, overlap point/circle queries (sorted by EntityId),
  and raycasts sorted by (distance, EntityId). Dynamic/kinematic body velocity and angular
  velocity are persisted each tick; warmed contact impulses are re-solved (a separating contact
  can reduce the accumulated impulse); box-box contact uses the center midpoint (face-clipping
  manifolds deferred). `PhysicsWorld::step` stages warm-start/contact/transform/body updates
  locally so a failed direct step leaves member state unchanged; `SceneRuntime::step` also rolls
  back all deterministic/event state atomically. Broadphase pairs are capped at 32768 and
  contacts at 16384 (structured `out-of-range`). Discrete-with-substeps only; CCD, joints, sleep,
  and multithreading are documented M8b.1+ limits.
- **Asset documents:** `SpriteDocument`, `AtlasDocument`, and `AnimationDocument` format 1
  canonical JSON (2-space indent, trailing newline, decimal-string fixed-point fields, JSON floats
  rejected, strict unknown-field rejection, structured error codes, bounds; over-cap arrays
  reject before materializing entries). Atlas packing is pure deterministic first-fit
  decreasing-height shelf packing with padding/extrusion; sprite lookup resolves each id once,
  rejects null/mis-keyed lookups, and output pages/regions and content hash (covering atlas id,
  page size, padding, extrusion, and packed pages) are independent of sprite input order;
  `atlasCachePath()` derives `assets/.cache/atlases/<atlas-id>/<hash>.json` (empty for unsafe
  ids) and `PackedAtlas::dump()` is the canonical writer payload (cache reader/version rejection
  and actual file/cache-page writing land in M8b.2 with the typed API). Reference guards:
  `validateAtlasReferences`, `validateAnimationReferences`, `validateSceneAssetReferences`
  (optional `PrefabLookup`; validates expanded prefab-instance entities and lookup identity),
  `validateSceneReferences` (shares the full expansion validation path, including expanded caps/
  depth/physics-root checks), plus `SceneRuntime::fromScene` checks expanded entities against
  supplied `RuntimeAssets`; `setSpriteDocuments`/`setAnimationDocuments` validate and store
  canonical parsed documents (invalid enums rejected).
- **Animation/tilemaps/particles:** animation playback advances by tick, supports
  `once`/`loop`/`ping_pong`, fires frame entry events once per boundary in deterministic order,
  exposes `animationEvents()`, and snapshots the current frame sprite. Tilemaps validate
  width/height/tile size/extent/tile IDs/flip bits and snapshot non-empty tiles row-major with
  composed world transforms; tile cells are anchored top-left (pivot zero for tile items). CPU
  particles use a per-emitter SplitMix64 stream derived from `(initialSeed, EntityId)` (unrelated
  entities do not perturb streams), fixed per-emitter and global caps, integer emission
  accumulator, lifetime/age, size/color ramps, checked integration, and snapshot quads. Emitter
  state/rng/accumulator/particles are in state checksums and are reset on
  `setParticleEmitter`/`removeParticleEmitter`; snapshot item count is capped at 65536
  (structured `out-of-range`).
- **Audio:** ordered `AudioCommand` kinds (Play/Stop/SetVolume/SetPan/SetPitch/SetLoop) with
  validated fixed-point ranges; `NullAudioBackend` records commands/logical sound state and
  missing-asset diagnostics; `SdlAudioBackend` (`voyabon-runtime-audio-sdl`) consumes the same
  stream with SDL3 audio streams + `SDL_LoadWAV` (WAV first, no new dependency; Ogg/mixing later).
  The SDL3 adapter applies volume/pitch, plays registered WAV clips, and currently ignores
  `SetPan`/`SetLoop` (replaying one buffer per `Play`); pan/loop remain command/headless-state
  fields. Audio sources auto-emit Play on the first tick, Stop/Play on clip change, and Stop on
  despawn/removal; audio commands and `audio_source` components are excluded from deterministic
  state/checksums and never feed back into simulation.
- **Bounds/ranges:** tilemap width/height [1,256], `tile_sprites` <= 4096, tiles = width*height
  <= 65536, `tile_size` in (0,1024] with total extent <= 1024 units, tile IDs 1..`tile_sprites`,
  flip bits only with non-empty tile; particles `max_particles`/`burst_count` <= 1024 (global
  cap 8192), `rate_per_tick` [0,64], `lifetime_ticks` [1,4096], speed range 0..1024, offset/
  acceleration +/-1024, sizes (0,1024]; sprite source pixels 1..16384 and x/y+size <= 65536,
  pivot [0,1], `pixels_per_unit` (0,1024]; atlas page [1,16384], `max_pages` [1,64],
  padding/extrusion [0,64] with extrusion <= padding, sprites 1..1024; animation frames 1..256,
  `duration_ticks` [1,65535]; physics iterations [1,16], substeps [1,4], gravity/velocity within
  +/-1024, angular velocity [-16,16] turns/tick, gravity scale [-8,8], friction [0,4],
  restitution [0,1], density (0,1024], broadphase pairs <= 32768, contacts <= 16384; audio
  volume [0,1], pan [-1,1], pitch [0.25,4]; snapshot items <= 65536.
- **Snapshot/bridge:** `SceneSnapshot` items carry `kind` (Quad/Sprite), sprite source/pivot/ppu/
  flip metadata, and presentation fields; per-entity order is quad, sprite/animation, tilemap
  tiles, particle quads. The legacy 3-argument `buildDrawList` keeps M8b.0 quad behavior; the new
  resolver overload maps Sprite items to `render2d::SpriteDraw` with float conversion only at the
  presentation boundary (unrotated quad path and pinned NullDevice hashes unchanged); tile flip
  flags and negative-scale sprite mirroring are not rendered yet (`SpriteDraw` has no flip field).
- **Tests/fuzz:** `tests/runtime_test.cpp` adds 18 cases (49 total) covering vector math, asset
  document round-trip/validation, deterministic/order-independent atlas packing/cache path,
  component canonical JSON/validation/reference guards, physics manifolds/layers/dynamic motion/
  floor collision/queries/raycast/bounds rollback, animation loops/events/missing-document
  rollback, tilemap snapshot/bridge, particle determinism/lifetime/caps/isolation/rollback, audio
  commands/diagnostics/runtime emission/exclusion from checksums, sprite bridge/rotation/color,
  and action events. `tests/fuzz_test.cpp` adds `Fuzz.RuntimeM8b1DocumentsSystemsAndAudio` (23
  fuzz targets). `voyabon-runtime-audio-sdl` compiles when SDL3 is present.
- **Validation:** clang-format applied; `voyabon-runtime-tests` 49/49 (also green in the existing
  ASan+UBSan build tree); runtime and M8b.1 fuzz tests green; `./verify.sh` after review/doc sync
  (recorded in EV-173/AIWorkflow). Full sanitizer/determinism/install gates remain M8b.5 work and
  were not re-run for this slice.
- **Status:** Phase 8b active (EV-170); M8b.0 complete (EV-172), M8b.1 complete (EV-173); M8b.2
  next and M8b.2-M8b.5 not started; no other gap work active or scheduled.

## 5. Runtime-systems research (M8b.1 delivered in EV-173; M8b.2-M8b.5 later)

Section 5.1-5.5 records the research that informed the delivered M8b.1 systems; §4.12 is the
authoritative delivered contract and records deltas/limits. Sections 5.6-5.8 remain research for
M8b.2-M8b.4 and do not claim implementation.

### 5.1 M8b.1 deterministic 2D collision and physics

**Scope/requirements to lock:** integer/fixed-point 2D physics inside `voyabon-runtime`; no
floats in state; deterministic order and checksums; headless; bounded; no external physics
dependency by default; game logic can read transforms/bodies/contacts/events.

**Algorithm research:**

- **Broadphase:** sweep-and-prune on sorted AABB endpoints or uniform/spatial-hash grid with
  deterministic bucket/iteration order; BVH optional for static/large worlds. For 2D bounded
  scenes, sorted sweep-and-prune or spatial hash is simple and deterministic; sort candidate pairs
  by `(EntityIdA, EntityIdB)` before narrowphase. Box2D's determinism article and Newton's docs
  both emphasize canonical contact/pair ordering; parallel/atomic contact collection must be
  replaced by deterministic ordering or fixed reductions.
- **Narrowphase:** AABB/circle/OBB/polygon tests. SAT for convex polygons (`dyn4j`/classical
  references), contact clipping for manifold points (dyn4j contact-point article, Box2D/dyn4j
  clipping method), circle-polygon and circle-circle exact fixed-point formulas. ArcadeCollision
  demonstrates integer quantized shape tests/manifolds/continuous casts; fx2d documents SAT
  detection + XPBD solver with golden bitwise tests.
- **Solver options:**
  - Sequential impulses (Box2D/VolatilePhysics lineage; standard, easy to reason about; requires
    contact manifold caching, warm starting, Baumgarte/slop tuning in fixed-point). `plumb`
    demonstrates pure Q16.16 box/circle/friction/stacking with machine-checked overflow bounds.
  - XPBD (Müller et al. 2020 "Detailed Rigid Body Simulation with Extended Position Based
    Dynamics"; fx2d uses substepped XPBD): position-level constraint projection, unified joints/
    soft constraints, small substeps; compliance parameters and energy behavior need careful
    fixed-point tuning; no separate float-free guarantee unless implemented in fixed point.
  - Recommendation: build collision queries/manifolds first (independent of solver), then a
    bounded rigid-body solver using **sequential impulses** in Q16.16 behind a `PhysicsWorld`
    boundary, with fixed iteration/substep counts, sorted contact rows, deterministic tie-breaks,
    and state-included warm-start caches. Run a small XPBD prototype only if stacking/energy
    quality fails; record the decision in an EV before M8b.1 delivery. Do not use multithreaded
    physics initially (Box2D/Newton show thread-order hazards); deterministic parallel reduction
    is later optional research.
- **Shapes/components (initial):** AABB/OBB (fixed-point position/orientation/size), circle,
  static/kinematic/dynamic bodies, mass/density/friction/restitution computed deterministically
  from validated fixed-point values, collision layers/masks as integer bitmasks. Ray/point/circle
  casts and overlap queries return deterministically ordered results by EntityId.
- **Continuous collision:** swept AABB/circle for fast movers (sources: swept AABB tutorial,
  ArcadeCollision continuous casts, VolatilePhysics notes CCD as wishlist); implement speculatively
  or discrete-with-substeps first; document limits.
- **Joints/limits:** defer hinge/distance joints until core collision/rigid dynamics is stable;
  they are listed in XPBD/Box2D/VolatilePhysics references for later.
- **Determinism rules:** validate bounded ranges; use checked fixed-point ops with explicit
  overflow error; no `std::sort` unstable tie ambiguity (provide full tie-break keys); never
  iterate pointer/hash order; fixed substeps/iterations in config (bounded); RNG only for
  stochastic setup (e.g., debris) through seeded streams; state checksum includes bodies,
  contacts/warm-start impulses, and solver counters; tests: two runs same checksum, tick batching,
  permutation of creation order with sorted queries yields same canonical state? (spawn order
  affects EntityId; test same document load), stack stability bounds, golden scenarios.
- **Sources/licenses:** Box2D MIT, Chipmunk2D MIT, fx2d BSD-3, ArcadeCollision MIT, Gravitas MIT,
  Klotho Apache-2.0, renew Apache-2.0, phyxed-2d PD/MIT, VolatilePhysics zlib, plumb Apache-2.0,
  ALICE proprietary (reference only), Newton Apache-2.0. All concepts only; no code copied.

### 5.2 Sprite/atlas/animation documents and deterministic packing

**Evidence:**

- `render2d` already defines atlas page/region metadata (`atlas.hpp`: source rect, pivot, trim,
  PPU, nine-slice, half-texel UV inset); M8.1 decided `sprites/`, `atlases/`, `animations/`
  document directories but no typed docs exist yet.
- Godot `SpriteFrames`/`AnimatedSprite2D`: frame lists with per-frame duration, loop modes,
  speed scale, animations; `AnimationPlayer` adds property tracks/keyframes/events.
- Deterministic atlas packing: rectangle-pack (Apache-2.0) and atlasforge (MIT, MaxRects)
  emphasize deterministic output; `stb_rect_pack.h` (already in pinned stb) is a candidate
  implementation. 2D renderer doc requires padding/extrusion, half-texel UV inset, clamp/nearest,
  no mipmaps; cache pages under `assets/.cache/atlases/` (Git-ignored).

**Recommendation (proposed):**

- Typed `sprites/`, `atlases/`, `animations/` format 1 canonical JSON with schema/ETag/reference
  guards; reference assets (images) and sprite/atlas/animation ids by stable id; package copies
  them (additive); sealed set includes them; cache only derived atlas pages.
- `sprites/<id>.json`: atlas/page + region/source rect, pivot, trim, PPU, nine-slice/animation
  frame refs as needed; `atlases/<id>.json`: page size/max size, padding/extrusion, sprite list
  + deterministic pack input (sort by stable key, e.g., descending height/area then id, fixed
  packing heuristic); derive deterministic page PNGs at build/import/cache time with content hash
  in manifest/metadata.
- `animations/<id>.json`: flipbook frame track referencing sprite/frame ids with integer tick
  durations (no floats), loop mode (`once`/`loop`/`ping_pong`) and event markers at frame
  boundaries; optionally property/timeline tracks (target component field, keyframes at tick,
  interpolation `step`/`linear` in fixed-point, easing table ids) for scene animation. Playback is
  deterministic by tick counter; no wall-clock time in state. Keep skeletal/rigged animation out
  of Phase 8b (separate format/toolchain decision).
- Determinism tests: atlas pack repeated runs/page-order independent of input iteration order;
  animation tick sampling exact at boundaries; event firing once per boundary; round-trip goldens;
  reference guards and package copy.
- Open decision: `animated` sprite state and event dispatch ordering relative to systems
  (recommend animation system after physics/before render snapshot; event queue drained at a
  fixed phase and included in state).

### 5.3 Tilemaps

**Evidence:**

- Tiled JSON format: finite maps with `width`/`height` and tile layer `data` as unsigned GID
  array (or base64); infinite maps use chunk arrays; tilesets with tile definitions and tile
  animation frames; object groups with rect/ellipse/polygon/polyline/tile objects; layers have
  offsets/opacity/parallax/flip flags.
- LDtk: JSON-first project/levels/layers schema; typed entity layers/instances/fields, IntGrid/
  AutoLayer/Tiles layers, external level files, JSON schema.

**Recommendation (proposed):**

- Start with finite, bounded rectangular tile layers stored as flat integer arrays (explicit
  width/height + tile size; 0/negative = empty; tile ID + optional flip bits), not base64 (keeps
  canonical JSON/text diffs and token-friendliness). Sparse/infinite chunks can be added only
  with a versioned format if needed later.
- Represent tile layers as a typed component on a scene entity (or a separate `tilemaps/` doc if
  approved); tileset definitions reference atlases/sprites and define tile size/grid, collision
  shapes/layers, and optional per-tile animation frames with integer tick durations. Support
  object layers/colliders as typed components or tile collision masks; deterministic render order
  (layer order, then row-major or y-sort rules) and culling.
- **Scope flag:** the EV-170 locked new-document list names only `scenes/`, `prefabs/`,
  `sprites/`, `atlases/`, `animations/`. Adding `tilesets/` and/or `tilemaps/` documents requires
  a scope decision/EV update; the initial alternative is embedding tileset/tilemap components in
  scene/prefab documents. Research recommends separate `tilesets/` and `tilemaps/` docs for reuse
  and token economy, pending approval.
- Tests: canonical round-trip, GID/flip decoding, bounds/overflow, deterministic render DrawList,
  tile collision extraction, fuzz malformed maps.

### 5.4 Particles

**Evidence:** Godot `CPUParticles2D`/`ParticleProcessMaterial`: CPU-driven 2D particles with
amount, lifetime, one-shot/explosiveness/randomness, emission shape, initial velocity/acceleration,
ramps/curves, damping, angular velocity, color/scale over lifetime; GPU particles are a separate
path (less deterministic/replayable). `renew` lists particle features in its deterministic engine.

**Recommendation (proposed):**

- CPU-only, fixed-tick deterministic particles; explicitly no GPU simulation in Phase 8b.
- Emitter component config (bounded): max particles (hard pool cap), emission rate/count via
  deterministic integer accumulator, lifetime in ticks, one-shot/loop, burst counts, seeded
  per-emitter RNG stream derived from world seed + EntityId + emitter ordinal (so unrelated entity
  changes do not perturb streams if derivation is stable; document derivation), integer/fixed
  initial position/velocity distributions, fixed-point forces/damping, color/scale ramps as byte/
  fixed LUT with tick-indexed sampling, deterministic particle index allocation from a stable
  free-list (ideally no reuse until dead; test).
- Include live particle state in runtime state checksum for replay determinism; particles render
  as quads/sprites in snapshot. Tests: identical seed/step sequence checksum, lifetime end exact
  tick, pool cap behavior, removing/adding emitters does not perturb others (if stream design
  guarantees), stress cap. No wall-clock or thread nondeterminism.

### 5.5 Audio

**Evidence:**

- SDL3 audio is built around `SDL_AudioStream`; a device can mix multiple bound streams; SDL
  provides logical devices, stream conversion/resampling, `SDL_LoadWAV` for uncompressed WAV, and
  does not include compressed decoders. SDL3 is already pinned (zlib).
- `SDL3_mixer` (libsdl-org/SDL_mixer) is a redesigned SDL3 library under zlib with decoding of
  many formats, mixing, DSP effects, positional audio; adding it means a new pinned dependency
  (URL+SHA256, license/notice, build changes).
- `stb_vorbis.c` is already present in the pinned stb `6b5799ba` tree (public domain/MIT) and
  decodes Ogg Vorbis to PCM; `stb_rect_pack.h` likewise. Current notices list only used stb
  modules; update if compiled.
- `miniaudio` (public domain/MIT-0) is an optional single-file alternative with built-in
  decoding/mixing/device management; new dependency if adopted.

**Recommendation (proposed):**

- Keep audio out of deterministic state: runtime emits ordered **audio commands/events** (play,
  stop, set volume/pan/pitch, loop, 2D position, music change) at tick boundaries; headless tests
  compare event log/checksum. Actual mixing/playback uses the device clock and never feeds back
  into simulation state or checksums.
- Implement a headless `NullAudioBackend` plus an SDL3 windowed backend in the runtime/player
  adapters (no SDL in `voyabon-runtime`). Audio assets use existing project `assets/` pipeline
  (WAV via `SDL_LoadWAV`; Ogg Vorbis via `stb_vorbis` if needed) with bounded decode sizes;
  update `THIRD_PARTY_NOTICES.md`/module notice if stb_vorbis is compiled.
- Prefer no new third-party dependency for M8b.1; revisit `SDL3_mixer` only with an EV if the
  project needs broad format decoding/DSP/positional mixing beyond in-project mixing. Format
  support for WAV first, Ogg Vorbis second.
- Tests: command ordering/determinism, volume/pan fixed-point clamping, missing asset diagnostics,
  headless null backend, decode tests on fixture audio, bounded memory.

### 5.6 Authoring, play-in-editor, and standalone runtime player

**Evidence:**

- Existing editor has a headless document/command stack (`DocumentSession`, `CommandStack`),
  card/deck/template editors with dirty/ETag/atomic save, an ImGui docking shell, and read-only
  PlayView offscreen rendering.
- Play-in-editor references (Estella docs, Jackdaw/Vixen/Talos/Vixen/Source/BareEngine design
  notes, Godot/Unity/Unreal workflow docs): snapshot authored scene at Play, run runtime on the
  snapshot, restore/clear runtime state on Stop, keep editor state separate from play state,
  optionally expose runtime hierarchy.
- Gizmo reference: ImGuizmo (MIT) is immediate-mode transform manipulation; a 2D viewport can use
  simpler own hit-testing/drag math (existing `PlayView`/hit target patterns).

**Recommendation (proposed):**

- Build a headless scene editor model first: open scene/prefab docs via typed API, selection/
  hierarchy/inspector snapshot, command classes for add/remove/rename/component edits with
  bounded undo/redo, per-document dirty/ETag; GUI renders ImGui hierarchy/inspector/asset browser
  and an offscreen render2d viewport (reuse `PlayView`/`GpuDevice`/`AssetTextureCache` patterns).
- Viewport features: pan/zoom camera, pick entities via screen/world transforms, selection
  highlight, 2D transform gizmos (translate/rotate/scale) implemented in-project; inspector edits
  whole fields/components; all commits route through the typed API/document/command layer.
- Play-in-editor: snapshot the authored scene (document bytes/model) into a separate runtime
  world/seed, run fixed ticks (play/pause/single-step/stop), show runtime overlay/hierarchy and
  diagnostics; Stop restores the editor model, never writes runtime state back unless explicitly
  requested (not in M8b.2). Deterministic CPU input for tests; windowed SDL input in adapter.
- Standalone runtime player: separate executable built from runtime + render2d + platform (SDL3
  for window/input/audio; no ImGui/editor), loading packaged `build/<project>/` scene content with
  a deterministic headless smoke mode; update package manifest/layout/install/CI. Naming decision
  (avoid colliding with the `voyabon-runtime` library; e.g., executable `voyabon-scene-player` or
  extending `voyabon-player`) should be decided in M8b.3 with an EV; packaging/install gates must
  stay green.
- Tests: headless editor model command/undo/ETag/selection tests; play snapshot/restore/step
  determinism; package/player smoke; no writes under `projects/` in tests (temporary fixture
  projects).

### 5.7 G-10 live hot-reload and tuning loop

**Evidence:**

- Hot-reload references: Bevy hot-reload docs (asset server detects modified assets), Comfy
  Engine/Renzora notes (file-watcher tradeoffs, asset events, shader reload), MonoGame shader hot
  reload, kENGINE/asset file-watcher pattern (`Watch(dir)`/`Poll` change kinds). OS watcher APIs
  vary by platform; polling content hashes/mtimes through `voyabon-platform` is portable and can
  be bounded; atomic project writes already prevent partially written files.
- Existing service/project architecture serializes writes and emits ETags; editor has
  document/command layer; runtime is headless and deterministic.
- G-10 also names "running matches" (card duels): changing game rules mid-match would break
  determinism/replay unless handled as explicit tuning state or applied next match; this needs a
  decision.

**Recommendation (proposed):**

- Implement reload as **validate-then-swap at a tick boundary**: a scanner polls tracked project
  documents/assets for content-hash changes at a bounded cadence (no new dependency; optional OS
  watcher later), loads/normalizes/validates candidates into staging, reports structured
  diagnostics, and either atomically swaps at the next tick boundary or keeps the last-good
  version; never apply mid-tick, never mutate runtime state from a render thread.
- For scene/asset changes: preserve stable IDs; rebuild affected derived caches (atlases,
  textures) atomically; notify editor/runtime diagnostics; deterministic reload behavior tested
  with synthetic file changes. Optional live tuning overrides (validated bounded parameters)
  apply to new ticks and are not silently written into project documents or checksums; the
  override set is explicit/auditable.
- For running card matches: distinguish presentation-only reloads (templates/art) from rule/
  card/config changes; recommend card/duel-config changes apply to the next match or to an
  explicit, separately recorded tuning overlay (with deterministic checksum scope) rather than
  silently mutating an in-progress match. Decide exact product behavior before M8b.4.

### 5.8 G-11 runtime profiler and frame debugger

**Evidence:**

- Tracy (BSD-3) and Remotery (Apache-2.0) are mature external profilers; Godot profiler docs
  (off by default, frame data/scope breakdown), Unity Frame Debugger (step rendering events),
  Mainframe design doc (named CPU scopes, GPU timestamps, per-frame counters, history ring, spike
  capture, trace export).
- Existing renderer exposes `RenderStats` (draw calls/batches/sprites/lights), `NullDevice`
  captures deterministic command streams; runtime will have tick/entity/system counters.

**Recommendation (proposed):**

- Implement a lightweight in-project profiler in the presentation/editor layer (no new
  dependency): compile-time/runtime toggle, bounded ring buffer of recent frames/ticks, named
  scope timings (wall-clock only, explicitly not game state), per-frame/tick counters (systems,
  entities/components, physics contacts, audio voices, draw calls/batches/sprites from
  render2d), spike/hitch capture, and optional Chrome trace export later. GUI ImGui panel with
  plots/table; headless deterministic **counter** snapshot for tests (no wall times in state or
  checksums).
- Frame debugger: step/select a frame or tick, inspect DrawList batches/pass descriptors via
  `NullDevice`/capture, entity transform/component summary, and system timing; never lets
  inspection mutate runtime state. Timing APIs remain outside `voyabon-runtime` deterministic
  entry points; tests pin counter snapshots and assert checksums unchanged with profiler
  enabled/disabled.

---

## 6. Papers, standards, and novel/differentiating methods

### 6.1 Selected papers and specifications

| Source | Year | Key finding / relevance |
|---|---|---|
| [On Determinism of Game Engines used for Simulation-based Autonomous Vehicle Verification](https://arxiv.org/abs/2104.06262) | 2021 | Game engines are seldom deterministic; reviews causes (timing, physics, rendering, randomness, parallelism) and case study; supports explicit deterministic design and continuous determinism tests |
| [The Essence of Entity Component System](https://arxiv.org/abs/2606.14919) | 2026 | Formalizes archetype ECS (entity creation, composition, system execution, migration) and benchmark/cache comparison; supports our explicit iteration-order contract and deferring archetype until needed |
| [Detailed Rigid Body Simulation with Extended Position Based Dynamics](https://matthias-research.github.io/pages/publications/PBDBodies.pdf) / [XPBD](https://matthias-research.github.io/pages/publications/XPBD.pdf) | 2020 / 2016 | XPBD rigid-body solver with contacts/joints/substeps and compliant constraints; candidate solver research for fixed-point physics |
| [Box2D Determinism](https://box2d.org/posts/2024/08/determinism/) | 2024 | Determinism is brittle and needs CI; multithreading/order hazards; float pitfalls (fast-math, FMA, trig); fixed-point tradeoff discussion |
| [WaveFunctionCollapse is constraint solving in the wild](https://dl.acm.org/doi/10.1145/3102071.3110566) | 2017 | WFC as local constraint solving; basis for optional deterministic constraint-based tilemap/scene generation with validation |
| [Automatic Game Design via Mechanic Generation](https://arxiv.org/abs/1908.01420) | 2019 | Composable cross-domain mechanic representation generated under design requirements with constraint solving/planner |
| [Mechanic Maker: Accessible Game Development Via Symbolic Learning Program Synthesis](https://arxiv.org/abs/2410.01096) | 2024 | Synthesizes mechanics from examples without programming; relevant to example/intent-driven DSL editing and CEGIS-style feedback |
| [Game Generation via Large Language Models](https://arxiv.org/abs/2404.08706) | 2024 | LLM framework generating game rules + levels in a video game description language; supports closed DSL + validation instead of unrestricted code |
| [Procedural Content Generation in Games: A Survey with Insights on Emerging LLM Integration](https://arxiv.org/abs/2410.15644) | 2024 | Surveys search, ML, noise, and LLM-based PCG and hybrids |
| [Narrative-to-Scene Generation](https://arxiv.org/abs/2509.04481) | 2025 | LLM pipeline from narrative to 2D tile scenes using spatial predicates + asset retrieval; potential future authoring assistant workflow |
| [RuleSmith: Multi-Agent LLMs for Automated Game Balancing](https://arxiv.org/abs/2602.06232) | 2026 | LLM self-play + surrogate optimization over parameterized rules finds balanced configurations; relates to our deterministic balance/sensitivity data |
| [Automated Playtesting with Procedural Personas through MCTS with Evolved Heuristics](https://arxiv.org/abs/1802.06881) | 2018 | Procedural persona playtesters cover content/playstyle; foundation for deterministic persona bots |
| [Assessing Video Game Balance using Autonomous Agents](https://arxiv.org/abs/2304.08699) | 2023 | Autonomous agents assess difficulty/balance across versions and skill/luck demands |
| [AI for Games in the Foundation Model Era](https://arxiv.org/abs/2609.16679) | 2026 | Survey organizing AI for games into six roles (playing/acting, modeling players/games, designing, building/maintaining, runtime generation/adaptation, evaluation); helps position Voyabon's authoring surfaces |
| [Twin: Playing an Unknown Game with a Test-Time Digital Twin](https://arxiv.org/abs/2608.14490) | 2026 | Coding agent writes an executable world model and validates it by interaction; relevant to agent-generated test harnesses/verification loops |
| [Fix Your Timestep!](https://gafferongames.com/post/fix_your_timestep/) | 2004 | Accumulator/fixed-step/interpolation/spiral-of-death; basis for scheduler design |
| [Reliable fixed timestep & inputs](https://jakubtomsu.github.io/posts/input_in_fixed_timestep/) | 2024 | Per-tick input polling, single fixed tick for gameplay+physics, double-buffered state, integer nanosecond accumulator |
| RFC 8785 JSON Canonicalization Scheme (JCS) | 2020 | Deterministic property ordering/serialization principles; note Voyabon's canonical JSON uses sorted nlohmann keys + project conventions and forbids floats in state |

### 6.2 Novel/differentiating methods not commonly built into major engines (feasibility)

These are candidate differentiators for Voyabon; major engines may have partial plugins/research
versions, so the novelty is in the integrated deterministic, AI-first, open format design.
Implementation requires explicit phase/EV scope.

| Candidate | Evidence / basis | Why major engines lack it | Fit / feasibility | Recommendation |
|---|---|---|---|---|
| **Deterministic fixed-point 2D runtime with verifiable state hashes** | Box2D float-determinism traps; specialized engines Klotho/renew/plumb/Photon Quantum/ALICE show demand/feasibility; our `core::Fixed`/replay heritage | Unity/Unreal/Godot physics are float-based; cross-platform bit-exact gameplay is not a default promise | High; M8b.0/M8b.1 core scope; Q16.16 range needs tests | Continue; expose per-tick checksum/replay hooks and CI determinism tests from day one |
| **Deterministic simulation testing for games (property-based/desync fuzzing)** | FoundationDB/Antithesis deterministic simulation testing; Box2D determinism CI examples | Mainstream engines offer testing tools but not built-in seeded deterministic simulation/search with minimized failing replays and state-hash bisection | High; headless runtime + existing fuzz/replay harness; token-cheap AI verification | Build into runtime tests/CLI: seeded scenario fuzzing, state hashes, replay minimization, cross-compiler/arch checks |
| **AI-native closed-DSL mechanic synthesis with counterexample-guided verification (CEGIS)** | CEGIS (program synthesis), Game Generation via LLMs, Mechanic Maker, Automatic Game Design via Mechanic Generation; existing closed DSL + deterministic simulator | Major engines let LLMs generate arbitrary scripts/code; no built-in formal closed effect schema + deterministic verifier/counterexample loop optimized for agents | Medium-high; use existing `voyabon-duel`/DSL, schema, check/balance/replay diagnostics; new agent workflow/skills/evals, not a new mutation path | Prototype as a prompt/skill + eval workflow using existing check/replay; consider DSL extension only with EV |
| **Intent Brief + Back-Briefing as first-class creator↔AI↔engine protocol** | Horvitz mixed-initiative (1999), Amershi Guidelines (2019), 2026 intent taxonomy/back-briefing papers; intent rarely represented as interaction object | Engines have no structured creator intent/acceptance artifact or bidirectional brief; chat assistants are external and stateless | Medium; mostly docs/skills/MCP prompts + optional project/session artifact; ties AI to validation/evals | Prototype via skills/prompts and eval tasks first; decide artifact persistence later (see `ai-first-research.md`) |
| **Token-efficient semantic scene/API operations** | Anthropic code-execution-with-MCP (98.7% reduction), ITR (95%), SkillReducer (48%/39%), tool-schema compression (44-50%); existing `search`/`execute`, progressive disclosure | Engine editors/REST APIs usually return whole documents and eager tool catalogs; not designed for agent context budgets | High; M8b.2 API design can expose list/inspect/patch/simulate summaries + on-demand schema; measure with evals | Prioritize in M8b.2 surface and extend eval token metrics |
| **Persona-based automated playtesting + deterministic surrogate balancing** | Procedural personas (2018), autonomous agents balance assessment (2023), RuleSmith (2026); existing AI policies + balance/sensitivity | Engines ship profilers/debuggers, rarely built-in deterministic persona suites and balance-search using same engine | Medium; leverage existing deterministic duel/balance; later runtime scenes; needs integer surrogate optimizer/search, no LLM runtime dependency | Prototype with existing AI policies/balance; record as future phase candidate, not M8b.0 |
| **State-hash time-travel debugging and trace-to-test synthesis** | Replay/checkpoint/diagnose already in Voyabon; FoundationDB-style deterministic testing; Twin validates generated world models by interaction | Major engines have record/replay debuggers but not deterministic state-hash branch/minimization/test synthesis as first-class API | High; extend existing replay/checkpoint patterns to runtime snapshots; export failing scenario as deterministic regression test | Add to M8b.1+ runtime tooling plan; tie to evals and AI self-correction |
| **Deterministic constraint-authored scenes/tilemaps (WFC/constraint solving) with validation** | WFC constraint-solving paper (2017), PCG survey (2024), Narrative-to-Scene (2025); Tiled/LDtk formats | Major engines rarely ship deterministic, seed-reproducible constraint-based generation with built-in validation/regression checks | Medium; optional generator API on tilemap/scene docs with fixed seeds; no engine dependency | Candidate future phase/feature after tilemaps exist; keep generator deterministic and non-mutating until committed via typed API |
| **Fixed-point XPBD physics exploration** | XPBD/rigid-body papers (Müller et al.), fx2d bitwise-deterministic XPBD, plumb Q16.16 proof | Major engines use float physics; fixed-point XPBD is rare; deterministic soft/rigid unified solver potential | Medium-risk research spike; Q16.16 precision/solver tuning unknown | Run bounded spike in M8b.1 planning alongside sequential-impulse baseline; adopt only with tests/EV |

---

## 7. Risks and open decisions

- **Numeric risk:** Q16.16 range/precision may be tight for physics/rotation; mitigation: bound
  validation, range invariants, solver prototype, tests; changing representation later requires a
  versioned decision.
- **Scope risk:** Phase 8b is XL; M8b.0 must stay headless/model-only (no editor/API wiring), and
  M8b.1 systems should land incrementally with tests.
- **Determinism risk:** unordered containers, sorting ties, floating-point leakage, overflow,
  RNG stream derivation, threading; mitigation: explicit iteration contracts, sorted keys,
  checked arithmetic, no floats in runtime, no threads initially, state hashes in CI.
- **Document-format risk:** new docs touch schema/package/sealed/reference guards and tokens;
  mitigation: define format 1/additive docs carefully in M8b.0, wire API/package/seal in M8b.2
  with full gates and no changes to legacy formats.
- **AI/token risk:** over-eager tool/skill growth and full-document responses inflate context;
  mitigation: token budgets/evals, projections/patches, progressive disclosure, `concise` modes,
  measured tool response sizes.
- **Open decisions:** see §4.10; plus tilemap/tileset document paths, audio decoder dependency
  choice, standalone executable naming, input-map persistence, G-10 running-match tuning semantics,
  nested prefabs/variants timing, and which novel differentiators get future phases/EVs.

---

## 8. Sources checked (key links)

- Papers/specs: arXiv links in §6.1; Müller et al. XPBD/PBD PDFs
  ([`PBDBodies.pdf`](https://matthias-research.github.io/pages/publications/PBDBodies.pdf),
  [`XPBD.pdf`](https://matthias-research.github.io/pages/publications/XPBD.pdf)); RFC 8785
  ([rfc-editor](https://www.rfc-editor.org/info/rfc8785/)); Horvitz mixed-initiative
  ([PDF](https://erichorvitz.com/chi99horvitz.pdf)); Amershi et al. Guidelines
  ([DOI](https://doi.org/10.1145/3290605.3300233)).
- Engine/language docs: Godot `.tscn` format, InputMap, physics interpolation, SpriteFrames,
  CPUParticles2D, profiler (`docs.godotengine.org`); Unity YAML prefab serialization, Input
  System actions, Frame Debugger (`docs.unity3d.com`/`docs.unity.com`); Tiled JSON Map Format
  (`doc.mapeditor.org/en/stable/reference/json-map-format/`); LDtk JSON docs (`ldtk.io/docs/` and
  deepnight/ldtk); Open Engine prefabs docs; Bevy scenes/news/query docs and cheatbook; Box2D
  determinism/simulation docs; Newton determinism docs; SDL3 audio wiki/header; SDL3_mixer
  docs/wiki.
- Project repositories and license files: see tables in §3.
- Existing Voyabon docs/source: `documents/2d-renderer.md`, `engine-design.md`, `roadmap.md`,
  `AIHelper.md`, `AIWorkflow.md`, `ai-context.md`, and `src/{core,render2d,play,editor,api,service}`.
