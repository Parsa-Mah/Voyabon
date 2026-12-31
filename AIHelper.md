# AIHelper.md - Voyabon

AI-native card-game development environment: deterministic C++23 engine, typed API, Dear ImGui editor, curated MCP adapter, lightweight player, and secure object store.

**Status:** Phases through Phase 20 (G-24 Git LFS assets) are complete; Phase 8b (runtime/scene/authoring, including G-10/G-11) is active (EV-170; milestones M8b.0-M8b.5) with M8b.0 complete (EV-172) and M8b.1 complete (EV-173); M8b.2 is next and M8b.2-M8b.5 are not started. M8b.0 delivered headless `voyabon-runtime` + `voyabon-runtime-render2d`; M8b.1 delivered action events, fixed-point 2D physics, typed sprite/atlas/animation documents with deterministic atlas packing/cache paths, animation playback/events, tilemap component/bridge, CPU particles, audio command boundary (`NullAudioBackend` + optional SDL3 adapter), reference guards, 49 runtime tests, and two runtime fuzz targets (23 fuzz total). Phase 8b research recorded in EV-171 ([`documents/2d-runtime.md`](documents/2d-runtime.md), [`documents/ai-first-research.md`](documents/ai-first-research.md)); implementation records in §4.11/§4.12 (EV-172/EV-173). No open audit items; no other gaps scheduled. Current phase state, counts, and deferred checks live in [`documents/status.md`](documents/status.md); plan in [`documents/roadmap.md`](documents/roadmap.md); gap dispositions in [`documents/gap-register.md`](documents/gap-register.md); decisions/evidence in [`documents/AIWorkflow.md`](documents/AIWorkflow.md).

## Architecture

```
core (integer state, Q16.16 Fixed, RNG, canonical JSON, tick)
  |- duel (CardForge rules, AI policies, meta formats) -> replay (v7) -> balance
  |- runtime (M8b.0/M8b.1: fixed-point world/transform/scene/prefab/input/step/checksum,
  |    |   physics, animation, tilemaps, particles, asset documents, audio command boundary)
  |    -> runtime-render2d (read-only snapshot -> DrawList; presentation boundary)
  |    -> runtime-audio-sdl (optional SDL3 adapter; runtime itself SDL-free)
  |- vault (libsodium) -> service object store
api (typed project/card/deck/asset/template/simulation/format/authoring/check/package)
  |- editor (headless documents/commands) -> gui (ImGui on SDL_GPU, SDL3 windowing)
  |- cli, dsl/lsp, mcp, code, agent, skills, eval
play-scene (read-only Play snapshot, interaction, runtime UI toolkit/screens)
  |- render2d (presentation only; DrawList + Renderer2D + optional SDL_GPU backend)
player (read-only presentation over duel/replay/platform + SDL3 + play-scene)
platform (files/locks/ACL/sockets/argv/spawn)   service (auth/scopes/approvals/audit, MCP HTTP, sealed)
```

- `voyabon-core` is deterministic/headless and exposes only the `advance` clock action; `voyabon-duel` owns game `getLegalActions`/`applyAction` (why: EV-43).
- `voyabon-service` is a policy/audit boundary, not an OS sandbox; `voyabon-platform` is internal portability, not a capability grant or second API; `voyabon-render2d` is presentation-only and consumes a read-only snapshot; `voyabon-player` is read-only over project docs.
- One mutation path: typed `voyabon-api`; CLI, GUI, MCP, code mode, and player are thin adapters, never direct state writers.

## Components

