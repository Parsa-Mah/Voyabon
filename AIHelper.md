# AIHelper.md - Voyabon

AI-native card-game development environment: deterministic C++23 engine, typed API, Dear ImGui editor, curated MCP adapter, lightweight player, and secure object store; detail stays in linked docs/source.

**Status (2026-12-23):** v1.0.0 released (Phase 10 complete, EV-127; development-environment/toolchain release framing confirmed EV-142; Phase 11 docs/onboarding queued; Phase 12 playable card-game depth activated by EV-142, P12.1 showcase termination delivered EV-143, P12.2 effect queue/ordering contract and interaction model delivered EV-144, P12.3 board entities/targeting/zones delivered EV-145, P12.4 pending, G-02/G-03 delivered in P12.2/P12.3, G-04 bounded; platform breadth frozen). Phase 8a renderer/editor (M8.2-M8.4) and M8.5 mobile slices are delivered locally; the Android arm64 native + debug APK build is verified locally and offline from cached official toolchains (EV-138/EV-141). Remaining Android on-device/iOS validation is deferred (EV-139, not claimed). Hosted Windows/macOS and hardware-GPU confirmation remain pending; audit items P2-03/P2-04 remain open (P3 decided EV-142). Detail: [roadmap](documents/roadmap.md), [known-issues](documents/known-issues.md), [platforms](documents/platforms.md), [mobile](documents/mobile.md), [release notes](RELEASE_NOTES.md).

## Quick facts

| Area | Fact |
|---|---|
| Engine | `voyabon-core`: integer game state (no floats; Q16.16 `Fixed` reserved/unused by the duel), seeded SplitMix64 RNG, canonical JSON, fixed-step tick |
| Game | `voyabon-duel` is the current CardForge rules/effects engine (not `core`): immediate damage/heal/draw/destroy/exile/discard, card `timing` (sorcery default/instant), `kind` (spell default/entity + health), board entities with explicit targeting, zones graveyard/exile/discard/sideboard, priority/stack with implicit auto-pass, trigger/continuous effects active from played pile or board; replay v6/balance build on it |
| Mutation | One path: typed `voyabon-api`; CLI, GUI, MCP, code mode, and player are adapters, never direct state writers |
| Editor / player | Dear ImGui docking shell on SDL_GPU (`ImGui_ImplSDLGPU3`) with Home/Art/Design/Code/AI Ops/Play; `voyabon-player` direct-swapchain `SdlGpuDevice`+`Renderer2D` is the only windowed view (no SDL_Renderer fallback), plus headless fixed-seed `--smoke`; Play snapshot/card editor handle entity targets/zones |
| Packaging / init | `voyabon build <project>` writes deterministic `build/<project>/{bin,project,build-manifest.json}` (no timestamps); `voyabon init <dir> [--name NAME]` scaffolds/validates a playable project; both are local API/CLI operations, not service/MCP methods |
| Service / MCP | Authenticated local JSON-RPC over UDS/TCP with scopes, approvals, audit, project-wide mutation serialization; dual-era MCP (stdio `2025-06-18` + service-hosted HTTP `2026-07-28`); `jobs.maximum` fixed 64 |
| Vault / security | Argon2id master key -> project KEK -> per-object DEK (XChaCha20-Poly1305); sealed projects are service-only; `voyabon-service` is a policy/audit boundary, not an OS sandbox |
| Platforms | WSL Linux is the only fully supported dev environment; Windows/macOS/Linux packaging, SteamRT4, and manylinux build/test evidence lives in [platforms](documents/platforms.md); ChromeOS dropped; SteamOS hardware/display and Googlebook OS device validation deferred (EV-122) |
| Mobile / offline Android | SDL_GPU-only (Vulkan Android, Metal iOS), Low 480x270 default, ASTC4x4 sampled-only (no cooking); Android toolchain is cached outside the repo and builds offline (EV-141); setup/commands in [mobile](documents/mobile.md) §3 |
| Gates | `./verify.sh` (build + ctest + docs/CI links), `./verify-install.sh`, `./verify-determinism.sh`, `./verify-sanitizers.sh`; `-DVOYABON_RENDER2D_GPU_TESTS=ON` adds the `gpu`-labeled SDL_GPU smoke; counts live in [known-issues](documents/known-issues.md) and [platforms](documents/platforms.md) |

