# AIHelper.md - Voyabon

AI-native card-game development environment: deterministic C++23 engine, typed API, Dear ImGui editor, curated MCP adapter, lightweight player, and secure object store; detail stays in linked docs/source.

**Status:** see [`documents/status.md`](documents/status.md) for the canonical current phase,
test/artifact counts, release state, open audit items, and deferred external checks. No phase
implementation is active; Phase 11 (documentation/onboarding, EV-147), Phase 12 (playable
card-game depth, EV-146), the bounded Phase 13 P13.1 G-05 play-interaction slice (EV-153), and
Phase 14 G-05 runtime UI (EV-154: custom runtime UI toolkit, main menu, HUD, settings, deck
select) are complete; Phase 8b (runtime/scene/authoring) is scheduled for the 1.1 release after
v1.0.0 (EV-156; not started). EV-155 recorded interactive GUI/player hardware validation on
Windows D3D12 hardware (AMD Radeon 8050S), while Linux hardware Vulkan validation remains
pending; `v1.0.0` remains the development-environment/toolchain release; platform breadth is
frozen (EV-142) except web export (G-21) in scope (EV-156). EV-156 recorded all remaining gap
product decisions and no gap implementation is scheduled beyond Phase 8b's G-10/G-11. Detail:
[roadmap](documents/roadmap.md), [gap-register](documents/gap-register.md),
[known-issues](documents/known-issues.md), [platforms](documents/platforms.md),
[mobile](documents/mobile.md), [release notes](RELEASE_NOTES.md).

## Quick facts

| Area | Fact |
|---|---|
| Engine | `voyabon-core`: integer game state (no floats; Q16.16 `Fixed` reserved/unused by the duel), seeded SplitMix64 RNG, canonical JSON, fixed-step tick |
| Game | `voyabon-duel` is the current CardForge rules/effects engine (not `core`): immediate damage/heal/draw/destroy/exile/discard, `condition` batches over six closed state checks, card `timing` (sorcery default/instant), `kind` (spell default/entity + health), `alternative_cost` (`life`/`discard`), keywords `ward N`/`hexproof`/`lifesteal`, board entities with explicit targeting, zones graveyard/exile/discard/sideboard, priority/stack with implicit auto-pass, trigger/continuous effects active from played pile or board; replay v7/balance build on it |
| Mutation | One path: typed `voyabon-api`; CLI, GUI, MCP, code mode, and player are adapters, never direct state writers |
| Editor / player | Dear ImGui docking shell on SDL_GPU (`ImGui_ImplSDLGPU3`) with Home/Art/Design/Code/AI Ops/Play; `voyabon-player` direct-swapchain `SdlGpuDevice`+`Renderer2D` is the only windowed view (no SDL_Renderer fallback), plus headless fixed-seed `--smoke`; Play and card editor handle entity targets/zones; EV-153 adds the shared headless Play picker (mana vs alternative-cost mode choice, explicit highlighted/paged entity targets) and selectable board entity cards with HP badges in both GUI Play and the player; EV-154 adds the shared runtime UI toolkit/screens (main menu, deck select, settings, HUD); EV-155 records interactive GUI/player hardware validation on Windows D3D12 hardware |
| Runtime UI | Custom headless toolkit (`voyabon::ui`, EV-154) in `voyabon-play-scene`: MainMenu/DeckSelect/Settings/Playing screens, main menu, deck select (first two deck slots, paged rows, card/sideboard counts), settings (quality tier + HUD hints, in-memory), toolkit HUD (HP/mana bars, counts, status, Menu/End Turn/Pass Priority, match-over New Match/Main Menu); shared `RuntimeUi` hit routing in GUI Play + player; settings apply to renderer lighting/hint visibility; no new mutation path or format change; EV-155 validates both interactively on Windows D3D12 hardware |
| Packaging / init | `voyabon build <project>` writes deterministic `build/<project>/{bin,project,build-manifest.json}` (no timestamps); `voyabon init <dir> [--name NAME]` scaffolds/validates a playable project; both are local API/CLI operations, not service/MCP methods |
| Service / MCP | Authenticated local JSON-RPC over UDS/TCP with scopes, approvals, audit, project-wide mutation serialization; dual-era MCP (stdio `2025-06-18` + service-hosted HTTP `2026-07-28`); `jobs.maximum` fixed 64 |
| Vault / security | Argon2id master key -> project KEK -> per-object DEK (XChaCha20-Poly1305); sealed projects are service-only; `voyabon-service` is a policy/audit boundary, not an OS sandbox |
| Platforms | WSL Linux is the only fully supported dev environment; Windows/macOS/Linux packaging, SteamRT4, and manylinux build/test evidence lives in [platforms](documents/platforms.md); ChromeOS dropped; SteamOS hardware/display and Googlebook OS device validation deferred (EV-122); platform breadth frozen (EV-142) except web export (G-21) in scope but unscheduled (EV-156) |
| Mobile / offline Android | SDL_GPU-only (Vulkan Android, Metal iOS), Low 480x270 default, ASTC4x4 sampled-only (no cooking); Android toolchain is cached outside the repo and builds offline (EV-141); setup/commands in [mobile](documents/mobile.md) §3 |
| Gates | `./verify.sh` (build + ctest + status/docs/CI checks), `./verify-install.sh`, `./verify-determinism.sh`, `./verify-sanitizers.sh`; `-DVOYABON_RENDER2D_GPU_TESTS=ON` adds the `gpu`-labeled SDL_GPU smoke; current counts live in [status](documents/status.md) |

## Architecture

