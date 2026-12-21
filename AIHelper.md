# AIHelper.md - Voyabon

AI-native card-game development environment: deterministic C++23 engine, typed API, Dear ImGui editor, curated MCP adapter, lightweight player, and secure object store; deep detail stays in linked docs/source.

**Status (2026-12-21):** v1.0.0 released (Phase 10 complete); Phase 8a M8.2 Sections A-F, M8.3, M8.4 paper tier, the M8.5 mobile slices, the Android Gradle/SDLActivity wrapper + APK packaging path, and the real Android arm64 native build + debug Gradle APK compile (EV-138) are delivered locally; remaining Android/on-device and iOS validation is deferred to a later date after substantial project work (EV-139, not claimed); hosted Windows/macOS confirmation and hardware-GPU validation remain pending; Phase 11 queued; audit P0/P1 complete, P2-01/02/05/06/07 complete (EV-140) with P2-03/P2-04 and P3 open per section 6.1. Status detail: [roadmap](documents/roadmap.md), [known-issues](documents/known-issues.md), [platforms](documents/platforms.md), [mobile](documents/mobile.md), [release notes](RELEASE_NOTES.md).

## Quick facts

| Area | Fact |
|---|---|
| Engine | `voyabon-core`: integer game state (no floats; Q16.16 `Fixed` utility reserved/unused by the duel), seeded SplitMix64 RNG, canonical JSON, fixed-step tick |
| Game | `voyabon-duel` is the current CardForge game engine (EV-43); `core::getLegalActions` exposes only `advance` |
| Mutation | One path: the typed `voyabon-api`; CLI, GUI, MCP, and code mode are adapters |
| Editor | Dear ImGui docking shell on SDL_GPU (`ImGui_ImplSDLGPU3`) with Home/Art/Design/Code/AI Ops/Play workspaces; `voyabon-gui --play` opens Play directly |
| Player | `voyabon-player`: direct-swapchain `SdlGpuDevice`+`Renderer2D` Play view built on `voyabon-play-scene` is the only windowed view (no SDL_Renderer fallback, `--render2d` compatibility flag, clear error/stub when SDLGPU off) + headless `--smoke` fixed-seed JSON over `voyabon-player-core` (duel/replay/platform only) |
| Packaging | `voyabon build <project>` (`api::Client::buildPackage`) writes deterministic `build/<project>/{bin,project,build-manifest.json}`; no timestamps, never edits project docs; `voyabon init <dir> [--name NAME]` (`api::initProject`) scaffolds `project.json`, `match_config.json`, `duel.json`, `cards/strike.json`, `decks/starter.json` and validates it |
| Service | Authenticated local JSON-RPC over UDS/TCP; protocol 2, service 1.13.0; scopes, approvals, audit, project-wide mutation serialization; request/idle deadlines, bounded MCP HTTP workers |
| MCP | Dual-era stdio `2025-06-18` (1.1.0) plus service-hosted `2026-07-28` HTTP (1.2.0); curated tools/resources/prompts; fixed `jobs.maximum` 64 |
| Secure store | Phase 6 vault: Argon2id master key (KDF caps 1..16 ops, 8 MiB..1 GiB) -> project KEK -> per-object DEK, XChaCha20-Poly1305; sealed projects are service-only; persistent portable `project_id` |
| Platforms | WSL Linux is the only fully supported dev environment; Windows full preset and macOS arm64 `.app`/DMG build/test; SteamRT4 build/package gate green; manylinux packages/AppImage build/test; SteamOS hardware/display and Googlebook OS device validation deferred (EV-122; not claimed verified); ChromeOS/Crostini dropped (EV-118); M8.5 mobile slices and the Android arm64 native build + debug APK compile (EV-138) are local-only; remaining Android/on-device validation and the iOS project/build are deferred to a later date (EV-139; APK not installed/launched, not claimed) |
| Distribution | Linux TGZ/DEB/RPM/AppImage + Flatpak manifest (P9.6; built locally in EV-125, not hosted CI); Windows ZIP/NSIS; macOS `.app`/DMG; Googlebook OS Terminal Debian VM `.deb`/tarball documented (P9.7) |
| Gates | Linux gate `./verify.sh` (build + ctest + docs/CI links); `./verify-install.sh`, `./verify-determinism.sh`, `./verify-sanitizers.sh`; opt-in `-DVOYABON_RENDER2D_GPU_TESTS=ON` adds the `gpu`-labeled `voyabon-render2d-gpu-smoke`; current counts/platform status live in [known-issues](documents/known-issues.md) and [platforms](documents/platforms.md) |