## Architecture

```
core (integer state, reserved Q16.16 utility, RNG, JSON, tick)
  |- duel (CardForge rules incl. board/targeting/zones) -> replay (v6) -> balance
  |- vault (libsodium) -> service object store
api (typed project/card/deck/asset/template/simulation/authoring/check/package)
  |- editor (headless documents/commands) -> gui (ImGui on SDL_GPU, SDL3 windowing)
  |- cli, dsl/lsp, mcp, code, agent
player (read-only presentation over duel/replay/platform + SDL3)
service (tokens/scopes/approvals/audit, modern MCP HTTP, sealed projects)
platform (files/locks/ACL/sockets/argv/spawn)   render2d (presentation only)
```

- `voyabon-core` is deterministic/headless; its tick-clock rules API exposes `getLegalActions`/`applyAction` with `advance` as its only action, while game `getLegalActions`/`applyAction` live in `voyabon-duel`.
- `voyabon-service` is a policy/audit boundary (not an OS sandbox); `voyabon-platform` is internal portability (not a capability grant or second API); `voyabon-player` is read-only presentation; `voyabon-render2d` consumes a read-only snapshot.

## Components

| Component | Responsibility | Start here |
|---|---|---|
| Core | Integer state, reserved Q16.16 utility, hash/RNG, errors, cards (optional `kind`/`health`), decks (optional `sideboard`), loader, JSON Schema | `src/core/` |
| Duel / replay / balance | CardForge state/effects/legal actions/priority-stack/triggers/continuous/board entities/explicit targets/zones/match end; JSONL replay v6 (board/graveyard/exile/discard/sideboard + `target_id`, v5 `pass`/stack/priority, hex 64-bit fields, checksums; v2-v5 readable), seek, mass sim, balance/matchup/sensitivity reports (deck analysis v2, report v4) | `src/duel/`, `src/replay/`, `src/balance/` |
| Vault / platform | Key envelopes, DEKs, sealed files, recovery codes/shares, rotation, memory locking; bounded reads, atomic/copy writes, locks, ACLs, sockets, UTF-8 argv/paths, spawn | `src/vault/`, `src/platform/` |
| API / editor | Typed services, ETags, atomic writes, schema/manifest, package build; headless document/command stack | `src/api/`, `src/editor/` |
| Service | Auth, scopes, approval queue, audit, path policy, vault/object/sealed APIs, locks, handoffs; lightweight `voyabon-service-client` for GUI/CLI | `src/service/` |
| MCP | Curated stdio/HTTP tools, resources, prompts; service-hosted `search`/`execute` | `src/mcp/` |
| CLI / DSL / LSP | Commands (`validate`, `check`, `run`, `build`, ...), card DSL compile (`timing`, `kind`, `health`, entity/zone effects), stdio language server (hover/completion incl. entity tokens) | `src/cli/`, `src/dsl/`, `src/lsp/` |
| Skills / evals | Agent Skills catalog and transcript-based held-out eval harness | `src/skills/`, `src/eval/`, `skills/`, `evals/` |
| Code mode | Generated JS/TS SDK, deterministic search, capability-bound QuickJS runtime (not a sandbox) | `src/code/` |
| GUI / player | Role workspaces, documents, art/templates, balance/replay, Code, AI Ops, Play; lightweight play view + deterministic smoke | `src/gui/`, `src/player/` |
| Renderer | `voyabon-render2d` presentation core, committed SPIR-V/DXBC/DXIL/MSL shaders, optional SDL_GPU backend, `voyabon-play-scene`, paper materials/normal maps/forward lights/quality tiers, M8.5 mobile profile/safe-area/touch/lifecycle and ASTC4x4/RGBA8 policy | `src/render2d/`, `src/play/`, `src/gui/src/play_view.*` |

## Where to look