```
core (integer state, reserved Q16.16 utility, RNG, JSON, tick)
  |- duel (CardForge rules incl. board/targeting/zones) -> replay (v7) -> balance
  |- vault (libsodium) -> service object store
api (typed project/card/deck/asset/template/simulation/authoring/check/package)
  |- editor (headless documents/commands) -> gui (ImGui on SDL_GPU, SDL3 windowing)
  |- cli, dsl/lsp, mcp, code, agent
play-scene (read-only Play snapshot, card plans, Play picker, runtime UI toolkit/screens)
  |- render2d (presentation only; DrawList + Renderer2D + SDL_GPU backend)
player (read-only presentation over duel/replay/platform + SDL3 + play-scene)
service (tokens/scopes/approvals/audit, modern MCP HTTP, sealed projects)
platform (files/locks/ACL/sockets/argv/spawn)   render2d (presentation only)
```

- `voyabon-core` is deterministic/headless; its tick-clock rules API exposes `getLegalActions`/`applyAction` with `advance` as its only action, while game `getLegalActions`/`applyAction` live in `voyabon-duel`.
- `voyabon-service` is a policy/audit boundary (not an OS sandbox); `voyabon-platform` is internal portability (not a capability grant or second API); `voyabon-player` is read-only presentation; `voyabon-render2d` consumes a read-only snapshot.

## Components

| Component | Responsibility | Start here |
|---|---|---|
| Core | Integer state, reserved Q16.16 utility, hash/RNG, errors, cards (optional `kind`/`health`), decks (optional `sideboard`), loader, JSON Schema, shared internal text/JSON/path/atomic-write utilities (`util.hpp`) | `src/core/` |
| Duel / replay / balance | CardForge state/effects/legal actions/conditions/alternative costs/keywords/priority-stack/triggers/continuous/board entities/explicit targets/zones/match end; JSONL replay v7 (`alternative_cost` play marker, board/graveyard/exile/discard/sideboard + `target_id`, `pass`/stack/priority, hex 64-bit fields, checksums; v2-v6 readable), seek, mass sim, balance/matchup/sensitivity reports (deck analysis v2, report v4) | `src/duel/`, `src/replay/`, `src/balance/` |
| Vault / platform | Key envelopes, DEKs, sealed files, recovery codes/shares, rotation, memory locking; bounded reads, atomic/copy writes, locks, ACLs, sockets, UTF-8 argv/paths, spawn | `src/vault/`, `src/platform/` |
| API / editor | Typed services, ETags, atomic writes, schema/manifest, package build; headless document/command stack | `src/api/`, `src/editor/` |
| Service | Auth, scopes, approval queue, audit, path policy, vault/object/sealed APIs, locks, handoffs; lightweight `voyabon-service-client` for GUI/CLI | `src/service/` |
| MCP | Curated stdio/HTTP tools, resources, prompts; service-hosted `search`/`execute` | `src/mcp/` |
| CLI / DSL / LSP | Commands (`validate`, `check`, `run`, `build`, ...), card DSL compile (`timing`, `kind`, `health`, entity/zone effects), stdio language server (hover/completion incl. entity tokens) | `src/cli/`, `src/dsl/`, `src/lsp/` |
| Skills / evals | Agent Skills catalog and transcript-based held-out eval harness | `src/skills/`, `src/eval/`, `skills/`, `evals/` |
| Code mode | Generated JS/TS SDK, deterministic search, capability-bound QuickJS runtime (not a sandbox) | `src/code/` |
| GUI / player | Role workspaces, documents, art/templates, balance/replay, Code, AI Ops, Play; lightweight play view + deterministic smoke | `src/gui/`, `src/player/` |
| Runtime UI | Headless toolkit (`UiTheme`/`UiLayout`/`UiCanvas`), screen/deck/settings model (`PlayUiState`/`routePlayUiControl`/`applyPlayUiDecks`), MainMenu/DeckSelect/Settings/HUD rendering and `RuntimeUi` hits in `play_scene`; shared by GUI Play and player | `src/play/include/voyabon/{runtime_ui,play_ui}.hpp`, `src/play/src/{runtime_ui,play_ui,play_scene}.cpp` |
| Renderer | `voyabon-render2d` presentation core, committed SPIR-V/DXBC/DXIL/MSL shaders, optional SDL_GPU backend, `voyabon-play-scene`, paper materials/normal maps/forward lights/quality tiers, M8.5 mobile profile/safe-area/touch/lifecycle and ASTC4x4/RGBA8 policy | `src/render2d/`, `src/play/`, `src/gui/src/play_view.*` |

## Where to look