## Architecture

```
core (integer state, reserved Q16.16 utility, RNG, JSON, tick)
  |- duel (CardForge rules) -> replay -> balance
  |- vault (libsodium) -> service object store
api (typed project/card/deck/asset/template/simulation/authoring/check/package)
  |- editor (headless documents/commands) -> gui (ImGui on SDL_GPU, SDL3 windowing)
  |- cli, dsl/lsp, mcp, code, agent
player (read-only presentation over duel/replay/platform + SDL3)
service (tokens/scopes/approvals/audit, modern MCP HTTP, sealed projects)
platform (files/locks/ACL/sockets/argv/spawn)   render2d (presentation only)
```

- `voyabon-core` is deterministic/headless; `voyabon-duel` is the current game, not a core rules API; the API centralizes mutation (GUI/MCP/CLI adapters never write project state directly).
- `voyabon-service` is a policy/audit boundary, not an OS sandbox; `voyabon-platform` is internal portability, not a capability grant or second API; `voyabon-player` is read-only presentation and `voyabon-render2d` consumes a read-only snapshot.

## Components

| Component | Responsibility | Start here |
|---|---|---|
| Core | Integer state, reserved Q16.16 utility, hash/RNG, errors, cards, loader, JSON Schema | `src/core/` |
| Duel | CardForge state, effects, legal actions, turns, match end | `src/duel/` |
| Replay / balance | JSONL replay v4 (hex 64-bit fields, checksums; v2/v3 numeric seed_hash readable), seek, mass sim; balance/matchup/sensitivity reports | `src/replay/`, `src/balance/` |
| Vault | Key envelopes, DEKs, sealed files, recovery codes/shares, rotation, memory locking | `src/vault/` |
| Platform | Bounded reads, atomic/copy writes, locks, ACLs, sockets, UTF-8 argv/paths, spawn, target/executable info | `src/platform/` |
| API / editor | Typed services, ETags, atomic writes, schema/manifest, package build; headless document/command stack | `src/api/`, `src/editor/` |
| Service | Auth, scopes, approval queue, audit, path policy, vault/object/sealed APIs, locks, handoffs | `src/service/` |
| MCP | Curated stdio/HTTP tools, resources, prompts; service-hosted `search`/`execute` | `src/mcp/` |
| CLI / DSL / LSP | Commands (`validate`, `check`, `run`, `build`, ...), card DSL compile, stdio language server | `src/cli/`, `src/dsl/`, `src/lsp/` |
| Skills / evals | Agent Skills catalog and transcript-based held-out eval harness | `src/skills/`, `src/eval/`, `skills/`, `evals/` |
| Code mode | Generated JS/TS SDK, deterministic search, capability-bound QuickJS runtime (not a sandbox) | `src/code/` |
| GUI | Role workspaces, documents, art/templates, balance/replay, Code, AI Ops, Play | `src/gui/` |
| Player | Lightweight play view + deterministic smoke; project/package loading and rules-API play state | `src/player/` |
| Renderer | `voyabon-render2d`: M8.1 `DrawList`/camera/atlas/`QuadBatcher`/`NullDevice`/`Renderer2D`; M8.2 Sections A-F: `CompositeLayout`, bitmap font/text batching, committed SPIR-V/DXBC/DXIL/MSL shaders, optional `voyabon-render2d-sdlgpu`, opt-in `voyabon-render2d-gpu-smoke` (`--expect-format`/`--swapchain`/`--benchmark`) with default paper checks, 1,000/2,000-sprite draw-call/performance budgets, SDL-free `voyabon-play-scene` (image texture cache, `gui::CardRenderPlan` -> `DrawList` adapter, read-only Play snapshot/scene/hit targets) and shared `voyabon-gui-visuals` composer; M8.3 (EV-133): GUI uses SDL_GPU + ImGui SDL_GPU3 with `GpuDevice`-backed `AssetTextureCache` and offscreen `PlayView` shown in ImGui (native texture ids via `GpuDevice::nativeTextureId`/`SdlGpuDevice::nativeDevice`); M8.4 (EV-134): paper profile (`QualityTier` Low/Medium/High, masked/unlit/lit/translucent materials, optional normal maps on Lit sprites, Point/Global forward lights capped at 0/4/8); M8.5 (EV-135): SDL-free mobile profile/safe-area/touch/lifecycle and ASTC4x4/RGBA8 policy (`mobile.hpp`), `RenderOptions::safeArea`, `Renderer2D::releaseSceneTarget`; Android Gradle/SDLActivity wrapper + APK packaging path and arm64 native build/debug APK compile verified locally (EV-136/EV-138), remaining on-device/iOS validation deferred (EV-139) | `src/render2d/`, `src/play/`, `src/gui/src/play_view.*` |

