# AIHelper.md - Voyabon

AI-native card-game development environment: deterministic C++23 engine, typed API, Dear ImGui editor, curated MCP adapter, lightweight player, and secure object store; deep detail stays in linked docs/source.

**Status (2026-12-17):** v1.0.0 shipped as the engine milestone; product 1.0 boundary Phase 10 (EV-111) is in progress: P10.1 player/build-deploy delivered (EV-123), P10.2-P10.5 remain. Phases 1-7 complete; Phase 8a M8.0/M8.1 delivered (M8.2+ paused through Phase 10); Phase 9 complete (EV-122; SteamOS hardware/display and actual Googlebook OS device validation deferred as best-effort external checks, not claimed verified); Phase 11 queued. Judge audit in [known-issues](documents/known-issues.md) section 6 (EV-112): P0 cleared, P1 precedes the Phase 10 release unless waived. See [roadmap](documents/roadmap.md), [known-issues](documents/known-issues.md), [platforms](documents/platforms.md), [googlebook](documents/googlebook.md).

## Quick facts

| Area | Fact |
|---|---|
| Engine | `voyabon-core`: Q16.16 fixed point, seeded SplitMix64 RNG, canonical JSON, fixed-step tick; no floats in game state |
| Game | `voyabon-duel` is the current CardForge game engine (EV-43); `core::getLegalActions` exposes only `advance` |
| Mutation | One path: the typed `voyabon-api`; CLI, GUI, MCP, and code mode are adapters |
| Editor | Dear ImGui docking shell (SDL3 renderer) with Home/Art/Design/Code/AI Ops/Play workspaces; `voyabon-gui --play` opens Play directly |
| Player | `voyabon-player`: lightweight read-only SDL3 play view + headless `--smoke` fixed-seed JSON over `voyabon-player-core` (duel/replay/platform only) |
| Packaging | `voyabon build <project>` (`api::Client::buildPackage`) writes deterministic `build/<project>/{bin,project,build-manifest.json}`; no timestamps, never edits project docs |
| Service | Authenticated local JSON-RPC over UDS/TCP; protocol 2, service 1.13.0; scopes, approvals, audit; request/idle deadlines, bounded MCP HTTP workers |
| MCP | Dual-era stdio `2025-06-18` (1.1.0) plus service-hosted `2026-07-28` HTTP (1.2.0); curated tools/resources/prompts |
| Secure store | Phase 6 vault: Argon2id master key -> project KEK -> per-object DEK, XChaCha20-Poly1305; sealed projects are service-only |
| Platforms | WSL Linux is the only fully supported dev environment; Windows full preset and macOS arm64 `.app`/DMG build/test; SteamRT4 build/package gate green; manylinux packages/AppImage build/test; SteamOS hardware/display and Googlebook OS device validation deferred (EV-122; not claimed verified); ChromeOS/Crostini dropped (EV-118) |
| Distribution | Linux TGZ/DEB/RPM/AppImage + Flatpak manifest (P9.6); Windows ZIP/NSIS; macOS `.app`/DMG; Googlebook OS Terminal Debian VM `.deb`/tarball documented (P9.7); `voyabon init` and real-agent deploy acceptance remain Phase 10 work |
| Gates | Linux gate `./verify.sh` (63/63 ctest); cross-OS manifest 35 checks (local + hosted, EV-120/EV-121); install/platform package smokes also build and smoke the player package |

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
| Replay / balance | JSONL replay v3 with checksums, seek, mass sim; balance/matchup/sensitivity reports | `src/replay/`, `src/balance/` |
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
| Renderer | M8.1 draw list, camera, atlas metadata, batching, `NullDevice`; GPU/pixel passes pending | `src/render2d/` |

## Where to look

