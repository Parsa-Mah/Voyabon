# AIHelper.md - Voyabon

AI-native card-game development environment: deterministic C++23 engine, typed API, Dear ImGui
editor, curated MCP adapter, and a service-held secure object store. This file is the compact
orientation index; deep detail stays in the linked documents and source.

**Status (2026-12-16):** v1.0.0 shipped as the engine milestone; the product 1.0 boundary is Phase
10 (EV-111). Phases 1-7 complete. Phase 8a activated with M8.0/M8.1 delivered (M8.2-M8.5 paused).
Phase 9: P9.0-P9.3, P9.5, and P9.6 complete (P9.6 EV-116/EV-117; hosted `linux-manylinux.yml` green
in runs 49642468803 at `2da9ca4` and 49650429872 at `5bfb2d2`, including the renamed
`googlebook-debian-12` proxy job); P9.4 SteamRT4 build gate green (SteamOS
Deck/Machine runtime pending); P9.7 is documented and decided for Googlebook OS through its Terminal
app's Debian Linux VM (EV-118; ChromeOS/Crostini dropped, no native Android editor APK scheduled,
actual Googlebook OS VM/device validation pending); P9.8's in-repo verification scope and decisions
are implemented in EV-119 (35-check cross-OS manifest adding deterministic service manifest + GUI
smoke, service/GUI scope decision, Windows ASan deferral, SteamRT4 install smoke, docs/CI link
check); its earlier 33-check manifest was green in hosted run 49247597561 at `81c4eec`; the
35-check hosted rerun is pending next push. P9.5's
hosted `macos-26` arm64 job is green in run 49271131063 at `f8daf1d` (59/59 tests, signed
`Voyabon.app` + DMG). Phase 10 (1.0 completion: player/build-deploy, `voyabon init`, real-agent
acceptance, and a minimal release) is next and blocked on Phase 9 exit; Phase 11
documentation/onboarding is queued (EV-111). The 2026-12-15 judge audit backlog is in
[known-issues](documents/known-issues.md) section 6 (EV-112); EV-113..EV-115 cleared all Phase 9 P0
gates, while Phase 9 stays active and frozen for P9.4/P9.7 validation and the next hosted run. See
[roadmap](documents/roadmap.md), [known issues](documents/known-issues.md),
[platforms](documents/platforms.md), and [googlebook](documents/googlebook.md).

## Quick facts

| Area | Fact |
|---|---|
| Engine | `voyabon-core`: Q16.16 fixed point, seeded SplitMix64 RNG, canonical JSON, fixed-step tick; no floats in game state |
| Game | `voyabon-duel` is the current CardForge game engine (EV-43); `core::getLegalActions` exposes only `advance` |
| Mutation | One path: the typed `voyabon-api`; CLI, GUI, MCP, and code mode are adapters |
| Editor | Dear ImGui docking shell (SDL3 renderer) with Home/Art/Design/Code/AI Ops/Play workspaces |
| Service | Authenticated local JSON-RPC over UDS/TCP; protocol 2, service 1.13.0; scopes, approvals, audit; request/idle deadlines, bounded MCP HTTP workers |
| MCP | Dual-era stdio `2025-06-18` (1.1.0) plus service-hosted `2026-07-28` HTTP (1.2.0); curated tools/resources/prompts |
| Secure store | Phase 6 vault: Argon2id master key -> project KEK -> per-object DEK, XChaCha20-Poly1305; sealed projects are service-only |
| Platforms | WSL Linux is the only fully supported dev environment; Windows full preset and macOS arm64 `.app`/DMG build/test; SteamRT4 build gate green; manylinux packages/AppImage build/test locally and hosted (run 49642468803); SteamOS runtime and actual Googlebook OS Terminal VM/device validation pending (ChromeOS/Crostini dropped in EV-118) |
| Distribution | Linux TGZ/DEB/RPM/AppImage + Flatpak manifest (P9.6); Windows ZIP/NSIS; macOS `.app`/DMG; Googlebook OS Terminal Debian VM `.deb`/tarball install/test documented (P9.7); a game player/build-deploy path is Phase 10 work, not implemented |
| Gates | Linux 60/60 ctest + docs/CI link check; Linux manylinux 60/60 + 5-container distro matrix locally and hosted (runs 49642468803 and 49650429872; `googlebook-debian-12` confirmed); Windows 55/55 hosted full preset (54/54 native before the P9.8 manifest test); macOS 59/59 hosted (`macos-26` arm64, signed `.app` + DMG); SteamRT4 58/58 hosted (EV-119 adds install smoke, pending hosted rerun); 33-check CLI/MCP manifest was green in hosted run 49247597561 at `81c4eec`, EV-119 expands to 35 checks local/repeatable (adds service manifest + GUI smoke; hosted rerun pending); sanitizer, determinism, and install gates green |