## Where to look

| Task | Start here |
|---|---|
| Build and test | [README.md](README.md) quick start; [AGENTS.md](AGENTS.md); `./verify.sh` (Linux build + ctest + docs/CI links); add `-DVOYABON_RENDER2D_GPU_TESTS=ON` for the `gpu`-labeled SDL_GPU smoke |
| Player / build-deploy / init | [engine-design](documents/engine-design.md) section 7.5; `src/player/` (`--render2d` in `src/player/src/render2d_view.cpp`), `src/play/`, `src/api/src/package.cpp`, `src/api/src/init.cpp` (`voyabon init`), `src/cli/src/main.cpp` (`voyabon build`), `tests/play_scene_test.cpp`, `tests/player_package.cmake`, `tests/init_cli.cmake`, `tests/acceptance_eval.cmake`, `evals/design-to-deploy.json` |
| Cross-OS determinism | `tests/cross_os_determinism.cmake` (35 checks incl service manifest + GUI smoke; live service transport excluded), `tests/compare_cross_os_manifests.cmake`; `linux-cross-os`/`cross-os-determinism` jobs; `cmake/verify-docs-links.cmake` (docs/CI links); [platforms](documents/platforms.md) |
| Linux quality gates | `./verify-sanitizers.sh`, `./verify-determinism.sh`, `./verify-install.sh`; `.github/workflows/linux-quality.yml`; [platforms](documents/platforms.md) |
| Windows full gate / packages | `windows-msvc-release`; `cmake/verify-windows-package.cmake`; hosted `windows-clangcl` engine job in `.github/workflows/windows-engine.yml`; [platforms](documents/platforms.md) |
| SteamOS / SLR4 | `./verify-steamrt4.sh`; `linux-steamrt4.yml`; [platforms](documents/platforms.md) |
| Linux packaging / manylinux | `./verify-manylinux.sh` (`packaging/linux/`, `packaging/flatpak/org.voyabon.Voyabon.yml`, `cmake/toolchains/manylinux_2_28.Dockerfile`, `linux-manylinux.yml`); [platforms](documents/platforms.md) |
| Googlebook OS / P9.7 | [googlebook](documents/googlebook.md); `packaging/linux/googlebook-verify.sh`; `./verify-manylinux.sh --distro googlebook`; [platforms](documents/platforms.md) |
| Engine/API design | [engine-design](documents/engine-design.md), [blueprint](documents/blueprint.md) |
| Service security | [service-security](documents/service-security.md), [mcp-conformance](documents/mcp-conformance.md) |
| Collaboration workflow | [collaboration](documents/collaboration.md) |
| Renderer plan / GPU smoke | [2d-renderer](documents/2d-renderer.md) sections 14-17: M8.2 Sections A-F, M8.3, M8.4 paper tier, and M8.5 slices; paper profile in `src/render2d/include/voyabon/render2d/paper.hpp` and `src/render2d/src/paper.cpp`; shaders in `src/render2d/shaders/`; tests in `tests/render2d_test.cpp`; decisions in [AIWorkflow](documents/AIWorkflow.md) EV-128/EV-130..EV-136 |
| Mobile path / M8.5 | [mobile](documents/mobile.md); `src/render2d/include/voyabon/render2d/mobile.hpp` + `src/render2d/src/mobile.cpp`, `src/platform/`, `src/player/src/render2d_view.cpp`/`main.cpp`, `tests/mobile_test.cpp`; Android preset `android-arm64-release` + `cmake/toolchains/android-ndk.cmake`; `packaging/android/` (`app/` Gradle/SDLActivity wrapper + `build-apk.sh`) and `tests/android_packaging.sh`; Android arm64 native build + debug APK compile verified locally (EV-138); remaining Android/on-device and iOS validation deferred by EV-139 (details in [mobile](documents/mobile.md)) |
| 1.0 completion (complete) | [roadmap](documents/roadmap.md) Phase 10 (EV-111) complete in EV-127; [release notes](RELEASE_NOTES.md); quick start in [README.md](README.md); [CONTRIBUTING.md](CONTRIBUTING.md), [SECURITY.md](SECURITY.md), [SUPPORT.md](SUPPORT.md) |
| Judge audit TODO / Phase 9 quality gates | [known-issues](documents/known-issues.md) section 6 (EV-112): P0 cleared, P1 completed; P2/P3 follow section 6.1 |
| AI teaching layer | [ai-context](documents/ai-context.md) |
| Repository review subagents / local skills | [AGENTS.md](AGENTS.md) "Project subagents"; `.opencode/agents/`, `.opencode/skills/docs-sync-audit/` |
| Decisions and history | [AIWorkflow](documents/AIWorkflow.md) (append-only EV log) |