| Task | Start here |
|---|---|
| Build and test | [AGENTS.md](AGENTS.md); `./verify.sh` (Linux 63/63) |
| Player / build-deploy | [engine-design](documents/engine-design.md) section 7.5; `src/player/`, `src/api/src/package.cpp`, `src/cli/src/main.cpp` (`voyabon build`), `tests/player_package.cmake` |
| Cross-OS determinism | `tests/cross_os_determinism.cmake` (35 checks incl service manifest + GUI smoke), `tests/compare_cross_os_manifests.cmake`; `linux-cross-os`/`cross-os-determinism` jobs; `cmake/verify-docs-links.cmake` (docs/CI links) |
| Windows full gate / packages | `windows-msvc-release`; `cmake/verify-windows-package.cmake`; [platforms](documents/platforms.md) |
| SteamOS / SLR4 | `./verify-steamrt4.sh`; `linux-steamrt4.yml`; [platforms](documents/platforms.md) |
| Linux packaging / manylinux | `./verify-manylinux.sh` (`packaging/linux/`, `packaging/flatpak/`, `cmake/toolchains/manylinux_2_28.Dockerfile`, `linux-manylinux.yml`); [platforms](documents/platforms.md) |
| Googlebook OS / P9.7 | [googlebook](documents/googlebook.md); `packaging/linux/googlebook-verify.sh`; `./verify-manylinux.sh --distro googlebook`; [platforms](documents/platforms.md) |
| Engine/API design | [engine-design](documents/engine-design.md), [blueprint](documents/blueprint.md) |
| Service security | [service-security](documents/service-security.md), [mcp-conformance](documents/mcp-conformance.md) |
| Collaboration workflow | [collaboration](documents/collaboration.md) |
| Renderer plan | [2d-renderer](documents/2d-renderer.md) |
| 1.0 completion (in progress) | [roadmap](documents/roadmap.md) Phase 10 (EV-111); P10.1 delivered (EV-123), remaining `voyabon init`, real-agent run, release hygiene, verification |
| Judge audit TODO / Phase 9 quality gates | [known-issues](documents/known-issues.md) section 6 (EV-112); Phase 9 complete (EV-122); P0 gates cleared, P1 before the Phase 10 release unless waived |
| AI teaching layer | [ai-context](documents/ai-context.md) |
| Decisions and history | [AIWorkflow](documents/AIWorkflow.md) (append-only EV log) |

## Data flow

```
project.json + cards/decks + duel.json -> loadProjectSession -> DuelState
  -> actions (one per tick) -> replay JSONL v3 (checksums) / aggregates
write: adapter -> voyabon-api -> validated atomic JSON (ETags, refs)
package: project -> api::Client::buildPackage -> build/<project>/{bin, project, build-manifest.json}
  -> voyabon-player <package> or --smoke (same fixed match-0 checksum as CLI simulate)
service: hello/token -> scope + write check -> auto: audit + API
  -> queue: preview + approvals.json -> admin decision -> execute once
vault: passphrase -> master key -> project KEK -> per-object DEK -> sealed object
  -> sealed projects materialize .voyabon/worktree while unlocked, reseal writes, remove on lock
render: DuelState/scene -> read-only snapshot -> DrawList -> sort/cull/batch -> GpuDevice
```

## Conventions and gotchas

- No floating point in game state; fixed-point/integer only, seeded RNG, fixed-step simulation.
- JSON stays canonical (stable key order); plain-text card projects; sealed projects are opt-in and service-only.
- `voyabon-core` only defines `advance`; the duel layer owns `getLegalActions`/`applyAction` (EV-43), so do not turn core into a rules layer.
- Keep the platform layer internal; no scattered `#ifdef _WIN32` and no second mutation path.
- Player/package rules: player reads only and applies actions through the rules API; `buildPackage` requires an output root named `build`, writes only `build/<project>/`, skips `.voyabon` and `assets/.cache`, and emits a timestamp-free manifest (engine version, FNV-1a 64 content/seed hashes, target platform/arch, duel config, layout); the player auto-detects packages via `build-manifest.json`.
- Sealed-project limits: unlocked worktree is same-UID plaintext; moving a sealed project invalidates its path-derived id; embedded CLI/GUI/stdio-MCP file access is unsupported; manifest paths/sizes/hashes are plaintext by design.
- Collaboration primitives (asset locks, handoffs) are advisory at the service boundary; same-UID access bypasses them; code mode is capability-bound, not a sandbox (do not claim process isolation).
- Phase 9 is complete (EV-122): Windows, macOS, and major Linux are build/package verified; Windows builds/tests the full CLI/GUI/service/vault and packages ZIP/NSIS, and the 35-check full-product cross-OS manifest is green; SteamOS hardware/display and Googlebook OS device/windowed-GUI validation are deferred as best-effort external checks, not claimed verified.
- Keep dependencies pinned by URL + SHA256 and update `THIRD_PARTY_NOTICES.md`/`LICENSES/` with any change.

## External dependencies