| Task | Start here |
|---|---|
| Build and test | [README.md](README.md) quick start; [AGENTS.md](AGENTS.md); `./verify.sh`; add `-DVOYABON_RENDER2D_GPU_TESTS=ON` for the `gpu`-labeled SDL_GPU smoke |
| Player / package / init | [engine-design](documents/engine-design.md) §7.5; `src/player/`, `src/play/`, `src/api/src/package.cpp`, `src/api/src/init.cpp`, `src/cli/src/main.cpp`, `tests/play_scene_test.cpp`, `tests/player_package.cmake`, `tests/init_cli.cmake`, `tests/acceptance_eval.cmake`, `evals/design-to-deploy.json` |
| Runtime UI (G-05) | [engine-design](documents/engine-design.md) §5.4f; [2d-renderer](documents/2d-renderer.md) §18; `src/play/include/voyabon/{runtime_ui,play_ui}.hpp`, `src/play/src/{runtime_ui,play_ui,play_scene}.cpp`, `src/gui/src/{viewport,render_panels,play_view}.cpp`, `src/player/src/render2d_view.cpp`, `tests/play_scene_test.cpp` (`RuntimeUiToolkit.*`, `RuntimeUi.*`), `tests/play_view_test.cpp` (`PlayView.RendersRuntimeUiScreensDeterministically`), `tests/gui_shell_test.cpp` (`PlayUiState.RestartUsesSelectedDecksAndPreservesScreen`), EV-154 in [AIWorkflow](documents/AIWorkflow.md) |
| Cross-OS determinism | `tests/cross_os_determinism.cmake` (47 checks with GUI smoke / 46 without, including service manifest; current count tracked in [status](documents/status.md); live service transport excluded; 47/47 hosted-green in EV-151), `tests/compare_cross_os_manifests.cmake`; `linux-cross-os`/`cross-os-determinism` jobs; `cmake/verify-docs-links.cmake`; [platforms](documents/platforms.md) |
| Linux quality gates | `./verify-sanitizers.sh`, `./verify-determinism.sh`, `./verify-install.sh`; `.github/workflows/linux-quality.yml`; [platforms](documents/platforms.md) |
| Windows full gate / packages | `windows-msvc-release`; `cmake/verify-windows-package.cmake`; hosted `windows-clangcl` engine job in `.github/workflows/windows-engine.yml`; [platforms](documents/platforms.md) |
| SteamOS / SLR4 | `./verify-steamrt4.sh`; `linux-steamrt4.yml`; [platforms](documents/platforms.md) |
| Linux packaging / manylinux | `./verify-manylinux.sh` (`packaging/linux/`, `packaging/flatpak/org.voyabon.Voyabon.yml`, `cmake/toolchains/manylinux_2_28.Dockerfile`, `linux-manylinux.yml`); [platforms](documents/platforms.md) |
| Googlebook OS / P9.7 | [googlebook](documents/googlebook.md); `packaging/linux/googlebook-verify.sh`; `./verify-manylinux.sh --distro googlebook`; [platforms](documents/platforms.md) |
| Engine / API / service docs | [engine-design](documents/engine-design.md), [blueprint](documents/blueprint.md), [service-security](documents/service-security.md), [mcp-conformance](documents/mcp-conformance.md), [collaboration](documents/collaboration.md) |
| Renderer plan / GPU smoke | [2d-renderer](documents/2d-renderer.md) §§14-17; `src/render2d/`, `src/play/`; shaders in `src/render2d/shaders/`; tests in `tests/render2d_test.cpp`; decisions in [AIWorkflow](documents/AIWorkflow.md) EV-128..EV-136 |
| Mobile / offline Android | [mobile](documents/mobile.md) §3 offline commands; `src/render2d/include/voyabon/render2d/mobile.hpp`, `src/player/src/render2d_view.cpp`, `packaging/android/`, `tests/mobile_test.cpp`, `tests/android_packaging.sh`; `CMakePresets.json` preset `android-arm64-release`; missing `ANDROID_NDK_HOME` fails clearly; decisions EV-135/EV-136/EV-138/EV-141 in [AIWorkflow](documents/AIWorkflow.md) |
| 1.0 completion / release | [roadmap](documents/roadmap.md) Phase 10 (EV-127); [RELEASE_NOTES.md](RELEASE_NOTES.md); [README.md](README.md) quick start; [CONTRIBUTING.md](CONTRIBUTING.md), [SECURITY.md](SECURITY.md), [SUPPORT.md](SUPPORT.md) |
| Judge audit backlog / Phase 9 quality gates | [known-issues](documents/known-issues.md) §6: P0/P1 cleared, P2-01/02/05/06/07 cleared (EV-140), P2-04 fixed (EV-147), P2-03 fixed (EV-149); P3 decided EV-142 (Phase 12 card depth activated, v1.0.0 confirmed, platform breadth frozen); P12.2 interaction model + ordering contract in [engine-design](documents/engine-design.md) §5.4c (EV-144), P12.3 entities/targeting/zones delivered EV-145, P12.4 conditions/alternative costs/keywords delivered EV-146 (Phase 12 complete) |
| Gap decisions / 1.1 plan | [gap-register](documents/gap-register.md) EV-156 decisions; [roadmap](documents/roadmap.md) Phase 8b scheduled for 1.1 (not started); web export and G-08/G-16/G-20 in scope but unscheduled; G-06/G-09 next-phase candidates; G-24 Git LFS; no gap implementation scheduled |
| Card interaction model | [engine-design](documents/engine-design.md) §5.4c (queue/ordering contract), §5.4d (board entities/targeting/zones), §5.4e (conditions/alternative costs/keywords), `src/duel/src/effects.cpp`, `src/duel/src/duel_state.cpp`, `src/play/include/voyabon/play_interaction.hpp`, `tests/duel_test.cpp`, `tests/replay_test.cpp`, `tests/play_scene_test.cpp`, `skills/card-design/SKILL.md` |
| AI teaching layer | [ai-context](documents/ai-context.md) |
| Repository review subagents / local skills | [AGENTS.md](AGENTS.md) "Project subagents"; `.opencode/agents/`, `.opencode/skills/docs-sync-audit/` |
| Decisions and history | [AIWorkflow](documents/AIWorkflow.md) (append-only EV log) |

## Data flow