| Component | Responsibility | Start here |
|---|---|---|
| Core | Integer state, Q16.16 `Fixed` (used by runtime, unused by duel), cards/decks, loader, JSON Schema, shared text/JSON/path/atomic-write utilities | `src/core/` |
| Runtime | M8b.0/M8b.1 SDL-free runtime: fixed-point trig/checked math, sparse-set entity world (`EntityId` non-recycled), transform hierarchy, scene/prefab format 1 canonical JSON/validation/expansion + additive `collider`/`body`/`sprite`/`animation`/`tilemap`/`particles`/`audio_source` components, input actions + events, 60 Hz `SceneRuntime`/RNG/state checksum/`FixedStepAccumulator`, `PhysicsWorld` (box/OBB/circle, sequential impulses, queries/raycast), `SpriteDocument`/`AtlasDocument`/`AnimationDocument` + deterministic atlas packing/cache paths, animation playback/events, CPU particles, audio commands (`NullAudioBackend` + optional `voyabon-runtime-audio-sdl`), read-only `SceneSnapshot` + separate `voyabon-runtime-render2d` bridge (legacy quad + resolver sprite overload) | `src/runtime/`, `documents/2d-runtime.md` §4.11-§4.12 |
| Duel / replay / balance | CardForge rules (timing, priority/stack, triggers, conditions, alternative costs, keywords, board entities/targeting, zones, optional `campaign.json`), AI policies, meta formats; JSONL replay v7 (v2-v6 readable), seek, mass sim; balance/matchup/sensitivity reports | `src/duel/`, `src/replay/`, `src/balance/` |
| Vault / platform | Key envelopes, DEKs, sealed files, recovery codes/Shamir shares, rotation, mlock; bounded reads, atomic/copy writes, locks, ACLs, sockets, UTF-8 argv/paths, spawn | `src/vault/`, `src/platform/` |
| API / editor | Typed services, ETags, atomic writes, schema/manifest, package build, `init`; headless document/command stack | `src/api/`, `src/editor/` |
| Service | Auth, scopes, approval queue, audit, path policy, vault/object/sealed APIs, asset locks, handoffs, project history, MCP HTTP | `src/service/` |
| MCP / code / skills / evals | Curated stdio (`2025-06-18`) + service-hosted HTTP (`2026-07-28`) MCP; generated JS/TS SDK + capability-bound QuickJS runtime; Agent Skills catalog; transcript eval harness | `src/mcp/`, `src/code/`, `src/skills/`, `src/eval/`, `skills/`, `evals/` |
| CLI / DSL / LSP | Commands (`validate`, `check`, `run`, `build`, `init`, `format-check`, `series`, `sealed`, `draft`, `tournament`, ...), card DSL compile, stdio language server | `src/cli/`, `src/dsl/`, `src/lsp/` |
| Runtime UI / play-scene | Headless toolkit (`UiTheme`/`UiLayout`/`UiCanvas`), screen model (`PlayUiState`/`PlayUiProgress`/`PlayUiTutorial`/`routePlayUiControl`), MainMenu/DeckSelect/Campaign/Collection/Settings/Tutorial/HUD, Play snapshot/interaction picker | `src/play/include/voyabon/{runtime_ui,play_ui,play_scene,play_interaction}.hpp`, `src/play/src/` |
| Player | Project/package loading, profile/settings/decks/opponent AI/tutorial progress, campaign unlocks, match saves/autosave, seat-1 AI auto-play, `--data-dir`, direct-swapchain view, `--smoke` | `src/player/` (`player_profile.hpp`, `player_model.cpp`) |
| Renderer | Presentation core, committed SPIR-V/DXBC/DXIL/MSL shaders, optional SDL_GPU backend, paper materials/lights/quality tiers, mobile profile/safe-area/touch/lifecycle/ASTC policy | `src/render2d/`, `src/play/`, `src/gui/src/play_view.*` |
| GUI | Dear ImGui docking shell (Home/Art/Design/Code/AI Ops/Play) on SDL_GPU3, textures, headless composer | `src/gui/` |

## Where to look

