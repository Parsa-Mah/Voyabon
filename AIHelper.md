# AIHelper.md - Voyabon

AI-native card-game development environment: deterministic C++23 engine, typed API, Dear ImGui editor, curated MCP adapter, lightweight player, and secure object store; deep detail stays in linked docs/source.

**Status (2026-12-18):** v1.0.0 released (Phase 10 complete, EV-127; annotated `v1.0.0` tag cut); Phases 1-7 and Phase 9 complete; Phase 8a M8.0/M8.1 delivered, and M8.2 Checkpoint 1+2 (Sections A-D: headless pixel/text boundary, committed shaders, optional SDL_GPU backend, opt-in smoke) delivered (EV-129/EV-130); M8.2 Sections E-F then M8.3 are next (1.1 viewport); Phase 11 queued. Judge audit [known-issues](documents/known-issues.md) section 6 (EV-112): P0 cleared; P1 AUD-P1-01..10 completed locally (EV-124; hosted `linux-quality` green in EV-126); P2/P3 follow section 6.1. See [roadmap](documents/roadmap.md), [known-issues](documents/known-issues.md), [platforms](documents/platforms.md), [release notes](RELEASE_NOTES.md).

## Quick facts

| Area | Fact |
|---|---|
| Engine | `voyabon-core`: Q16.16 fixed point, seeded SplitMix64 RNG, canonical JSON, fixed-step tick; no floats in game state |
| Game | `voyabon-duel` is the current CardForge game engine (EV-43); `core::getLegalActions` exposes only `advance` |
| Mutation | One path: the typed `voyabon-api`; CLI, GUI, MCP, and code mode are adapters |
| Editor | Dear ImGui docking shell (SDL3 renderer) with Home/Art/Design/Code/AI Ops/Play workspaces; `voyabon-gui --play` opens Play directly |
| Player | `voyabon-player`: lightweight read-only SDL3 play view + headless `--smoke` fixed-seed JSON over `voyabon-player-core` (duel/replay/platform only); `voyabon init <dir>` scaffolds a valid playable project |
| Packaging | `voyabon build <project>` (`api::Client::buildPackage`) writes deterministic `build/<project>/{bin,project,build-manifest.json}`; no timestamps, never edits project docs; `voyabon init <dir> [--name NAME]` (`api::initProject`) scaffolds `project.json`, `match_config.json`, `duel.json`, `cards/strike.json`, `decks/starter.json` and validates it |
| Service | Authenticated local JSON-RPC over UDS/TCP; protocol 2, service 1.13.0; scopes, approvals, audit, project-wide mutation serialization; request/idle deadlines, bounded MCP HTTP workers |
| MCP | Dual-era stdio `2025-06-18` (1.1.0) plus service-hosted `2026-07-28` HTTP (1.2.0); curated tools/resources/prompts; fixed `jobs.maximum` 64 |
| Secure store | Phase 6 vault: Argon2id master key (KDF caps 1..16 ops, 8 MiB..1 GiB) -> project KEK -> per-object DEK, XChaCha20-Poly1305; sealed projects are service-only; persistent portable `project_id` |
| Platforms | WSL Linux is the only fully supported dev environment; Windows full preset and macOS arm64 `.app`/DMG build/test; SteamRT4 build/package gate green; manylinux packages/AppImage build/test; SteamOS hardware/display and Googlebook OS device validation deferred (EV-122; not claimed verified); ChromeOS/Crostini dropped (EV-118) |
| Distribution | Linux TGZ/DEB/RPM/AppImage + Flatpak manifest (P9.6; built locally in EV-125, not hosted CI); Windows ZIP/NSIS; macOS `.app`/DMG; Googlebook OS Terminal Debian VM `.deb`/tarball documented (P9.7) |
| Gates | Linux gate `./verify.sh` (66/66 ctest incl. render2d shader-hash check, 628 GoogleTest cases, docs/CI links); opt-in `-DVOYABON_RENDER2D_GPU_TESTS=ON` adds the `gpu`-labeled `voyabon-render2d-gpu-smoke`; `./verify-install.sh` and `./verify-determinism.sh` green locally; hosted `linux-quality` and `windows-clangcl` workflows green (EV-126); cross-OS manifest 35 checks (hosted green EV-120/EV-121) |

## Architecture