## Data flow

```
project.json + cards/decks + duel.json -> loadProjectSession -> DuelState
  -> actions (one per tick) -> replay JSONL v4 (hex hashes, checksums) / aggregates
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
- Build split (EV-140): `voyabon-gui`/`voyabon-cli` link lightweight `voyabon-service-client` instead of `voyabon-service`; vault/libsodium, MCP-HTTP server, and QuickJS-runtime objects do not resolve into GUI/CLI binaries (CLI still links `voyabon-code` for catalog with private `voyabon-quickjs`; GUI/CLI link `voyabon-eval`, which carries `voyabon-mcp` protocol core). SDL3 is fetched only for GUI/player/SDL_GPU consumers and ImGui only for the GUI; `VOYABON_BUILD_RENDER2D_SDLGPU` is shadow-off with no consumer; headless presets skip SDL3/ImGui and the M8.0 spike.
- FNV-1a 64 is a non-cryptographic identifier (ETags, content/manifest hashes, replay checksums, audit `params_hash`), not collision-resistant/authentication; use SHA-256 where collision resistance is required.
- JSON stays canonical (stable key order); plain-text card projects; sealed projects are opt-in and service-only.
- `voyabon-core` only defines `advance`; the duel layer owns `getLegalActions`/`applyAction` (EV-43), so do not turn core into a rules layer.
- Keep the platform layer internal; no scattered `#ifdef _WIN32` and no second mutation path.
- Player/package rules: player reads only and applies actions through the rules API; `buildPackage` requires an output root named `build`, writes only `build/<project>/`, skips `.voyabon` and `assets/.cache`, and emits a timestamp-free manifest (engine version, FNV-1a 64 content/seed hashes, target platform/arch, duel config, layout); the player auto-detects packages via `build-manifest.json`.
- Sealed-project limits/ids: unlocked worktree is same-UID plaintext; embedded CLI/GUI/stdio-MCP file access is unsupported; manifest paths/sizes/hashes are plaintext by design. The project id is persistent (`project_id` in `project.json` + `sealed/manifest.json` format v2; v1 readable/migrated from legacy path-derived envelope ids), so moving/cloning a sealed project works. Default envelope is Git-ignored `<project>/.voyabon/key-envelope.json`.
- Deterministic reports omit host-dependent `jobs`; `jobs.maximum` is fixed 64 in service/MCP; replay v4 serializes 64-bit `seed_hash`/checksums as hex and still reads v2/v3 numeric logs; `seedHash` inputs accept hex or integer.
- Service project mutations serialize behind a recursive mutation guard; approval execution holds it across precondition recheck + dispatch. GUI card/deck saves send their loaded ETags and surface `version-mismatch`.
- `describe()` covers name/permission/description/typed params, `write_when` dynamic-write rules, and the shared `$defs` type/view schemas; full project-file shapes via `project.schema`, scopes in `service.manifest`; MCP validates `jsonrpc:"2.0"`, and local `list_skills`/`get_skill` require the read scope.
- Collaboration primitives (asset locks, handoffs) are advisory at the service boundary; same-UID access bypasses them; code mode is capability-bound, not a sandbox (do not claim process isolation).
- Renderer boundary: `voyabon-render2d` is presentation-only and its public headers stay SDL-free; optional `voyabon-render2d-sdlgpu` links SDL3 and selects committed SPIR-V/DXBC/DXIL/MSL artifacts via `SDL_GetGPUShaderFormats()` (MSL source for Metal; no runtime compiler; regenerated offline via `src/render2d/shaders/generate.sh` with pinned SDL_shadercross; 30-file SHA256 manifest after M8.4). M8.3 removed SDL_Renderer from GUI/player: `voyabon-gui` uses `ImGui_ImplSDL3_InitForSDLGPU` + `ImGui_ImplSDLGPU3` on a shared `SdlGpuDevice`, requires `VOYABON_BUILD_RENDER2D_SDLGPU=ON`, reports a clear error if `SDL_CreateGPUDevice` fails; `AssetTextureCache` is `GpuDevice`-backed with native texture ids; Play workspace renders `PlayView` offscreen and routes clicks via the rules API; `voyabon-player`'s direct-swapchain view is its only windowed view (`--render2d` compatibility flag). M8.5 adds SDL-free `mobile.hpp` helpers, `GpuDevice::supportsTextureFormat` (RGBA8 default; ASTC4x4 optional sampled-only), `RenderOptions::safeArea`, and `Renderer2D::releaseSceneTarget`; player registers an SDL event-watch lifecycle callback, routes `FINGER_DOWN` taps, applies safe area, uses a fullscreen mobile window, and builds `libmain.so` on Android.
- Mobile path (EV-135/EV-136): SDL_GPU-only (Vulkan Android, Metal iOS; no GLES3/bgfx fallback); `mobileProfile` defaults to Low 480x270 (Medium 640x360, High 960x540; portrait swaps); RGBA8 is the universal baseline, ASTC4x4 is block-aligned sampled-only with no asset cooking yet; safe-area layout centers the scene inside insets while the full output clears; Android preset `android-arm64-release` needs `ANDROID_NDK_HOME` (NDK r27+) and builds shared SDL3 + `libmain.so`; `packaging/android/` adds a Gradle/SDLActivity wrapper (`VoyabonActivity` extracts bundled `assets/voyabon/` to internal files and passes the path to `SDL_main`) and `build-apk.sh` (copies SDL `android-project`, overlays the wrapper, stages prebuilt libs + assets, runs Gradle `assembleDebug` or `--stage-only`); the local `voyabon-android-packaging` gate covers staging only (no NDK, Java compile, or APK); EV-138 verified the real Android arm64 native build + debug APK compile locally (Temurin JDK 21, SDK 35, NDK r27c, Gradle 8.12/AGP 8.9.1; APK not installed/launched); remaining Android/on-device and iOS validation (iOS Xcode project/build, on-device profiling, ASTC GPU validation, 60 FPS/device coverage) is deferred to a later date after substantial project work by EV-139 and not verified (see [mobile](documents/mobile.md)).
- Renderer paper/budgets: sort key is `(layer, order, ySortDepth)`; batch compatibility is `(texture, normalTexture for Lit, material, blend)`. Materials: Unlit/Translucent use the unlit sprite shader; Masked discards when `sample.a * tint.a < 0.5`; Lit samples optional `normalTexture` (shared albedo UVs, 1x1 flat-normal fallback) and applies ambient + forward lights from `RenderOptions::lighting`/`prepareLighting` (Point/Global supported; Spot/Sprite/Freeform and invalid lights ignored/counted). `QualityTier` Low/Medium/High caps forward lights at 0/4/8; no extra pass or depth attachment; tier-2 lightmaps/shadows/post are future. Draw-call budgets: typical 1,000/2,000 sprites 4 draws (<20), 40-layer worst case 40 (<50). `voyabon-render2d-gpu-smoke` includes the default paper scene and `--expect-format`/`--swapchain`/`--benchmark` (local WSL llvmpipe SPIR-V only; hosted confirmation pending; benchmark timing informational). `voyabon-play-scene` is SDL-free/read-only: `ImageTextureCache` (stb_image -> `GpuDevice`, mtime invalidation; returned pointers invalidated by `clear()` or a changed-file reload), `appendCardPlan` (cover/contain, 3x3 nine-slice, wrapped/aligned embedded-font text; missing-texture outlines; custom font assets fall back to the embedded pixel font and `cornerRadius`/circular badges draw square), read-only `capturePlayScene`/`buildPlayScene` with hit targets.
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