| Task | Start here |
|---|---|
| Build and test | [`README.md`](README.md) quick start; [`AGENTS.md`](AGENTS.md); `./verify.sh` (wraps `cmake/verify.cmake`); GPU smoke: `-DVOYABON_RENDER2D_GPU_TESTS=ON` |
| Quality gates | `./verify-sanitizers.sh`, `./verify-determinism.sh`, `./verify-install.sh`, `./verify-steamrt4.sh`, `./verify-manylinux.sh`; `cmake -P cmake/verify-status.cmake`, `verify-docs-links.cmake`, `verify-lfs.cmake` |
| Game rules / card model | [`documents/engine-design.md`](documents/engine-design.md) §§5.4c-5.4e; `src/duel/{include/voyabon,src}/`, `src/play/include/voyabon/play_interaction.hpp`, `skills/card-design/SKILL.md` |
| AI opponent | `src/duel/include/voyabon/ai.hpp`, `src/duel/src/ai.cpp`; [`documents/engine-design.md`](documents/engine-design.md) §5.4h |
| Meta formats | `src/duel/include/voyabon/formats.hpp`, `src/duel/src/formats.cpp`, `src/api/src/formats.cpp`, `src/cli/src/cli_project.cpp`; §5.4i |
| Player / persistence / runtime UI / tutorial | [`documents/engine-design.md`](documents/engine-design.md) §§5.4f-5.4j; [`documents/2d-renderer.md`](documents/2d-renderer.md) §18; `src/play/`, `src/player/`, `src/gui/src/play_view.*`; `tests/{play_scene,player,gui_shell}_test.cpp` |
| Renderer / GPU / mobile | [`documents/2d-renderer.md`](documents/2d-renderer.md), [`documents/mobile.md`](documents/mobile.md); `src/render2d/`, `src/play/`; `tests/render2d_test.cpp`, `tests/mobile_test.cpp` |
| Phase 8b runtime / M8b.0-M8b.1 | `src/runtime/`, `tests/runtime_test.cpp`, `tests/fuzz_test.cpp`; [`documents/2d-runtime.md`](documents/2d-runtime.md) §4/§4.11/§4.12, EV-171/EV-172/EV-173 |
| Platform / packaging / CI | [`documents/platforms.md`](documents/platforms.md), `CMakePresets.json`, `packaging/`, `.github/workflows/`, `cmake/toolchains/` |
| Service / vault / security / MCP | [`documents/service-security.md`](documents/service-security.md), [`documents/mcp-conformance.md`](documents/mcp-conformance.md), [`documents/collaboration.md`](documents/collaboration.md) |
| Determinism | `tests/cross_os_determinism.cmake`, `tests/compare_cross_os_manifests.cmake`; [`documents/platforms.md`](documents/platforms.md) |
| Status / roadmap / gaps / history | [`documents/status.md`](documents/status.md), [`documents/roadmap.md`](documents/roadmap.md), [`documents/gap-register.md`](documents/gap-register.md), [`documents/known-issues.md`](documents/known-issues.md), [`documents/AIWorkflow.md`](documents/AIWorkflow.md) |
| Teaching agents | [`documents/ai-context.md`](documents/ai-context.md), `skills/`, `evals/`, `llms.txt` |
| Local subagents / skills | [`AGENTS.md`](AGENTS.md) "Project subagents"; `.opencode/agents/`, `.opencode/skills/` |

## Data flow

- Project: `project.json` + cards/decks + `duel.json` (+ optional `campaign.json`) -> `loadProjectSession` -> `DuelState`; actions resolve priority/stack/triggers/targets -> replay JSONL v7 / aggregates.
- Writes: adapter -> `voyabon-api` -> validated atomic JSON (ETags, refs, canonical key order). Service wraps scope/approval/audit; sealed projects materialize `.voyabon/worktree` while unlocked, reseal writes, and remove the tree on lock/idle/shutdown.
- Player: project + optional campaign + profile -> UnlockState/decks/AI/tutorial state; actions (+ seat-1 `runOpponentAi`) -> state -> autosave/match save -> outcome -> profile; player docs are canonical JSON under the data root.
- Render/UI: `DuelState`/scene -> read-only snapshot -> `DrawList` -> `Renderer2D` -> `GpuDevice`; runtime UI pointer hits route to `StartMatch`/`StartTutorialMatch`/`StartCampaignStage`/`ContinueMatch`/`Quit` effects.
- Package/init: `voyabon build <project>` writes deterministic `build/<project>/{bin,project,build-manifest.json}` (no timestamps); `voyabon init` scaffolds/validates a playable project. Both are local API/CLI operations, not service/MCP methods.