| Task | Start here |
|---|---|
| Build and test | [README.md](README.md) quick start; [AGENTS.md](AGENTS.md); `./verify.sh`; add `-DVOYABON_RENDER2D_GPU_TESTS=ON` for the `gpu`-labeled SDL_GPU smoke |
| Player / package / init | [engine-design](documents/engine-design.md) §7.5; `src/player/`, `src/play/`, `src/api/src/package.cpp`, `src/api/src/init.cpp`, `src/cli/src/main.cpp`, `tests/play_scene_test.cpp`, `tests/player_package.cmake`, `tests/init_cli.cmake`, `tests/acceptance_eval.cmake`, `evals/design-to-deploy.json` |
| Cross-OS determinism | `tests/cross_os_determinism.cmake` (35 checks incl. service manifest + GUI smoke; live service transport excluded), `tests/compare_cross_os_manifests.cmake`; `linux-cross-os`/`cross-os-determinism` jobs; `cmake/verify-docs-links.cmake`; [platforms](documents/platforms.md) |
| Linux quality gates | `./verify-sanitizers.sh`, `./verify-determinism.sh`, `./verify-install.sh`; `.github/workflows/linux-quality.yml`; [platforms](documents/platforms.md) |
| Windows full gate / packages | `windows-msvc-release`; `cmake/verify-windows-package.cmake`; hosted `windows-clangcl` engine job in `.github/workflows/windows-engine.yml`; [platforms](documents/platforms.md) |
| SteamOS / SLR4 | `./verify-steamrt4.sh`; `linux-steamrt4.yml`; [platforms](documents/platforms.md) |
| Linux packaging / manylinux | `./verify-manylinux.sh` (`packaging/linux/`, `packaging/flatpak/org.voyabon.Voyabon.yml`, `cmake/toolchains/manylinux_2_28.Dockerfile`, `linux-manylinux.yml`); [platforms](documents/platforms.md) |
| Googlebook OS / P9.7 | [googlebook](documents/googlebook.md); `packaging/linux/googlebook-verify.sh`; `./verify-manylinux.sh --distro googlebook`; [platforms](documents/platforms.md) |
| Engine / API / service docs | [engine-design](documents/engine-design.md), [blueprint](documents/blueprint.md), [service-security](documents/service-security.md), [mcp-conformance](documents/mcp-conformance.md), [collaboration](documents/collaboration.md) |
| Renderer plan / GPU smoke | [2d-renderer](documents/2d-renderer.md) §§14-17; `src/render2d/`, `src/play/`; shaders in `src/render2d/shaders/`; tests in `tests/render2d_test.cpp`; decisions in [AIWorkflow](documents/AIWorkflow.md) EV-128..EV-136 |
| Mobile / offline Android | [mobile](documents/mobile.md) §3 offline commands; `src/render2d/include/voyabon/render2d/mobile.hpp`, `src/player/src/render2d_view.cpp`, `packaging/android/`, `tests/mobile_test.cpp`, `tests/android_packaging.sh`; `CMakePresets.json` preset `android-arm64-release`; missing `ANDROID_NDK_HOME` fails clearly; decisions EV-135/EV-136/EV-138/EV-141 in [AIWorkflow](documents/AIWorkflow.md) |
| 1.0 completion / release | [roadmap](documents/roadmap.md) Phase 10 (EV-127); [RELEASE_NOTES.md](RELEASE_NOTES.md); [README.md](README.md) quick start; [CONTRIBUTING.md](CONTRIBUTING.md), [SECURITY.md](SECURITY.md), [SUPPORT.md](SUPPORT.md) |
| Judge audit backlog / Phase 9 quality gates | [known-issues](documents/known-issues.md) §6: P0/P1 cleared, P2-01/02/05/06/07 cleared (EV-140), P2-03/P2-04 open; P3 decided EV-142 (Phase 12 card depth activated, v1.0.0 confirmed, platform breadth frozen); P12.2 interaction model + ordering contract in [engine-design](documents/engine-design.md) §5.4c (EV-144), P12.3 entities/targeting/zones delivered EV-145, P12.4 pending |
| Card interaction model | [engine-design](documents/engine-design.md) §5.4c (queue/ordering contract) and §5.4d (board entities/targeting/zones), `src/duel/src/effects.cpp`, `src/duel/src/duel_state.cpp`, `tests/duel_test.cpp`, `tests/replay_test.cpp`, `skills/card-design/SKILL.md` |
| AI teaching layer | [ai-context](documents/ai-context.md) |
| Repository review subagents / local skills | [AGENTS.md](AGENTS.md) "Project subagents"; `.opencode/agents/`, `.opencode/skills/docs-sync-audit/` |
| Decisions and history | [AIWorkflow](documents/AIWorkflow.md) (append-only EV log) |

## Data flow