## Architecture

```
core (fixed-point, RNG, JSON, tick)
  |- duel (CardForge rules) -> replay -> balance
  |- vault (libsodium) -> service object store
api (typed project/card/deck/asset/template/simulation/authoring/check)
  |- editor (headless documents/commands) -> gui (ImGui/SDL3)
  |- cli, dsl/lsp, mcp, code, agent
service (tokens/scopes/approvals/audit, modern MCP HTTP, sealed projects)
platform (files/locks/ACL/sockets/argv/spawn)   render2d (presentation only)
```

- `voyabon-core` is deterministic and headless; `voyabon-duel` is the current game, not a core
  rules API.
- The API centralizes mutation. GUI models and MCP/CLI adapters do not write project state directly.
- `voyabon-service` is a policy/audit boundary, not an OS sandbox. `voyabon-platform` is internal
  portability, not a capability grant or second API.
- `voyabon-render2d` consumes a read-only render snapshot; presentation is separate from game state.

## Components

| Component | Responsibility | Start here |
|---|---|---|
| Core | Fixed point, hash/RNG, errors, cards, loader, JSON Schema | `src/core/` |
| Duel | CardForge state, effects, legal actions, turns, match end | `src/duel/` |
| Replay / balance | JSONL replay v3 with checksums, seek, mass sim; balance/matchup/sensitivity reports | `src/replay/`, `src/balance/` |
| Vault | Key envelopes, DEKs, sealed files, recovery codes/shares, rotation, memory locking | `src/vault/` |
| Platform | Bounded reads, atomic private writes, locks, ACLs, sockets, UTF-8 argv/paths, spawn | `src/platform/` |
| API / editor | Typed services, ETags, atomic writes, schema/manifest; headless document/command stack | `src/api/`, `src/editor/` |
| Service | Auth, scopes, approval queue, audit, path policy, vault/object/sealed APIs, locks, handoffs | `src/service/` |
| MCP | Curated stdio/HTTP tools, resources, prompts; service-hosted `search`/`execute` | `src/mcp/` |
| CLI / DSL / LSP | Commands, card DSL compile, stdio language server diagnostics/hover/completion | `src/cli/`, `src/dsl/`, `src/lsp/` |
| Skills / evals | Agent Skills catalog and transcript-based held-out eval harness | `src/skills/`, `src/eval/`, `skills/`, `evals/` |
| Code mode | Generated JS/TS SDK, deterministic search, capability-bound QuickJS runtime (not a sandbox) | `src/code/` |
| GUI | Role workspaces, documents, art/templates, balance/replay, Code, AI Ops | `src/gui/` |
| Renderer | M8.1 draw list, camera, atlas metadata, batching, `NullDevice`; GPU/pixel passes pending | `src/render2d/` |

## Where to look