## Conventions and gotchas

- No floating point in game state (integer; runtime uses Q16.16 `core::Fixed`, duel stays integer); seeded SplitMix64 RNG; fixed-step tick. Determinism is per-architecture across OSes (x86_64 vs arm64 little-endian proven; big-endian untested) — floats/randomness in state break replay checksums.
- Runtime (M8b.0/M8b.1): `voyabon-runtime` links `voyabon-core` only (SDL-free); `voyabon-runtime-render2d` is the only fixed→float conversion point in the bridge; `voyabon-runtime-audio-sdl` is an optional separate SDL3 target. Rotations are turns `[0,1)`; trig is a committed integer quarter-wave table; checked arithmetic returns `runtime-overflow`; coordinates bound ±1024. Scene/prefab format 1 canonical JSON (2-space, sorted arrays, decimal-string fields, JSON floats rejected, unknown fields/components rejected, defaults omitted, `transform` always emits position/rotation/scale); scenes have single-root non-nested prefabs (no `prefab_instances` inside prefabs), overrides target existing transform/quad fields with `/component/field` paths; bounds 4096 entities, 1024 instances, 4096 overrides/instance, depth 64. New M8b.1 components: `collider`/`body` (root/local-transform physics only, colliders ignore scale, dynamic mass/inertia bounded), `sprite`/`animation`, `tilemap` (embedded; no new doc dirs; flip flags snapshot-only), `particles` (per-emitter seed from world seed+EntityId, caps), `audio_source` (excluded from checksum). Asset docs `sprites/`/`atlases/`/`animations/` format 1, pure atlas packing + `assets/.cache/atlases/<id>/<hash>.json` cache path (cache writes/cooking in M8b.2), reference guards. Physics is discrete-with-substeps (no CCD/joints/sleep), sequential impulses with warm start; overlap queries sorted by EntityId, raycasts by (distance, EntityId). Runtime IDs monotonic/non-recycled (1.., 4096 alive cap); queries ascending EntityId; expansion order scene entities sorted by id then instances sorted by id/prefab entities sorted by id; keys `instanceId/entityId`. 60 Hz step order input/action events → physics → transform resolve → animation → particles → audio emission; failed ticks roll back atomically. Checksum FNV-1a 64 (`voyabon-runtime-state/2`, logic version 2) over seed/RNG/tick/entities/transform/quad/new components/asset doc hashes/physics config+contacts+warm cache/action+animation state/events/particle emitter state (not transform cache/presentation alpha/audio); `FixedStepAccumulator` integer rational adapter clamps 4 steps/frame by default and keeps fractional alpha. Legacy 3-arg bridge draws unrotated quads only (rotated skipped); 4-arg resolver overload maps sprites/tiles/animation frames to `SpriteDraw` with rotation at float boundary.
- Canonical JSON (stable key order) and plaintext card projects by default; sealed projects are opt-in and service-only. FNV-1a 64 is a fast identifier/checksum (ETags, content/manifest hashes, replay checksums, audit `params_hash`), not collision-resistant or authentication; use SHA-256 where that matters.
- Duel contracts (why: legacy projects/states/checksums/replays must stay byte-identical): replay is v7 (v2-v6 readable); optional board/zone/target/stack fields serialize only when non-empty/nonzero; default `AiPolicy{}` is legacy-greedy-equivalent; simulation/balance/CLI/MCP keep legacy greedy unless calling the duel API directly; AI policy never enters duel state/checksums/replay/duel config. Full contracts: [`documents/engine-design.md`](documents/engine-design.md) §§5.4c-5.4i.
- Build split: `voyabon-gui`/`voyabon-cli` link lightweight `voyabon-service-client`, not full `voyabon-service`; vault/libsodium, MCP-HTTP server, and QuickJS runtime objects do not resolve into GUI/CLI (CLI links `voyabon-code` catalog with private `voyabon-quickjs`; GUI/CLI link `voyabon-eval`, carrying `voyabon-mcp` protocol core). SDL3 is fetched only for GUI/player/SDL_GPU consumers, ImGui only for GUI; `VOYABON_BUILD_RENDER2D_SDLGPU` shadows off with no consumer; headless presets skip SDL3/ImGui.
- Platform-specific code belongs in internal `voyabon-platform`, not scattered `#ifdef _WIN32`; file I/O binary, paths UTF-8.
- Dependencies: pin by URL + SHA256 `URL_HASH`; update `THIRD_PARTY_NOTICES.md`/`LICENSES/` with any change.
- Git LFS (why: shader artifacts are hash-pinned build inputs that must survive tarballs): binary media extensions (`.png`/`.jpg`/`.jpeg`/`.gif`/`.webp`/`.bmp`/`.tga`/`.psd`, `.wav`/`.ogg`/`.mp3`/`.flac`, `.ttf`/`.otf`/`.woff`/`.woff2`) use LFS rules in `.gitattributes`; run `git lfs install --local && git lfs pull` (2.12+); compiled `src/render2d/shaders/compiled/**` and SVG stay plain Git; `cmake/verify-lfs.cmake` rejects unresolved pointers without needing git. History was not rewritten, so old binary blobs remain.
- Player/package: player reads project/package docs and only acts through the rules API; `buildPackage` requires output root named `build`, writes only `build/<project>/`, skips `.voyabon`/`assets/.cache`, emits a timestamp-free manifest (engine version, FNV-1a 64 content/seed hashes, target, layout); fixed match-0 seed ties player `--smoke` checksum to CLI simulation. Profile/saves live under `--data-dir`/per-user config as atomic bounded canonical JSON (FNV-1a 64 checks are integrity, not auth; profiles have no checksum); GUI Play is profile-less/session-only; tutorial practice never autosaves or changes match stats.
- Sealed projects: unlocked `.voyabon/worktree` is same-UID plaintext; embedded CLI/GUI/stdio-MCP file access is unsupported; manifest paths/sizes/hashes are plaintext by design; project id is persistent (`project_id` in `project.json` + `sealed/manifest.json` v2; v1 readable/migrated); default envelope is Git-ignored `<project>/.voyabon/key-envelope.json`.
- Service: project mutations serialize behind a recursive guard; approval execution holds it across precondition recheck + dispatch; GUI card/deck saves send loaded ETags and surface `version-mismatch`; collaboration primitives (locks, handoffs) are advisory and same-UID access bypasses them; code mode is capability-bound, not a sandbox. `describe()` covers name/permission/description/typed params/`write_when`/shared `$defs`; MCP validates `jsonrpc:"2.0"`; local `list_skills`/`get_skill` require the read scope.
- Runtime UI: `routePlayUiControl` ignores stale/wrong-screen/locked/paged controls and emits effects for the adapter to commit; controls are mouse/touch-only. Screen/state details: [`documents/engine-design.md`](documents/engine-design.md) §§5.4f-5.4j.
- Renderer: `voyabon-render2d` public headers stay SDL-free; GUI uses SDL_GPU + ImGui SDL_GPU3 on a shared `SdlGpuDevice` (requires `VOYABON_BUILD_RENDER2D_SDLGPU=ON`); `voyabon-player`'s direct-swapchain view is its only windowed view (no SDL_Renderer fallback); shaders are selected via `SDL_GetGPUShaderFormats()` from committed artifacts (no runtime compiler; regenerate offline with pinned SDL_shadercross; 30-file SHA256 manifest). Paper materials, sort key `(layer, order, ySortDepth)`, forward lights capped 0/4/8 by Low/Medium/High; tier-2 lightmaps/shadows/post are not implemented.
- Mobile: SDL_GPU-only (Vulkan Android, Metal iOS; no GLES3/bgfx fallback); Low 480x270 default (Medium 640x360, High 960x540, portrait swaps); ASTC4x4 sampled-only, no asset cooking; Android offline toolchain lives outside the repo; APK install/on-device and iOS build/on-device validation are deferred and not claimed.
- Deterministic aggregates omit host-dependent `jobs`; `jobs.maximum` is fixed 64 in service/MCP. After editing `documents/status.json`, regenerate with `cmake -DVOYABON_WRITE_STATUS=ON -P cmake/verify-status.cmake`; run `cmake -P cmake/verify-docs-links.cmake` after doc/link changes.