```
project.json + cards/decks + duel.json -> loadProjectSession -> DuelState
  -> actions (one per tick; mana or alternative-cost payment, priority/stack instant responses, triggers, conditions, explicit entity targets/keywords) -> replay JSONL v7 (alternative_cost marker, board/zone/target fields; v5/v6 pass/stack; hex hashes, checksums) / aggregates
write: adapter -> voyabon-api -> validated atomic JSON (ETags, refs)
package: project -> api::Client::buildPackage -> build/<project>/{bin, project, build-manifest.json} -> voyabon-player <package> or --smoke (same fixed match-0 checksum as CLI simulate)
service: hello/token -> scope + write check -> auto: audit + API
  -> queue: preview + approvals.json -> admin decision -> execute once
vault: passphrase -> master key -> project KEK -> per-object DEK -> sealed object
  -> sealed projects materialize .voyabon/worktree while unlocked, reseal writes, remove on lock
render: DuelState/scene -> read-only snapshot -> DrawList (materials/lights) -> sort/cull/batch -> GpuDevice -> scene pass (RGBA8 virtual target, material pipelines, forward lighting uniforms) -> composite pass (integer letterbox, nearest; swapchain/offscreen)
runtime UI: PlayUiState -> UiCanvas/UiLayout screens + HUD (MainMenu/DeckSelect/Settings/Playing) -> RuntimeUi hits -> routePlayUiControl -> screen/settings transition or adapter startSelectedMatch (applyPlayUiDecks -> duel::createDuel); no project writes
```

## Conventions and gotchas