| Library | Use |
|---|---|
| nlohmann/json 3.11.3 (MIT) | Project/state/schema JSON |
| GoogleTest 1.15.2 (BSD-2-Clause) | Tests |
| Dear ImGui docking `5635ee04` (MIT) | Editor UI |
| SDL3 3.4.22 (zlib) | Windowing/input/renderer (GUI + player view) |
| stb `6b5799ba` (public domain/MIT) | Image probing, thumbnails, player ASCII font |
| QuickJS-ng 0.18.0 (MIT) | Code-mode runtime behind `CodeRuntime` |
| libsodium 1.0.22 (ISC) | Vault crypto; Windows uses the pinned MSVC archive |
| SDL_shadercross / Wasmtime / Deno | Planned only; not dependencies yet |

## Current limits

- P5.7 remote MCP/OAuth is deferred (external OAuth/CIMD not implemented); no separate isolated key-service process and no encrypted manifest/opaque-id scheme (guidance/metadata policy documented, not enforced isolation).
- Phase 8a: M8.2 pixel renderer, M8.3 editor SDL_GPU migration, M8.4 paper tier, and M8.5 mobile do not exist; hardware-GPU validation pending; M8.2/M8.3 resume after Phase 10 (EV-111).
- Phase 10 P10.1 delivered the player/package path, but there is no `voyabon init`, no recorded real-agent design -> deploy acceptance run, and no tagged 1.0 product release yet; the package is a local `build/<project>` directory, not a store/Steam submission or notarized installer. `buildPackage` is a local API/CLI adapter, not exposed as a service/MCP method or in `Client::describe()`.
- macOS notarization remains a follow-up; SteamOS hardware/display and actual Googlebook OS Terminal VM/device validation are deferred best-effort external checks (EV-122; not claimed verified); ChromeOS/Crostini is dropped (EV-118); Flatpak manifest is unbuilt; only WSL Linux is fully supported for day-to-day work.
- Q-08 (cross-architecture determinism) is open; same-architecture identity has a 35-check cross-OS manifest gate (live service transport excluded; no deterministic service fixture). The MCP `jobs.maximum` is still host-dependent (4x hardware concurrency), so runner-size parity is required until Phase 10 fixes it. Windows ASan is intentionally not in Phase 9 (static `/MT` vs MSVC dynamic CRT/libsodium; EV-119).
- Fuzzing is a deterministic mutation gate, not coverage-guided; `voyabon-fuzz` runs in ctest on Windows/macOS/SteamRT4/manylinux. Unplanned gaps live in [gap-register](documents/gap-register.md) and are not scheduled.
- The 2026-12-15 judge audit (EV-112) backlog is in [known-issues](documents/known-issues.md) section 6 (AUD-P0/P1/P2/P3); P0 gates are cleared, P1 precedes the Phase 10 release unless waived, P2 follows after/alongside Phase 10 where safe, and P3 remains explicit decisions.

## Durable decisions

- EV-43: the duel layer, not `core`, is the current game engine.
- Phases 1-7: typed API is the single mutation path; adapters stay thin.
- Phase 6/7: sealed projects are service-only and vault keys stay in service memory, never in MCP/code; merge previews, asset locks, history, and handoffs are advisory, not a second authority.
- EV-95/EV-96/EV-111: Phase 8a is game-content-only; M8.2+ resumes after Phase 10.
- EV-97/EV-118: Phase 9 targets Windows -> SteamOS/SLR4 -> macOS -> Linux -> Googlebook OS Terminal Debian VM (ChromeOS/Crostini dropped); same-architecture cross-OS determinism is the release gate.
- EV-112..EV-115: audit P0 gates cleared; P1 hardening precedes the Phase 10 release unless waived.
- EV-116/EV-117: Linux packages build only from `manylinux-release` (Release, glibc 2.28, static libstdc++/libgcc); appimagetool 1.9.1 + type2-runtime 20251108 SHA256-pinned; Flatpak manifest unbuilt.
- EV-119: cross-OS manifest is 35 checks (adds service manifest + GUI `--smoke`, live service transport excluded); SteamRT4 install smoke and docs/CI link check wired into verify; Windows ASan deferred.
- EV-122: Phase 9 closed with SteamOS hardware/display and actual Googlebook OS Terminal VM/device validation deferred as best-effort external checks; do not claim those hardware/device checks verified until a real run is logged.
- EV-123: `voyabon-player` is read-only presentation over the duel/replay engine; `voyabon build` and `Client::buildPackage` write only deterministic `build/<project>/` packages (no timestamps); the fixed match-0 seed ties player smoke checksum to CLI simulation.

## Metadata

Updated 2026-12-17 at `2754065` + uncommitted changes. Scope: Phase 10 P10.1 delivered (EV-123: player, deterministic build/deploy package, package smoke hooks); status/count/limits refreshed; links checked.