- P5.7 remote MCP/OAuth is deferred (external OAuth/CIMD not implemented); no separate isolated key-service process and no encrypted manifest/opaque-id scheme (guidance/metadata policy documented, not enforced isolation).
- Phase 8a: M8.2 Sections A-F, M8.3, M8.4, the M8.5 mobile slices, the Android Gradle/SDLActivity wrapper + APK staging script, and the real Android arm64 native build + debug Gradle APK compile (EV-138; APK not installed/launched) are delivered/verified locally; remaining Android/on-device validation and the iOS Xcode project/build are deferred to a later date after substantial project work (EV-139, not claimed); on-device profiling/60 FPS/device coverage, ASTC device validation, tier-2 screen-space lightmap/shadow geometry/shaped lights/post-processing, independent normal-map UV rects, configurable mask cutoff, sprite document schema/API integration, hosted Windows/macOS confirmation, and hardware-GPU/60 FPS validation remain. GPU smoke, hidden-window swapchain, and windowed GUI/player launch smoke are verified on WSL llvmpipe SPIR-V only; no deterministic scene-smoke JSON and the 35-check cross-OS manifest is unchanged. The package is a local `build/<project>` directory, not a store/Steam submission or notarized installer. `initProject` and `buildPackage` are local API/CLI operations, not exposed as service/MCP methods or in `Client::describe()`.
- macOS notarization remains a follow-up; SteamOS hardware/display and actual Googlebook OS Terminal VM/device validation are deferred best-effort external checks (EV-122; not claimed verified); ChromeOS/Crostini is dropped (EV-118); the Flatpak manifest builds locally in EV-125 (not hosted CI); only WSL Linux is fully supported for day-to-day work.
- Q-08 (cross-architecture determinism) is open; same-architecture identity has a 35-check cross-OS manifest gate (live service transport excluded; no deterministic service fixture). MCP `jobs.maximum` is now fixed at 64 (EV-124), so the schema no longer varies with runner hardware. Windows ASan is intentionally not in Phase 9 (static `/MT` vs MSVC dynamic CRT/libsodium; EV-119).
- Fuzzing is a deterministic mutation gate (18 targets, EV-124), not coverage-guided; `voyabon-fuzz` runs in ctest on Windows/macOS/SteamRT4/manylinux. The hosted `linux-quality` workflow (sanitizers/determinism/install) and `windows-clangcl` engine job are green (EV-126); confirmation details live in platforms/known-issues. Unplanned gaps live in [gap-register](documents/gap-register.md) and are not scheduled.