- No floating point in game state; plain integer state today (Q16.16 `Fixed` is a reserved utility, unused by the duel), seeded RNG, fixed-step simulation.
- Build split (EV-140): `voyabon-gui`/`voyabon-cli` link lightweight `voyabon-service-client`, not full `voyabon-service`; vault/libsodium, MCP-HTTP server, and QuickJS-runtime objects do not resolve into GUI/CLI binaries (CLI still links `voyabon-code` catalog with private `voyabon-quickjs`; GUI/CLI link `voyabon-eval`, carrying `voyabon-mcp` protocol core). SDL3 is fetched only for GUI/player/SDL_GPU consumers, ImGui only for GUI; `VOYABON_BUILD_RENDER2D_SDLGPU` is shadow-off with no consumer; headless presets skip SDL3/ImGui.
- FNV-1a 64 is a fast non-cryptographic identifier (ETags, content/manifest hashes, replay checksums, audit `params_hash`), not collision-resistant/authentication; use SHA-256 where collision resistance is required.
- JSON stays canonical (stable key order); plain-text card projects; sealed projects are opt-in and service-only.
- `voyabon-core`'s only action is `advance`; the duel layer owns game `getLegalActions`/`applyAction` (EV-43), so do not turn core into a rules layer.
- Interaction model (EV-144, contract in engine-design §5.4c): card `timing` defaults to `sorcery` (omitted from JSON) and `instant` is playable only with priority while the stack is non-empty; the stack is LIFO, explicit `pass` is a tick action, implicit auto-pass happens when the priority holder has no affordable instant (so legacy projects/states/checksums stay byte-identical). One resolving item applies immediate effects in source order; `trigger` (`card_played`/`turn_start`/`damage_taken`, subject self/enemy/any) and `continuous` effects are static from the played pile or board, only after the card finishes resolving. Triggers caused during a batch queue after the batch, ordered active player first then played-pile/effect order; continuous modifiers stack additively and clamp each effect to [0, kMaxDamage] (a zero amount fires no `damage_taken`); resolution is bounded (4096 steps/1024 stack items) with `resolution-limit-exceeded`. Legacy state JSON omits `stack`/`priority_player`/`passes`/`turn_pending`; replay format is v7 (v2-v6 readable).
- Board entities/targeting/zones (EV-145, contract in engine-design §5.4d): optional card `kind` (`spell` default/`entity`) with bounded `health`; entities enter the owner's `board` after resolving, damage floors at 0 (lethal -> `graveyard`), heal caps at card health, `destroy`/`exile` move to graveyard/exile, `discard <n> [to self|enemy]` moves newest hand cards to `discard`; explicit `targetInstanceId`/`target_id` chooses a board entity (one scope per card, missing target = invalid-target, target gone at resolution = fizzle, no valid target = not legal), and deck files accept optional `sideboard` loaded at `createDuel` (never dealt). Trigger/continuous records are active from the played pile **or** board (played order then board order). State/JSON/checksums stay byte-identical for legacy states/actions because board/zone fields and target ids serialize only when non-empty/nonzero; replay v6 gates the new vocabulary (v5/older logs carrying it are rejected); balance deck analysis is format v2 and report format v4 (legacy readable).
- Card expressiveness (EV-146, contract in engine-design §5.4e): `condition` wraps immediate effects with a closed predicate (`self_hp_at_most`/`enemy_hp_at_most` value 0..kMaxHp, `self_controls_entity`/`enemy_controls_entity`, `self_hand_at_least`/`enemy_hand_at_least` value 0..kMaxDamage) evaluated at resolution for the controller (false skips nested effects; nested effects count toward cumulative bounds and the single entity target scope). Card-level `alternative_cost` is `life` (requires HP > N, pays HP, no `damage_taken`) or `discard` (requires N other hand cards, moves newest remaining cards to discard); legal actions list mana then alternative modes, `DuelAction`/`ReplayEntry`/replay action events emit `alternative_cost: true` only then, policy prefers mana on ties. Keywords: `ward N` (entity-only; entity damage reduced by N, floor 0; destroy/exile unaffected), `hexproof` (entity-only; excluded from enemy_entity targeting, `invalid-target` reason hexproof; self_entity still allowed), `lifesteal` (any card; opponent-player damage heals controller by HP actually lost, capped at maxHp, including trigger-sourced effects; self-damage never heals). Duplicate keywords and ward/hexproof on spells are `invalid-keyword`; `canonical JSON` omits empty `alternative_cost`; replay format is v7 (v2-v6 readable, v6-or-older carrying `alternative_cost` rejected).
- Keep the platform layer internal; no scattered `#ifdef _WIN32` and no second mutation path.
- Player/package rules: player reads only and applies actions through the rules API; `buildPackage` requires an output root named `build`, writes only `build/<project>/`, skips `.voyabon` and `assets/.cache`, and emits a timestamp-free manifest (engine version, FNV-1a 64 content/seed hashes, target platform/arch, duel config, layout); the player auto-detects packages via `build-manifest.json`; fixed match-0 seed ties player smoke checksum to CLI simulation.
- Sealed-project limits/ids: unlocked worktree is same-UID plaintext; embedded CLI/GUI/stdio-MCP file access is unsupported; manifest paths/sizes/hashes are plaintext by design. The project id is persistent (`project_id` in `project.json` + `sealed/manifest.json` format v2; v1 readable/migrated from legacy path-derived envelope ids), so moving/cloning a sealed project works. Default envelope is Git-ignored `<project>/.voyabon/key-envelope.json`.
- Deterministic reports omit host-dependent `jobs`; `jobs.maximum` is fixed 64 in service/MCP; replay v7 adds the `alternative_cost` play-action marker, v6 adds board/zone state and `target_id`, and v5 adds `pass` actions and stack/priority state, while v4 hex 64-bit `seed_hash`/checksums and v2/v3 numeric logs remain readable; `seedHash` inputs accept hex or integer.
- Service project mutations serialize behind a recursive mutation guard; approval execution holds it across precondition recheck + dispatch. GUI card/deck saves send their loaded ETags and surface `version-mismatch`.
- `describe()` covers name/permission/description/typed params, `write_when` dynamic-write rules, and shared `$defs` type/view schemas; full project-file shapes via `project.schema`, scopes in `service.manifest`; MCP validates `jsonrpc:"2.0"`, and local `list_skills`/`get_skill` require the read scope.
- Collaboration primitives (asset locks, handoffs) are advisory at the service boundary; same-UID access bypasses them; code mode is capability-bound, not a sandbox (do not claim process isolation).
- Renderer boundary (EV-154 update): `voyabon-render2d` is presentation-only and public headers stay SDL-free; optional `voyabon-render2d-sdlgpu` links SDL3 and selects committed SPIR-V/DXBC/DXIL/MSL artifacts via `SDL_GetGPUShaderFormats()` (no runtime compiler; regenerate offline via pinned SDL_shadercross; 30-file SHA256 manifest). GUI uses SDL_GPU + ImGui SDL_GPU3 on a shared `SdlGpuDevice` and requires `VOYABON_BUILD_RENDER2D_SDLGPU=ON`; `voyabon-player` direct-swapchain view is its only windowed view (`--render2d` compatibility flag). A custom runtime UI toolkit in `voyabon-play-scene` (`runtime_ui.hpp`/`play_ui.hpp`, EV-154) draws game-content menus/HUD/settings/deck select through render2d (ImGui remains the editor UI). M8.5 adds SDL-free `mobile.hpp` helpers, `GpuDevice::supportsTextureFormat` (RGBA8 default; ASTC4x4 optional sampled-only), `RenderOptions::safeArea`, and `Renderer2D::releaseSceneTarget`.
- Runtime UI (EV-154): `PlaySceneOptions.ui` carries `PlayUiState` (default screen `Playing`; player starts on `MainMenu`); `PlaySceneHitKind::RuntimeUi` stores `uiControl`/`uiValue`; `routePlayUiControl` handles per-screen transitions and ignores stale/wrong-screen controls and paging at a bound (`StartMatch`/`New Match` emit `PlayUiEffect::StartMatch`/`Quit` emits `Quit` without changing screen on Start; adapters commit `Playing` only after match creation succeeds; deckless projects reject start controls). `applyPlayUiDecks` copies the base config and applies valid player/opponent deck ids to `deckIds[0..1]` only; `initPlayUiState` preserves still-valid selections and falls back to config/first deck. GUI Play opens on the match table/HUD with a Menu button; player opens on MainMenu, ignores SDL key repeat, routes Escape/R through `routePlayUiKey` (Escape cancels an active picker or opens the menu, second Escape on menu quits; R restarts with selected decks and enters Playing on success), clears stale hits on Escape/R and ignores non-RuntimeUi hits outside Playing. Settings (`qualityTier`, `showHudHints`) are in-memory presentation-only; deck select/runtime controls are mouse/touch-only (Android Back not mapped); toolkit ignores non-finite/empty inputs and sanitizes single-line label/card/picker controls; deckless projects disable/reject Start Match and New Match; picker overlays remain unchanged/topmost; player quit clears stale hits and skips queued input/final frame; no project/duel/replay format or checksum change and no second mutation path.
- Mobile path (EV-135/EV-136/EV-138/EV-141): SDL_GPU-only (Vulkan Android, Metal iOS; no GLES3/bgfx fallback); `mobileProfile` defaults to Low 480x270 (Medium 640x360, High 960x540; portrait swaps); ASTC4x4 is block-aligned sampled-only with no asset cooking yet; safe-area layout centers the scene inside insets while the full output clears; `android-arm64-release` needs `ANDROID_NDK_HOME` (NDK r27+) and builds shared SDL3 + `libmain.so`; `packaging/android/` adds Gradle/SDLActivity wrapper (`VoyabonActivity` extracts `assets/voyabon/` to internal files) and `build-apk.sh`; **offline Android builds are supported** with the cached official toolchain outside the repo (`$HOME/android-tools/offline-env.sh`, `cmake-deps/`, `offline-cache/`; network disabled, `FETCHCONTENT_FULLY_DISCONNECTED=ON` + `FETCHCONTENT_SOURCE_DIR_*`, `build-apk.sh --sdl-android-project`; see [mobile](documents/mobile.md) §3). No emulator/system image; APK not installed/launched; remaining on-device/iOS validation deferred by EV-139.
- Renderer paper/budgets: sort key is `(layer, order, ySortDepth)`; batch compatibility is `(texture, normalTexture for Lit, material, blend)`. Materials: Unlit/Translucent use unlit sprite shader; Masked discards when `sample.a * tint.a < 0.5`; Lit samples optional `normalTexture` (shared albedo UVs, 1x1 flat-normal fallback) and ambient + forward lights from `RenderOptions::lighting`/`prepareLighting` (Point/Global only; Spot/Sprite/Freeform and invalid lights ignored/counted). `QualityTier` Low/Medium/High caps forward lights at 0/4/8; no extra pass or depth attachment; tier-2 lightmaps/shadows/post are future. Draw-call budgets: typical 1,000/2,000 sprites 4 draws (<20), 40-layer worst case 40 (<50). `voyabon-render2d-gpu-smoke` includes the default paper scene and `--expect-format`/`--swapchain`/`--benchmark` (local WSL llvmpipe SPIR-V and hosted Windows DXBC/macOS MSL `--expect-format` smoke confirmed on virtual/software devices, EV-151; Windows D3D12 hardware-GPU smoke/swapchain/benchmark recorded on AMD Radeon 8050S, EV-152 — hashes match llvmpipe, 0.28-0.48 ms/frame offscreen for 1,000-2,000 sprites; interactive GUI/player hardware validation recorded on Windows D3D12 hardware, EV-155; Linux hardware Vulkan validation pending). `voyabon-play-scene` is SDL-free/read-only: `ImageTextureCache` (stb_image -> `GpuDevice`, mtime invalidation), `appendCardPlan` (cover/contain, 3x3 nine-slice, wrapped/aligned embedded-font text; missing-texture outlines; custom fonts fall back to embedded pixel font; `cornerRadius`/circular badges draw square), `capturePlayScene`/`buildPlayScene` with hit targets.
- Keep dependencies pinned by URL + SHA256 and update `THIRD_PARTY_NOTICES.md`/`LICENSES/` with any change.