```
project.json + cards/decks + duel.json -> loadProjectSession -> DuelState
  -> actions (one per tick; priority/stack instant responses, triggers, explicit entity targets) -> replay JSONL v6 (board/zone/target fields; v5 pass/stack; hex hashes, checksums) / aggregates
write: adapter -> voyabon-api -> validated atomic JSON (ETags, refs)
package: project -> api::Client::buildPackage -> build/<project>/{bin, project, build-manifest.json} -> voyabon-player <package> or --smoke (same fixed match-0 checksum as CLI simulate)
service: hello/token -> scope + write check -> auto: audit + API
  -> queue: preview + approvals.json -> admin decision -> execute once
vault: passphrase -> master key -> project KEK -> per-object DEK -> sealed object
  -> sealed projects materialize .voyabon/worktree while unlocked, reseal writes, remove on lock
render: DuelState/scene -> read-only snapshot -> DrawList (materials/lights) -> sort/cull/batch -> GpuDevice -> scene pass (RGBA8 virtual target, material pipelines, forward lighting uniforms) -> composite pass (integer letterbox, nearest; swapchain/offscreen)
```

## Conventions and gotchas

- No floating point in game state; plain integer state today (Q16.16 `Fixed` is a reserved utility, unused by the duel), seeded RNG, fixed-step simulation.
- Build split (EV-140): `voyabon-gui`/`voyabon-cli` link lightweight `voyabon-service-client`, not full `voyabon-service`; vault/libsodium, MCP-HTTP server, and QuickJS-runtime objects do not resolve into GUI/CLI binaries (CLI still links `voyabon-code` catalog with private `voyabon-quickjs`; GUI/CLI link `voyabon-eval`, carrying `voyabon-mcp` protocol core). SDL3 is fetched only for GUI/player/SDL_GPU consumers, ImGui only for GUI; `VOYABON_BUILD_RENDER2D_SDLGPU` is shadow-off with no consumer; headless presets skip SDL3/ImGui.
- FNV-1a 64 is a fast non-cryptographic identifier (ETags, content/manifest hashes, replay checksums, audit `params_hash`), not collision-resistant/authentication; use SHA-256 where collision resistance is required.
- JSON stays canonical (stable key order); plain-text card projects; sealed projects are opt-in and service-only.
- `voyabon-core`'s only action is `advance`; the duel layer owns game `getLegalActions`/`applyAction` (EV-43), so do not turn core into a rules layer.
- Interaction model (EV-144, contract in engine-design §5.4c): card `timing` defaults to `sorcery` (omitted from JSON) and `instant` is playable only with priority while the stack is non-empty; the stack is LIFO, explicit `pass` is a tick action, implicit auto-pass happens when the priority holder has no affordable instant (so legacy projects/states/checksums stay byte-identical). One resolving item applies immediate effects in source order; `trigger` (`card_played`/`turn_start`/`damage_taken`, subject self/enemy/any) and `continuous` effects are static from the played pile or board, only after the card finishes resolving. Triggers caused during a batch queue after the batch, ordered active player first then played-pile/effect order; continuous modifiers stack additively and clamp each effect to [0, kMaxDamage] (a zero amount fires no `damage_taken`); resolution is bounded (4096 steps/1024 stack items) with `resolution-limit-exceeded`. Legacy state JSON omits `stack`/`priority_player`/`passes`/`turn_pending`; replay format is v6 (v2-v5 readable).
- Board entities/targeting/zones (EV-145, contract in engine-design §5.4d): optional card `kind` (`spell` default/`entity`) with bounded `health`; entities enter the owner's `board` after resolving, damage floors at 0 (lethal -> `graveyard`), heal caps at card health, `destroy`/`exile` move to graveyard/exile, `discard <n> [to self|enemy]` moves newest hand cards to `discard`; explicit `targetInstanceId`/`target_id` chooses a board entity (one scope per card, missing target = invalid-target, target gone at resolution = fizzle, no valid target = not legal), and deck files accept optional `sideboard` loaded at `createDuel` (never dealt). Trigger/continuous records are active from the played pile **or** board (played order then board order). State/JSON/checksums stay byte-identical for legacy states/actions because board/zone fields and target ids serialize only when non-empty/nonzero; replay v6 gates the new vocabulary (v5/older logs carrying it are rejected); balance deck analysis is format v2 and report format v4 (legacy readable).
- Keep the platform layer internal; no scattered `#ifdef _WIN32` and no second mutation path.
- Player/package rules: player reads only and applies actions through the rules API; `buildPackage` requires an output root named `build`, writes only `build/<project>/`, skips `.voyabon` and `assets/.cache`, and emits a timestamp-free manifest (engine version, FNV-1a 64 content/seed hashes, target platform/arch, duel config, layout); the player auto-detects packages via `build-manifest.json`; fixed match-0 seed ties player smoke checksum to CLI simulation.
- Sealed-project limits/ids: unlocked worktree is same-UID plaintext; embedded CLI/GUI/stdio-MCP file access is unsupported; manifest paths/sizes/hashes are plaintext by design. The project id is persistent (`project_id` in `project.json` + `sealed/manifest.json` format v2; v1 readable/migrated from legacy path-derived envelope ids), so moving/cloning a sealed project works. Default envelope is Git-ignored `<project>/.voyabon/key-envelope.json`.
- Deterministic reports omit host-dependent `jobs`; `jobs.maximum` is fixed 64 in service/MCP; replay v6 adds board/zone state and `target_id` (v5 adds `pass` actions and stack/priority state) while v4 hex 64-bit `seed_hash`/checksums and v2/v3 numeric logs remain readable; `seedHash` inputs accept hex or integer.
- Service project mutations serialize behind a recursive mutation guard; approval execution holds it across precondition recheck + dispatch. GUI card/deck saves send their loaded ETags and surface `version-mismatch`.
- `describe()` covers name/permission/description/typed params, `write_when` dynamic-write rules, and shared `$defs` type/view schemas; full project-file shapes via `project.schema`, scopes in `service.manifest`; MCP validates `jsonrpc:"2.0"`, and local `list_skills`/`get_skill` require the read scope.
- Collaboration primitives (asset locks, handoffs) are advisory at the service boundary; same-UID access bypasses them; code mode is capability-bound, not a sandbox (do not claim process isolation).
- Renderer boundary: `voyabon-render2d` is presentation-only and public headers stay SDL-free; optional `voyabon-render2d-sdlgpu` links SDL3 and selects committed SPIR-V/DXBC/DXIL/MSL artifacts via `SDL_GetGPUShaderFormats()` (no runtime compiler; regenerate offline via pinned SDL_shadercross; 30-file SHA256 manifest). GUI uses SDL_GPU + ImGui SDL_GPU3 on a shared `SdlGpuDevice` and requires `VOYABON_BUILD_RENDER2D_SDLGPU=ON`; `voyabon-player` direct-swapchain view is its only windowed view (`--render2d` compatibility flag). M8.5 adds SDL-free `mobile.hpp` helpers, `GpuDevice::supportsTextureFormat` (RGBA8 default; ASTC4x4 optional sampled-only), `RenderOptions::safeArea`, and `Renderer2D::releaseSceneTarget`.
- Mobile path (EV-135/EV-136/EV-138/EV-141): SDL_GPU-only (Vulkan Android, Metal iOS; no GLES3/bgfx fallback); `mobileProfile` defaults to Low 480x270 (Medium 640x360, High 960x540; portrait swaps); ASTC4x4 is block-aligned sampled-only with no asset cooking yet; safe-area layout centers the scene inside insets while the full output clears; `android-arm64-release` needs `ANDROID_NDK_HOME` (NDK r27+) and builds shared SDL3 + `libmain.so`; `packaging/android/` adds Gradle/SDLActivity wrapper (`VoyabonActivity` extracts `assets/voyabon/` to internal files) and `build-apk.sh`; **offline Android builds are supported** with the cached official toolchain outside the repo (`$HOME/android-tools/offline-env.sh`, `cmake-deps/`, `offline-cache/`; network disabled, `FETCHCONTENT_FULLY_DISCONNECTED=ON` + `FETCHCONTENT_SOURCE_DIR_*`, `build-apk.sh --sdl-android-project`; see [mobile](documents/mobile.md) §3). No emulator/system image; APK not installed/launched; remaining on-device/iOS validation deferred by EV-139.
- Renderer paper/budgets: sort key is `(layer, order, ySortDepth)`; batch compatibility is `(texture, normalTexture for Lit, material, blend)`. Materials: Unlit/Translucent use unlit sprite shader; Masked discards when `sample.a * tint.a < 0.5`; Lit samples optional `normalTexture` (shared albedo UVs, 1x1 flat-normal fallback) and ambient + forward lights from `RenderOptions::lighting`/`prepareLighting` (Point/Global only; Spot/Sprite/Freeform and invalid lights ignored/counted). `QualityTier` Low/Medium/High caps forward lights at 0/4/8; no extra pass or depth attachment; tier-2 lightmaps/shadows/post are future. Draw-call budgets: typical 1,000/2,000 sprites 4 draws (<20), 40-layer worst case 40 (<50). `voyabon-render2d-gpu-smoke` includes the default paper scene and `--expect-format`/`--swapchain`/`--benchmark` (local WSL llvmpipe SPIR-V only; hosted confirmation pending). `voyabon-play-scene` is SDL-free/read-only: `ImageTextureCache` (stb_image -> `GpuDevice`, mtime invalidation), `appendCardPlan` (cover/contain, 3x3 nine-slice, wrapped/aligned embedded-font text; missing-texture outlines; custom fonts fall back to embedded pixel font; `cornerRadius`/circular badges draw square), `capturePlayScene`/`buildPlayScene` with hit targets.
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