## External dependencies

| Library | Use |
|---|---|
| nlohmann/json 3.11.3 (MIT) | Project/state/schema JSON |
| GoogleTest 1.15.2 (BSD-2-Clause) | Tests |
| Dear ImGui docking `5635ee04` (MIT) | Editor UI |
| SDL3 3.4.22 (zlib) | Windowing/input/renderer (GUI, player view, optional render2d SDL_GPU backend) |
| stb `6b5799ba` (public domain/MIT) | Image probing, thumbnails, player ASCII font |
| QuickJS-ng 0.18.0 (MIT) | Code-mode runtime behind `CodeRuntime` |
| libsodium 1.0.22 (ISC) | Vault crypto; Windows uses the pinned MSVC archive |
| SDL_shadercross `2397ead4` (Zlib) | Build-time-only offline shader cross-compiler; not linked at runtime |

## Decisions

- EV-43: `voyabon-duel` (not core) owns the game rules layer; typed API is the single mutation path; adapters stay thin; sealed projects are service-only; collaboration primitives are advisory.
- EV-95/97/111/118/119/122/127/142/156: v1.0.0 is the development-environment/toolchain release; product direction is card-game-first; platform breadth is frozen except web export (G-21 web, in scope, unscheduled, backend undecided) and opt-in telemetry/crash reporting (G-20, in scope, unscheduled). Any gap starts only with a user decision, a roadmap phase with exit criteria, and an EV entry.
- EV-128..136: SDL_GPU-only baseline, pinned/committed shaders, SDL-free render2d core, read-only play-scene, paper materials/lights/tiers, Android wrapper/staging; direct-swapchain player view is the only windowed view.
- EV-150..169: runtime UI toolkit/screens shared by GUI Play and player; profile/save/campaign persistence (`--data-dir`); AI policies wired into Play/player but legacy-equivalent by default; meta formats headless/read-only with API/CLI/service handlers (no player/GUI meta UI, no `meta.json`, no new MCP tools); tutorial is generic English copy with no project document/DSL; Git LFS forward-only with compiled shaders plain Git. Evidence in [`documents/AIWorkflow.md`](documents/AIWorkflow.md).
- EV-157: Phase 8b was deferred until all scheduled gaps are done (now satisfied; activated by EV-170). Hard rule: never edit bundled game/demo content under `projects/` unless explicitly requested; see [`AGENTS.md`](AGENTS.md).
- EV-170: Phase 8b activated (runtime/scene/authoring, including G-10/G-11) with fixed exit criteria and milestones M8b.0-M8b.5. Locked: SDL-free deterministic `voyabon-runtime` (integer/fixed-point state, seeded RNG, fixed-step ticks, tick-batching invariance); `voyabon-render2d` presentation-only; typed-API canonical JSON format-1 documents under `scenes/`, `prefabs/`, `sprites/`, `atlases/`, `animations/`; no new dependency; no `projects/` edits.
- EV-171: Phase 8b research recorded before M8b.0 coding (no implementation): M8b.0 proposals (core Q16.16 `Fixed` + decimal-string JSON, turns rotation + deterministic trig, sparse-set typed components sorted by EntityId with no ID recycling, scene/prefab format 1 with non-nested prefabs and entity/JSON-pointer overrides, 60 Hz ticks + integer rational adapter accumulator, programmatic ActionMap in M8b.0, SceneSnapshot + separate render2d bridge, tests); later system research (fixed-point physics, atlas/animation, tilemaps, particles, SDL3 audio, authoring/play-in-editor, standalone runtime, G-10/G-11); external project licenses and papers; AI-first intent/back-briefing/clarification and token-efficiency priorities.
- EV-172: M8b.0 approved and delivered: `voyabon-runtime` (SDL-free; links core only) + `voyabon-runtime-render2d`; 31 runtime tests and a runtime scene/prefab fuzz target; no new dependency, no API/package/seal/editor/GUI/player changes, no `projects/` edits.
- EV-173: M8b.1 approved and delivered: action events, fixed-point 2D physics (`PhysicsWorld`, sequential impulses, queries/raycast), typed sprite/atlas/animation docs + deterministic packing/cache paths, animation playback/events, tilemap component/bridge, CPU particles, audio commands (`NullAudioBackend` + optional SDL3 adapter), reference guards; 49 runtime tests (ctest 72, GoogleTest 870), 23 fuzz targets; Q16.16 retained; no new dependency, no API/package/seal/editor/GUI/player changes, no `projects/` edits; M8b.2 next, M8b.2-M8b.5 not started.