| Task | Start here |
|---|---|
| Build and test | [AGENTS.md](AGENTS.md); `./verify.sh` (Linux 60/60) |
| Cross-OS determinism | `tests/cross_os_determinism.cmake` (35 checks incl service manifest + GUI smoke), `tests/compare_cross_os_manifests.cmake`; `linux-cross-os`/`cross-os-determinism` jobs; `cmake/verify-docs-links.cmake` (docs/CI links) |
| Windows full gate / packages | `windows-msvc-release`; `cmake/verify-windows-package.cmake`; [platforms](documents/platforms.md) |
| SteamOS / SLR4 | `./verify-steamrt4.sh`; `linux-steamrt4.yml`; [platforms](documents/platforms.md) |
| Linux packaging / manylinux | `./verify-manylinux.sh` (`packaging/linux/`, `packaging/flatpak/`, `cmake/toolchains/manylinux_2_28.Dockerfile`, `linux-manylinux.yml`); [platforms](documents/platforms.md) |
| Googlebook OS / P9.7 | [googlebook](documents/googlebook.md); `packaging/linux/googlebook-verify.sh`; `./verify-manylinux.sh --distro googlebook`; [platforms](documents/platforms.md) |
| Engine/API design | [engine-design](documents/engine-design.md), [blueprint](documents/blueprint.md) |
| Service security | [service-security](documents/service-security.md), [mcp-conformance](documents/mcp-conformance.md) |
| Collaboration workflow | [collaboration](documents/collaboration.md) |
| Renderer plan | [2d-renderer](documents/2d-renderer.md) |
| 1.0 completion (planned) | [roadmap](documents/roadmap.md) Phase 10 (EV-111); player/build-deploy and `voyabon init` are not implemented |
| Judge audit TODO / Phase 9 quality gates | [known-issues](documents/known-issues.md) section 6 (EV-112); Phase 9 finishes first; P0 gates clear before Phase 9 exit sign-off, P1 before the Phase 10 release |
| AI teaching layer | [ai-context](documents/ai-context.md) |
| Decisions and history | [AIWorkflow](documents/AIWorkflow.md) (append-only EV log) |

## Data flow

```
project.json + cards/decks + duel.json -> loadProjectSession -> DuelState
  -> actions (one per tick) -> replay JSONL v3 (checksums) / aggregates
write: adapter -> voyabon-api -> validated atomic JSON (ETags, refs)
service: hello/token -> scope + write check -> auto: audit + API
  -> queue: preview + approvals.json -> admin decision -> execute once
vault: passphrase -> master key -> project KEK -> per-object DEK -> sealed object
  -> sealed projects materialize .voyabon/worktree while unlocked, reseal writes, remove on lock
render: DuelState/scene -> read-only snapshot -> DrawList -> sort/cull/batch -> GpuDevice
```

## Conventions and gotchas

- No floating point in game state; fixed-point/integer only, seeded RNG, fixed-step simulation.
- JSON stays canonical (stable key order); plain-text card projects. Sealed projects are opt-in and
  service-only.
- `voyabon-core` only defines `advance`; the duel layer owns `getLegalActions`/`applyAction` by
  decision (EV-43). Do not "fix" core into a game rules layer.
- Keep the platform layer internal; no scattered `#ifdef _WIN32` and no second mutation path.
- Sealed-project limits: unlocked worktree is same-UID plaintext; moving a sealed project
  invalidates its path-derived id; embedded CLI/GUI/stdio-MCP file access is unsupported; manifest
  paths/sizes/hashes are plaintext by design.
- Collaboration primitives (asset locks, handoffs) are advisory at the service boundary; same-UID
  access bypasses them.
- Code mode is capability-bound, not a sandbox. Do not claim process isolation.
- Windows now builds/tests the full CLI/GUI/service/vault and packages ZIP/NSIS, but Windows is not
  a supported release platform until the remaining Phase 9 exits and full-product determinism land.
- Keep dependencies pinned by URL + SHA256 and update `THIRD_PARTY_NOTICES.md`/`LICENSES/` with any
  change.