```
core (fixed-point, RNG, JSON, tick)
  |- duel (CardForge rules) -> replay -> balance
  |- vault (libsodium) -> service object store
api (typed project/card/deck/asset/template/simulation/authoring/check/package)
  |- editor (headless documents/commands) -> gui (ImGui/SDL3)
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
| Core | Fixed point, hash/RNG, errors, cards, loader, JSON Schema | `src/core/` |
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
| Renderer | `voyabon-render2d`: M8.1 draw list/camera/atlas/batcher/`NullDevice`/`Renderer2D`; M8.2 Cp1 `CompositeLayout`+bitmap font/text batching; M8.2 Cp2 committed SPIR-V/DXBC/DXIL/MSL shaders + optional SDL_GPU backend `voyabon-render2d-sdlgpu` + opt-in `voyabon-render2d-gpu-smoke`; core stays SDL-free; Play scene producer/editor migration/paper/mobile pending | `src/render2d/` |

## Where to look

| Task | Start here |
|---|---|
| Build and test | [README.md](README.md) quick start; [AGENTS.md](AGENTS.md); `./verify.sh` (Linux 66/66; add `-DVOYABON_RENDER2D_GPU_TESTS=ON` for the `gpu`-labeled SDL_GPU smoke) |
| Player / build-deploy / init | [engine-design](documents/engine-design.md) section 7.5; `src/player/`, `src/api/src/package.cpp`, `src/api/src/init.cpp` (`voyabon init`), `src/cli/src/main.cpp` (`voyabon build`), `tests/player_package.cmake`, `tests/init_cli.cmake`, `tests/acceptance_eval.cmake`, `evals/design-to-deploy.json` |
| Cross-OS determinism | `tests/cross_os_determinism.cmake` (35 checks incl service manifest + GUI smoke), `tests/compare_cross_os_manifests.cmake`; `linux-cross-os`/`cross-os-determinism` jobs; `cmake/verify-docs-links.cmake` (docs/CI links) |
| Linux quality gates | `./verify-sanitizers.sh`, `./verify-determinism.sh`, `./verify-install.sh`; `.github/workflows/linux-quality.yml` (EV-125 clang-19 fix; hosted green in EV-126); [platforms](documents/platforms.md) |
| Windows full gate / packages | `windows-msvc-release`; `cmake/verify-windows-package.cmake`; hosted `windows-clangcl` engine job in `.github/workflows/windows-engine.yml` (green in EV-126); [platforms](documents/platforms.md) |
| SteamOS / SLR4 | `./verify-steamrt4.sh`; `linux-steamrt4.yml`; [platforms](documents/platforms.md) |
| Linux packaging / manylinux | `./verify-manylinux.sh` (`packaging/linux/`, `packaging/flatpak/org.voyabon.Voyabon.yml`, `cmake/toolchains/manylinux_2_28.Dockerfile`, `linux-manylinux.yml`); [platforms](documents/platforms.md) |
| Googlebook OS / P9.7 | [googlebook](documents/googlebook.md); `packaging/linux/googlebook-verify.sh`; `./verify-manylinux.sh --distro googlebook`; [platforms](documents/platforms.md) |
| Engine/API design | [engine-design](documents/engine-design.md), [blueprint](documents/blueprint.md) |
| Service security | [service-security](documents/service-security.md), [mcp-conformance](documents/mcp-conformance.md) |
| Collaboration workflow | [collaboration](documents/collaboration.md) |
| Renderer plan / GPU smoke | [2d-renderer](documents/2d-renderer.md) section 14: EV-128 M8.2 plan (sections A-F, 3 checkpoints); A+B delivered EV-129, C+D delivered EV-130 (pinned SDL_shadercross shaders, optional `voyabon-render2d-sdlgpu`, `voyabon-render2d-gpu-smoke`); E-F pending; research notes in [AIWorkflow](documents/AIWorkflow.md) EV-128/EV-130 |
| 1.0 completion (complete) | [roadmap](documents/roadmap.md) Phase 10 (EV-111) complete in EV-127 (P10.1-P10.5 delivered); [release notes](RELEASE_NOTES.md); quick start in [README.md](README.md); [CONTRIBUTING.md](CONTRIBUTING.md), [SECURITY.md](SECURITY.md), [SUPPORT.md](SUPPORT.md) |
| Judge audit TODO / Phase 9 quality gates | [known-issues](documents/known-issues.md) section 6 (EV-112); Phase 9 complete (EV-122); P0 cleared; P1 AUD-P1-01..10 completed locally (EV-124; hosted `linux-quality` green in EV-126); Q-23 closed in EV-127; P2/P3 follow section 6.1 |
| AI teaching layer | [ai-context](documents/ai-context.md) |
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
render: DuelState/scene -> read-only snapshot -> DrawList -> sort/cull/batch -> GpuDevice -> scene pass (RGBA8 virtual target) -> composite pass (integer letterbox, nearest; swapchain/offscreen)
```

## Conventions and gotchas