- Phase 8a: M8.2 Sections A-F, M8.3, M8.4 paper tier, and M8.5 mobile slices are delivered locally (EV-138/EV-141 verified Android native + debug APK locally/offline); remaining Android on-device/iOS validation, iOS Xcode project/build, on-device profiling/60 FPS/device coverage, ASTC device validation, tier-2 lightmaps/shadows/post, independent normal-map UV rects, configurable mask cutoff, sprite document schema/API integration, hosted Windows/macOS confirmation, and hardware-GPU validation remain or are deferred (EV-139, not claimed). See [2d-renderer](documents/2d-renderer.md), [mobile](documents/mobile.md), [platforms](documents/platforms.md).
- P5.7 remote MCP/OAuth is deferred (external OAuth/CIMD not implemented); no separate isolated key-service process and no encrypted manifest/opaque-id scheme (policy guidance documented, not enforced isolation). Only WSL Linux is fully supported for day-to-day work; macOS notarization is a follow-up; SteamOS hardware/display and actual Googlebook OS VM/device validation are deferred best-effort external checks (EV-122); ChromeOS/Crostini is dropped (EV-118); Flatpak manifest builds locally only (EV-125); Android offline toolchain/cache stays outside the repo and no emulator/system image is installed.
- Q-08 (cross-architecture determinism) is open; same-architecture identity has a 35-check cross-OS manifest gate (live service transport excluded; no deterministic service fixture); MCP `jobs.maximum` is fixed at 64 (EV-124); Windows ASan is intentionally not in Phase 9 (static `/MT` vs MSVC dynamic CRT/libsodium; EV-119).
- Fuzzing is a deterministic mutation gate (19 targets, EV-124/EV-144/EV-145), not coverage-guided; `voyabon-fuzz` runs in ctest on Windows/macOS/SteamRT4/manylinux. Unplanned gaps live in [gap-register](documents/gap-register.md); G-02 was delivered by Phase 12 P12.2 (EV-144) and G-03 by P12.3 (EV-145), G-04 remains activated under Phase 12 (EV-142; P12.1 showcase termination delivered EV-143, P12.4 pending), and the rest stay unscheduled. Platform breadth is frozen (EV-142). P12.3 review follow-ups/remaining checks are tracked in [known-issues](documents/known-issues.md) ("P12.3 follow-ups and checks to continue"); GUI Play/player auto-pick the first legal entity target (runtime entity picker deferred with G-05).