## Current limits

- Open items (all deferred/unscheduled or out of scope), audit state, and deferred external checks (SteamOS hardware/display, Googlebook OS VM/device, Android on-device, iOS build/on-device, Linux hardware Vulkan, macOS notarization): [`documents/status.md`](documents/status.md), [`documents/gap-register.md`](documents/gap-register.md), [`documents/known-issues.md`](documents/known-issues.md).
- Phase 8b (runtime, scene/authoring, physics, audio, animation, tilemaps, G-10 hot-reload, G-11 profiler) is active (EV-170; milestones M8b.0-M8b.5); M8b.0 complete (EV-172, `documents/2d-runtime.md` §4.11), M8b.1 complete (EV-173, §4.12); M8b.2 next and M8b.2-M8b.5 not started. M8b.1 limits: physics discrete-with-substeps only (no CCD/joints/sleep; pair cap 32768, contact cap 16384), root-local physics transforms, tile flip flags snapshot-only, negative-scale sprites not mirrored, SDL3 audio adapter applies volume/pitch but ignores pan/loop and replays one buffer per Play, snapshot item cap 65536, atlas cache file/page materialization and audio asset catalog/project wiring deferred to M8b.2; numeric caps/ranges in `documents/2d-runtime.md` §4.12. Tier-2 lighting/shadows/post and remaining M8.5 mobile validation are unclaimed; see [`documents/2d-renderer.md`](documents/2d-renderer.md), [`documents/mobile.md`](documents/mobile.md).
- Feature limits: one player autosave slot (named slots API-only), read-only collection, match-save FNV-1a 64 is integrity not auth, GUI Play profile-less/session-only; AI hard lookahead is bounded (top 16 + one legacy reply); meta formats are headless engine/API/CLI only; tutorial copy generic English, practice not scripted; fuzzing is deterministic mutation, not coverage-guided. Details in [`documents/engine-design.md`](documents/engine-design.md), [`documents/fuzzing.md`](documents/fuzzing.md).

## Metadata

Updated: 2026-12-31. Scope: M8b.1 delivery (EV-173): update status, runtime architecture/component/lookup/gotcha/decision/limit entries for physics, asset documents, animation, tilemaps, particles, audio boundary, snapshot bridge, tests/fuzz counts; M8b.1 complete, M8b.2 next, M8b.2-M8b.5 not started.