- No floating point in game state; fixed-point/integer only, seeded RNG, fixed-step simulation.
- JSON stays canonical (stable key order); plain-text card projects; sealed projects are opt-in and service-only.
- `voyabon-core` only defines `advance`; the duel layer owns `getLegalActions`/`applyAction` (EV-43), so do not turn core into a rules layer.
- Keep the platform layer internal; no scattered `#ifdef _WIN32` and no second mutation path.
- Player/package rules: player reads only and applies actions through the rules API; `buildPackage` requires an output root named `build`, writes only `build/<project>/`, skips `.voyabon` and `assets/.cache`, and emits a timestamp-free manifest (engine version, FNV-1a 64 content/seed hashes, target platform/arch, duel config, layout); the player auto-detects packages via `build-manifest.json`.
- Sealed-project limits/ids: unlocked worktree is same-UID plaintext; embedded CLI/GUI/stdio-MCP file access is unsupported; manifest paths/sizes/hashes are plaintext by design. The project id is persistent (`project_id` in `project.json` + `sealed/manifest.json` format v2; v1 readable/migrated from legacy path-derived envelope ids), so moving/cloning a sealed project works. Default envelope is Git-ignored `<project>/.voyabon/key-envelope.json`.
- Deterministic reports omit host-dependent `jobs`; `jobs.maximum` is fixed 64 in service/MCP; replay v4 serializes 64-bit `seed_hash`/checksums as hex and still reads v2/v3 numeric logs; `seedHash` inputs accept hex or integer.
- Service project mutations serialize behind a recursive mutation guard; approval execution holds it across precondition recheck + dispatch. GUI card/deck saves send their loaded ETags and surface `version-mismatch`.
- `describe()` covers name/permission/description/typed params plus `write_when` dynamic-write rules; full shapes live in `project.schema`/`$defs`, scopes in `service.manifest`; MCP validates `jsonrpc:"2.0"`, and local `list_skills`/`get_skill` require the read scope.
- Collaboration primitives (asset locks, handoffs) are advisory at the service boundary; same-UID access bypasses them; code mode is capability-bound, not a sandbox (do not claim process isolation).
- Phase 9 is complete (EV-122): Windows, macOS, and major Linux are build/package verified; Windows builds/tests the full CLI/GUI/service/vault and packages ZIP/NSIS, and the 35-check full-product cross-OS manifest is green; SteamOS hardware/display and Googlebook OS device/windowed-GUI validation are deferred as best-effort external checks, not claimed verified.
- Renderer: `voyabon-render2d` is presentation-only and its public headers stay SDL-free; the optional `voyabon-render2d-sdlgpu` backend links SDL3 and selects committed SPIR-V/DXBC/DXIL/MSL shader artifacts via `SDL_GetGPUShaderFormats()` (MSL source for Metal; no runtime compiler). Shader artifacts are regenerated offline via `src/render2d/shaders/generate.sh` with pinned SDL_shadercross and verified by SHA256 manifest; `SDL_Renderer` GUI/player fallback remains until M8.3.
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
- Phase 8a: M8.2 Checkpoint 1+2 (Sections A-D) delivered (EV-129/EV-130): `CompositeLayout`, bitmap font/text batching, committed shaders, optional `voyabon-render2d-sdlgpu` backend, and opt-in `voyabon-render2d-gpu-smoke` (verified on llvmpipe SPIR-V). M8.2 Sections E-F (Play scene producer/direct-swapchain preview, Windows DXBC/macOS MSL runtime verification, performance), M8.3 editor SDL_GPU migration, M8.4 paper tier, and M8.5 mobile remain (hardware-GPU/window-swapchain validation pending). Phase 10 delivered the player/package path, `voyabon init` scaffolding, recorded real-agent design -> deploy acceptance, release notes/quick start/real Play screenshot/root release docs, and local 1.0 verification; the annotated `v1.0.0` tag is cut. The package is a local `build/<project>` directory, not a store/Steam submission or notarized installer. `initProject` and `buildPackage` are local API/CLI operations, not exposed as service/MCP methods or in `Client::describe()`.
- macOS notarization remains a follow-up; SteamOS hardware/display and actual Googlebook OS Terminal VM/device validation are deferred best-effort external checks (EV-122; not claimed verified); ChromeOS/Crostini is dropped (EV-118); the Flatpak manifest builds locally in EV-125 (not hosted CI); only WSL Linux is fully supported for day-to-day work.
- Q-08 (cross-architecture determinism) is open; same-architecture identity has a 35-check cross-OS manifest gate (live service transport excluded; no deterministic service fixture). MCP `jobs.maximum` is now fixed at 64 (EV-124), so the schema no longer varies with runner hardware. Windows ASan is intentionally not in Phase 9 (static `/MT` vs MSVC dynamic CRT/libsodium; EV-119).
- Fuzzing is a deterministic mutation gate (18 targets, EV-124), not coverage-guided; `voyabon-fuzz` runs in ctest on Windows/macOS/SteamRT4/manylinux. The hosted `linux-quality` workflow (sanitizers/determinism/install) and `windows-clangcl` engine job are green (EV-126); confirmation details live in platforms/known-issues. Unplanned gaps live in [gap-register](documents/gap-register.md) and are not scheduled.
- The 2026-12-15 judge audit (EV-112) backlog is in [known-issues](documents/known-issues.md) section 6 (AUD-P0/P1/P2/P3); P0 gates are cleared, P1 AUD-P1-01..10 is completed locally (EV-124; hosted `linux-quality` green in EV-126), P2 follows section 6.1 where safe before Phase 11, and P3 remains explicit decisions.