## External dependencies

| Library | Use |
|---|---|
| nlohmann/json 3.11.3 (MIT) | Project/state/schema JSON |
| GoogleTest 1.15.2 (BSD-2-Clause) | Tests |
| Dear ImGui docking `5635ee04` (MIT) | Editor UI |
| SDL3 3.4.22 (zlib) | Windowing/input/renderer (GUI + player view + optional render2d SDL_GPU backend) |
| stb `6b5799ba` (public domain/MIT) | Image probing, thumbnails, player ASCII font |
| QuickJS-ng 0.18.0 (MIT) | Code-mode runtime behind `CodeRuntime` |
| libsodium 1.0.22 (ISC) | Vault crypto; Windows uses the pinned MSVC archive |
| SDL_shadercross `2397ead4` (Zlib) | Build-time-only offline shader cross-compiler for committed render2d artifacts; not linked at runtime |

## Current limits

- Canonical status, test/artifact counts, open audit items, and deferred external checks:
  [`documents/status.md`](documents/status.md). No audit backlog items remain open (`AUD-P2-03`
  large translation-unit/shared-helper cleanup was fixed in EV-149; `AUD-P2-04` in EV-147).
- Renderer: Phase 8a M8.2-M8.4 and M8.5 mobile slices are delivered locally; hosted Windows
  DXBC/macOS MSL shader smoke is confirmed on virtual/software devices (EV-151), and Windows
  D3D12 hardware-GPU smoke/swapchain/benchmark is recorded on AMD Radeon 8050S (EV-152;
  0.28-0.48 ms/frame offscreen for 1,000-2,000 sprites, hashes match llvmpipe), and
  interactive GUI/player hardware validation is recorded on the same Windows D3D12 hardware
  (EV-155; no interactive/vsync-capped FPS timing captured). Phase 8b runtime/scene/authoring
  (including G-10/G-11) is scheduled for the 1.1 release after v1.0.0 (EV-156; not started).
  Remaining Android on-device/iOS validation, Linux hardware Vulkan validation, tier-2
  lightmaps/shadows/post, independent normal-map UV rects, configurable mask cutoff, and sprite
  document/schema integration remain or are deferred (EV-139/EV-156, not scheduled/not claimed).
  See [2d-renderer](documents/2d-renderer.md) and [mobile](documents/mobile.md).
- P5.7 remote MCP/OAuth is deferred; no isolated key-service process or encrypted manifest/opaque-id
  scheme is implemented. Platform breadth is frozen (EV-142) except web export (G-21) in scope but
  unscheduled (EV-156; console/stores deferred); ChromeOS/Crostini is dropped, Android offline
  toolchains stay outside the repo, and macOS notarization is a follow-up.
- Q-08 (cross-architecture determinism) is open; same-architecture identity has a cross-OS manifest
  gate covering 47 outputs with GUI smoke (46 without; fixed CLI/MCP/service/GUI-smoke outputs plus
  one per CardForge DSL card; live service transport excluded; current count in
  [`documents/status.md`](documents/status.md)). The current 47-output manifest is hosted-green
  (`47 outputs identical`, run 51924710136 at `39fa580`, EV-151; earlier 35-check manifests in
  EV-120/EV-121). Windows ASan is intentionally deferred.