## Durable decisions

- EV-43: the duel layer, not `core`, is the current game engine.
- Phases 1-7: typed API is the single mutation path; adapters stay thin; sealed projects are service-only and vault keys stay in service memory (never in MCP/code); merge previews, asset locks, history, and handoffs are advisory.
- EV-95/EV-111/EV-127: Phase 8a is game-content-only (ImGui remains editor UI); Phase 10 is complete (`v1.0.0` tag, release notes, quick start, real Play screenshot, root release docs; development-environment/toolchain framing confirmed EV-142); full README rewrite remains Phase 11 (EV-93), prioritized with AUD-P2-04 by EV-142.
- EV-97/EV-118/EV-119/EV-122: Phase 9 targets Windows -> SteamOS/SLR4 -> macOS -> Linux -> Googlebook OS Terminal Debian VM (ChromeOS dropped); same-architecture cross-OS determinism is the release gate; SteamOS hardware/display and Googlebook VM/device validation are deferred, not claimed.
- EV-123: `voyabon-player` is read-only presentation; `voyabon build`/`buildPackage` write only deterministic `build/<project>/` packages (no timestamps); fixed match-0 seed ties player smoke to CLI simulation.
- EV-124/EV-125: AUD-P1 hardening plus `voyabon init`, real-agent acceptance, pinned dependencies/licenses, hosted Linux quality/windows-clangcl gates (details in [AIWorkflow](documents/AIWorkflow.md)).
- EV-128..EV-136: Linux-compatible SDL_GPU/Vulkan baseline (RGBA8, nearest, two passes, no neural/upscaling); committed pinned SDL_shadercross shader artifacts; optional `voyabon-render2d-sdlgpu`, `voyabon-play-scene`/`voyabon-gui-visuals`; M8.3 removed SDL_Renderer from GUI/player; M8.4 paper materials/lights/tiers; M8.5 SDL_GPU-only mobile profile/ASTC policy and Android Gradle/SDLActivity wrapper + APK staging path.
- EV-137: project-local read-only review subagents live in `.opencode/agents/`; vendored `docs-sync-audit` skill lives in `.opencode/skills/`; no global config or mirror.
- EV-138/EV-139/EV-140/EV-141: Android native + debug APK compile verified locally and offline from cached official archives; remaining Android on-device/iOS validation deferred by user decision; P2 code/build cleanup and consistency fixes delivered (P2-03/P2-04 remain open); offline cache/guide outside the repo.
- EV-142: AUD-P3 decisions — invest in playable card depth via bounded Phase 12 (G-02/G-03/G-04 only: CardForge termination, effect ordering contract, priority/stack/timing, zones/targeting, expressive cards; P12.1 delivered in EV-143, P12.2-P12.4 pending); v1.0.0 confirmed as development-environment/toolchain release (no waiver, Phase 10 gates unchanged); AUD-P2-04 prioritized with Phase 11; platform breadth frozen, other gaps unscheduled. Full EV log in [AIWorkflow](documents/AIWorkflow.md).
- EV-143: Phase 12 P12.1 delivered — rebalanced CardForge showcase decks so the default `check`/simulate match ends `reason: "eliminated"` at tick 16 (`player-2`, final HP 0/4) instead of `max_ticks`/`undecided-match`; no rule/policy/schema change; `tests/check_determinism.cmake` and `tests/cli_determinism.cmake` assert elimination and no timeout.
- EV-144: Phase 12 P12.2 delivered (G-02) — `engine-design.md` §5.4c effect queue/ordering contract; card `timing` (`sorcery` default/`instant`); priority/stack with explicit/implicit `pass` (legacy behavior/checksums unchanged); deterministic `trigger`/`continuous` effects; replay format v5 with v2-v4 readability; DSL/schema/LSP/MCP/GUI/player/skills/evals/tests/fuzz updates (`Fuzz.DuelStateJson`); default CardForge match stays elimination at tick 16.
- EV-145: Phase 12 P12.3 delivered (G-03) — `engine-design.md` §5.4d board entities/targeting/zones; card `kind` (`spell` default/`entity` + bounded `health`), entity-targeting `damage`/`heal`/`destroy`/`exile` with explicit `target_id`, `discard`, per-player board/graveyard/exile/discard/sideboard zones, optional deck `sideboard` loader/schema/API, replay v6 with v2-v5 readability and version gates, balance deck/report formats v2/v4, showcase cards `sentinel`/`flame_lash`/`reinforce`/`sunder`/`banish`/`forbid` + deck sideboards, default match elimination at tick 16; DSL/LSP/GUI/player/MCP/skills/evals (7 tasks)/fuzz/state/API tests. P12.4 pending.

## Metadata

Updated: 2026-12-23. Scope: EV-145 Phase 12 P12.3 delivery — board entities/targeting/zones, sideboard loader, replay v6, balance formats v2/v4, DSL/LSP/GUI/player/MCP/skills/evals/tests docs sync, 70 ctest/730 GoogleTest counts, and review follow-ups pointer.