## External dependencies

| Library | Use |
|---|---|
| nlohmann/json 3.11.3 (MIT) | Project/state/schema JSON |
| GoogleTest 1.15.2 (BSD-2-Clause) | Tests |
| Dear ImGui docking `5635ee04` (MIT) | Editor UI |
| SDL3 3.4.22 (zlib) | Windowing/input/renderer |
| stb `6b5799ba` (public domain/MIT) | Image probing and thumbnails |
| QuickJS-ng 0.18.0 (MIT) | Code-mode runtime behind `CodeRuntime` |
| libsodium 1.0.22 (ISC) | Vault crypto; Windows uses the pinned MSVC archive |
| SDL_shadercross / Wasmtime / Deno | Planned only; not dependencies yet |

## Current limits

- P5.7 remote MCP/OAuth is deferred; external OAuth/CIMD is not implemented.
- No separate isolated key-service process and no encrypted manifest/opaque-id scheme; guidance and
  metadata policy are documented, not enforced isolation.
- Phase 8a: M8.2 pixel renderer, M8.3 editor SDL_GPU migration, M8.4 paper tier, and M8.5 mobile do
  not exist; hardware-GPU validation is pending. M8.2/M8.3 are the 1.1 viewport and resume after
  Phase 10 (EV-111), not immediately after Phase 9.
- No player/build-deploy path yet: AI can design, make, test, and compile project content, but the
  GUI Play view is editor-only and there is no packaged runnable game. Phase 10 adds
  `voyabon-player`, `voyabon init`, a deterministic `build/<project>/` package, and a recorded
  real-agent design -> deploy run (Q-23).
- macOS notarization, SteamOS runtime/hardware, and actual Googlebook OS Terminal VM/device
  validation are pending (P9.4/P9.7); ChromeOS/Crostini is dropped as a target (EV-118); P9.6 Linux
  packaging is complete locally and hosted, with the Flatpak manifest unbuilt. Only WSL Linux is
  fully supported for day-to-day work.
- Q-08 (cross-architecture determinism) is open; same-architecture identity has a 35-check
  Linux/Windows manifest gate (EV-119; adds deterministic service manifest + GUI `--smoke`; local
  repeatable, hosted 35-check rerun pending; prior 33-check run 49247597561 was green). Live
  service transport stays excluded by decision (random tokens; covered by platform suites); no
  deterministic service fixture is added. The MCP `jobs.maximum` is still host-dependent
  (4x hardware concurrency), so runner-size parity is required until Phase 10 fixes it. Windows
  ASan is intentionally not in Phase 9 (MSVC requires dynamic CRT vs static `/MT` release/libsodium;
  EV-119 decision).
- Fuzzing is a deterministic mutation gate, not coverage-guided; `voyabon-fuzz` runs in ctest on
  Windows/macOS/SteamRT4/manylinux and was re-verified with 1000 iterations (13 tests) in EV-119.
  Unplanned gaps live in [gap-register](documents/gap-register.md) and are not scheduled.
- The 2026-12-15 judge audit (EV-112) recorded defects and follow-ups in
  [known-issues](documents/known-issues.md) section 6 (AUD-P0/P1/P2/P3). EV-113..EV-115 cleared
  all Phase 9 P0 gates (AUD-P0-01..09); P1 hardening precedes the Phase 10 release unless
  explicitly waived, and P2/P3 do not preempt Phase 9.

## Durable decisions

- EV-43: the duel layer, not `core`, is the current game engine.
- Phases 1-7: typed API is the single mutation path; adapters stay thin.
- Phase 6: sealed projects are service-only; vault keys stay in service memory, never in MCP/code.
- Phase 7: merge previews, asset locks, history, and handoffs are advisory coordination, not a
  second authority.