- Fuzzing is a deterministic mutation gate, not coverage-guided. Gap decisions live in
  [gap-register](documents/gap-register.md) and no gap implementation is scheduled; G-02/G-03/G-04
  were the bounded Phase 12 exceptions. P12.3/P12.4 review follow-ups were cleared in EV-150 (shared
  `duel::matchOutcome` stalemate/outcome helper, board id validation, effect cap, balance
  entity/zone deltas, whole-card preview/forward validation, replay v5/v6 and viewer target
  validation, headless action-log summary, multi-target adapter tests); EV-153 delivered the
  bounded Phase 13 P13.1 G-05 play-interaction slice (`play_interaction` headless cost-mode and
  target picker, selectable board entity cards with HP badges and hidden-target paging, shared
  hit routing in GUI Play + player; single-action cards still apply immediately); EV-154 delivered
  Phase 14 G-05 runtime UI (custom headless toolkit `runtime_ui`/`play_ui`, shared main menu, deck
  select, settings, and toolkit HUD/match-over/menu controls in GUI Play + player; settings are
  in-memory, runtime controls mouse/touch-only, deck select covers the first two slots, quality
  tier flows to renderer lighting). Other gap decisions are in
  [gap-register](documents/gap-register.md) (EV-156: G-08/G-16/G-20/web export in scope but
  unscheduled; G-06/G-09 next-phase candidates; G-07 plan on activation; G-24 Git LFS;
  G-13 deferred; G-01/G-12/G-15/G-18 out of scope for now; no gap implementation scheduled). Structured
  condition/keyword authoring is JSON/DSL-first. See [engine-design](documents/engine-design.md)
  §5.4f and [2d-renderer](documents/2d-renderer.md) §18.

## Durable decisions