## Durable decisions

- EV-43: the duel layer, not `core`, is the current game engine.
- Phases 1-7: typed API is the single mutation path; adapters stay thin.
- Phase 6/7: sealed projects are service-only and vault keys stay in service memory, never in MCP/code; merge previews, asset locks, history, and handoffs are advisory, not a second authority.
- EV-95/EV-96/EV-111/EV-127/EV-129/EV-130: Phase 8a is game-content-only; M8.2 Sections A-D delivered (EV-129/EV-130), Sections E-F then M8.3 are next; Phase 10 is complete (EV-127).
- EV-97/EV-118: Phase 9 targets Windows -> SteamOS/SLR4 -> macOS -> Linux -> Googlebook OS Terminal Debian VM (ChromeOS/Crostini dropped); same-architecture cross-OS determinism is the release gate.
- EV-116/EV-117: Linux packages build only from `manylinux-release` (Release, glibc 2.28, static libstdc++/libgcc); appimagetool 1.9.1 + type2-runtime 20251108 SHA256-pinned; Flatpak manifest built locally in EV-125 (AppStream needs the PNG icon; SVG removed in the Flatpak post-install; `skip` entries are exact paths).
- EV-119/EV-122: cross-OS manifest is 35 checks (adds service manifest + GUI `--smoke`, live service transport excluded), SteamRT4 install smoke and docs/CI link check wired into verify, Windows ASan deferred; Phase 9 closed with SteamOS hardware/display and actual Googlebook OS Terminal VM/device validation deferred as best-effort external checks (do not claim verified until a real run is logged).
- EV-123: `voyabon-player` is read-only presentation over the duel/replay engine; `voyabon build` and `Client::buildPackage` write only deterministic `build/<project>/` packages (no timestamps); the fixed match-0 seed ties player smoke checksum to CLI simulation.
- EV-124: AUD-P1 hardening completed: persistent random project id (`project_id`/manifest v2, legacy migrated, envelope stays Git-ignored `.voyabon` state), KDF caps, replay v4 hex 64-bit fields + host `jobs` omitted/fixed MCP cap 64, GUI ETag saves, MCP `jsonrpc` validation + skill read scope + `describe()` `write_when`, mutation guard/approval atomicity, 18-target fuzz gate, hosted `linux-quality` workflow.
- EV-125: `voyabon init <dir> [--name NAME]` (`api::initProject`) scaffolds/validates a playable project and rejects non-empty/non-directory/symlink targets; real-agent design -> deploy run recorded in `evals/design-to-deploy.json` + transcript with `voyabon-acceptance-eval` gate; MCP legacy conformance re-run on TypeScript SDK 2.x (`client`/`core` 2.5.0, 19 tools); Flatpak PNG icon for AppStream; hosted `windows-clangcl` job added; `linux-quality` installs clang-19 and `verify-manylinux.sh` quoting fixed.
- EV-127: Phase 10 complete — annotated `v1.0.0` release tag, release notes/quick start/real Play screenshot (in [README.md](README.md) and installed docs), root release docs (`CONTRIBUTING.md`, `SECURITY.md`, `SUPPORT.md`), local gate verification; full README rewrite remains Phase 11.
- EV-128/EV-129/EV-130: M8.2 plan + Checkpoints 1-2 — Linux-compatible SDL_GPU/Vulkan baseline (RGBA8, nearest, two passes, no neural); headless `NullDevice` tests + opt-in lavapipe smoke; `SDL_Renderer` fallback until M8.3; committed pinned-SDL_shadercross shader artifacts, optional `voyabon-render2d-sdlgpu` backend, and `voyabon-render2d-gpu-smoke` delivered; Play scene producer + direct-swapchain preview (M8.2 E-F) and editor migration (M8.3) pending.

## Metadata

Updated 2026-12-18 at `90a2a51` + uncommitted EV-130 changes. Scope: EV-130 M8.2 Checkpoint 2 (shaders + SDL_GPU backend + opt-in smoke) docs sync and AIHelper refresh; links checked.