- EV-95/EV-96: Phase 8a is game-content-only; M8.2+ resumes after Phase 10 (EV-111).
- EV-97: Phase 9 targets Windows -> SteamOS/SLR4 -> macOS -> Linux -> Googlebook OS (ChromeOS
  dropped by EV-118); same-architecture
  cross-OS determinism is the release gate.
- EV-104..EV-107: P9.3 Windows CLI/GUI/package gate and P9.4 SteamRT4 SDK build gate are green
  natively/hosted; SteamOS hardware/display verification remains.
- EV-108/EV-109: P9.8 initially hashed 33 fixed-seed CLI/MCP outputs per OS and compared the
  Linux/Windows manifests (green in hosted run 49247597561); expanded in EV-119.
- EV-110: P9.5 macOS arm64 gate is green in hosted run 49271131063 (59/59 tests, `Voyabon.app` +
  CLI, ad-hoc signed TGZ + DMG); notarization remains a follow-up.
- EV-111: Phase 9 is frozen and finishes first; Phase 10 completes the 1.0 product definition with
  player/build-deploy, `voyabon init`, a real-agent acceptance run, and a minimal release; Phase 8a
  M8.2/M8.3 resumes after Phase 10 as the 1.1 viewport; documentation/onboarding is Phase 11.
- EV-112: The 2026-12-15 judge audit backlog (`known-issues.md` section 6, AUD-P0/P1/P2/P3) leaves
  Phase 9 active/frozen; P0 output-quality gates are cleared before Phase 9 exit sign-off and P1
  hardening precedes the Phase 10 release unless waived (no source fixes in the audit record).
- EV-113..EV-115: all audit Phase 9 P0 gates cleared (AUD-P0-01..09: service-call envelope, card
  ID/path safety, card deletion contract, structured errors, atomic API/DSL writes, token-store
  locking, no-follow reads/export, truthful CI matrix, client/HTTP request deadlines and idle
  timeout, bounded MCP HTTP worker pool).
- EV-116/EV-117: Linux packages build only from `manylinux-release` (Release, glibc 2.28, static
  libstdc++/libgcc); appimagetool 1.9.1 + type2-runtime 20251108 are SHA256-pinned; local 60/60 +
  five-container matrix green and hosted run 49642468803 green; Flatpak manifest is unbuilt.
- EV-118: P9.7 targets Googlebook OS through its Terminal app's Debian Linux VM with the manylinux
  `.deb`/tarball; ChromeOS/Crostini is dropped from the target matrix; no native Android editor APK
  is scheduled; the Debian 12 proxy mode/job is renamed `googlebook`; actual Googlebook OS
  Terminal VM/device validation remains external pending. Hosted `linux-manylinux.yml` run
  49650429872 at `5bfb2d2` is green, including `distro smoke (googlebook-debian-12)`.
- EV-119: P9.8 in-repo verification scope/decisions complete: cross-OS manifest expanded to 35
  checks (`service manifest` + `voyabon-gui --smoke`; Linux cross-os job builds GUI with console
  SDL), service/GUI scope decision (live service transport excluded; no deterministic fixture),
  Windows ASan deferred (static `/MT` vs MSVC dynamic CRT), SteamRT4 install smoke, docs/CI link
  check (`cmake/verify-docs-links.cmake` wired into `verify.cmake` and `linux-manylinux.yml`), and
  7 broken `AIWorkflow.md` AIHelper links fixed. Hosted 35-check rerun pending next push.

## Metadata

Updated 2026-12-16 at `5bfb2d2` plus uncommitted EV-119 P9.8 changes. Scope: P9.8 verification
completion/decisions (35-check cross-OS manifest incl service manifest + GUI smoke, SteamRT4
install smoke, docs/CI link check, Windows ASan/service-fixture decisions); retains EV-111
sequencing and Phase 9 records. Remaining Phase 9: P9.4 SteamOS hardware/display, actual Googlebook
OS Terminal VM/device validation, and hosted confirmation of the EV-119 gates; P1 precedes the
Phase 10 release.