- EV-43: the duel layer, not `core`, is the current game engine.
- Phases 1-7: typed API is the single mutation path; adapters stay thin; sealed projects are service-only and vault keys stay in service memory (never in MCP/code); merge previews, asset locks, history, and handoffs are advisory.
- EV-95/EV-111/EV-127: Phase 8a is game-content-only (ImGui remains editor UI); Phase 10 is complete (`v1.0.0` tag, release notes, quick start, release docs; development-environment/toolchain framing confirmed EV-142); full README rewrite and documentation/onboarding were delivered as Phase 11 (EV-147).
- EV-97/EV-118/EV-119/EV-122: Phase 9 targets Windows -> SteamOS/SLR4 -> macOS -> Linux -> Googlebook OS Terminal Debian VM (ChromeOS dropped); same-architecture cross-OS determinism is the release gate; SteamOS hardware/display and Googlebook VM/device validation are deferred, not claimed.
- EV-123: `voyabon-player` is read-only presentation; `voyabon build`/`buildPackage` write only deterministic `build/<project>/` packages (no timestamps); fixed match-0 seed ties player smoke to CLI simulation.
- EV-124/EV-125: AUD-P1 hardening plus `voyabon init`, real-agent acceptance, pinned dependencies/licenses, hosted Linux quality/windows-clangcl gates (details in [AIWorkflow](documents/AIWorkflow.md)).
- EV-128..EV-136: Linux-compatible SDL_GPU/Vulkan baseline (RGBA8, nearest, two passes, no neural/upscaling); committed pinned SDL_shadercross shader artifacts; optional `voyabon-render2d-sdlgpu`, `voyabon-play-scene`/`voyabon-gui-visuals`; M8.3 removed SDL_Renderer from GUI/player; M8.4 paper materials/lights/tiers; M8.5 SDL_GPU-only mobile profile/ASTC policy and Android Gradle/SDLActivity wrapper + APK staging path.
- EV-137: project-local read-only review subagents live in `.opencode/agents/`; vendored `docs-sync-audit` skill lives in `.opencode/skills/`; no global config or mirror.
- EV-138/EV-139/EV-140/EV-141: Android native + debug APK compile verified locally and offline from cached official archives; remaining Android on-device/iOS validation deferred by user decision; P2 code/build cleanup and consistency fixes delivered (AUD-P2-04 fixed by EV-147; AUD-P2-03 fixed by EV-149); offline cache/guide outside the repo.
- EV-142: AUD-P3 decisions — bounded Phase 12 card depth (G-02/G-03/G-04 only) was the product investment and is complete; v1.0.0 confirmed as development-environment/toolchain release (no waiver, Phase 10 gates unchanged); status consolidation and Phase 11 prioritized; platform breadth frozen, other gaps unscheduled. Full EV log in [AIWorkflow](documents/AIWorkflow.md).
- EV-143..EV-146: Phase 12 completed all three bounded gaps — elimination showcase match; effect queue/ordering contract, priority/stack, instant timing, triggered/continuous effects; board entities, explicit targeting/fizzle, zones/sideboards; conditions, alternative costs, and keywords (`engine-design.md` §5.4c-§5.4e). Legacy behavior/checksums remain byte-identical where documented; replay format v7 reads v2-v6. Details and format contracts are in [engine-design](documents/engine-design.md) and [AIWorkflow](documents/AIWorkflow.md).
- EV-147: Phase 11 delivered — rewritten README with real renderer/workspace screenshots and Paper2D scene, canonical status/test-count source (`documents/status.json` -> generated `documents/status.md`) checked by `cmake/verify-status.cmake`, and duplicated status prose reduced across current-state docs; AUD-P2-04 fixed; docs-only change.
- EV-148: hosted Windows Cross-platform builds failures fixed locally — `.gitattributes` pins `*.hlsl`/`*.hashes`/`*.dsl` LF and compiled shader artifacts `-text` so SHA-256 shader verification and hashed DSL builds are checkout-stable; project-load performance budget raised 1000→4000 ms for hosted runners. Hosted re-run/47-check confirmation recorded in EV-151.
- EV-149: AUD-P2-03 fixed — `voyabon-core` `voyabon/util.hpp`/`util.cpp` consolidates UTF-8, hex, JSON-field, path-normalization, and bounded atomic-write helpers; the five large translation units are split with internal headers (`vault`, `vault_store`, `mcp_http`, CLI, GUI render); no API/format/state/behavior change.
- EV-151: hosted confirmation recorded for `39fa580` (EV-150) — all five workflows green: Cross-platform builds (run 51924710136: Windows engine 33/33, vault 34/34, service 47/47, full 64/64, DXBC shader smoke, and `47 outputs identical` cross-OS manifest), macOS arm64 (70/70 + MSL shader smoke), Linux quality gates (70/70 ASan/UBSan + TSan, determinism, install, docs/status checks), SteamRT4 (70/70), manylinux (70/70 + five distro smokes). Shader smoke ran on virtual/software-backed devices (D3D12 Microsoft Basic Render Driver, Apple Paravirtual Metal); hardware-GPU/60 FPS validation then remained deferred (Windows D3D12 hardware run recorded in EV-152). Docs-only change.
- EV-152: Windows D3D12 hardware-GPU renderer validation recorded on AMD Radeon 8050S — `voyabon-render2d-gpu-smoke --expect-format dxbc` (scene/paper hashes match the llvmpipe SPIR-V baseline), `--swapchain` (hidden 640x360, 3 frames), and `--benchmark` (0.281/0.480/0.416 ms/frame for 1,000 typical / 2,000 typical / 2,000 worst-case sprites; 4/4/40 draw calls; 60 FPS headroom); first hardware-GPU swapchain run. Linux hardware Vulkan, interactive GUI/player hardware validation, and interactive/vsync-capped 60 FPS remain unclaimed. Docs-only change.
- EV-153: bounded Phase 13 P13.1 G-05 play-interaction slice — headless `voyabon-play-scene` picker (`legalPlayChoices`/mode+target choice helpers, `PlayPicker` state, single-action immediate play, multi-mode choice, explicit entity target selection, hidden-target paging, shared `routePlaySceneHit`/`playSceneHitAt`), board entity cards (compact fallback name/HP-safe badge) with modal blockers and non-overlapping hidden-target panel, deterministic picker overlays/hit targets wired into GUI Play (`ViewportState.playPicker`, reset on restart/apply) and `voyabon-player` (topmost hit routing, stale-hit clearing, Escape cancels picker); no duel/replay/format/state change and no second mutation path.
- EV-154: Phase 14 G-05 runtime UI — user chose the custom runtime UI toolkit strategy (game-content widget/layout layer in `voyabon-play-scene`/`voyabon-render2d`; ImGui stays editor UI) and all four runtime UI pieces. Headless `runtime_ui` toolkit (`UiTheme`/`UiLayout`/`UiCanvas` panels/bars/labels/buttons/hits; non-finite/invalid inputs ignored or zero cells, single-line labels sanitize control/newline bytes) + `play_ui` model (`PlayUiScreen`/`PlayUiSettings`/`PlayUiState`/`PlayUiControl`/`PlayUiEffect`, `initPlayUiState`, `applyPlayUiDecks`, `routePlayUiControl`, `routePlayUiKey`) + `play_scene` MainMenu/DeckSelect/Settings/toolkit HUD screens (wrapped zone counts, deckless Start disabled) and `RuntimeUi` hits. Adapters: GUI `ViewportState.playUi` deck-aware `restart`, `drawDuelPanel` routing committing Playing only on successful restart, quality tier in `PlayView`; player starts on MainMenu, ignores SDL key repeat, routes Escape/R via `routePlayUiKey`, clears stale hits on Escape/R, gates non-RuntimeUi hits to Playing, deck selection via `applyPlayUiDecks` -> `beginMatch` committing Playing on success, quality tier in renderer options. No duel/replay/project/state/checksum/format/dependency changes; settings in-memory, controls mouse/touch-only, deck select first two slots.
- EV-155: interactive GUI/player hardware validation recorded on Windows D3D12 hardware (AMD Radeon 8050S, same host GPU as EV-152) from the WSL2 VM via `voyabon-player` and `voyabon-gui --play` at `5b06fdd` (EV-154): runtime UI MainMenu/Settings (Quality High, HUD hints Off, persistent in-session)/Deck Select (swapped player/opponent decks)/Playing HUD, hand `Spark`, board `Sentinel`, explicit-target `Flame Lash`, Escape menu and R restart with selected decks/settings, clean close; Windows modules DXGI/D3D12 loaded; no code/format change. WSL VM still exposes only faux `vgem` + llvmpipe, so Linux hardware Vulkan validation remains pending. Docs-only change.
- EV-156: gap-register product decisions (no gap implementation scheduled; docs-only) — Phase 8b (runtime/scene/authoring incl. G-10/G-11) scheduled for the 1.1 release after v1.0.0 (not started); web export only in scope for shipping (G-21 web; unscheduled, backend undecided; console/stores deferred); opt-in telemetry + opt-in crash reporting (G-20), meta formats (G-08), and prioritized tutorial (G-16) in scope but unscheduled; G-06/G-09 next-phase candidates; G-07 localization planned on activation; G-24 adopts Git LFS; G-13 deferred; G-01/G-12/G-15/G-18 out of scope for now; G-14/G-17/G-19/G-25 deferred/unscheduled; G-22/G-23 trigger-based; deferred external checks stay deferred.

## Metadata

Updated: 2026-12-27. Scope: EV-156 recorded all gap-register product decisions and scheduled Phase 8b for the 1.1 release (not started); platform breadth frozen except web export in scope; no gap implementation scheduled beyond Phase 8b's G-10/G-11.