## Durable decisions

- EV-43: the duel layer, not `core`, is the current game engine.
- Phases 1-7: typed API is the single mutation path; adapters stay thin.
- Phase 6/7: sealed projects are service-only and vault keys stay in service memory, never in MCP/code; merge previews, asset locks, history, and handoffs are advisory, not a second authority.
- EV-95/EV-111/EV-127: Phase 8a is game-content-only (ImGui remains editor UI); Phase 10 is complete (EV-127: annotated `v1.0.0` tag, release notes/quick start/real Play screenshot/root release docs; full README rewrite remains Phase 11); later M8.2-M8.5 delivery is in EV-128..EV-136.
- EV-97/EV-118: Phase 9 targets Windows -> SteamOS/SLR4 -> macOS -> Linux -> Googlebook OS Terminal Debian VM (ChromeOS/Crostini dropped); same-architecture cross-OS determinism is the release gate.
- EV-116/EV-117: Linux packages build only from `manylinux-release` (Release, glibc 2.28, static libstdc++/libgcc); appimagetool 1.9.1 + type2-runtime 20251108 SHA256-pinned; Flatpak manifest built locally in EV-125 (AppStream needs the PNG icon; SVG removed in the Flatpak post-install; `skip` entries are exact paths).
- EV-119/EV-122: cross-OS manifest is 35 checks (adds service manifest + GUI `--smoke`, live service transport excluded), SteamRT4 install smoke and docs/CI link check wired into verify, Windows ASan deferred; Phase 9 closed with SteamOS hardware/display and actual Googlebook OS Terminal VM/device validation deferred as best-effort external checks (do not claim verified until a real run is logged).
- EV-123: `voyabon-player` is read-only presentation over the duel/replay engine; `voyabon build` and `Client::buildPackage` write only deterministic `build/<project>/` packages (no timestamps); the fixed match-0 seed ties player smoke checksum to CLI simulation.
- EV-124: AUD-P1 hardening completed: persistent random project id (`project_id`/manifest v2, legacy migrated, envelope stays Git-ignored `.voyabon` state), KDF caps, replay v4 hex 64-bit fields + host `jobs` omitted/fixed MCP cap 64, GUI ETag saves, MCP `jsonrpc` validation + skill read scope + `describe()` `write_when`, mutation guard/approval atomicity, 18-target fuzz gate, hosted `linux-quality` workflow.
- EV-125: `voyabon init <dir> [--name NAME]` (`api::initProject`) scaffolds/validates a playable project and rejects non-empty/non-directory/symlink targets; real-agent design -> deploy run recorded in `evals/design-to-deploy.json` + transcript with `voyabon-acceptance-eval` gate; MCP legacy conformance re-run on TypeScript SDK 2.x (`client`/`core` 2.5.0, 19 tools); Flatpak PNG icon for AppStream; hosted `windows-clangcl` job added; `linux-quality` installs clang-19 and `verify-manylinux.sh` quoting fixed.
- EV-128..EV-136: Linux-compatible SDL_GPU/Vulkan baseline (RGBA8, nearest, two passes, no neural/upscaling); committed pinned-SDL_shadercross artifacts with SHA256 manifest (30 files after EV-134: sprite/masked/lit/composite), optional `voyabon-render2d-sdlgpu`, `voyabon-play-scene`/`voyabon-gui-visuals`; M8.3 removed SDL_Renderer from GUI/player; M8.4 adds paper materials/normal maps/forward lights/quality tiers; M8.5 (EV-135) keeps SDL_GPU-only with no GLES3/bgfx fallback, Low tier default, ASTC4x4 optional sampled-only, and adds the Android NDK preset foundation; EV-136 adds the Android Gradle/SDLActivity wrapper + APK staging script (`packaging/android/`, `voyabon-android-packaging` staging gate); tier-2 lightmaps/shadows/post remain unimplemented.
- EV-137: project-local read-only review subagents live in `.opencode/agents/` with default-deny permissions, explicit read/glob/grep access, and allowlisted read-only Git shell checks; the vendored `docs-sync-audit` skill (MIT, pinned upstream commit) lives in `.opencode/skills/` for `docs-sync-auditor`; no global OpenCode config or mirror.
- EV-138: the real Android arm64 native build and debug Gradle APK compile are verified locally (Temurin JDK 21, SDK 35, NDK r27c, Gradle 8.12/AGP 8.9.1; APK not installed/launched); Android API 26 `randomBytes()` uses `/dev/urandom` because bionic lacks `getrandom()`.
- EV-139: by user decision, remaining Android/mobile on-device validation (APK install/launch, on-device smoke/profiling, 60 FPS/device coverage, ASTC device validation) and the iOS Xcode project/build are deferred to a later date after substantial project work; delivered EV-135/EV-136/EV-138 work is not reverted and nothing deferred is claimed verified.
- EV-140: P2 audit cleanup: `voyabon-service-client` split for GUI/CLI, headless SDL3/ImGui gating (with no-consumer SDL_GPU shadow-off and gated spike/tests), `Fixed` reserved-utility disposition and rounding/truncation wording, FNV-1a 64 non-cryptographic scope docs, and export-scope/code-mode/error/SDK/CI-matrix consistency fixes; AUD-P2-03/P2-04 remain open.

## Metadata

Updated 2026-12-21 at `2be2963` + uncommitted EV-140 changes. Scope: P2 audit code/build items (service-client split, headless SDL/ImGui gating), fixed-point disposition, hash-scope and consistency docs; P2-03/P2-04 open.
