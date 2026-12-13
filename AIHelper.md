# AIHelper.md - Voyabon

Compact, factual knowledge base for AI assistants working on this project. It describes the project,
not the tasks. Read it before exploring the repository; it is the index, not the source of truth.

**Status (2026-12-13): v1.0.0 shipped; post-v1.0 Phases 1-4 complete; Phase 5 P5.1-P5.6
complete; Phase 6 complete (vault foundation plus service-held keys, object APIs, history/diff,
master-key and project-KEK rotation, recovery codes and 2-of-3 Shamir shares, memory locking,
core-dump suppression, idle lock, sealed-project opt-in/migration, code-like views, diff/export,
isolated-service guidance, and the metadata policy); Phase 7 complete (7.1 JSON merge preview,
7.2 asset reservations, 7.3 document history, 7.4 role handoffs, and the Git-plus-API review guide);
Phase 8a is activated (EV-95) and M8.0/M8.1 are delivered: the SDL_GPU/ImGui spike and the
headless `voyabon-render2d` library (draw list, camera, atlas metadata, CPU batcher, `NullDevice`,
`Renderer2D`, 26 tests); Phase 9 P9.0 foundation is delivered (EV-98), P9.1 is complete
(EV-99/EV-100/EV-101), and P9.2 is complete (EV-102/EV-103): the internal `voyabon-platform`
library (POSIX and Windows
file/lock/random/process/socket primitives, command-line UTF-8, detached spawn, user/runtime
directories), `CMakePresets.json` plus the clang-cl+xwin toolchain, the prebuilt-libsodium path,
vault/service file/lock migrations, binary JSONL/stdio, portable CMake gate scripts, engine-only
component options, and a portable Wilson interval. The native MSVC 14.52 engine/MCP build passes
29/29 Windows tests (EV-100), the promoted hosted `windows-2025-vs2026` workflow is green with
29/29 tests (EV-101), and a same-architecture cross-OS check makes the fixed-seed MCP simulation
output byte-identical between Linux x86_64 and Windows x64; the clang-cl 20 + xwin subset also
cross-builds. P9.2 adds a separate `VOYABON_BUILD_VAULT` component, the pinned libsodium MSVC x64
archive, owner-only protected DACLs, the Windows AF_UNIX/TCP service transport, Windows MCP HTTP, the
audit appender, reparse-safe containment, and WER best-effort hardening;
`windows-vault-msvc-release` passes 30/30 and `windows-service-msvc-release` passes 44/44 tests
natively and in hosted CI. P9.3 is complete (EV-104/EV-105): the full `windows-msvc-release`
preset builds the CLI and GUI (the GUI is a Windows-subsystem SDL3/SDL_main binary with a
per-monitor-v2 DPI/long-path/UTF-8 manifest), 54/54 Windows tests pass locally (four POSIX-only
CLI shell gates are documented skips), and the install/package gate produces a 32 MiB ZIP and a
21 MiB NSIS installer with release PDBs. The hosted `windows-full` job is green (run 49165253187 at
`f5d968b`, full job 11m41s) with the other Windows jobs. P9.4's pinned SteamRT4 SDK
container gate (`verify-steamrt4.sh` plus `.github/workflows/linux-steamrt4.yml`) is green in hosted
run 49174908945 (8m47s, 58/58; it asserts SDL Wayland/X11/Vulkan are enabled); SteamOS Deck/Machine
verification and macOS/manylinux builds are **not** verified. Phase 9 remains the
current/final major phase (EV-97), and Phase 10 documentation/onboarding is queued (EV-93).** The v1.0
card engine, replay/mass-simulation, MCP server, DSL, agent loop, and GUI editor are complete and
verified. Post-v1.0 Phase 1 added the typed `voyabon-api` service layer and the headless
`voyabon-editor` document/command foundation; MCP and CLI are adapters over the API. Phase
2 added the dockable role-workspace shell; Phase 3 the asset pipeline, Art browser, and
card visual templates; Phase 4 balance/replay analysis. Phase 5 P5.1 added
`voyabon-service` (authenticated local JSON-RPC, scoped tokens, audit, path/cap policy);
P5.2 added the persistent approval queue; P5.3 added local modern MCP `2026-07-28`
(`server/discover`, `_meta`, `resultType`, resources, prompts, loopback HTTP with
Bearer→scope/approval mapping) while keeping legacy stdio, plus replay format v3 per-tick
checksums and divergence diagnosis (Q-14). P5.4 added `voyabon lsp` (stdio DSL
diagnostics, hover, completion) and the Code workspace (external editors, project tree,
DSL diagnostics, schema/API explorer, deterministic simulation controls, activity log,
clipboard gate shortcuts). P5.5 delivered the Agent Skills layer (five shipped skills with
references, MCP `list_skills`/`get_skill` tools, `voyabon://skills/...` resources, and project
overrides), the transcript-based eval harness (`voyabon eval`, held-out gate), the
`voyabon skills` CLI, and the AI Ops panel (a headless `AiOpsConsole` plus workspace UI over
service/token status, approvals/diffs with stale re-review, audit, skills, and evals).
P5.6 delivered server-side code mode: `voyabon-code` (generated JavaScript SDK and
TypeScript declarations from `describe()`, deterministic manifest/schema/docs search),
`code.search`/`code.execute` service methods, `search`/`execute` tools on the service-hosted
modern MCP surface, and `voyabon code search|sdk|run`. Scripts run in a capability-bound
QuickJS-ng context with no ambient filesystem/network/process/std/os modules/timers; every
host call is scoped, dynamically write-checked, audited, and (for queue-mode tokens) queued
through the existing approval path.
Service protocol version is 2, service version 1.13.0; service-hosted MCP server version is
1.2.0 (legacy stdio remains 1.1.0). The suite is Linux `ctest` 58/58 and Windows `ctest` 54/54
(554 GoogleTest cases; the Windows run skips four POSIX-only CLI shell gates), plus the
`voyabon-sealed-cli`, `voyabon-merge-cli`, `voyabon-history-cli`, and `voyabon-handoff-cli` shell
gates; including `voyabon-json-merge`,
`voyabon-service-merge`, `voyabon-asset-locks`, `voyabon-document-history`, `voyabon-handoff`,
`voyabon-code`, `voyabon-code-cli`,
`voyabon-service-code`, `voyabon-vault`, `voyabon-vault-service`, and `voyabon-project-seal`);
ASan+UBSan and TSan, cross-build
determinism (including `code sdk`/`code search`, `merge`, `history`, `index`, `sensitivity`, and
`replay-verify`/`replay-diff`), and install/package gates are green.
Post-Phase 5 quality items Q-18 (Wilson intervals, low-sample warnings, one-card sensitivity)
and Q-19 (project ID index, duplicate/broken-reference findings) are complete (EV-78). Phase 6
has the self-contained `voyabon-vault` crypto library (EV-79), canonical key-envelope
persistence and atomic sealed-object file I/O (EV-80), the service-held project key plus
scoped `vault.*`/`object.*` APIs (EV-82), bounded sealed history, text/JSON diff, and
master-key rotation (EV-83), one-time, project-bound recovery codes with one-shot recovery
and re-minting (EV-84), and key hardening: page-level memory locking, process core-dump
suppression, and a configurable idle auto-lock with audit (EV-85), and opt-in sealed projects:
`project.sealStatus|seal|unseal`, Git-visible `sealed/` ciphertext with a canonical manifest, and a
service-owned `.voyabon/worktree` while unlocked that is resealed after writes and removed on
lock/idle/shutdown/start (EV-86), project-KEK rotation with journal-backed crash recovery (EV-87),
the code-like object/project view with schema/line-column diagnostics (EV-87), and the
`voyabon diff`/`export --plaintext` adapters (EV-87). EV-88 completes Phase 6 with optional 2-of-3
Shamir recovery shares, isolated-service deployment guidance, and the metadata-leakage policy.

The 2026 research review (EV-70/EV-71/EV-72) re-baselined the remaining work. MCP is now `2026-07-28`
(stateless core, `server/discover`, per-request `_meta`, `resultType`, header-routed Streamable HTTP);
P5.3 kept the legacy `2025-06-18` stdio path and added a **local modern dual-era** surface with
resources/prompts over loopback HTTP; external internet-facing OAuth/CIMD is deferred to P5.7. The
Code workspace (P5.4) is complete: external editors are the editing surface, `voyabon lsp` serves
DSL diagnostics/hover/completion, and the GUI workspace adds the project tree, schema/API explorer,
check/simulation controls, activity log, and clipboard gate shortcuts. P5.5 delivered the open Agent
Skills standard (`skills/<name>/SKILL.md` + references, five shipped skills), MCP/CLI discovery and
loading, a transcript-based held-out eval harness, and the AI Ops review/control panel. P5.6
delivered server-side code mode with a generated SDK and a capability-bound runtime; it is not a
sandbox. Phase 6 adopts envelope encryption
with per-object DEKs, XChaCha20-Poly1305 (libsodium), Argon2id, and crypto-shredding; WSL defaults to
passphrase + service-held key (no TPM/Secret Service). Phase 8a is activated (EV-95) with the 2026
corrections (SDL 3.4.22, ImGui SDLGPU3 API, SDL_shadercross, Android Vulkan data, WSL GPU probe);
M8.0 is delivered on WSL software Vulkan. Phase 9 P9.0 is delivered (EV-98), P9.1 is complete
(EV-99/EV-100/EV-101), and P9.2 is complete (EV-102/EV-103) with the platform library,
presets, portability migrations, native MSVC engine/MCP build, the promoted hosted `windows-2025`
engine/MCP workflow, and the Windows vault/service gates; Phase 10
documentation/onboarding is queued (EV-93). The teaching layer is
specified in [`documents/ai-context.md`](documents/ai-context.md); no
fine-tuning or model training is required.

**What is NOT done (do not claim otherwise):** No external remote MCP/OAuth (P5.7). P5.4's
`voyabon lsp` and Code workspace exist; P5.5 ships Agent Skills, the eval harness, and the AI Ops
panel; P5.6 ships server-side code mode, but there is no embedded code editor and no AI Ops
agent-execution console. Code mode is a capability-bound QuickJS-ng prototype, **not a sandbox**;
the QuickJS-in-WASM/Wasmtime or Deno hardening path is not implemented. The legacy stdio MCP
server does not expose `execute` (only the service-hosted modern surface does). Code mode does not
embed a model, fine-tune, or train anything. Phase 7 (asynchronous collaboration) is complete:
7.1 delivers deterministic JSON merge previews (`mergeJsonDocuments`, `project.mergePreview`,
`voyabon merge`), 7.2 delivers persistent asset reservations (`asset.lock|unlock|lockStatus`,
stale-owner takeover, admin force-unlock, and enforcement on asset writes), 7.3 delivers the
content-free audit-backed document history (`project.history`, `voyabon history`), 7.4 delivers
durable role handoffs (`handoff.*`, `voyabon handoff`) with audit/history linkage, and EV-94 adds
the Git-plus-API review guide ([`documents/collaboration.md`](documents/collaboration.md)). The
collaboration primitives are advisory at the service boundary; embedded API and same-UID access
bypass them. Phase 6 is complete:
the `voyabon-vault` primitives,
service-held key, authenticated sealed object APIs (list/read/view/write/delete/history/diff,
master-key and project-KEK rotation), one-time recovery codes and 2-of-3 Shamir recovery shares, key
hardening (mlock/core-dump suppression/idle lock), opt-in sealed projects
(`project.sealStatus|seal|unseal`, Git-visible `sealed/` ciphertext, service-owned
`.voyabon/worktree` while unlocked), the code-like object/project view, and
`voyabon diff`/`export --plaintext` are delivered, along with isolated-service **guidance** and the
metadata-leakage policy. There is **no separate isolated key-service process, no encrypted
manifest/opaque-id scheme, and no TPM/keyring unlock on WSL**. The unlocked working tree is same-UID
plaintext; embedded CLI/GUI/stdio-MCP file access is not supported for sealed projects, and moving a
sealed project directory invalidates its path-derived project id (unseal before moving). Manifest
paths/sizes/hashes are plaintext by design ([`documents/service-security.md`](documents/service-security.md)
sections 13-14). There is no
general 2D renderer library, scene/actor/prefab editor, sprites, animations, physics, or audio
(Phase 8b and most of 8a). Phase 8a is activated (EV-95); M8.0's SDL_GPU/ImGui spike and M8.1's
headless `voyabon-render2d` library (draw list, camera, atlas metadata, CPU quad batcher,
`NullDevice`, `Renderer2D`) exist in `src/render2d/`. The pixel renderer (M8.2), editor SDL_GPU
migration (M8.3), paper tier (M8.4), mobile path (M8.5), and Phase 8b do not exist; M8.2-M8.5 are
paused while Phase 9 (cross-platform builds and distribution, EV-97) runs. Phase 10 README/onboarding
polish is queued (EV-93); the current README has no renderer-era screenshots and is not the final
front-door pass.
The automated ImGui interaction
test covers the card override/save path, the Code workspace refresh path, and AI Ops
lazy-loading plus connected tabs, not every dialog; the Balance/Replay controls are covered by
headless model tests, not pointer interaction. There is no cross-architecture
determinism proof (Q-08); the same-architecture cross-OS fixed-seed check now passes for the
engine/MCP subset (EV-100), and the promoted hosted `windows-2025` engine/MCP workflow is green
(29/29, EV-101); the hosted Linux/macOS/SteamOS matrix has not run (Q-06). The Windows
vault, service, CLI, and GUI are built and tested (EV-102/EV-103/EV-104), but Windows remains
unsupported as a release platform until the hosted full preset and the remaining Phase 9 exit
criteria land. Per-tick
checksums and replay
divergence are implemented for archived logs (Q-14 closed); there is no continuous
per-tick checksum stream in the in-memory aggregate. Fuzzing is a deterministic mutation
gate, not a coverage-guided campaign; its scope and limits are in
[`documents/fuzzing.md`](documents/fuzzing.md). See
[`documents/known-issues.md`](documents/known-issues.md). Unplanned gaps such as multiplayer,
full card-game interaction depth, runtime game UI, save/meta progression, localization, plugin/store
ecosystem, and consented datasets are recorded in
[`documents/gap-register.md`](documents/gap-register.md); none are scheduled.

**Execution environment:** native WSL Linux (Ubuntu) remains the primary development environment.
OpenCode runs natively in WSL; the Windows-side OpenCode install is retired. The workspace stays on
`D:\Projects\MyOwnGameEngine` (visible as `/mnt/d/Projects/MyOwnGameEngine`) as a file repository.
Day-to-day commands, builds, tests, git, and toolchain run natively in WSL (cmake, ctest, ninja, g++,
git). Phase 9 adds multi-OS release builds: MSVC 2026 on Windows/CI, clang-cl 19+ (20 tested) + xwin
from WSL, Xcode 27 on macOS, and pinned steamrt4/manylinux containers. LM Studio runs on the Windows
host and is reached from WSL over localhost.

## Project summary

Voyabon is an AI-native development environment for card games, designed so AI agents are
first-class citizens of the build-play-read-fix loop, while artists, designers, and coders work in
role-specific editor workspaces over the same typed project. The vision is defined by
[`documents/blueprint.md`](documents/blueprint.md); this file is the map.

**Showcase game:** CardForge (`projects/cardforge/`), built to demonstrate Voyabon.

The deterministic engine core is **Voyabon Game Engine**; the duel layer (`src/duel/`) is the
CardForge showcase game built on top of it; the typed API, IDE shell, and viewport are components of
the same project. General 2D engine work is deferred to the last roadmap phase; its renderer plan is
[`documents/2d-renderer.md`](documents/2d-renderer.md).

## Project goals

1. Deterministic simulation core (fixed-point math, seeded RNG, fixed-step loop).
2. Typed API as the primary interface for CLI, GUI, MCP, and AI clients.
3. Headless, replay-capable simulation backend.
4. Declarative rules and card authoring for the card game.
5. An AI-native editor with role workspaces (Art, Design, Code, AI Ops, Play).
6. API-mediated, permissioned access to project objects, with a secure store for sealed projects.
7. Buildable and distributable on Windows x64, SteamOS/SLR4, macOS arm64, major Linux distributions,
   and ChromeOS Crostini with deterministic per-architecture output (Phase 9, EV-97).

## High-level architecture

Three pillars, per the blueprint, with a typed API and editor shell layered on top:

```
Deterministic Engine Core (fixed-point, RNG, JSON, tick clock)
  |- CardForge duel layer (current game engine; rules API)
  |- Headless simulation backend (replay, seek, mass-sim)
  |- Typed Voyabon API (implemented Phase 1: services, documents, versions, schema)
        |--> CLI
        |--> LSP (implemented P5.4: voyabon lsp over stdio for cards/*.dsl)
        |--> Editor GUI (implemented workspaces: Home / Art / Design / Code / AI Ops / Play;
              the Code workspace is an external-editor/LSP control plane; AI Ops is a
              review/control plane over the service, not a chat or agent runtime)
        |--> Game viewport/player (Phase 8a activated; M8.0 SDL_GPU/ImGui spike and
              M8.1 headless DrawList/camera/batcher library exist; pixel renderer M8.2+;
              ImGui stays editor UI)
        |--> MCP adapter (curated tools, compatibility)
        |--> Skills/evals (P5.5: validated SKILL.md catalog + transcript harness)
        |--> Code Mode (P5.6: generated SDK over the API, capability-bound QuickJS)
  |- Platform layer (Phase 9: voyabon-platform; atomic files, locks, permissions/ACLs, sockets,
        UTF-8 paths, process spawn; internal portability, not a mutation path)
  |- Secure object store (Phase 6: voyabon-vault crypto + key-envelope/sealed-file persistence;
        service-held key; object APIs with bounded history, diff, master-key/project-KEK rotation,
        one-time recovery codes and 2-of-3 Shamir shares, opt-in sealed projects with Git-visible
        ciphertext, code-like object/project views, diff/export adapters, isolated-service
        guidance, and the metadata policy; a separate isolated key process and an encrypted
        manifest are not implemented)
```

Determinism is non-negotiable: no floating-point in game state; fixed-point arithmetic; seeded RNG
from immutable session inputs; fixed-step simulation decoupled from rendering. The typed API does not
change the simulation; it centralizes mutation and makes every caller testable.

**Important nuance (be accurate):** `core::getLegalActions()` exposes only `advance`. The duel layer
implements its own `getLegalActions`/`applyAction`/`runDuel`. This is the **decided** boundary
(EV-43), not a temporary gap: the **duel layer is the current game engine**, and `core` is a
deterministic library (fixed-point, RNG, JSON, tick clock). A second game reuses `core` and either
reuses or replaces the duel layer.

**AI-first philosophy (EV-17):** design decisions favor what is easier for an AI agent over human UX
or visualization. AI gets the typed API, a code-like object view, scoped permissions, and curated
MCP compatibility; humans get role-specific editor workspaces and an AI Ops review surface. The
engine and tooling stay machine-readable.

## Folder structure

Actual today (2026-12-13):

| Path | Status | Purpose |
|---|---|---|
| `documents/` | exists | all project docs (see table below) |
| `README.md` | exists | scope-first entry point + build/test |
| `AIHelper.md` | this file | compact project knowledge base |
| `AGENTS.md` | exists | repository instructions for coding agents (build/test, conventions, docs map) |
| `llms.txt` | exists | compact docs/schema/command index for agents that discover docs over HTTP |
| `LICENSE` | exists | Apache-2.0 |
| `.gitignore` | exists | ignores CMake/Ninja and package artifacts, logs, index |
| `.gitattributes` | exists | preserves upstream license whitespace under `LICENSES/*.txt` |
| `.git/` | exists | initialized on `main`, `origin` configured |
| `CMakeLists.txt` | exists | workspace root (C++23, nineteen modules / twenty-one production CMake targets today; install/CPack rules, optional format targets, pinned QuickJS-ng + libsodium, imported `voyabon-sodium`/`VOYABON_SODIUM_ROOT`) |
| `.clang-format` / `.clang-tidy` / `.editorconfig` | exists | formatting authority, opt-in static-analysis baseline, editor defaults (Q-04/EV-52) |
| `LICENSES/` + `THIRD_PARTY_NOTICES.md` | exists | verbatim third-party license texts + component/version/use map (Q-05/EV-53) |
| `src/core/` | exists | voyabon-core: fixed_point, hash, rng, error_record, types (cards incl. optional `CardVisual`), rules, project, loader, JSON Schema export |
| `src/duel/` | exists | voyabon-duel: CardForge duel layer (config, state, rules, effect parser/resolver, run loop, shared `loadProjectSession`, `duel.json`/effect schemas) |
| `src/replay/` | exists | voyabon-replay: JSONL archive (format v3 with initial/action/checkpoint/final checksums), checkpoint + tail seek with verification, match listing (`listMatches`), replay verification/divergence (`verifyReplayChecksums`, `compareReplays`), mass-simulation |
| `src/balance/` | exists | voyabon-balance: headless deck analysis (mana curve, effect totals), deterministic balance reports/deltas with Wilson win-rate intervals and sample-size warnings, leave-one-card-out sensitivity, seat-balanced matchup matrix, atomic report export |
| `src/vault/` | exists | voyabon-vault: Phase 6 crypto and persistence primitives - Argon2id master keys, project-KEK wrapping, per-object DEKs, XChaCha20-Poly1305 secretstream in 64 KiB chunks, versioned context-bound headers, zeroization/crypto-shredding, canonical key-envelope JSON with passphrase unlock and optional project-bound recovery wraps (one-time code or 2-of-3 Shamir shares), atomic owner-only sealed-object file I/O with bounded reads (`0600`/`0700` on POSIX, protected DACLs on Windows), `rewrapKeyEnvelope` master-key rotation, and `rewrapObject` project-KEK header rotation with sealed-object header/key-id introspection. Recovery codes and `VYS1-...` shares use Crockford base32 with project-bound checksums; the service layer adds sealed-project migration (EV-86), journal-backed project-KEK rotation (EV-87), and Shamir share minting/recovery (EV-88); isolated-service deployment is guidance, not a separate process. The Windows vault builds against the pinned libsodium archive and passes its tests (EV-102) |
| `src/cli/` | exists | voyabon-cli executable "voyabon": `validate`, `schema`, `compile`, `lsp`, `check`, `run`, `archive`, `replay`, `replay-verify`, `replay-diff`, `simulate`, `balance`, `matchup`, `asset ...`, `template ...`, `approval ...`, `token ...`, `service ...`, `skills ...`, `eval ...`, `merge`, `history`, and `code search|sdk|run`; builds on Windows in the full preset with UTF-8 argv reconstructed from the wide command line and the shared runtime manifest |
| `src/gui/` | exists | voyabon-gui: Dear ImGui docking shell + SDL3; split into project_io / viewport / render / card_view / editor_model / asset_browser / asset_textures / asset_fonts / card_composer / template_editor / balance_dashboard / replay_viewer / code_workspace / ai_ops / smoke / window; Home/Art/Design/Code/AI Ops/Play workspaces, document tabs, project/preview/inspector/diagnostics/balance/replay panels, draw-list `CardView`, card/deck/template editors saving through the API, Art asset browser/inspector, runtime fonts, nine-slice, live composed editor/duel previews, full per-card overrides, deck search/filter + mana curve, balance dashboard, replay viewer, the Code workspace (external-editor launch, project tree, DSL diagnostics, schema/API explorer, background simulation, activity log, clipboard gates), and the AI Ops control plane (service/token status, approvals/diffs, audit, skills, evals); `--smoke` headless mode and headless ImGui interaction gate. On Windows it is a GUI-subsystem binary driven by SDL_main with the shared DPI/long-path/UTF-8 manifest; the editor config lives under the platform user config directory |
| `src/render2d/` | exists (M8.0/M8.1) | voyabon-render2d (Phase 8a): `voyabon-render2d-spike` proves SDL_GPU device/swapchain, an offscreen 480x270 RGBA8 target, the ImGui SDL_GPU3 nearest composite, and a windowless pixel-readback smoke. The SDL-free `voyabon-render2d` library adds `DrawList`, `Camera2D`, atlas metadata/UV insets, stable painter's-order sort + culling, the CPU quad batcher, `NullDevice` command capture, `Renderer2D`, and 26 headless tests; the pixel/paper renderers and SDL_GPU backend are M8.2/M8.4 |
| `src/platform/` | exists (P9.0 foundation; Windows MSVC build/tests verified in P9.1/P9.2) | internal `voyabon-platform` layer: bounded file reads, atomic owner-only writes, private directories, advisory locks, owner-only append files, OS randomness, process ids, best-effort memory locking/core-dump suppression, standard-stream binary/UTF-8 setup, UTF-8 paths, generic `file://` path conversion, UTF-8 command-line arguments, detached spawn, AF_UNIX/TCP sockets and listeners, socket path inspection/removal, case-insensitive path containment, and per-user config/runtime directories. POSIX and Windows implementations are tested (Windows MSVC 14.52 in P9.1/EV-100; protected owner-only DACLs, TCP, and the service transport in P9.2/EV-102/EV-103). Not a mutation path |
| `.github/workflows/` | exists (green Windows engine, vault, service, full, and SteamRT4 jobs) | public-repo GitHub Actions: `windows-engine.yml` runs the `windows-2025` engine/MCP subset (green 29/29, EV-101), the P9.2 vault preset (green, EV-102), the P9.2 service preset (green 44/44 native and hosted, EV-103), and the P9.3 full build+package job (configure/build/ctest 54/54, ZIP/NSIS via `cmake/verify-windows-package.cmake`, artifact upload; green in run 49165253187 at `f5d968b`, EV-105) on `main` pushes, pull requests, and manual dispatch; `linux-steamrt4.yml` runs the P9.4 pinned-SDK container build+ctest (green in run 49174908945, 58/58, EV-107); the full OS matrix (`macos-26`, `ubuntu-24.04/26.04`, manylinux containers) is planned; standard runners are free for public repositories |
| `CMakePresets.json` + toolchain files | exists (P9.0; P9.1 engine, P9.2 vault/service, and P9.3 full presets verified natively) | Linux debug/release/sanitizer presets (verified), the `windows-engine-msvc-release` engine/MCP subset (verified natively with MSVC 14.52 and in hosted CI, EV-100/EV-101), the `windows-vault-msvc-release` vault subset (30/30, hosted green, EV-102), the `windows-service-msvc-release` service subset (44/44 native and hosted green, EV-103), the full `windows-msvc-release` preset (CLI+GUI+service+vault, 54/54 native, release PDBs, ZIP/NSIS package gate, EV-104), and planned `windows-clangcl-xwin` full, `steamrt4`, `macos-arm64`, and `manylinux` presets; `cmake/toolchains/windows-clangcl-xwin.cmake`; Windows fetches the pinned libsodium MSVC archive unless `VOYABON_SODIUM_ROOT` is set |
| `src/mcp/` | exists | voyabon-mcp static lib + stdio executable: dual-era legacy `2025-06-18` (`initialize`/`ping`/`tools/*`) and modern `2026-07-28` (`server/discover`, `_meta`, `resultType`, resources, prompts), allowlist/write gate/audit, nineteen legacy tools (cards, assets, templates, simulation, schema, replay diagnosis, skills), 1 MiB line cap; the service-hosted modern surface adds `search`/`execute` (21 tools) |
| `src/dsl/` | exists | voyabon-dsl: card DSL compiler, damage/heal/draw (`cards/*.dsl` -> canonical `cards/*.json`), read-only in-memory compiles with unsaved-source overrides |
| `src/lsp/` | exists | voyabon-lsp: card DSL language server over stdio (Content-Length JSON-RPC, initialize/shutdown/exit, full-sync document lifecycle, compiler-backed diagnostics, hover, completion) |
| `src/skills/` | exists | voyabon-skills: Agent Skills discovery/parsing/validation (`skills/<name>/SKILL.md` + references), first-root-wins project/docs/cwd/install precedence, safe reference reads, metadata JSON |
| `src/eval/` | exists | voyabon-eval: transcript-based agent evals (JSON Schema subset, tool selection, required-tool coverage, check pass, turn/token budgets, skill presence, held-out gate) |
| `src/code/` | exists | voyabon-code: generated JavaScript SDK + TypeScript declarations from `describe()`, deterministic manifest/schema/docs search, `CodeRuntime` boundary, capability-bound QuickJS-ng runtime (limits, host bridge, no ambient FS/network/std/os/timers); source library only, linked into service/CLI |
| `src/agent/` | exists | voyabon-agent: in-process build-play-read-fix loop |
| `src/api/` | exists | voyabon-api: typed project/card/deck/asset/template/simulation/authoring/check services, stable errors, versions/ETags, `describe()` schema, MCP/CLI adapters; Phase 3 asset/template services; Phase 4 `balance`, `matchup`, and `replayMatches`; Q-18 `sensitivity`; Q-19 tolerant `projectIndex` (duplicate ids, unresolved references); Phase 7 `mergeJsonDocuments` three-way JSON merge/conflict helper |
| `src/editor/` | exists | voyabon-editor: headless document tabs, selection/dirty state, bounded undo/redo command stack (Phase 1 foundation) |
| `src/service/` | exists | voyabon-service: authenticated local JSON-RPC over UDS/loopback TCP, per-project token store (`0600`), scopes/roles, append-only audit, path/cap policy, persistent approval queue with structured previews/stale re-review/exactly-once decisions, modern MCP `2026-07-28` loopback HTTP endpoint (`--mcp-http`) with Bearer→scope/approval mapping, teaching resources/prompts, code-mode `code.search`/`code.execute` with nested host-call scopes/audit, service-held vault key with admin `vault.create|unlock|recover|recovery|recoveryShamir|rotate|rotateProject|lock|status` and scoped `object.list|read|write|delete|history|diff` over sealed files/history, plus service-only `project.sealStatus|seal|unseal`, sealed-project migration into `sealed/` with a service-owned `.voyabon/worktree`, read-only `project.mergePreview` (three-way JSON merge with JSON Pointer conflicts), advisory `asset.lock|unlock|lockStatus` reservations under `.voyabon/asset-locks.json` (0600, flock-guarded, stale-owner takeover, admin force-unlock, enforced on asset writes), the content-free audit-backed `project.history` timeline (actor/role, action, document/asset, etag chain, approval links; works sealed/locked), and durable role `handoff.create|list|get|accept|decline|complete|cancel` under `.voyabon/handoffs.json` (role-targeted, admin force, advisory, audit/history linked); synchronous client; executable `voyabon-service` |
| `tests/` | exists | GoogleTest suites (`core`, `schema`, `editor`, `asset`, `asset browser`, `template`, `template editor/composer`, `balance`, `balance dashboard`, `replay viewer`, `gui interaction`, `lsp`, `code workspace`, `ai ops`, `skills`, `eval`, `code`, `vault`, `vault service`, `project seal`, `service code`, `json merge`, `service merge`, `asset locks`, `document history`, `handoff`, `duel`, `replay`, `dsl`, `agent`, `mcp`, `mcp http`, `service`, `service security`, `fuzz`, `performance`) + `cli_template.cmake`, `code_cli.cmake`, `cli_determinism.cmake`, `service_cli.cmake`, `merge_cli.sh`, `history_cli.sh`, `handoff_cli.sh`, `mcp_determinism.cmake`, `mcp_transport.cmake`, `lsp_stdio.cmake`, `skills_eval.cmake`, `dsl_determinism.cmake`, `check_determinism.cmake`, `cross_build_determinism.cmake` gates; optional `mcp_conformance.mjs` SDK harness |
| `verify.sh` | exists | one-command local gate: build + ctest |
| `verify-sanitizers.sh` | exists | ASan+UBSan (`build-asan`) and TSan (`build-tsan`) builds + tests |
| `verify-determinism.sh` | exists | cross-build determinism gate: `-O0` vs `-O2`, optional clang++, optional `VOYABON_SECOND_CLI_BIN` |
| `verify-install.sh` | exists | POSIX install + CPack smoke: installs to a temp prefix, runs installed CLI/GUI/MCP/service, verifies TGZ/checksum/licenses and rejects gtest leakage (Windows uses `cmake/verify-windows-package.cmake`) |
| `verify-steamrt4.sh` | exists (P9.4, green hosted run) | build + ctest inside the pinned SteamRT4 SDK container (`VOYABON_STEAMRT4_IMAGE`/`_ENGINE` overrides); mounts the repository at `/src`, runs the `steamrt4-release` preset, asserts SDL Wayland/X11/Vulkan, and runs the 58-test gate |
| `cmake/verify-windows-package.cmake` | exists (P9.3) | Windows install/package gate: installs into `_package-smoke/install`, runs installed CLI/`check`, GUI `--smoke`, and MCP help, requires PDBs, builds ZIP and (when `makensis` is available) NSIS, and verifies archive layout/checksums |
| `projects/cardforge/` | exists | CardForge: Fireball/Spark (aggro) plus Mend/Insight/Siphon (support/tempo); 2-player duel with a mana curve and two decks |
| `skills/` | exists | Five shipped Agent Skills (`card-design`, `deck-tuning`, `replay-debugging`, `project-conventions`, `architecture-review`) with `SKILL.md` frontmatter and `references/`; installed under `share/doc/voyabon/skills` |
| `evals/` | exists | `cardforge-baseline.json` held-out suite plus recorded fixture transcripts; installed under `share/doc/voyabon/evals` |
| `projects/<name>/assets/` | created on first import | imported binaries under `images/`/`fonts/`, authoritative `.meta.json` sidecars, Git-ignored `.cache/thumbnails/` |

Deferred (not implemented; do not reference as existing):

| Item | Status | Purpose |
|---|---|---|
| Pixel/paper renderers, SDL_GPU `backend_sdlgpu.cpp`, shader toolchain, sprite/atlas document schemas, plus `src/runtime/`, `src/physics2d/`, `src/audio/`, and `src/player/` | deferred Phase 8a M8.2-M8.5 / Phase 8b (M8.0/M8.1 delivered) | low-res pixel pass, materials/lighting, editor SDL_GPU migration, mobile path, runtime, physics, audio, standalone player; detailed renderer plan in [`documents/2d-renderer.md`](documents/2d-renderer.md) |
| Artist scene/object editor | deferred Phase 8b | actors, prefabs, node trees, sprites, animations, tilemaps |
| Separate isolated key process, encrypted manifest/metadata | not implemented (documented Phase 6 limits) | strong isolation needs a container/VM or separate user plus a mediated transport ([`documents/service-security.md`](documents/service-security.md) section 13); the plaintext manifest is accepted for Git review and the leak is documented (section 14); 2-of-3 Shamir recovery shares are implemented (EV-88) |

**AI context/teaching layer.** [`documents/ai-context.md`](documents/ai-context.md) specifies how the
API/MCP teaches architecture, card design, and engineering without fine-tuning: progressive
disclosure, `voyabon://` resources, workflow prompts, Agent Skills, enriched `describe()`, actionable
diagnostics, and a held-out eval suite. P5.3 delivered the modern MCP resources/prompts surface; P5.5
delivered the five shipped skills, `list_skills`/`get_skill`, the transcript-based eval harness, and
the AI Ops panel. P5.6 delivered code mode: generated SDK, manifest/docs search, and scoped script
execution. No fine-tuning is planned.

**Phase 8a 2D renderer (activated; M8.0/M8.1 delivered).**
[`documents/2d-renderer.md`](documents/2d-renderer.md) defines `voyabon-render2d`: a
presentation-only, headless-testable draw-list and batcher with a `GpuDevice` boundary, SDL_GPU
first backend, low-resolution pixel-perfect target + nearest composite, Paper2D-style
material/lighting tiers, and mobile quality tiers. ImGui remains the editor UI. M8.0's
`voyabon-render2d-spike` proves the device, swapchain, offscreen target, nearest composite, and
pixel readback on WSL software Vulkan. M8.1's SDL-free `voyabon-render2d` library adds `DrawList`,
`Camera2D`, atlas metadata/UV insets, stable sort/cull, CPU quad batching, `NullDevice`,
`Renderer2D`, and deterministic batch snapshots; 1,000 sprites batch in one call. The pixel renderer
(M8.2), editor SDL_GPU migration (M8.3), paper tier (M8.4), and mobile path (M8.5) are not
implemented. Activation decisions: game content only, desktop/WSL first, tier 0/1 lighting,
`sprites/`/`atlases/`/`animations/` document directories in M8.1, and offscreen-to-ImGui first
(EV-68 records the plan; EV-70 records 2026 corrections; EV-95 activates Phase 8a; EV-96 delivers
M8.1). Phase 8b remains deferred.

## Documents

| Document | Purpose |
|---|---|
| [`documents/blueprint.md`](documents/blueprint.md) | vision source of truth |
| [`documents/roadmap.md`](documents/roadmap.md) | future-only post-v1.0 phase plan, exit criteria, risks |
| [`documents/ai-context.md`](documents/ai-context.md) | AI teaching/context layer: progressive disclosure, resources/prompts/skills, evals, no fine-tuning |
| [`documents/known-issues.md`](documents/known-issues.md) | recorded reality, known defects, quality gaps, remaining open items |
| [`documents/gap-register.md`](documents/gap-register.md) | unscheduled gaps and scope guardrails (decision aid, not a roadmap) |
| [`documents/engine-design.md`](documents/engine-design.md) | full engine design in C++23 |
| [`documents/service-security.md`](documents/service-security.md) | service transport/tokens/scopes, approval queue and diffs, audit, path policy, threat model |
| [`documents/collaboration.md`](documents/collaboration.md) | Git-plus-API review workflow: ETags, merge previews, asset reservations, history/diffs, approvals, role handoffs, sealed projects, limits |
| [`documents/2d-renderer.md`](documents/2d-renderer.md) | Phase 8 2D renderer/runtime plan (Phase 8a activated; M8.0/M8.1 delivered, M8.2-M8.5 not implemented) |
| [`documents/platforms.md`](documents/platforms.md) | Phase 9 platform support matrix, toolchains, build recipes, distribution, determinism scope, limits |
| [`documents/AIWorkflow.md`](documents/AIWorkflow.md) | append-only decision/event log (EV-01 onward) |
| [`documents/mcp-conformance.md`](documents/mcp-conformance.md) | MCP supported subset, tool surface, trust boundary, recorded SDK conformance run |
| [`documents/fuzzing.md`](documents/fuzzing.md) | Q-02 deterministic mutation fuzz gate: targets, budget, reproduction, limits |
| [`documents/migration-to-native-linux.md`](documents/migration-to-native-linux.md) | Windows -> native-Linux migration history + multi-OS addendum |

## Core components

- **Fixed-point arithmetic** - Q16.16, integer-backed; no floats in game state. Hand-rolled in-core
  (`voyabon::core::Fixed`), checked arithmetic, overflow rejected, never wraps.
- **Seeded RNG** - FNV-1a 64-bit + SplitMix64 (hand-rolled, never `std::hash`); seeded from a
  canonical hash of deck contents (`voyabon::core::hash` / `voyabon::core::SplitMix64`).
- **Data-oriented state** - `EngineState` (tickCount, seedHash, players, board) with
  `CardDefinition`, `EffectRecord`, `CardInstance`, minimal `Player`; JSON-serializable with stable
  key order. `voyabon::core::types`.
- **Fixed-step loop** - `advance(ticks)` increments the abstract tick clock; tick-aligned states.
  `voyabon::core::advance`.
- **Rules API shape (core)** - `getLegalActions(state)` -> `applyAction(state, action)` returning
  `std::expected<EngineState, ErrorRecord>`; core defines only `advance`. Per EV-43 the duel layer,
  not core, is the current game engine. `voyabon::core::rules`.
- **Project loader** - JSON files, validated: `project.json` (name, version, optional
  `format_version` - missing = 1, newer rejected), `cards/*.json` (id/name/cost/effects, cost <=
  INT32_MAX, optional `visual` template/art/overrides), `match_config.json` (players in
  [1, 1'000'000], max_ticks > 0), `decks/*.json` (id + card->quantity refs resolved; quantity <=
  100'000, deck <= 1'000'000 cards). All errors collected
  as structured records. `voyabon::core::loader`. The same contract is exported as JSON Schema
  2020-12 by `voyabon::core::schema` (`voyabon schema`, MCP `get_project_schema`); the loaders stay
  authoritative, and cross-file invariants (resolved deck refs, unique ids, duel deck/player counts)
  are loader checks, not schema checks (EV-44).
- **Duel layer (`src/duel/`)** - the current game engine. `DuelConfig` (hp, starting_hand,
  draw_per_turn, starting_mana, mana_per_turn, mana_cap, deck_ids) validated against the project.
  `DuelState` (2 players, sequential instance ids, seed = hash of canonical deck contents). Rules:
  strict alternation, one tick per action; at the start of a player's turn their mana ceiling is
  `min(starting_mana + (turn-1) * mana_per_turn, mana_cap)` and the pool refills; playing a card
  spends its `cost` and unaffordable cards are not legal actions (`getLegalActions(state, project)`);
  played cards move to the played pile; acting player draws `draw_per_turn`; match ends on a player
  at 0 HP, tick cap (`max_ticks`), or both decks empty (`stalemate`). Effects (`src/duel/effects.*`):
  `damage`/`heal`/`draw`, each with an optional `self`/`enemy` target (defaults: damage->enemy,
  heal/draw->self), resolved in source order; damage floors at 0, heal caps at `DuelState.maxHp`,
  draw pulls from the target's deck; a self-destruct that drops both players to 0 loses for the actor.
  Policy: highest effect score (`2*(enemy damage - self damage) + effective self-heal - effective
  enemy-heal + self draw - enemy draw`), then lowest cost, then a seeded SplitMix64 hash; a play
  scoring <= 0 is skipped. **Mana is real - `cost` gates playability.** Hardening bounds: `hp` /
  `starting_hand` / `draw_per_turn` / `starting_mana` / `mana_per_turn` / `mana_cap` <= 1'000'000;
  effect amount and per-card per-type totals <= `kMaxDamage` (1'000'000); HP math runs in `int64`
  and floors at 0. Exports the `duel.json` schema and the stricter CardForge effect shape
  (`voyabon::duel::schema`, EV-44).
- **Balance analysis (`src/balance/`)** - Phase 4 headless library. `analyzeDeck` produces a
  quantity-weighted mana curve, min/max/average cost (integer milli-units), declared enemy
  damage/heal/draw totals via `duel::cardEffectSummary`, resolved/missing card counts, and stable
  JSON. `buildBalanceReport`/`runBalance` aggregate winner/reason distributions, per-player wins and
  effect totals, per-card play/effect totals, average ticks, failure counts, and a compact text
  summary; `compareBalance` emits signed run-to-run deltas. Reports are deterministic (integer
  statistics, `std::map` ordering, no timestamps), versioned (format 2), and atomically written;
  newer versions are rejected. Q-18 adds per-player Wilson 95% win-rate intervals
  (`win_rate_milli`/`win_rate_low_milli`/`win_rate_high_milli`), a `low_sample_size` warning below
  `kMinReliableBalanceMatches` (400), and `runCardSensitivity` leave-one-card-out variants per
  (card, deck) pair with integer deltas. `runMatchupMatrix` runs every unordered deck pair in both
  seat orientations with pair-specific FNV-derived seeds, optional mirrors, a deck subset, and a
  total-match cap; cells are seat-balanced and mirrors are excluded from per-deck win rates. Tests:
  `voyabon-balance` 18 cases, `voyabon-balance-dashboard` 3 cases.
- **Project session (`voyabon::duel::loadProjectSession`)** - the one shared loader used by the CLI,
  MCP tools, agent loop, and viewport: core project first, then optional `duel.json`; keeps
  `coreErrors` / `duelErrors` separated so the agent can attribute stages. Replaces the former
  per-caller `loadAndValidate` copies (D-07).
- **Replay (`src/replay/`)** - `archiveMatch` (append-only JSONL: match_start + actions +
  checkpoints + match_end), `seekTo` (nearest checkpoint + tail replay, v3 checksum
  verification), `listMatches` (deterministic match index/end tick/winner/reason/format
  version listing with old/new format rejection), `runSimulation` (parallel `std::thread`,
  cap = hardware_concurrency, per-match deterministic seeds, scheduling-independent
  aggregate JSON; workers use per-worker partials reduced after `join`).
  `match_start` carries `format_version` (current 3; missing = 1, newer rejected on seek;
  v1 predates mana and is rejected; v2 is readable without checksums). Version 3 adds
  `initial_checksum`, per-action `state_checksum`, checkpoint `state_checksum`, and
  `final_checksum` (FNV-1a of canonical `DuelState` JSON). `verifyReplayChecksums`
  reports the first stale/tampered tick; `compareReplays` reports the first divergent
  action/state/length tick with both states and checksums. Action lines carry
  `damage`/`heal`/`draw` totals when non-zero; state snapshots carry `max_hp` (missing =
  pre-effects state). Per-match lines interleave across workers by design; readers filter
  by `match_id`.
- **Platform layer (`src/platform/`, P9.0 foundation)** - internal `voyabon-platform` library used
  by the vault, service, CLI, GUI, and MCP: atomic owner-only file writes, bounded regular-file
  reads (symlink/reparse rejection), private directories, advisory shared/exclusive locks,
  owner-only append files, OS randomness, process ids, best-effort memory locking and core-dump
  suppression, standard-stream binary/UTF-8 setup, UTF-8 paths and command-line arguments, detached
  process spawn, AF_UNIX/TCP sockets and listeners, UTF-8 socket paths, socket path
  inspection/removal, case-insensitive path containment, per-user config/runtime directories, and
  generic `file://` path conversion. The POSIX implementation is tested by `voyabon-platform`;
  the Windows implementation (`CreateFileW`/`MoveFileExW`/`LockFileEx`/`BCryptGenRandom`/
  `VirtualLock`/`CommandLineToArgvW`/`CreateProcessW`/AF_UNIX/TCP) is built and tested natively
  with MSVC 14.52 (EV-100), and P9.2 adds protected owner-only DACLs, the service transport, and
  the audit appender (EV-102/EV-103). It is a portability layer, not a mutation path.
- **Cross-platform builds (Phase 9, EV-97; P9.0 delivered EV-98, P9.1 complete EV-101, P9.2 complete EV-103, P9.3 complete EV-104/EV-105)** -
  MSVC 14.51+ (VS 2026) is the authoritative Windows toolchain with clang-cl 19+ (20 tested) + xwin
  for WSL-local builds; SteamOS uses the pinned steamrt4 SDK container and Steam Linux Runtime 4.0;
  macOS is arm64/macOS 14+ with Xcode 27 and ad-hoc signing; Linux release builds use manylinux_2_28
  (glibc 2.28); ChromeOS starts with Crostini. CI is public-repo GitHub Actions. Same-architecture
  cross-OS determinism is the release gate. The engine/MCP subset builds natively with MSVC and in
  the promoted hosted `windows-2025` workflow, both passing 29/29 tests, and fixed-seed MCP output
  is byte-identical to Linux x86_64. The Windows vault passes 30/30 tests against the pinned
  libsodium archive with owner-only DACLs, and the Windows service passes 44/44 tests with the
  AF_UNIX/TCP + MCP HTTP transport, audit appender, and reparse-safe containment. P9.3 builds the
  full CLI/GUI/service/MCP product on Windows (54/54 tests, GUI-subsystem SDL_main binary, shared
  manifest, release PDBs, ZIP + NSIS package gate); the other platforms are not verified yet. P9.4
  adds a pinned SteamRT4 SDK container gate (`verify-steamrt4.sh`, `linux-steamrt4.yml`); it is
  green in hosted run 49174908945 (58/58, SDL Wayland/X11/Vulkan asserted), with Deck/Machine
  hardware verification pending.
  Only WSL Linux is a supported/verified environment today.
- **MCP server (`src/mcp/`)** - hand-rolled dual-era server. Legacy `2025-06-18` stdio:
  `initialize`, `ping`, `notifications/initialized`, `tools/list` + `tools/call`; write
  tools hidden unless `--allow-write`. Modern `2026-07-28`: `server/discover`
  (works before initialization), per-request `_meta` validation, `resultType`, structured
  tool results, resources, and prompts. Nineteen tools: cards (`create_card`,
  `add_effect`), build/check/simulation (`compile_project`, `check_project`,
  `run_simulation`), schema (`get_project_schema`), assets (`list_assets`, `get_asset`,
  `import_asset`, `update_asset`, `delete_asset`), templates (`list_templates`,
  `get_template`, `create_template`, `update_template`, `delete_template`),
  `diagnose_replay` (Q-14), and skills (`list_skills`, `get_skill`). `check_project` never compiles; compilation is a separate
  write tool. Allowlisted dispatch, permission check, input validation, append-only audit
  log (`mcp-audit.jsonl`, cwd-relative by default, truncated per launch, no timestamps).
  Resource caps (D-04 / EV-64): `matches <= 1'000'000`, `jobs <= 4 * hardware_concurrency`,
  effects per card <= 64, card cost <= 1'000'000, list pages <= 1000, asset imports <= 64
  MiB, templates <= 64 layers; stdio lines are capped at 1 MiB (`--max-message-bytes`,
  EV-46). Over-limit input is a structured `ToolExecutionError`. The service hosts the
  modern HTTP transport (`--mcp-http`); external internet-facing OAuth/CIMD is P5.7. See
  [`documents/mcp-conformance.md`](documents/mcp-conformance.md).
- **Schema export (`src/core/`, `src/duel/`, `src/api/`)** - JSON Schema 2020-12 for `project.json`,
  cards, `match_config.json`, decks, the core effect record, `duel.json`, the CardForge effect, and
  asset metadata sidecars. `voyabon schema [--kind ...]` prints one kind or the default `$defs`
  bundle (which includes `asset` and `card_template`); MCP `get_project_schema` returns the same API
  bundle and accepts `kind=asset` and `kind=template`. Tool input schemas stay in `tools/list`
  (EV-44/EV-63).
- **Fuzz gate (`tests/fuzz_test.cpp`)** - deterministic mutation fuzzing (fixed seed + 300
  iterations per target) over `CardDefinition`/`EffectRecord`/`DuelConfig` JSON loaders,
  `dsl::compileCardSource`, `McpServer::handleLine`, and a one-file-mutated `core::loadProject`
  tree. Runs as ctest `voyabon-fuzz` and under both sanitizer builds; it found and fixed the DSL
  invalid-UTF-8 error path. It is not coverage-guided; see
  [`documents/fuzzing.md`](documents/fuzzing.md) (EV-47).
- **Card DSL (`src/dsl/`)** - `voyabon compile <project>` compiles `cards/*.dsl` to canonical
  `cards/*.json`. Grammar: `card <id>` (required), optional `name <text>` (defaults to id),
  `cost <n>` (required), `effect damage|heal <n> to self|enemy`, `effect draw <n> [to self|enemy]`
  (zero or more; default targets are omitted from JSON); blank lines and `#` comments ignored; CRLF
  accepted. All-or-nothing writes; deterministic re-compile; structured errors with file/line. JSON
  stays canonical; the loader ignores `.dsl`. `compileProjectInMemory(project, overrides)` is the
  read-only project compile used by LSP/approval previews and can include unsaved `.dsl` buffers.
- **Language server (`src/lsp/`)** - `voyabon lsp [--project PATH]` serves the DSL over stdio using
  Content-Length framed JSON-RPC. Supports `initialize`/`initialized`/`shutdown`/`exit`, full-sync
  `didOpen`/`didChange`/`didSave`/`didClose`, push diagnostics (`publishDiagnostics`), hover, and
  context-aware completion. Diagnostics reuse `dsl::compileCardSource`/`compileProjectInMemory`, so
  the CLI, GUI, and editor always agree; unsaved buffers participate in project-wide duplicate-id
  checks. Project resolution: explicit `--project`, then `initializationOptions.projectPath`/
  `project`, `rootUri`, `rootPath`, `workspaceFolders[0]`, then cwd. stdout is protocol-only; logs go
  to stderr. UTF-16 LSP positions are converted to UTF-8 byte offsets.
- **Agent loop (`src/agent/`)** - `voyabon check <project>`: `checkProject()` runs compile (optional)
  -> core load/validate -> duel config validate -> one deterministic `runDuel`, stopping at the
  first fatal stage. Returns `CheckReport` with per-stage `{ran, ok, detail}`, structured
  diagnostics `{severity, stage, code, message, context}`, and the `DuelSummary`. Deterministic JSON.
- **Editor shell (`src/gui/`)** - `voyabon-gui` (Dear ImGui docking commit `5635ee04` + SDL3
  release-3.4.22, SDL3 renderer at runtime). Dockable panels: Project, Code, Editor document tabs,
  Preview, Inspector, Diagnostics, Console, Assets, Balance, Replay, AI Ops, Duel. Role
  workspaces: Home, Art, Design, Code, AI Ops, Play; layouts persist in `~/.config/voyabon/editor.ini`.
  Card/deck/template documents open as tabs; save/discard/undo/redo flow through the API-backed
  editor models. Hand cards use the draw-list `CardView` or a composed template; preview mode
  reuses the same compositor without the play affordance. The Duel panel renders `DuelState` and
  mutates only via `duel::applyAction()`. The Design workspace deck builder adds search/filter and
  a draw-list mana curve; the Balance panel runs background reports/matchups, shows distributions,
  card/player tables, delta comparisons, and exports JSON; the Replay panel lists JSONL matches,
  steps ticks, inspects read-only state, and compares two matches at independent ticks. The Code
  workspace adds external-editor launch (VISUAL/EDITOR, `{}` path placeholder, shell-quoted,
  detached), a plaintext project tree, saved-tree DSL diagnostics, a `describe()`-backed schema/API
  explorer, background deterministic simulation with aggregate counts, a bounded activity log, and
  curated gate commands copied to the clipboard (the GUI does not run builds, avoiding relinking the
  running executable). The AI Ops workspace connects to `voyabon-service` with a token, shows
  service/client counters and token scopes, reviews approvals with structured diffs and stale
  re-review, follows the audit tail, reads Agent Skills/references, and runs transcript evals with
  the held-out gate; it never runs agent code, embeds a model, displays secrets, or opens another
  mutation path. Split by responsibility into `project_io.*`, `viewport.*`, `render.*`,
  `card_view.*`, `editor_model.*`, `asset_browser.*`, `asset_textures.*`, `asset_fonts.*`,
  `card_composer.*`, `template_editor.*`, `balance_dashboard.*`, `replay_viewer.*`,
  `code_workspace.*`, `ai_ops.*`, `smoke.*`, and `window.*`; rendering reads state only, mutation
  stays in `viewport.*`/`editor_model.*`. Art/template/balance/replay/code/ai-ops models are
  headless-tested; a backend-free ImGui pointer test covers the override/save, Code refresh, and AI
  Ops initialization paths, not the Balance/Replay controls. `--smoke` headless mode + ctest
  `voyabon-gui-smoke`; windowed mode needs a display (WSLg/X11).
- **Typed API (`src/api/`)** - implemented Phase 1, extended Phase 4. One service layer for
  project/card/deck/asset/template/simulation/authoring/check operations: `api::Client`,
  `ApiError`/`Result`, `ProjectSummary`, `CardView`/`DeckView`/`AssetView`/`TemplateView`,
  content-hash ETags, atomic writes, schema/manifest export. Phase 4 adds `balance`, `matchup`, and
  `replayMatches` over the balance/replay libraries. Q-18 adds `sensitivity`; Q-19 adds
  `projectIndex`, a tolerant scan of cards/decks/assets/templates that reports duplicate ids and
  unresolved card/asset/template/deck/duel references (it works on invalid projects so they can be
  repaired). Phase 7 adds `mergeJsonDocuments`, a deterministic three-way JSON merge/conflict helper
  used by the service and CLI; it is read-only and never writes. MCP, CLI, and the GUI models are
  adapters. This is the single mutation path.
- **Document/command layer (`src/editor/`)** - implemented Phase 1. Headless `DocumentSession`
  (open/activate/dirty/close/etag), `Command` and bounded `CommandStack` (apply/undo/redo). The
  editor shell is a view over these models; tests do not need a display.
- **Asset pipeline (`src/api/src/assets.cpp`)** - Phase 3 foundation. Imports images/fonts into
  `assets/images|fonts/<id>.<ext>` next to an authoritative `<file>.meta.json` sidecar (format
  version, stable id, kind, project-relative file, `0x`-prefixed FNV-1a content hash, bytes, image
  format/dimensions/channels, source, license, sorted/deduped tags). Deterministic atomic writes;
  re-importing byte-identical content is idempotent; `updateAsset` edits tags/license/source with
  ETags; `reimportAsset` replaces content; `deleteAsset` refuses card/template references unless
  forced. Thumbnails are deterministic nearest-neighbor PNGs cached under `assets/.cache/thumbnails/`
  (ignored by Git) via pinned stb_image/stb_image_write. Cards carry optional
  `visual.template`/`visual.art` ids; `visual.overrides` is preserved as an object, validated for
  override asset/font references, and included in deletion guards. CLI:
  `voyabon asset list|get|import|update|reimport|delete|references|thumbnail` and
  `voyabon template list|get|create|update|delete|references`.
- **Art asset browser (`src/gui/src/asset_browser.*`, `asset_textures.*`, `asset_fonts.*`)** -
  implemented Phase 3. Headless `AssetBrowser` model (catalog, filter, selection, metadata draft,
  references, missing-art/template diagnostics, thumbnail path cache) is ImGui-free and tested. The
  Art panel lists thumbnails, imports images/fonts, previews art, edits tags/license/source,
  reimports, deletes with a reference confirmation/force flow, and shows missing-reference
  diagnostics. `AssetTextureCache` loads PNG/JPEG through stb and uploads SDL textures keyed by path
  + mtime; `AssetFontCache` loads imported TTF/OTF assets into ImGui's dynamic font atlas.
- **Card visual templates (`src/api/src/card_template.cpp`, `templates.cpp`,
  `src/gui/src/template_editor.*`, `card_composer.*`)** - implemented Phase 3. Templates live at
  `templates/<id>.json`: fixed canvas, background, ordered layers (art, frame, image, title, cost,
  effects, footer), rects, colors, fonts, fit, corner radius, and nine-slice. The API provides
  list/get/create/update/delete, ETags, shape/asset validation, card-reference guards, schema
  export, and `template.*` manifest methods. `TemplateEditor` is a headless draft/save model. The
  GUI opens templates as document tabs, edits canvas/layers, assigns them plus art to cards, and
  shows a live composed preview through `composeCard`: art/frame images, title/cost/effects/footer
  text, per-card `visual.overrides` (color/background/text/asset/font/font-size/align/
  max-lines/corner-radius/fit), missing-art/font/template diagnostics, and text-overflow warnings.
  The editor exposes a per-layer override panel; override asset/font ids are validated and included
  in reference guards. Nine-slice frames and runtime template fonts are drawn.
- **Vault primitives, service key, and object APIs (`src/vault/`, `src/service/`; EV-79/EV-80/
  EV-82/EV-83/EV-84/EV-85)** - envelope encryption with a passphrase-derived master key -> project KEK ->
  per-object DEK; XChaCha20-Poly1305 secretstream in 64 KiB chunks via pinned libsodium 1.0.22;
  Argon2id (`m=64 MiB, t=2, p=1`); key IDs derived from key material; versioned object header binds
  project id, object path, version, key ID, stream header, plaintext size, and chunk size through the
  DEK-wrapping AAD; move-only keys zeroized on destruction/reset (crypto-shredding). EV-80 adds a
  canonical key-envelope JSON (`salt`, KDF params, master key id, wrapped project KEK),
  `createKeyEnvelope`/`unlockProjectKey`, and private atomic file helpers: `mkstemp` 0600 + `fsync`
  + `rename` (missing directories created 0700), bounded `O_NOFOLLOW` reads, and
  `writeSealedObject`/`readSealedObject` with caller caps. EV-82 adds the `VaultKeyHolder`
  service-held key and admin `vault.create|unlock|lock|status` plus scoped
  `object.list|read|write|delete` over `.voyabon/objects`; EV-83 adds `vault.rotate` (rewrap the
  project KEK under a new passphrase), bounded 20-revision sealed history under `.voyabon/history`,
  read-by-etag, and deterministic text/JSON `object.diff`; delete shreds all revisions and forced
  re-key removes prior ciphertext. EV-84 adds optional recovery wraps: the project KEK is wrapped
  under a fresh random 256-bit recovery key shown once as a project-bound Crockford-base32 code
  (`VYB1-...` with a 4-byte checksum), `vault.recover` unlocks and consumes the wrap, `vault.recovery`
  mints a replacement while unlocked, and `vault.rotate` preserves the wrap. EV-88 adds optional
  2-of-3 Shamir recovery shares (`VYS1-...`, threshold/index metadata, project-bound checksum): any
  two shares reconstruct the same recovery key, `vault.recover` accepts `recoveryShares`, and
  `vault.rotateProject` re-mints shares when the envelope is in share mode. EV-85 adds page-level
  `mlock` of held key bytes, core-dump suppression (`RLIMIT_CORE=0` plus Linux `PR_SET_DUMPABLE=0`),
  and a configurable idle auto-lock that zeroizes the key and appends an audit record. Tests cover
  derivation, wrap/unwrap context binding, recovery code round-trip/checksum/project binding,
  one-shot and re-minted recovery, multi-chunk/empty round-trips, tampering/reordering/truncation,
  key reset/move, envelope validation/unlock/rotation, permissions, atomic replacement, file caps,
  history/diff, locked/scope gating, audit redaction, approval-queued object writes, idle
  lock/countdown refresh, and process hardening; EV-86 adds `project.sealStatus|seal|unseal`,
  Git-visible `sealed/objects` + canonical manifest, and the service-owned `.voyabon/worktree`
  with write-through reseal and verified unseal; EV-87 adds project-KEK header rewrap and journal
  completion/rollback, `object.view`/`project.view` schema diagnostics, `project.list|read|diff`,
  and the sealed CLI diff/export gate; EV-88 adds Shamir share mint/recover/rotate coverage and the
  isolated-service and metadata-policy documentation; the fuzz gate adds envelope-parser (with
  recovery), recovery-code, recovery-share, sealed-object, and sealed-project manifest mutation
  targets. Phase 6 is complete. There is **no separate isolated key-service process and no encrypted
  manifest/opaque-id scheme**; both are documented limits, not pending implementation (EV-88).
  WSL defaults to passphrase + service-held key (no TPM/Secret Service); same-UID/root limits
  documented.
- **Code mode (`src/code/`, P5.6)** - server-side, optional over the same typed API.
  `code::Catalog::fromDescribe(api::Client::describe())` generates a frozen `voyabon.<ns>.<method>`
  JavaScript SDK plus TypeScript declarations and provides deterministic scored search over API
  methods, `$defs` schemas, the service method surface, and contained Markdown docs.
  `code::CodeRuntime` is the interpreter boundary; the QuickJS-ng implementation creates a fresh
  context per run with only JavaScript built-ins plus `__voyabon_host(method, paramsJson)`, and
  enforces script/output/call/time/memory/stack caps. Service `code.execute` routes every host call
  through `detail::dispatch` (scope check, dynamic write check, nested audit, queue-mode approval
  preview/enqueue); `service.*`, `approval.*`, and recursive `code.*` are refused. It is not a
  sandbox and does not add a mutation path.
- **AI context/teaching layer (P5.3 resources/prompts; P5.5 skills/evals; P5.6 code mode;
  [`documents/ai-context.md`](documents/ai-context.md))** - progressive disclosure through
  `describe()`, MCP resources (`voyabon://manifest`, schema, docs, examples, project objects,
  reports, and `voyabon://skills/...`), six MCP prompts, five shipped `SKILL.md` Agent Skills with
  references, and `list_skills`/`get_skill` tools; actionable errors, canonical examples, and a
  transcript-based held-out eval suite (`voyabon eval`, `evals/`). No fine-tuning or model
  training. The repository also ships `AGENTS.md` and `llms.txt` for coding agents.
- **Authenticated service & approvals (`src/service/`)** - Phase 5 P5.1/P5.2/P5.3/P5.6.
  JSON-RPC over a `0600` UDS (opt-in loopback TCP), per-project tokens
  (`read`/`write`/`simulate`/`admin`), role presets, immediate revocation, deterministic
  append-only audit, project-confined paths/caps. Queued writes are previewed read-only,
  persisted at `<project>/.voyabon/approvals.json`, and decided exactly once by an admin
  (`approval.list|get|approve|reject`); stale previews refresh and require re-review;
  interrupted executions become `failed` and are never retried; revoked owners cannot
  execute. `check.run` compilation and simulation log writes are dynamic write operations.
  Audit lines carry `approval_id`. P5.3 adds the opt-in modern MCP HTTP listener
  (`--mcp-http HOST:PORT`, loopback only, JSON responses, Origin/Host validation,
  `MCP-Protocol-Version`/`Mcp-Method`/`Mcp-Name` checks). Every authenticated MCP request
  opens a service client, calls `hello`, and maps tools/resources to the same
  scopes/approvals/audit; queued writes return `approval_required`. CLI: `voyabon approval
  ...`; the AI Ops panel is the human review surface over the same queue, audit, skills, and
  evals. It holds a token only in memory, never displays secrets, and adds no authority.
  P5.6 adds `code.search` (manifest/schema/docs) and `code.execute` (capability-bound script;
  every nested call re-enters dispatch with its own scopes/audit and queue-mode writes are
  previewed/enqueued). The service-hosted modern MCP surface adds `search`/`execute` tools.
  Phase 6 adds the service-held vault key (`VaultKeyHolder`, zeroized on lock/exit, page-locked,
  core dumps disabled, idle auto-lock), admin
  `vault.create|unlock|recover|recovery|recoveryShamir|rotate|rotateProject|lock|status`, and scoped
  `object.*`; `vault.*`/`object.*` are never queued for approval (passphrases, recovery codes, and
  shares) or exposed as MCP/code-mode tools, queue-mode object writes use the existing
  preview/approval path, and audit hashes redact passphrases/codes/shares. Missing share or
  code-mode errors are explicit (`recovery-shares-required`, `recovery-code-required`). Phase 7 adds
  the read-only `project.mergePreview` (base/local against the current sealed or plaintext document,
  returning merged JSON and JSON Pointer conflicts), advisory `asset.lock|unlock|lockStatus`
  reservations under `.voyabon/asset-locks.json` (0600, flock-guarded, stale-owner takeover, admin
  force-unlock), content-free `project.history`, and durable `handoff.*` role handoffs under
  `.voyabon/handoffs.json` (0600, flock-guarded, one open handoff per target). Locks are enforced on
  `asset.update|reimport|delete` before preview and at dispatch; queued approvals execute with the
  submitting token's identity, and lock/handoff operations are never queued. Handoffs are advisory
  coordination only: they do not grant scopes, block writes, or bypass approvals. Embedded API
  callers and same-UID processes bypass advisory state.

## Data flow

```
cards/*.dsl  -> voyabon compile -> cards/*.json (canonical)
voyabon check = compile -> loader/validation -> duel-config validation -> one match -> CheckReport
voyabon schema = JSON Schema 2020-12 (one kind or the $defs bundle) <- loaders' contract
JSON project (+ duel.json) -> loader -> duel state -> fixed-step simulation (one action/tick)
  -> replay log / result JSON -> JSONL archive (initial state + actions + checkpoints + match_end)
  -> seek by checkpoint + tail -> aggregates (winner/reason distribution, checksums)
MCP (legacy stdio): tools/call -> allowlist + permission + caps -> typed API -> same paths
MCP (modern HTTP, P5.3/P5.6): HTTP POST /mcp -> Origin/header/_meta checks -> Bearer -> service.hello
  -> scope/approval/audit -> service method -> typed API; resources/prompts are read-only
  search/execute tools -> code.search / code.execute (P5.6)
AI context: manifest/schema/docs/examples/project/reports -> MCP resources/prompts ->
  agent context -> tool call -> diagnostics/simulation -> replay divergence -> review
Service: client -> UDS/TCP JSON-RPC -> hello/token -> scope + dynamic write check
  -> auto: audit -> typed API
  -> queue: preview (no mutation) -> approvals.json + audit(pending) -> approval-required
Approval: admin -> approval.approve -> lock/reload -> stale? refresh + re-review
  -> execute stored write once -> audit decision + execution -> approved | failed
Merge preview: base/local + current project document -> readProjectDocument (sealed or plaintext)
  -> mergeJsonDocuments -> clean? merged JSON : JSON Pointer conflicts
  -> no write; applying a clean merge uses the typed API with expectedEtag
Asset locks: token -> asset.lock|unlock|lockStatus -> .voyabon/asset-locks.json (flock, 0600)
  -> asset.update|reimport|delete preview + dispatch -> asset-locked for another active owner
  -> queued approval executes with the submitting token identity; lock metadata is never queued
Document history: document write -> dispatch -> audit line with change/document|asset/etag/
  token_role/approval_id (content-free); queued writes keep the same fields on the approval entry
  -> project.history -> bounded tail scan -> filter path|asset|project -> newest-first timeline
  -> previous_etag chain; voyabon history (local audit read or scoped service method)
Role handoff: token -> handoff.create -> .voyabon/handoffs.json (flock, 0600) -> role queue
  -> matching-role accept/decline -> assignee complete -> creator/admin cancel
  -> audit change=handoff + handoff_id -> project.history (not in the content-etag chain)
Review workflow: branch/base + local edit -> voyabon merge -> expectedEtag write -> history/diff
  -> queue-mode approval (admin decides after re-review) -> commit canonical JSON or sealed
  ciphertext; see documents/collaboration.md (EV-94)
CLI: command parsing -> typed API; merge/history/service/token commands -> local helper / service client
LSP: editor buffer -> Content-Length JSON-RPC -> voyabon lsp -> dsl compile (unsaved overrides)
  -> published diagnostics + hover/completion responses
GUI: shell -> document/command models -> typed API (card/deck/template saves, asset import/
  metadata; rendering via ImGui/SDL)
Code workspace: GUI Code panel -> headless CodeWorkspace -> lsp::diagnoseProject / describe() /
  api::Client::simulate -> project tree + diagnostics + schema/API + deterministic aggregates + log
  external editor -> detached shell command; gate commands -> clipboard only
AI Ops: GUI AI Ops panel -> headless AiOpsConsole -> service::Client (token only in memory)
  -> hello/status/approval.list|get|approve|reject -> scopes/approvals/audit
  -> read-only audit tail + skills::Catalog + eval::evaluate -> human review surface
  (no agent execution in the GUI, no chat/model, no second mutation path)
Code mode: client -> code.search -> Catalog (describe + service methods + docs) -> ranked results
  client -> code.execute -> CodeRuntime (fresh QuickJS, no ambient capabilities)
  -> __voyabon_host -> service dispatch -> scope + dynamic write check -> nested audit
  -> auto: typed API call -> result JSON returned to the script
  -> queue: preview -> approvals.json + pending audit -> approval-required error to the script
  -> script result/error -> code.execute result (ok, value/error, host_calls, limits)
Assets: source file -> API import -> assets/<kind>/<id>.<ext> + .meta.json -> thumbnail cache
  -> cards reference asset ids via visual.art; template image/font layers reference ids
Templates: templates/<id>.json -> API template services (shape + asset validation, ETags)
  -> card visual.template id -> composeCard(template, card, asset resolver) -> editor preview
Balance: project + duel config -> replay::runSimulation -> SimulationResult -> buildBalanceReport
  -> BalanceReport (Wilson intervals/warnings)/JSON/delta -> GUI Balance panel / voyabon balance
Sensitivity: project + config -> baseline runBalance -> one variant per (card, deck) with one copy
  removed -> runBalance -> win-rate delta -> SensitivityReport -> voyabon sensitivity / API/service
ID index: project files -> tolerant raw scan (cards/decks/assets/templates/duel.json)
  -> entries + duplicate ids + resolved/unresolved references -> ProjectIndex -> voyabon index
Matchup: project + deck pool -> both seat orientations per pair -> runSimulation -> seat-balanced
  MatchupReport -> GUI table / voyabon matchup / reports/matchup.json
Replay: JSONL log -> replay::readLog + listMatches -> ReplayViewer (seekTo/step) -> GUI Replay panel
  (primary + comparison state); no mutation path
Sealed projects (Phase 6, EV-86):
  plaintext project -> project.seal (admin, unlocked) -> copy under .voyabon/worktree
  -> seal each file (AAD seal-v1 + project-relative path) -> sealed/objects/<path>.sealed
  -> canonical sealed/manifest.json -> remove root plaintext
  service request -> read seal manifest -> vault locked? vault-locked for document methods
  -> unlocked? materialize .voyabon/worktree -> api::Client(apiRoot) -> handler
  -> successful write -> reseal changed files + update manifest -> response
  -> vault.lock / idle / shutdown / start -> remove .voyabon/worktree
  -> project.unseal (admin) -> reseal pending edits -> verify all objects -> restore plaintext
  -> remove sealed/ and worktree
Sealed objects (Phase 6; service integration delivered EV-82/EV-83/EV-84/EV-85):
  client -> token/scopes -> vault.unlock (passphrase) -> VaultKeyHolder (service memory)
  -> object.write -> sealObject (project KEK -> per-object DEK -> XChaCha20-Poly1305 chunks)
  -> archive current sealed bytes under .voyabon/history -> atomic .voyabon/objects/*.sealed
  -> object.read (etag optional) / object.history / object.diff (text lines + JSON Pointer)
  -> object.delete -> authenticate then remove the object and every history revision
  -> vault.rotate -> rewrap the same project KEK under a new passphrase (objects stay valid)
  -> vault.create -> passphrase wrap + optional random recovery wrap; code shown once
  -> vault.create recoveryMode=shares / vault.recoveryShamir -> 3 VYS1 shares (threshold 2)
  -> vault.recover -> unlock with the recovery code or any 2 shares, then remove its wrap (one-time)
  -> vault.recovery / vault.recoveryShamir -> mint a new wrap while unlocked; older material stops working
  -> vault.rotateProject -> new project KEK; rewrap every object/history/sealed header; journal
     rollback or completion on unlock; refresh manifest hashes; issue a new code or share set
  -> idle timeout -> zeroize key; audit vault.lock/idle-timeout
  -> service start -> RLIMIT_CORE=0 + Linux PR_SET_DUMPABLE=0; keys page-locked with mlock
Sealed projects (Phase 6, EV-86/EV-87): project.seal migrates plaintext into sealed/objects +
  manifest, removes root documents, and keeps .voyabon/worktree while unlocked; service writes
  reseal changed files; project.unseal verifies and restores plaintext. object.view/project.view
  return the code-like text, canonical JSON, schema, and diagnostics; project.list/read/diff and
  voyabon diff/export --plaintext are the Git-review adapters.
Phase 8a render flow (M8.1 headless path implemented; GPU passes pending):
  DuelState/future scene -> render snapshot (floats, read-only) -> render2d::DrawList
  -> cull/stable sort/batch (QuadBatcher) -> Renderer2D -> GpuDevice (NullDevice now; SdlGpuDevice M8.2)
  -> main pass (low-res) -> optional light/post -> nearest composite
  -> ImGui viewport texture (editor) or swapchain (Play/player) + UI
  M8.0 spike: offscreen RGBA8 clear -> ImGui SDL_GPU3 nearest ImGui::Image -> swapchain
              (and a windowless composite -> offscreen -> pixel-readback verify)
  M8.1 NullDevice: DrawList -> sort/cull -> CPU vertex/index stream + batch breaks -> frame capture
```

## Dependency graph

`voyabon-core` (no external deps beyond JSON) <- `voyabon-duel` <- `voyabon-replay`; `voyabon-core`
<- `voyabon-duel` <- `voyabon-balance` (also depends on replay); `voyabon-core` <- `voyabon-vault`
(the only libsodium consumer); `voyabon-core` <- `voyabon-dsl` <-
`voyabon-agent`; `voyabon-dsl` <- `voyabon-lsp`; all are linked by `voyabon-api`, which privately
links the pinned stb image headers for asset probing/thumbnails. `voyabon-code` (generated SDK,
search, runtime) privately links the pinned QuickJS-ng library and JSON, and does not depend on the
API/library topology. `voyabon-cli` and `voyabon-mcp`
depend on `voyabon-api` only (MCP is CLI-independent); the CLI also links `voyabon-lsp`,
`voyabon-service`, and `voyabon-code`. `voyabon-service` privately links `voyabon-mcp` for the modern
protocol core, `voyabon-code` for code mode, and uses its own public `service::Client` for the HTTP
bridge (no second mutation path). `voyabon-editor`
is the headless document/command library; `voyabon-gui` depends on it, the API, `voyabon-lsp`,
`voyabon-service`, `voyabon-skills`, and `voyabon-eval`
for card/deck/template saves, asset/template catalogs, balance/matchup/replay/code models, and AI Ops
(connection, approvals, audit, skills, evals); it still links core/duel/agent for the duel
view/diagnostics. The GUI's composer, font/texture caches, balance dashboard, replay viewer, Code
workspace, and AI Ops console are presentation-only; AI Ops decisions go through the service, and
none of them mutate project state directly.
Phase 9 adds `voyabon-platform` as an internal static/interface library used by the vault, service,
CLI, GUI, and MCP. It wraps files, locks, permissions/ACLs, sockets, paths, random bytes, console/argv
UTF-8, and process spawn; it does not link back into mutation paths and does not change the typed API.
Phase 8a: the M8.0 `voyabon-render2d-spike` links SDL3 and ImGui and is diagnostic-only. The M8.1
`voyabon-render2d` library is presentation-only and SDL-free; callers build draw lists from
core/duel/API data. M8.2 adds the SDL_GPU backend and pixel pass inside the library; it does not
link back into mutation paths.

Phase 8 planning assumes SDL_GPU (already part of pinned SDL3) and the ImGui SDL_GPU3 backend
(already present in the pinned ImGui commit). `SDL_shadercross` is a planned shader-translation tool,
not yet a dependency; adding it requires the pinned URL/SHA256 and license process (Zlib). Phase 6
added libsodium 1.0.22 (ISC) for the vault via a pinned autotools `ExternalProject`; Phase 9 adds
pinned prebuilt MSVC (static `/MT`) and MinGW archives for Windows. P5.6 added QuickJS-ng (MIT)
behind the `CodeRuntime` boundary;
a WASM/Wasmtime or Deno runtime is the hardening path, not a dependency yet. None of the other
candidates are added.

## External libraries

| Library | License | Purpose | Status |
|---|---|---|---|
| nlohmann/json (v3.11.3) | MIT | JSON parsing/serialization | active (FetchContent, tag + SHA256, core PUBLIC link) |
| GoogleTest (v1.15.2) | BSD-2-Clause | test framework | active (FetchContent, tag + SHA256) |
| Dear ImGui docking branch `5635ee04` | MIT | viewport/editor GUI with docking | active (FetchContent commit + SHA256 `9864066e...`; Phase 2) |
| SDL3 release-3.4.22 | zlib | windowing/input | active (FetchContent, tag + SHA256, static build) |
| stb commit `6b5799ba` (`stb_image`, `stb_image_write`) | public domain / MIT | image probing + thumbnail encoding | active (FetchContent commit + SHA256 `87e9ecd2...`; Phase 3) |
| stb_truetype | public domain / MIT | runtime template font atlas | used indirectly via Dear ImGui's bundled `stb_truetype` (`AddFontFromFileTTF`) |
| QuickJS-ng (v0.18.0) | MIT | code-mode JavaScript runtime (capability-bound, no std/os modules) | active (FetchContent tag + SHA256 `28bcd89a...`; `voyabon-quickjs` static lib; P5.6) |
| ImPlot (optional) | MIT | balance charts | not added; Phase 4 uses ImGui draw-list tables/bars |
| libsodium v1.0.22 | ISC | vault XChaCha20-Poly1305 secretstream, Argon2id, zeroization | active (autotools `ExternalProject` on Linux/macOS, pinned URL + SHA256 `adbd...`; pinned prebuilt MSVC/MinGW archives planned for Windows in Phase 9; `voyabon-vault`, P6 foundation/EV-79) |
| SDL_shadercross (planned) | Zlib | SPIR-V/HLSL -> DXBC/DXIL/MSL/SPIR-V | not added; Phase 8, pin URL + SHA256 |
| Wasmtime / Deno (candidates) | Apache-2.0 / MIT | hardened code-mode runtime behind `CodeRuntime` | not added; hardening path for P5.6, pin/evals if adopted |

**Note:** every dependency archive is pinned by SHA256 `URL_HASH` (EV-50); changing a dependency
requires updating the URL, hash, and `THIRD_PARTY_NOTICES.md`/`LICENSES/` entry in the same commit.
Configure fails closed on a mismatch. The license bundle is installed under
`share/doc/voyabon/licenses/`.

## Configuration

Execution: native WSL Linux (Ubuntu 24.04). Build/test (Ninja, single-config):

- `./verify.sh` - configure, build, run the gate (58/58 ctest on Linux; the Windows full preset runs
  54/54 with four POSIX-only CLI shell gates skipped).
- Configure: `cmake -B build -G Ninja`
- Build: `cmake --build build`
- Test: `ctest --test-dir build --output-on-failure` (no `--config`; Ninja is single-config).
- Presets (P9.0, EV-98): `CMakePresets.json` defines `linux-debug`, `linux-release`, `linux-asan`,
  `linux-tsan` (verified path), the Windows engine/vault/service subsets, the full
  `windows-msvc-release` preset (verified natively, EV-104), and the planned
  `windows-clangcl-xwin-release`, `steamrt4-release`, `macos-arm64-release`, and
  `manylinux-release` presets. The Windows presets require a Developer shell (or the xwin SDK) and,
  for vault-enabled presets, find the pinned libsodium archive or a prebuilt prefix
  (`-DVOYABON_SODIUM_ROOT=...`); the Windows engine/MCP subset is verified natively with MSVC 14.52
  and in hosted CI (EV-100/EV-101), the full preset is 54/54 native, and the other platform presets
  are defined but not verified. See [`documents/platforms.md`](documents/platforms.md).
- Sanitizers: `./verify-sanitizers.sh` (ASan+UBSan in `build-asan`, TSan in `build-tsan`; option
  `-DVOYABON_SANITIZE=address,undefined|thread`, first-party targets only). The TSan tests run
  under `setarch <arch> -R` because the runtime aborts with `unexpected memory mapping` on kernels
  with high-entropy ASLR; the script handles this automatically.
- Cross-build determinism: `./verify-determinism.sh` builds `build-det-o0` (Debug) and
  `build-det-o2` (RelWithDebInfo) and compares CLI output byte-for-byte; optional clang++ and
  `VOYABON_SECOND_CLI_BIN` (external binary for a second machine/architecture).
- Format: `cmake --build build --target format`; `format-check` verifies without writing. Targets
  are created only when `clang-format` is on PATH. `.clang-tidy` is opt-in (compile_commands.json).
- Install/package: `cmake --install build --prefix <prefix>`; then
  `cpack --config build/CPackConfig.cmake -G TGZ -B dist`; `./verify-install.sh` runs the full
  install/package smoke.
- Windows full build/package (P9.3): from a Developer shell run
  `cmake --preset windows-msvc-release`, `cmake --build --preset windows-msvc-release`,
  `ctest --preset windows-msvc-release`, then
  `cmake -DVOYABON_BUILD_DIR=<build> -DVOYABON_EXPECT_PDBS=ON -P cmake/verify-windows-package.cmake`.
  The gate installs to `_package-smoke/install` and writes ZIP (always) and NSIS (when `makensis` is
  on PATH) packages with release PDBs.
- SteamOS/SLR4 (P9.4 build gate green; hardware pending): `./verify-steamrt4.sh` builds and tests
  inside `registry.gitlab.steamos.cloud/steamrt/steamrt4/sdk:4.0.20261110.268882`; override with
  `VOYABON_STEAMRT4_IMAGE` and choose the engine with `VOYABON_STEAMRT4_ENGINE=docker|podman`.
  `.github/workflows/linux-steamrt4.yml` runs the same gate on `ubuntu-24.04`; it is green in hosted
  run 49174908945 (58/58) and asserts SDL Wayland/X11/Vulkan. Deck/Machine and
  display/gamescope/Vulkan runtime verification remain external.
- Hosted CI: `.github/workflows/windows-engine.yml` is a promoted `windows-2025` job set
  (green engine/MCP 29/29, EV-101; vault, EV-102; service 44/44, EV-103; runs on `main` pushes,
  pull requests, and manual dispatch). P9.3's `windows-full` job (configure/build/ctest 54/54,
  install/package smoke, artifact upload) is green in run 49165253187 at `f5d968b` (EV-105).
  Public-repo GitHub Actions standard
  runners are allowed by EV-97 (free) and are the Phase 9 release gate; the local gate remains
  authoritative for day-to-day work and the not-yet-hosted matrix.
- Viewport: `./build/src/gui/voyabon-gui <project-path> [--workspace home|art|design|code|ai-ops|play]`
  (needs WSLg/X11); the Design workspace shows Balance/Replay; the Code workspace shows the
  project tree, DSL diagnostics, schema/API explorer, simulation controls, log, and gate shortcuts;
  the AI Ops workspace connects to a running service with a token for approvals/diffs, audit,
  skills, and evals; `--smoke` is the headless check (ctest `voyabon-gui-smoke`).
- Renderer spike (M8.0): `./build/src/render2d/voyabon-render2d-spike (--probe|--verify|--frames N)`
  probes the SDL_GPU/Vulkan device, runs a windowless composite pixel readback, or renders a bounded
  windowed SDL_GPU/ImGui composite (WSLg/X11). It is diagnostic, not part of ctest; the WSL run used
  llvmpipe software Vulkan, so hardware-GPU validation is still pending.
- Renderer core tests (M8.1): `./build/tests/voyabon-render2d-tests` (also ctest `voyabon-render2d`);
  headless camera/atlas/sort/cull/batch/NullDevice coverage, no display or GPU.
- DSL: `./build/src/cli/voyabon compile <project-path>`.
- Language server: `./build/src/cli/voyabon lsp [--project <project-path>]` (stdio, Content-Length
  JSON-RPC; configure an editor/LSP client with the same command). Without `--project`, the server
  resolves the project from initialization options/rootUri/workspaceFolders, then cwd.
- Skills: `./build/src/cli/voyabon skills list|get <name>|validate [--root PATH] [--project PATH]`
  (validated metadata/body/references; default roots project > docs > cwd > install).
- Evals: `./build/src/cli/voyabon eval list <suite.json>` and
  `./build/src/cli/voyabon eval run <suite.json>` with optional `--transcripts`, `--project`, and
  `--skills-root` (transcript metrics + held-out exit gate).
- Code mode: `./build/src/cli/voyabon code search <project> [--query TEXT] [--kinds methods,schemas,docs] [--limit N] [--docs PATH]`,
  `./build/src/cli/voyabon code sdk [--format js|ts]`, and
  `./build/src/cli/voyabon code run <project> (--script TEXT|--script-file PATH) --token T [--socket PATH] [--max-calls N] [--timeout-ms N] [--max-output-bytes N]`
  (search/sdk are local and deterministic; run calls `code.execute` on a running service).
- Assets: `./build/src/cli/voyabon asset list|get|import|update|reimport|delete|references|thumbnail <project-path> ...`
  (import copies under `assets/`, writes `.meta.json`, probes images, and can generate cached PNGs).
- Templates: `./build/src/cli/voyabon template list|get|create|update|delete|references <project-path> ...`
  (create/update read a `--file` document; writes go through the typed API).
- Agent loop: `./build/src/cli/voyabon check <project-path> [--no-compile] [--no-simulate]`.
- Balance: `./build/src/cli/voyabon balance <project-path> --matches N [--jobs J] [--baseline PATH]`
  `[--report PATH] [--log PATH]` prints a deterministic report and optional comparison.
- Matchups: `./build/src/cli/voyabon matchup <project-path> --matches N [--jobs J] [--decks all|a,b]`
  `[--mirrors] [--report PATH]` runs both seat orientations per pair.
- Sensitivity: `./build/src/cli/voyabon sensitivity <project-path> --matches N [--jobs J] [--cards a,b]`
  runs one leave-one-card-out variant per (card, deck) and prints win-rate deltas.
- ID index: `./build/src/cli/voyabon index <project-path>` prints project ids, duplicate ids, and
  resolved/unresolved references; exits non-zero when findings exist.
- Service: `./build/src/service/voyabon-service <project> [--socket PATH|--listen HOST:PORT]`
  `[--mcp-http HOST:PORT] [--mcp-docs-root PATH] [--mcp-examples PATH]`
  `[--max-pending-approvals N] [--max-approval-entries N]`
  `[--vault-idle-timeout-ms N]`;
  create/list/revoke tokens with `voyabon token ...`; inspect with
  `voyabon service status|socket|manifest|shutdown`; decide queued writes with
  `voyabon approval list|get|approve|reject <project> ... --token TOKEN`. Tokens live in
  `$VOYABON_STATE_DIR` / `$XDG_CONFIG_HOME/voyabon` / `$HOME/.config/voyabon`; audit is
  `<project>/.voyabon/audit.jsonl`; approvals are `<project>/.voyabon/approvals.json`. The
  modern MCP endpoint is `http://127.0.0.1:PORT/mcp` (port 0 = ephemeral); see
  [`documents/service-security.md`](documents/service-security.md) and
  [`documents/mcp-conformance.md`](documents/mcp-conformance.md). Vault/object/sealed-project
  calls use
  `voyabon service call <project> --method vault.status|vault.create|vault.recover|vault.recovery|vault.recoveryShamir|vault.rotate|vault.rotateProject|object.list|object.view|project.list|project.read|project.view|project.diff|project.history|project.mergePreview|asset.lock|asset.unlock|asset.lockStatus|handoff.create|handoff.list|handoff.get|handoff.accept|handoff.decline|handoff.complete|handoff.cancel|project.sealStatus|project.seal|project.unseal|...`
  `--token TOKEN [--params JSON|--params-file PATH]`; sealed files live under
  `<project>/.voyabon/objects` and history under `<project>/.voyabon/history`; sealed-project
  ciphertext is under `<project>/sealed` and its unlocked working tree under
  `<project>/.voyabon/worktree`. `vault.create`
  returns a one-time `recovery_code` (opt out with `"recovery":false`; `"recoveryMode":"shares"`
  returns three `recovery_shares`); `vault.recover` consumes a code or any two shares, and
  `vault.recovery`/`vault.recoveryShamir` mint a replacement while unlocked.
- Merge: `voyabon merge <project> --base FILE --local FILE (--remote FILE | --path PATH --token T)`
  previews a deterministic three-way JSON merge; prints `clean`, `merged`, and JSON Pointer
  `conflicts`, and exits 1 when conflicts exist. `--remote` is local-only; `--path` uses
  `project.mergePreview` and the authenticated service.
- History: `voyabon history <project> [--path PATH | --asset ID] [--limit N] [--before SEQ]
  [--format json|text] [--audit-log FILE] [--token T]` reads the audit-backed document timeline
  locally (optional explicit log) or through `project.history`; `--before` pages to older
  sequences and output includes actor/role, change, target, etag chain, and approval links.
- Asset locks: `voyabon service call <project> --method asset.lock|asset.unlock|asset.lockStatus
  --params '{"id":"hero","note":"art pass"}' --token T` reserves/releases an asset; admin
  `{"id":"hero","force":true}` breaks or releases another owner's reservation.
- Handoffs: `voyabon handoff list <project> --mine --token T`, `handoff create <project> --kind card
  --id hero --to-role designer [--note TEXT] [--etag ETAG] --token T`, then
  `handoff accept|decline|complete <project> <id> --token T [--note TEXT] [--force]` and
  `handoff cancel <project> <id> --token T [--note TEXT]`. Admin `--force` crosses roles.
- Diff/export: `voyabon diff <project> --token T --path PATH [--from ETAG] [--to ETAG] [--format json|text]`
  diffs sealed object revisions; `voyabon diff <project> --token T --left PATH --right PATH`
  diffs two project documents; `voyabon export --plaintext <project> --out DIR --token T [--kind project|objects] [--path PATH]`
  writes decrypted documents (sealed or plaintext) or object-store content.
- Replay diagnosis: `voyabon replay-verify <log> --project P [--match ID]` and
  `voyabon replay-diff <log-a> <log-b> --project P [--match-a ID] [--match-b ID]`.
- Schema: `./build/src/cli/voyabon schema [--kind project|card|match_config|deck|effect|asset|template|duel|duel_effect|all]`.
- MCP: `./build/src/mcp/voyabon-mcp [--allow-write] [--allowed-tools name,...] [--skills-root PATH]
  [--max-message-bytes N] [--no-audit]`
  (stdio, newline-delimited JSON-RPC; legacy + modern `server/discover` probe; 19 tools). Modern HTTP:
  `voyabon-service --mcp-http`. Optional SDK conformance harness:
  `tests/mcp_conformance.mjs` with `MCP_BIN` + `MCP_PROJECT` set; see
  [`documents/mcp-conformance.md`](documents/mcp-conformance.md).
- Fuzz gate: `./build/tests/voyabon-fuzz-tests` (also ctest `voyabon-fuzz`); longer deterministic
  runs via `VOYABON_FUZZ_SEED` and `VOYABON_FUZZ_ITERATIONS` (cap 100,000). See
  [`documents/fuzzing.md`](documents/fuzzing.md).
- Performance budgets: ctest `voyabon-performance` (200 loads / 1000 ms; 64 mass-sim matches /
  2000 ms). It copies the showcase to the temp filesystem before measuring loads to avoid WSL 9p
  noise; measured values are GoogleTest properties (EV-54).

Project JSON files live under `projects/`.

## Coding standards

- C++23; international style (Google/LLVM): PascalCase types, camelCase functions, snake_case files,
  lowercase namespaces. No Unreal Engine style anywhere.
- Determinism: no floats in game state; seeded RNG only.
- Plain-text JSON for card project data; sealed projects may encrypt object storage at rest.
- No rendering/UI logic in `core` - headless only.
- AI-first: machine-readable output by default.
- One typed API mutation path; MCP is a compatibility adapter, not a second implementation.

**Enforced:** `.clang-format` (4-space, 100-column, left-aligned pointers/references) is the
formatting authority. `format-check` was green through Phase 3; clang-format is not installed in the
current environment, so Phase 4 files were checked manually. `.clang-tidy` is an opt-in baseline,
and `.editorconfig` supplies editor defaults. See known-issues Q-04/EV-52.

## Design rules (durable)

- Determinism everywhere; design target is bitwise-identical results across machines. x86-64 and
  `-O0` vs `-O2` are proven; cross-architecture is open (Q-08). Phase 9's gate is
  same-architecture cross-OS (Windows x64/Linux x86_64; macOS arm64 separately).
- Cross-platform builds (Phase 9, EV-97): Windows x64, SteamOS/SLR4, macOS arm64, major Linux, and
  ChromeOS Crostini; platform code lives in the internal `voyabon-platform` layer; file I/O is
  binary and paths are UTF-8. Hosted CI is allowed only on public-repo free standard runners.
- Headless-first; the GUI is a viewport/client over the typed API.
- Rules-engine-first: legal actions then apply move.
- C++23 for all components (EV-17; supersedes Rust D-01/EV-02).
- AI-first philosophy (EV-17) and a typed API first (EV-55).
- Code editing is external-editor-first: `voyabon lsp` plus plain DSL/JSON; there is no embedded
  editor. The GUI Code workspace is a read-only control plane and copies gate commands instead of
  spawning builds (avoids relinking the running GUI).
- AI Ops is a review/control plane, not a chat panel: it connects to the service, reads approvals/
  audit/skills/evals, and decides approvals with an admin token, but never runs agent code, embeds
  a model, displays secrets, or creates another mutation path (EV-76).
- JSON project files, schema-validated; sealed projects are opt-in (EV-57). Sealed projects are
  service-only: `sealed/` holds Git-visible ciphertext, `.voyabon/worktree` is the unlocked
  plaintext working tree (removed on lock/idle/shutdown/start), and every document write is resealed
  before the service responds (EV-86).
- Role workspaces are views over one project, not separate apps/formats (EV-56).
- Teach agents through context, tools, diagnostics, and evals - not fine-tuning or a custom model
  (EV-71; [`documents/ai-context.md`](documents/ai-context.md)).
- MCP is dual-era: keep legacy stdio compatibility, add the modern `2026-07-28` surface locally;
  external remote OAuth/CIMD is a separate, deferred decision (EV-70).
- MCP tools are workflow-oriented; do not wrap REST endpoints one-to-one. Use resources/prompts and
  progressive disclosure instead of dumping definitions into context.
- Code mode is not a sandbox; the exposed function list is the boundary, and scopes/approvals are
  enforced inside every host function (EV-70; implemented P5.6/EV-77 with QuickJS-ng, no ambient
  filesystem/network/std/os/timers, nested audit, and approval-queued writes).
- Sealed storage uses envelope encryption with per-object DEKs and crypto-shredding; plain
  AES-256-GCM with random 96-bit nonces is not the default for long-lived keys (EV-72).
- Phase 8a renderer (activated): presentation-only; consumes a flat read-only `DrawList`;
  headless-testable sorting/batching; SDL_GPU behind a `GpuDevice` boundary; low-res pixel-perfect
  target + nearest composite; Paper2D-style material/lighting tiers; mobile quality tiers. ImGui
  stays the editor UI. Only the M8.0 spike exists; the library starts at M8.1
  (EV-68 plan, EV-70 corrections, EV-95 activation).
- The gap register ([`documents/gap-register.md`](documents/gap-register.md)) is **unscheduled**:
  Phase 6 and Phase 7 are complete, Phase 8a is activated with M8.0 delivered, and Phase 8b remains
  deferred. No multiplayer,
  card-depth, runtime-UI, save/meta, localization, plugin/store, or dataset work starts before
  Phase 8a/8b complete (EV-81/EV-89/EV-90/EV-94/EV-95).
- Decisions recorded in `documents/AIWorkflow.md` with rationale; planned items stay labeled
  "planned".
- Hard rule: if web search fails, do not fabricate findings from memory or continue by assumption;
  say so and stop (EV-17).
- Unreal Engine study constraint: workflow/layout/component connections/rendering approach only -
  never copy code, branded identifiers (UObject, AActor, etc.), or style conventions (EV-17).

## Decision log

| ID | Decision | Source | Status |
|---|---|---|---|
| D-01 | Rust for the deterministic core | EV-02 | superseded by C++23 (EV-17) |
| D-02 | Milestone 1: deterministic core + duel game | EV-02 | decided |
| D-03 | Headless-first: no UI in Milestone 1 | EV-02 | decided |
| D-04 | Plain-text JSON project files | blueprint (EV-01) | decided |
| D-05 | In-process / headless agents; MCP-driven IDE | blueprint (EV-01) | implemented (M5 + M6c) |
| D-06 | Fixed-point backend: hand-rolled Q16.16 | EV-07/EV-17 | decided |
| D-07 | Git init timing | EV-10 | decided |
| D-08 | Duel game specifics (HP, effects) | EV-08/EV-25 | decided (EV-25) |
| D-09 | Markdown docs as plain ASCII | EV-11 | superseded by EV-22 |
| D-10 | Apache-2.0 for everything | EV-14 | decided |
| D-11 | Engine name: Voyabon Game Engine | EV-15 | decided |
| D-12 | Everything becomes Voyabon; CardForge is the showcase game | EV-16 | decided |
| D-13 | C++23 + AI-first + viewport at M6 (Dear ImGui + SDL3) | EV-17 | decided |
| D-14 | M1 scope: game-agnostic core only; abstract ticks; full skeleton schema | EV-21 | decided |
| D-15 | Duel game specifics + duel.json schema + deterministic policy | EV-25 | decided |
| D-16 | Replay & simulation backend specifics | EV-28 | decided |
| D-17 | MCP server scope | EV-29 | decided |
| D-18 | Windows -> native-Linux migration | EV-29/EV-30 | implemented; WSL remains primary development, and D-78/EV-97 restores Windows as a supported release target |
| D-19 | M6a/M6b/M6c scope | EV-31/EV-32/EV-33/EV-34 | decided |
| D-20 | Documentation restructure: single `documents/` home, scope reinstated, roadmap made forward-looking, known-issues recorded | EV-35 (2026-12-05) | decided |
| D-21 | Phase 1 hardening: sanitizer option/gate, per-worker simulation aggregates, checked damage + bounded stats, MCP resource caps, format versions, shared project session | EV-36/EV-37 (2026-12-05) | implemented |
| D-22 | Phase 2 resource economy: mana ramp per turn (`starting_mana`/`mana_per_turn`/`mana_cap`), `cost` gates playability, policy = highest-damage affordable play | EV-38 (2026-12-05) | implemented |
| D-23 | Phase 4a addendum: visual cards - split GUI (D-08) + `CardView` draw-list now, effect/target rendering after Phase 2, sprites/artist editor deferred | EV-39 (2026-12-05) | implemented (split EV-42; CardView EV-48; sprites/artist editor deferred) |
| D-24 | Phase 2 effects: `damage`/`heal`/`draw` with self/enemy targets, shared resolver, effect-aware policy; `card` targeting deferred until a card-entity/board model | EV-40 (2026-12-05) | implemented |
| D-25 | Cross-build determinism gate: `-O0` vs `-O2` byte identity, optional clang++ and external binary | EV-41 (2026-12-05) | implemented |
| D-26 | GUI split by responsibility: project_io / viewport / render / smoke / window | EV-42 (2026-12-05) | implemented |
| D-27 | Ownership: duel layer is the current game engine; `core` is a deterministic library | EV-43 (2026-12-05) | decided |
| D-28 | Phase 3 schema export: JSON Schema 2020-12 in core+duel, `voyabon schema`, MCP `get_project_schema`; loaders authoritative | EV-44 (2026-12-05) | implemented |
| D-29 | Phase 3 MCP tools: write-gated `compile_project`, read-only `check_project`, read-only `get_project_schema` | EV-45 (2026-12-05) | implemented |
| D-30 | Phase 3 MCP conformance/trust boundary: 1 MiB line cap, documented subset + trust boundary, SDK conformance run; no wall-clock rate limiter | EV-46 (2026-12-05) | implemented |
| D-31 | Q-02 fuzzing: deterministic mutation gate (fixed seed/budget) over loaders, DSL, MCP framing, project loader; not coverage-guided | EV-47 (2026-12-05) | implemented |
| D-32 | Phase 4a CardView: draw-list cards with cost badge, effect/target lines, status footer; target selection deferred until card/board targeting | EV-48 (2026-12-05) | implemented |
| D-33 | Phase 4 IDE shell: JSON canonical for GUI edits, structured card editor, atomic save/reload, bounded undo/redo, confirmation-gated DSL compile | EV-49 (2026-12-06) | implemented and manually verified |
| D-34 | Supply-chain pinning: SHA256 `URL_HASH` on every `FetchContent` archive; URL/tag/hash change together | EV-50 (2026-12-06) | implemented |
| D-35 | Deck membership editing in the GUI: JSON canonical, atomic save, source file resolved by deck id, reload/restart so authored cards are playable; no deck creation/rename | EV-51 (2026-12-06) | implemented and manually verified |
| D-36 | Formatting: `.clang-format` is authoritative (LLVM base, 4-space, 100 col), one-time whole-tree format, optional `format`/`format-check`; `.clang-tidy` opt-in | EV-52 (2026-12-06) | implemented |
| D-37 | Distribution: `Runtime` install component (CLI/MCP/GUI + showcase + docs/licenses), CPack TGZ + SHA256, verbatim third-party licenses; no SDK install yet | EV-53 (2026-12-06) | implemented |
| D-38 | Performance budgets: ctest `voyabon-performance` (200 loads/1000 ms after local copy, 64 mass-sim matches/2000 ms) + v1.0.0 metadata | EV-54 (2026-12-06) | implemented; Phase 5 complete |
| D-39 | Post-v1.0 direction: card-first engine; typed API primary; MCP curated compatibility adapter; code mode later; general 2D deferred | EV-55 (2026-12-06) | decided |
| D-40 | Multi-role editor: ImGui docking workspaces, Art first, asset pipeline (card art/frames/icons/fonts), card template + per-card art, async collaboration first | EV-56 (2026-12-06) | decided |
| D-41 | Secure object store: encrypted vault + isolated service, sealed future 2D objects and opt-in sealed projects, ciphertext in Git, code-like text + JSON view | EV-57 (2026-12-06) | decided; vault crypto/persistence + service-held key/object APIs/history/diff/rotation EV-79/EV-80/EV-82/EV-83; sealed-project opt-in/migration EV-86; text view/project-KEK rotation EV-87; 2-of-3 Shamir shares/isolation guidance/metadata policy EV-88; a separate isolated key process is not implemented |
| D-42 | Phase 1 typed API + document foundation: `voyabon-api` services/ETags/schema, `voyabon-editor` document/command stack; MCP/CLI migrated, GUI followed in EV-60 | EV-59 (2026-12-06) | implemented |
| D-43 | Phase 2 editor shell: ImGui docking branch, Home/Art/Design/Code/AI Ops/Play workspaces, document tabs, panels, workspace persistence; GUI editor models save through the API | EV-60 (2026-12-06) | implemented |
| D-44 | Phase 3 asset pipeline foundation: assets/ + `.meta.json` sidecars, stable ids, FNV content hashes, tags/license/source, deterministic image probing + PNG thumbnail cache via pinned stb, CLI/API operations, card `visual.art`/`visual.template` references | EV-61 (2026-12-06) | implemented; browser/templates completed in EV-62/EV-63 |
| D-45 | Phase 3 Art workspace asset browser/inspector: headless `AssetBrowser` model, SDL texture cache via stb, catalog/filter/import/preview/metadata/reimport/reference-guarded delete/missing-asset diagnostics | EV-62 (2026-12-06) | implemented |
| D-46 | Phase 3 card visual templates: typed `templates/*.json` model/API with canvas/layers/fonts/colors/nine-slice, reference validation, headless `TemplateEditor`, document tabs, card visual bindings, runtime font cache, and `composeCard` live preview with per-card overrides/text-overflow diagnostics | EV-63 (2026-12-06) | implemented |
| D-47 | Phase 3 completion: full per-card override editor and validation, asset/template MCP tools, CLI template commands, and a headless ImGui pointer-interaction test | EV-64 (2026-12-06) | implemented |
| D-48 | Phase 4 balance foundation: headless `voyabon-balance` deck analysis/reports/deltas, typed API + CLI balance, Design workspace deck builder and background Balance dashboard, deterministic report files | EV-65 (2026-12-06) | implemented |
| D-49 | Phase 4 completion: `replay::listMatches`/API listing, replay viewer with two-run comparison, seat-balanced matchup matrix + API/CLI/panel, Phase 4 closeout | EV-66 (2026-12-06) | implemented |
| D-50 | Phase 8 2D renderer plan: presentation-only `voyabon-render2d`, flat `DrawList`, CPU quad batching first, SDL_GPU backend behind `GpuDevice`, pixel-perfect low-res composite, Paper2D material/lighting tiers, mobile quality tiers; ImGui stays editor UI; Phase 8 remains deferred | EV-68 (2026-12-06) | plan recorded; Phase 8a activated in D-76; M8.0/M8.1 delivered |
| D-51 | Phase 5 P5.2 approvals: persistent per-project queue (`approvals.json`, `0600`, flock), read-only structured previews/diffs, stale re-review with snapshot ETags/file hashes, exactly-once decisions and at-most-once execution, owner-revocation handling, `approval.*` service methods, `voyabon approval` CLI, dynamic write checks, audit `approval_id`; AI Ops UI remains P5.5 | EV-69 (2026-12-07) | implemented |
| D-52 | 2026 roadmap re-baseline: MCP dual-era (legacy stdio + local modern 2026-07-28), external remote OAuth/CIMD deferred; LSP-first Code workspace; server-side code mode with capability-bound runtime; renderer corrections (SDL 3.4.22, ImGui SDLGPU3, shadercross, Android Vulkan); per-tick checksums, per-document undo/agent change sets, asset ID robustness, balance CIs, effect-ordering contract | EV-70 (2026-12-07) | decided; P5.3/P5.4 implemented (EV-73/EV-74); P5.5 implemented (EV-75/EV-76); P5.6 implemented (EV-77); hardening/remaining items planned |
| D-53 | AI teaching/context layer: progressive disclosure via `describe()`, MCP resources/prompts, Agent Skills (`SKILL.md`), canonical examples, actionable errors, held-out evals; no fine-tuning/training/custom model; skills/resources never grant authority | EV-71 (2026-12-07) | resources/prompts implemented (P5.3); skills/evals implemented (P5.5, EV-75); code mode implemented (P5.6, EV-77) |
| D-54 | Phase 6 vault crypto: envelope encryption (master -> project KEK -> per-object DEK), XChaCha20-Poly1305 secretstream via libsodium (or XAES-256-GCM), Argon2id, AAD/versioned headers, crypto-shredding, recovery codes; WSL passphrase + service-held key default, optional keyring/TPM; same-UID limits documented | EV-72 (2026-12-07) | implemented through service-held key/object APIs/history/diff/master-key and project-KEK rotation/recovery codes and 2-of-3 Shamir shares/sealed projects/object view/diff-export/isolation guidance/metadata policy (EV-79/EV-80/EV-82/EV-83/EV-84/EV-85/EV-86/EV-87/EV-88); a separate isolated key process and optional keyring/TPM are not implemented |
| D-55 | P5.3 local dual-era MCP + Q-14: keep legacy stdio, add modern `2026-07-28` (`server/discover`, `_meta`, `resultType`, resources/prompts) over loopback HTTP hosted by the service, Bearer→token scopes/approvals/audit, JSON-only responses, no sessions/SSE; replay format v3 per-tick checksums with `diagnose_replay`/`replay-verify`/`replay-diff`; external OAuth remains P5.7 | EV-73 (2026-12-07) | implemented |
| D-56 | P5.4 Code workspace + LSP: `voyabon-lsp` library and `voyabon lsp` stdio subcommand (diagnostics/hover/completion, unsaved-buffer project checks), external-editor-first GUI Code workspace (project tree, schema/API explorer, background simulation, activity log, clipboard gate shortcuts); no embedded editor; no new dependency | EV-74 (2026-12-07) | implemented |
| D-57 | P5.5 Agent Skills + evals: `voyabon-skills` parser/discovery (project > docs > cwd > install, first root wins, validated frontmatter, contained references), five shipped skills with references, MCP `list_skills`/`get_skill` and `voyabon://skills/...` resources, `voyabon eval` transcript harness with held-out gate; skills never grant authority; no YAML dependency | EV-75 (2026-12-07) | implemented; AI Ops panel added by D-58 |
| D-58 | P5.5 AI Ops panel: headless `AiOpsConsole` + AI Ops workspace over the authenticated service (token scopes/status, approvals with structured diffs and stale re-review, audit tail, Agent Skills/references, transcript evals); token held only in memory, no secrets displayed, no agent code executed, no new mutation path; token administration stays in the CLI and code mode stays P5.6 | EV-76 (2026-12-07) | implemented |
| D-59 | P5.6 code mode: `voyabon-code` generated SDK from `describe()` + manifest/schema/docs search + `CodeRuntime`; capability-bound QuickJS-ng (MIT, pinned) with no ambient FS/network/std/os/timers; `code.search`/`code.execute` service methods and service-hosted MCP `search`/`execute`; every host call scoped/dynamically write-checked/nested-audited; queue-mode writes use the existing approval preview/enqueue path; legacy stdio has no execute; prototype is not a sandbox and retains a WASM/Deno hardening path | EV-77 (2026-12-07) | implemented |
| D-60 | Q-18/Q-19 quality items: integer Wilson 95% win-rate intervals, `low_sample_size` warnings below 400 matches, opt-in leave-one-card-out sensitivity per (card, deck) (capped, deterministic, explicitly not causal); tolerant project-wide ID index with duplicate ids, unresolved card/asset/template/deck/duel references, malformed-file findings, and id-based rename coverage; API/CLI/service adapters | EV-78 (2026-12-07) | implemented |
| D-61 | Phase 6 vault foundation: new `voyabon-vault` library and pinned libsodium 1.0.22 (ISC, autotools `ExternalProject`); Argon2id passphrase master keys, derived key IDs, project-KEK wrap/unwrap with project-context AAD, per-object DEKs, XChaCha20-Poly1305 secretstream in 64 KiB chunks, versioned object header binding context/key id/stream/size, move-only zeroized keys and crypto-shredding; no storage/service/sealed-project integration yet | EV-79 (2026-12-08) | implemented (foundation) |
| D-62 | Phase 6 vault persistence: canonical key-envelope JSON (format version, project id, passphrase salt/KDF params, master key id, wrapped project KEK as hex), `createKeyEnvelope`/`unlockProjectKey`, owner-only atomic file writes (`mkstemp` 0600, fsync, rename; missing dirs 0700), bounded `O_NOFOLLOW` reads, `writeSealedObject`/`readSealedObject`, and vault envelope/sealed-object fuzz targets; existing directories are validated but not chmod-ed; service/sealed-project integration remains | EV-80 (2026-12-08) | implemented (foundation) |
| D-63 | Gap register: the 2026 research findings are recorded in `documents/gap-register.md` as an unscheduled decision aid, not roadmap scope; Phase 6 integration is the current priority and Phase 8 remains deferred; no gap work starts before Phase 8 is activated; the consented dataset pipeline is a late G-25 candidate only | EV-81 (2026-12-08) | accepted; unscheduled; Phase 8a activated, gap work still unscheduled |
| D-64 | Phase 6 service integration: `VaultKeyHolder` service-held zeroized key, admin `vault.create|unlock|lock|status`, scoped `object.list|read|write|delete` over `.voyabon/objects` with 1 MiB text/hex content, canonical path policy, etag preconditions, approval-queued writes, passphrase redaction, and no vault/object exposure in code mode or MCP | EV-82 (2026-12-09) | implemented |
| D-65 | Phase 6 object history/diff/rotation: bounded 20-revision sealed history under `.voyabon/history`, read-by-etag, deterministic text-line + JSON-Pointer `object.diff`, delete-shreds-all-revisions, forced re-key cleanup, and `vault.rotate` master-key rewrap (project KEK unchanged); service version 1.5.0 | EV-83 (2026-12-09) | implemented |
| D-66 | Phase 6 recovery codes: optional `recovery` wrap in the key envelope (project KEK wrapped under a fresh random 256-bit key), one-time project-bound Crockford-base32 code (`VYB1-...`, 4-byte checksum) shown at `vault.create` (default on, opt-out), `vault.recover` unlocks and consumes the wrap, `vault.recovery` re-mints while unlocked, and `vault.rotate` preserves the wrap; recovery codes bypass Argon2id because they are high-entropy, service version 1.6.0 | EV-84 (2026-12-09) | implemented |
| D-67 | Phase 6 key hardening: best-effort page-level `sodium_mlock`/`sodium_munlock` on held master/project keys (move-safe, zeroize on reset), service start disables core dumps (`RLIMIT_CORE` 0, fails closed) and clears Linux dumpability, and `VaultKeyHolder` gains a configurable idle timeout (default 900000 ms, 0 disables) enforced by a watchdog thread that zeroizes the key and audits `vault.lock`/`idle-timeout`; `vault.status` reports `key_mlocked`, `idle_timeout_ms`, `idle_remaining_ms`, and `last_lock_reason`; service version 1.7.0 | EV-85 (2026-12-09) | implemented |
| D-68 | Phase 6 sealed-project opt-in/migration: `project.sealStatus|seal|unseal` (status read; seal/unseal admin), Git-visible `sealed/objects` ciphertext plus canonical `sealed/manifest.json` (sorted paths, plaintext/sealed hashes, caps 4096 files / 64 MiB per file / 512 MiB total, no symlinks), AAD domain `seal-v1`; while unlocked the service serves the typed API from a 0700/0600 `.voyabon/worktree` and reseals changed files after every successful write; lock/idle/shutdown/start remove the tree; `vault.create` refuses while sealed; `DispatchContext.apiRoot` separates document paths from vault/audit paths; service version 1.8.0 | EV-86 (2026-12-10) | implemented |
| D-69 | Phase 6 project-KEK rotation and views: `vault.rotateProject` generates a new project KEK and header-only rewraps objects/history/sealed documents, refreshes manifest sealed hashes, mints a fresh recovery code, and uses a 0600 journal for in-process rollback or next-unlock completion; `object.view`/`project.view` return code-like pretty JSON, canonical JSON, inferred schema, and line/column diagnostics; `project.list|read|diff` expose project documents; `voyabon diff` and `voyabon export --plaintext` are scoped CLI adapters; service version 1.9.0 | EV-87 (2026-12-10) | implemented |
| D-70 | Phase 6 completion: optional 2-of-3 Shamir recovery shares split the one-time recovery key (project-bound `VYS1-...` shares, threshold/index metadata, checksum; any two reconstruct, duplicate/mixed/tampered/wrong-project shares fail, one-shot consumption, rotation preserves share mode); isolated-service deployment guidance (container/VM or separate user plus a mediated transport; same-UID limits) and the metadata-leakage policy (plaintext manifest accepted for Git review, encrypted manifest not implemented) are documented; service version 1.10.0 | EV-88 (2026-12-11) | implemented |
| D-71 | Phase 7.1/7.2 collaboration primitives: deterministic three-way JSON merge (`mergeJsonDocuments`, read-only `project.mergePreview`, `voyabon merge` local/service modes) and advisory persistent asset reservations (`asset.lock|unlock|lockStatus`, `.voyabon/asset-locks.json` 0600 + flock, stale-owner takeover, admin force-unlock, enforcement on `asset.update|reimport|delete` before preview and at dispatch, queued approvals use the submitting token identity, lock methods never queued); merge is read-only and applying a merged document still uses `expectedEtag`; service version 1.11.0 | EV-90 (2026-12-11) | implemented (7.1/7.2) |
| D-72 | Phase 7.3 document history is audit-backed and content-free: document writes add `change`, `document`/`asset`, `etag`, `token_role`, and `approval_id` to the existing audit line; approval entries persist the same fields so enqueue/execution lines link; `project.history` filters a bounded 8 MiB tail window (limit 1..500, `before` paging, `truncated`, skipped malformed lines) and computes `previous_etag`; it works for sealed projects and while the vault is locked because it never stores or returns content; `voyabon history` supports local audit reads and scoped service mode; content diffs stay in `project.diff`/`object.diff`/approval previews; service version 1.12.0 | EV-91 (2026-12-11) | implemented (7.3) |
| D-73 | Phase 7.4 durable role handoffs: `handoff.create|list|get|accept|decline|complete|cancel` target a card/deck/template/asset by kind/id at a role; `.voyabon/handoffs.json` is 0600, flock-guarded, 4 MiB/4096 entries, deterministic `hnd_<n>` ids, no timestamps; one open handoff per target, terminal entries pruned oldest-first; matching-role tokens accept/decline, the assignee completes, creators cancel pending, admins cancel any open handoff and can `force` cross-role decisions; handoffs are advisory and never lock assets, grant scopes, or bypass approvals; mutation audit lines carry `change: "handoff"`, the target document/asset, and `handoff_id`, appear in `project.history`, and are excluded from the etag chain; methods do not require project data, so they work sealed/locked; `voyabon handoff` is the CLI adapter; service version 1.13.0 | EV-92 (2026-12-12) | implemented (7.4) |
| D-74 | Phase 10 documentation/onboarding (originally numbered Phase 9 by EV-93): docs-only phase queued after Phase 9's cross-platform distribution, Phase 8a's renderer/editor integration, and a presentable GUI/viewport; hybrid Godot-style quick start/visuals/community with Unreal-style source-build/platform/branch/licensing/contribution detail; README rewrite, real renderer-era screenshots/GIF, TOC, status/platform/maturity, feature highlights, docs map, build/test/install, limitations/troubleshooting, `CONTRIBUTING.md`/`SECURITY.md`/`SUPPORT.md` (`CODE_OF_CONDUCT.md` only if contributions open), clean-checkout command/link verification; no mockups, runtime/API changes, docs site, or second mutation path | EV-93 (2026-12-12); renumbered by EV-97 | queued; not activated; depends on Phase 9 and Phase 8a |
| D-75 | Phase 7 completion and Git-plus-API review guide: `documents/collaboration.md` documents ETag write discipline, deterministic three-way merge previews and applying clean results, advisory asset reservations, content-free history and content diffs, queue-mode approvals, durable role handoffs, plaintext/sealed Git practices, troubleshooting, and the honest limits; no code, service version, schema, dependency, or mutation-path change; Phase 7 closes with the guide | EV-94 (2026-12-12) | implemented; Phase 7 complete |
| D-76 | Phase 8a activation: game content only (ImGui stays editor UI); desktop/WSL first with the GLES3/bgfx decision at M8.5; tier 0/1 lighting first; sprite/atlas paths in M8.1; offscreen-to-ImGui first. M8.0 adds the diagnostic `voyabon-render2d-spike` (SDL_GPU device/swapchain, offscreen RGBA8 target, ImGui SDL_GPU3 nearest composite, probe/frames/verify); the render2d library starts at M8.1 and Phase 8b stays deferred | EV-95 (2026-12-12) | activated; M8.0 delivered on WSL software Vulkan; hardware-GPU run pending |
| D-77 | Phase 8a M8.1 headless core: new SDL-free `voyabon-render2d` library with `Vec2`/`Rect`/`Color`/`Mat3`, flat `DrawList`, `Camera2D` (virtual viewport, zoom, rotation, pixel-perfect snap, world AABB), atlas page/region metadata with half-texel UV inset, stable painter's-order sort `(layer, order, ySortDepth)` plus camera/AABB culling, CPU quad batcher (4 vertices/6 indices, 32-bit indices), `NullDevice` frame capture with FNV-1a snapshots, and `Renderer2D`; texture/material/blend are batch-break keys, not reorder keys; text is a batch barrier until M8.2; atlases live under `sprites/`, `atlases/`, and `animations/`; 26 headless tests, 1,000 sprites in one batch | EV-96 (2026-12-12) | implemented |
| D-78 | Phase 9 cross-platform builds and distribution: Windows x64 first (MSVC 14.51+/VS 2026 authoritative, clang-cl 21 + xwin for WSL-local, Windows 10 1809+, static `/MT`, prebuilt libsodium; `voyabon-mcp` + engine first, then service/vault, then CLI/GUI); SteamOS via pinned steamrt4 SDK and Steam Linux Runtime 4.0; macOS arm64/macOS 14+/Xcode 27 with ad-hoc signing; major Linux via manylinux_2_28; ChromeOS via Crostini now/Android later; public-repo GitHub Actions (free standard runners) supersedes EV-27; internal `voyabon-platform` layer; same-architecture cross-OS determinism (cross-arch remains Q-08). Documentation/onboarding renumbered Phase 10 (EV-93); M8.2-M8.5 paused while Phase 9 runs | EV-97 (2026-12-12) | in progress: P9.0 delivered (EV-98); P9.1 complete (EV-101); P9.2 complete (EV-103); P9.3 complete (EV-104/EV-105); hosted non-Windows matrix and macOS/SteamOS/manylinux pending |
| D-79 | Phase 9 P9.0 foundation: dependency-free internal `voyabon-platform` (platform error, RAII file lock, bounded regular-file reads with symlink rejection, atomic owner-only writes, private directories, OS randomness, process id, memory locking/core-dump policy, binary/UTF-8 standard streams, UTF-8 paths/argv, detached spawn, local sockets, user/runtime directories); POSIX implementation tested, Windows source present but unverified; vault storage and service file stores/locks/state dirs migrated; GUI editor spawn and CLI/MCP/service/GUI argv migrated; CMake 3.24 + presets + xwin toolchain; imported libsodium target with `VOYABON_SODIUM_ROOT` non-Unix fallback; explicit `Threads::Threads`; replay JSONL binary mode; LLP64-safe from_chars parsing; portable CMake gates and Windows test guards. ACLs and the service Winsock transport remain P9.2; Windows shell-adapter/install gates and real platform builds remain | EV-98 (2026-12-12) | implemented foundation |
| D-80 | Phase 9 P9.1 Windows engine/MCP gate: the MSVC flags come from `add_compile_options` (`/utf-8`, `/Zc:__cplusplus`) instead of replacing `CMAKE_CXX_FLAGS`, preserving `/EHsc`; native MSVC 14.52 + Ninja builds the engine/MCP subset and passes 29/29 Windows tests; UTF-8 file-URI/platform path conversion (`pathFromGenericUtf8`) fixes drive-letter URIs; MCP audit records append/close per line so Windows can remove project trees; fixed-seed MCP simulation/check output is byte-identical between Linux x86_64 and Windows x64. Hosted CI, the full Windows service/CLI/GUI preset, and the other platforms remain P9.2-P9.8 | EV-100 (2026-12-13) | engine/MCP verified locally; Windows is not yet a supported release platform |
| D-81 | Phase 9 P9.1 closeout: this repository uses Git's SHA-256 object format, and `actions/checkout` initializes SHA-1 then cannot fetch the 64-character commit id; the Windows workflow uses `git clone --depth 1`, `git fetch origin "$GITHUB_REF"`, and `git checkout FETCH_HEAD` instead. The promoted `windows-engine.yml` runs on `main` pushes and pull requests with per-ref concurrency and passed 29/29 in hosted CI on `windows-2025-vs2026` (MSVC 14.52, 432 build steps, 2.17 s ctest). P9.1 closes; the Windows service/CLI/GUI and other platforms remain P9.2-P9.8 | EV-101 (2026-12-13) | P9.1 complete; hosted engine/MCP gate active |
| D-82 | Phase 9 P9.2 stage 1: `VOYABON_BUILD_VAULT` is independent of `VOYABON_BUILD_SERVICE` so the Windows vault can be verified before the POSIX transport; the hidden engine preset disables both, and `windows-vault-msvc-release` enables the vault only. A clean Windows configure fetches the pinned `libsodium-1.0.22-msvc.zip` (SHA-256 `3e03a726...`), links `x64/Release/v143/static` with `SODIUM_STATIC`, and keeps `VOYABON_SODIUM_ROOT` as the MinGW/offline override. `voyabon-platform` creates private files/directories/lock files with a protected DACL containing one full-control ACE for the current user (inheritance flags for directories), so no inherited-permission window exists. The vault preset passes 30/30 natively and the hosted `windows-vault` job is green (run 49118803176 at `703caf3`); the platform/vault tests assert the ACL on created directories, lock files, envelopes, sealed objects, and atomic replacements. The service transport, reparse containment, and core-dump policy remain | EV-102 (2026-12-13) | P9.2 stage 1 complete (native + hosted); Windows is not yet a supported release platform |
| D-83 | Phase 9 P9.2 stage 2: `voyabon-platform` gains loopback `TcpListener`, TCP connect with bounded timeout, readable-wait/send-timeout/shutdown, owner-only `FileAppender`, case-insensitive `pathIsWithin`, and local socket path inspection/removal. The service, client, and MCP HTTP server use the platform transport (AF_UNIX or loopback TCP) with no new service-level `#ifdef _WIN32`; Windows `sun_path` is UTF-8 (non-ASCII endpoint test) and bound sockets receive a protected DACL. Audit storage uses the appender; sealed worktrees use `ensurePrivateDirectory`; containment uses weakly-canonical paths plus `pathIsWithin`; the idle watchdog removes plaintext before reporting the key locked. `ProcessHardening.bestEffort` suppresses WER UI and is reported as `dump_policy_best_effort` because Windows dump collection remains system policy. `windows-service-msvc-release` passes 44/44 natively (service, vault-service, project-seal, asset-locks, document-history, handoff, merge, code, security, mcp-http) and the hosted service job is green (run 49148009631 at `5ac85cc`) | EV-103 (2026-12-13) | P9.2 complete (native + hosted); CLI/GUI completed by EV-104 |
| D-84 | Phase 9 P9.3 Windows CLI/GUI/packaging: the full `windows-msvc-release` preset builds core/duel/replay/balance/dsl/lsp/skills/eval/code/agent/api/editor/mcp/vault/service/CLI/GUI. The GUI is a Windows GUI-subsystem binary driven by SDL3's header-only `SDL_main` (`WIN32_EXECUTABLE`), and both CLI and GUI embed a shared manifest (per-monitor-v2 DPI, long-path awareness, UTF-8 active code page, Win10/11 supportedOS) through `/MANIFESTINPUT`; release PDBs are generated and installed. `spawnDetached` on Windows now runs `cmd.exe /c` hidden for POSIX shell-contract parity, editor quoting is conditional, the editor config uses `userConfigDirectory`, `popen`/CRLF test portability is fixed, and CPack emits ZIP plus NSIS when `makensis` is present. The new `cmake/verify-windows-package.cmake` gate installs, runs the installed CLI/`check`, GUI `--smoke`, and MCP help, verifies PDBs, and checks ZIP/NSIS output. Native MSVC 14.52.37025 + CMake 4.4.4 + Ninja on Windows 11 passes 54/54 ctest (four POSIX-only CLI shell gates skipped), a non-ASCII project path passes CLI check and GUI smoke, and ZIP/NSIS package generation succeeds (32 MiB/21 MiB); Linux remains 58/58. The hosted `windows-full` job is green in run 49165253187 at `f5d968b` (11m41s) | EV-104 (2026-12-13); hosted confirmation EV-105 | P9.3 complete (native + hosted); Windows release support awaits the remaining Phase 9 targets |
| D-85 | Phase 9 P9.4 start: pin `registry.gitlab.steamos.cloud/steamrt/steamrt4/sdk:4.0.20261110.268882`, add `verify-steamrt4.sh` (mount `/src`, run the `steamrt4-release` preset, ctest; docker/podman plus Docker Desktop `docker.exe` fallback) and `.github/workflows/linux-steamrt4.yml`. Fix a clean-configure blocker: the libsodium autotools `ExternalProject` archive is no longer required at configure time (imported include directory created up front; `voyabon-vault` depends on the external target). Host `steamrt4-release` clean configure/build/ctest passes 58/58; the hosted SDK container gate is green in run 49174908945 (8m47s, 58/58, SDL Wayland/X11/Vulkan asserted), while Deck/Machine/display verification is pending. SteamOS packaging/launch/SLR4/Flatpak/arm64 notes are in `platforms.md` | EV-106 (2026-12-13); hosted confirmation EV-107 | P9.4 build gate complete (native + hosted); hardware/display verification pending |

## Current project status

- **v1.0.0 baseline:** shipped and verified. `ctest` 16/16 green (194 GoogleTest cases), sanitizer
  and determinism gates green, `format-check` and `verify-install.sh` green.
- **Post-v1.0 Phase 1:** complete (EV-59). Typed `voyabon-api` services, content-hash ETags, schema
  manifest, atomic writes; headless `voyabon-editor` document/command stack; MCP/CLI adapters.
- **Post-v1.0 Phase 2:** complete (EV-60). ImGui docking branch pinned; dockable role workspaces,
  document tabs, project/preview/inspector/diagnostics/console panels (Assets and AI Ops started as
  placeholders); card/deck editor saves go through the API. Suite was 19/19 ctest (213 cases).
- **Post-v1.0 Phase 3:** complete (EV-61/EV-62/EV-63/EV-64). Asset pipeline, Art browser,
  template model/API/editor, card visual bindings, runtime fonts, nine-slice, composed editor/duel
  previews, full per-card overrides, asset/template MCP tools, CLI template commands, and a headless
  ImGui pointer-interaction test. Suite was 26/26 ctest (244 GoogleTest cases).
- **Post-v1.0 Phase 4:** complete (EV-65/EV-66). Headless `voyabon-balance` deck analysis/reports/
  deltas/matchups, Design workspace deck search + mana curve + background Balance panel, replay
  viewer with two-run comparison, `voyabon balance`/`voyabon matchup`, deterministic report exports,
  and headless/API/CLI tests. Suite is 29/29 ctest (269 GoogleTest cases).
- **Post-v1.0 Phase 5 P5.1:** complete (EV-67). `voyabon-service` UDS/loopback JSON-RPC, tokens/
  scopes/roles, deterministic audit, path policy, caps.
- **Post-v1.0 Phase 5 P5.2:** complete (EV-69). Persistent approval queue with read-only structured
  previews, stale re-review, exactly-once decisions, owner-revocation handling, restart recovery,
  `approval.*` service methods, `voyabon approval` CLI, dynamic write scope checks, and audit
  `approval_id`.
- **Post-v1.0 Phase 5 P5.3:** complete (EV-73). Dual-era MCP: legacy stdio plus modern
  `2026-07-28` discovery/tools/resources/prompts over loopback HTTP hosted by the service;
  Bearer→scope/approval/audit mapping; deterministic lists/caching hints; docs/examples roots.
  Q-14 lands with replay format v3 per-tick checksums, `verifyReplayChecksums`/`compareReplays`,
  `voyabon replay-verify|replay-diff`, and MCP `diagnose_replay`. New `voyabon-mcp-http` gate.
- **Post-v1.0 Phase 5 P5.4:** complete (EV-74). New `voyabon-lsp` library and `voyabon lsp` stdio
  language server (compiler-backed diagnostics, hover, completion, unsaved-buffer project checks);
  the Code workspace adds external-editor launch, project tree, DSL diagnostics, schema/API explorer,
  background deterministic simulation, activity log, and clipboard gate shortcuts. New
  `voyabon-lsp`, `voyabon-lsp-stdio`, and `voyabon-code-workspace` gates.
- **Post-v1.0 Phase 5 P5.5:** complete (EV-75/EV-76). `voyabon-skills` parser/discovery,
  five shipped skills with references, MCP `list_skills`/`get_skill`, `voyabon://skills/...`
  resources, `voyabon skills` CLI, `voyabon eval` transcript harness with a held-out gate, and the
  AI Ops control plane (service/token status, approvals/diffs, audit, skills, evals).
- **Post-v1.0 Phase 5 P5.6:** complete (EV-77). `voyabon-code` generated SDK/TypeScript/search and
  capability-bound QuickJS-ng runtime; service `code.search`/`code.execute` with nested
  scope/write checks, audit, and approval queuing; modern MCP `search`/`execute` on the service
  surface; CLI `code search|sdk|run`; new `voyabon-code`, `voyabon-code-cli`, and
  `voyabon-service-code` gates. Suite was 45/45 ctest (427 GoogleTest cases at P5.6).
- **Post-Phase 5 quality items:** complete (EV-78). Balance reports carry Wilson 95% win-rate
  intervals and `low_sample_size` warnings; `runCardSensitivity`/`voyabon sensitivity` run
  leave-one-card-out variants; `Client::projectIndex`/`voyabon index` scan the whole project for
  duplicate ids, unresolved references, and malformed files. Service methods: `project.index`,
  `simulation.sensitivity`.
- **Phase 6 progress:** complete (EV-79/EV-80/EV-82/EV-83/EV-84/EV-85/EV-86/EV-87/EV-88).
  `voyabon-vault` static library +
  tests; pinned libsodium 1.0.22 builds through a local autotools `ExternalProject`. Implemented:
  Argon2id master keys with derived key IDs, project-KEK wrap/unwrap with project-context AAD,
  per-object DEKs, XChaCha20-Poly1305 secretstream in 64 KiB chunks, versioned header binding
  project/path/version/key ID/stream/size, move-only zeroized keys, crypto-shredding, canonical
  key-envelope JSON with passphrase unlock, owner-only atomic sealed-object file I/O with bounded
  reads and fuzz targets, master-key rotation, page-level key mlock, core-dump/process hardening,
  the service-held `VaultKeyHolder` with idle auto-lock, admin
  `vault.create|unlock|recover|recovery|recoveryShamir|rotate|rotateProject|lock|status`, scoped
  `object.list|read|view|write|delete|history|diff`, bounded 20-revision sealed history, text/JSON
  diff, delete-shredding, forced re-key cleanup, one-time project-bound recovery codes and 2-of-3
  Shamir shares (create/mint/consume, preserved across passphrase rotation), opt-in sealed projects
  (`project.sealStatus|seal|unseal`, Git-visible `sealed/` ciphertext, service-owned
  `.voyabon/worktree`, write-through reseal, unseal verification), project-KEK rotation with journal
  recovery, code-like object/project views, `voyabon diff`/`export --plaintext`, isolated-service
  deployment guidance, and the metadata-leakage policy. Suite is 58/58 ctest on Linux
  (554 GoogleTest cases) and 54/54 on Windows (four POSIX-only CLI shell gates skipped).
- **Phase 7:** complete (EV-90/EV-91/EV-92/EV-94). 7.1 adds `mergeJsonDocuments`
  (deterministic
  three-way JSON merge with JSON Pointer conflicts), the read-only `project.mergePreview` service
  method for sealed/plaintext documents, and local/service `voyabon merge` adapters. 7.2 adds
  advisory `asset.lock|unlock|lockStatus` reservations under `.voyabon/asset-locks.json` (0600,
  flock-guarded, stale-owner takeover, admin force-unlock), enforced on `asset.update|reimport|delete`
  before preview and at dispatch; queued approvals use the submitting token identity, and lock
  operations are never queued. 7.3 adds content-free change metadata to audit lines and approval
  entries plus the bounded `project.history` timeline and `voyabon history` adapters (actor/role,
  action, document/asset, etag chain, approval links; works sealed/locked). 7.4 adds durable
  role-targeted handoffs under `.voyabon/handoffs.json` (`handoff.*`, `voyabon handoff`) with
  accept/decline/complete/cancel, admin force, audit/`handoff_id` history links, and sealed/locked
  coverage; handoffs are advisory and do not lock assets or bypass approvals. EV-94 closes Phase 7
  with the Git-plus-API review guide in [`documents/collaboration.md`](documents/collaboration.md).
- **Phase 8a:** activated 2026-12-12 (EV-95); M8.0 and M8.1 delivered. `src/render2d` adds the
  diagnostic `voyabon-render2d-spike` (SDL_GPU device/swapchain, 480x270 RGBA8 offscreen target,
  ImGui SDL_GPU3 nearest composite, `--probe`/`--frames`/`--verify` pixel readback), verified on WSL
  llvmpipe software Vulkan. The SDL-free `voyabon-render2d` library adds `DrawList`, `Camera2D`,
  atlas metadata/UV insets, stable sort/cull, CPU quad batching, `NullDevice`, `Renderer2D`, and 26
  deterministic tests (1,000 sprites in one batch; pinned FNV snapshots). The pixel/paper renderers,
  SDL_GPU backend, editor migration, mobile path, and Phase 8b do not exist; a hardware-GPU run is
  still pending. M8.2-M8.5 are paused while Phase 9 (cross-platform builds and distribution) runs.
- **Gap register:** added 2026-12-08 (EV-81). [`documents/gap-register.md`](documents/gap-register.md)
  records unplanned gaps (multiplayer, card-game interaction depth, runtime UI, save/meta,
  localization, plugin/store, consented datasets, polish) with evidence and dispositions. None are
  scheduled; Phase 6 and Phase 7 are complete, Phase 8a is activated (M8.0/M8.1 delivered), and
  Phase 8b remains deferred; Phase 9 cross-platform builds and distribution has started P9.0
  (EV-98), and Phase 10 documentation/onboarding is queued (EV-93).
- **Post-v1.0 direction:** decided (EV-55/EV-56/EV-57). Card-game engine first; typed API primary;
  MCP curated compatibility; multi-role dockable editor; asset/card-visual pipeline; secure object
  store for sealed projects; general 2D deferred to the final phase.
- **2026 research review:** applied (EV-70/EV-71/EV-72). MCP dual-era plan, LSP-first Code workspace,
  AI context/teaching layer + Agent Skills, server-side code mode with a capability-bound runtime,
  vault envelope encryption/crypto-shredding, renderer corrections, and architecture refinements.
  [`documents/ai-context.md`](documents/ai-context.md), `AGENTS.md`, and `llms.txt` are new.
- **Phase 8 plan:** recorded (EV-68; [`documents/2d-renderer.md`](documents/2d-renderer.md)) and
  validated/corrected by EV-70; **Phase 8a activated** by EV-95. M8.0's SDL_GPU/ImGui spike and
  M8.1's headless `voyabon-render2d` library exist; M8.2-M8.5 do not. Phase 8b remains deferred.
- **Phase 9 plan:** recorded (EV-97); P9.0 delivered (EV-98), P9.1 complete
  (EV-99/EV-100/EV-101), and P9.2 is complete (EV-102). Windows x64
  (MSVC 14.51+/VS 2026, clang-cl 19+ (20 tested) + xwin for WSL-local, Windows 10 1809+, static
  `/MT`, prebuilt libsodium; `voyabon-mcp` + engine first, then service/vault, then CLI/GUI), SteamOS
  via pinned steamrt4/SLR 4.0, macOS arm64/macOS 14+/Xcode 27, major Linux via manylinux_2_28,
  ChromeOS Crostini, public-repo GitHub Actions, and the internal `voyabon-platform` layer. Delivered
  in P9.0: platform library + tests, CMake 3.24/presets/xwin toolchain, prebuilt-libsodium path,
  vault/service file-lock migrations, binary JSONL/stdio, UTF-8 argv reconstruction, detached
  spawn, local-socket primitives, user/runtime directories, LLP64-safe CLI parsing, Windows test
  guards, and portable CMake gate scripts (`cmake/verify*.cmake`). Delivered in P9.1 (complete):
  engine-only component options/presets, portable Wilson interval, a green clang-cl 20 + xwin
  engine/MCP cross-build, a native MSVC 14.52 engine/MCP build with 29/29 Windows tests, a promoted
  hosted `windows-2025` engine/MCP workflow with 29/29 tests and a plain-clone checkout for this
  SHA-256 repository, and a byte-identical fixed-seed MCP comparison against Linux x86_64.
  Delivered in P9.2: a separate `VOYABON_BUILD_VAULT` component, the pinned libsodium MSVC
  x64 archive, protected owner-only DACLs for Windows private paths, and a native `windows-vault`
  gate with 30/30 tests; then the `voyabon-platform` TCP/listener/appender/containment additions,
  the Windows AF_UNIX/TCP service transport, Windows MCP HTTP, audit storage via the appender,
  reparse-safe containment, and a 44/44 native `windows-service` gate. The hosted vault job is green
  alongside the engine/MCP job; the hosted service job is green. P9.3 adds the full Windows
  CLI/GUI build (GUI-subsystem SDL_main, shared manifest, release PDBs) with 54/54 native tests
  and a ZIP/NSIS package gate; the hosted `windows-full` job is green in run 49165253187 at
  `f5d968b`, and macOS/SteamOS/manylinux builds are not verified. Details in
  [`documents/platforms.md`](documents/platforms.md).
- **Phase 10 plan:** recorded (EV-93); docs-only README/onboarding rewrite queued after Phase 9's
  cross-platform distribution and Phase 8a's renderer/editor integration with a presentable
  GUI/viewport. It uses real renderer-era screenshots, Godot-style quick starts/visuals, and
  Unreal-style source-build/platform/branch/licensing detail; `CONTRIBUTING.md`, `SECURITY.md`, and
  `SUPPORT.md` are deliverables.
- **Current phase:** Phase 9 (cross-platform builds and distribution) P9.0 is delivered (EV-98),
  P9.1 is complete (EV-99/EV-100/EV-101), P9.2 is complete (EV-102/EV-103), and P9.3 is complete
  natively and in hosted CI (EV-104/EV-105) with the full Windows CLI/GUI/package gate; P9.4's
  pinned SteamRT4 container gate is green in hosted run 49174908945 (58/58), with SteamOS hardware
  verification pending. Phase 8a is activated
  (EV-95) with M8.0 delivered on WSL software
  Vulkan and M8.1's headless renderer core delivered (EV-96), but M8.2-M8.5 are paused while Phase 9
  runs; hardware-GPU verification is still pending. P9.0 delivered the `voyabon-platform` library,
  CMake presets/toolchain, prebuilt-libsodium path, vault/service file/lock migrations, binary
  JSONL/stdio, UTF-8 argv, detached spawn, local-socket primitives, user/runtime directories,
  LLP64-safe parsing, and portable CMake gates. P9.1 added engine-only component options/presets, a
  portable Wilson interval, a green clang-cl 20 + xwin cross-build, a native MSVC 14.52 engine/MCP
  build with 29/29 Windows tests, a promoted hosted `windows-2025` engine/MCP workflow with 29/29
  tests, and a byte-identical fixed-seed MCP comparison with Linux x86_64. P9.2 added the
  independent vault component, pinned libsodium MSVC archive, owner-only ACL layer, and a 30/30
  native vault gate (hosted green), then the platform TCP/appender/containment primitives, the
  Windows service transport, MCP HTTP, audit appender, and a 44/44 native service gate (hosted green). P9.3 adds
  the full Windows CLI/GUI build, GUI-subsystem SDL_main entry point, shared DPI/long-path/UTF-8
  manifest, release PDBs, 54/54 native tests, and a ZIP/NSIS install/package gate; the hosted
  `windows-full` job is green (run 49165253187 at `f5d968b`), while macOS/SteamOS/manylinux builds
  are not verified. Phase 7
  (asynchronous collaboration) is complete: 7.1 JSON merge preview, 7.2 asset reservations, 7.3
  document history, 7.4 role handoffs, and the Git-plus-API review guide
  (EV-90/EV-91/EV-92/EV-94). Phase 6 is complete
  (vault crypto/persistence, service-held key, sealed object APIs, history/diff, master-key and
  project-KEK rotation, recovery codes and 2-of-3 Shamir shares, key hardening, sealed-project
  opt-in/migration, code-like views, diff/export, isolated-service guidance, and metadata policy),
  and Phase 5 is complete (P5.1-P5.6); external remote MCP is P5.7 (deferred). Phase 8b remains
  deferred until the renderer work resumes. Phase 10 documentation/onboarding is queued (EV-93).
- **Known defects:** Q-08 (cross-architecture determinism), Q-16
  (external remote MCP/OAuth), Q-20 (code mode is a prototype, not a sandbox; hardened runtime
  deferred); Q-06 (the promoted Windows engine/MCP workflow is green; the hosted Linux/macOS/
  SteamOS matrix and the local gate remain authoritative elsewhere); Q-13 records the partially
  started Phase 8a (M8.0 spike plus M8.1 headless core; pixel renderer/runtime pending, M8.2-M8.5
  paused during Phase 9); Q-21 records the in-progress cross-platform port (P9.1 engine/MCP native
  and hosted Windows gates green, the P9.2 Windows vault and hosted service gates green, and the
  P9.3 full Windows CLI/GUI build and package gate green natively and hosted; macOS/SteamOS/manylinux
  remain);
  Q-22 records the platform-specific service/vault limits. Q-12/Q-17 are
  closed (Phase 6 complete, EV-88) with documented same-UID and metadata limits; Q-18/Q-19 are
  closed (EV-78). See `documents/known-issues.md`.
- **Targets (nineteen modules / twenty-one production CMake targets, plus the diagnostic
  `voyabon-render2d-spike`):** voyabon-platform, voyabon-core, voyabon-duel,
  voyabon-replay, voyabon-balance, voyabon-vault, voyabon-dsl, voyabon-lsp, voyabon-skills,
  voyabon-eval, voyabon-code, voyabon-agent, voyabon-api, voyabon-editor, voyabon-render2d,
  voyabon-mcp
  (+ executable), voyabon-service (+ executable), voyabon-cli, voyabon-gui. `voyabon-quickjs`
  and libsodium are third-party static libraries, not modules. stb is an interface dependency of
  voyabon-api. Planned targets: runtime and player; the SDL_GPU backend is a render2d source file,
  not a separate target.

## Glossary

- **AI-native IDE** - an IDE designed for programmatic AI control as a first-class citizen.
- **MCP** - Model Context Protocol; open standard for AI <-> tool integration.
- **ECS** - Entity-Component-System; data-oriented architecture (not yet used - flat structs).
- **Fixed-step loop** - simulation advances in discrete ticks, not wall-clock frames.
- **Rules-engine-first** - a game layer exposes legal actions + apply-move, with no UI/rendering
  coupled in. The duel layer is the current engine; `core` is the deterministic library (EV-43).
- **Headless** - core run without a graphical client.
- **Build-play-read-fix loop** - author/compile -> validate -> run -> read diagnostics -> fix
  (`voyabon check`).
- **Q16.16** - fixed-point: 16 integer bits + 16 fractional bits, integer-backed.
- **DSL** - the card authoring syntax (damage/heal/draw, self/enemy targets) compiled to canonical JSON.
- **LSP** - Language Server Protocol. `voyabon lsp` serves DSL diagnostics, hover, and completion
  over stdio using Content-Length framed JSON-RPC; diagnostics come from the same compiler as the
  CLI and GUI, including unsaved-buffer project checks.
- **Agent Skill** - a directory with `SKILL.md` frontmatter/instructions and optional references,
  discovered from project > docs > cwd > install roots; read-only teaching content, never authority.
- **Eval harness** - `voyabon eval` validates recorded transcripts against MCP schemas and task
  expectations, including held-out tasks; it does not call a model or execute tools.
- **Code workspace** - the coder role workspace: external-editor launch, plaintext project tree,
  saved-tree DSL diagnostics, schema/API explorer, deterministic simulation controls, bounded
  activity log, and clipboard gate shortcuts. It is a read-only control plane over the typed API;
  there is no embedded editor and no second mutation path.
- **Mana curve** - per-turn mana ramp (`starting_mana + (turn-1) * mana_per_turn`, capped by
  `mana_cap`) that gates which cards are playable each turn; also the quantity-weighted deck cost
  histogram in `voyabon-balance`.
- **Balance report** - deterministic aggregate of a mass simulation (winner/reason distributions,
  per-player/card stats, average ticks) with signed baseline deltas; report format version 1.
- **Matchup matrix** - seat-balanced deck-pair win-rate table from running both orientations of each
  unordered pair; mirror cells are optional and excluded from per-deck rates.
- **Replay viewer** - read-only headless model that lists JSONL matches, seeks/steps ticks, and
  compares primary/comparison states; it never mutates project state.
- **State checksum** - FNV-1a 64 of canonical `DuelState` JSON, recorded at the initial state, each
  action's post-state, each checkpoint, and the final state in replay format v3.
- **Replay diagnosis** - `verifyReplayChecksums` (stale/tampered tick) and `compareReplays` (first
  divergent action/state/length tick with both states and actions); exposed as `diagnose_replay`,
  `voyabon replay-verify`, and `voyabon replay-diff`.
- **MCP HTTP endpoint** - opt-in `voyabon-service --mcp-http` loopback `POST /mcp` modern
  `2026-07-28` surface with Bearer→token scopes, approvals, and audit; JSON responses, no sessions
  or SSE (P5.3).
- **CardView** - draw-list viewport widget for one hand card (cost badge, effect/target lines,
  status footer); it reports clicks back to the viewport boundary and never mutates state (EV-48).
- **Asset sidecar** - the authoritative `<file>.meta.json` next to an imported asset binary; stores
  the stable id, kind, content hash, dimensions, provenance, license, and tags. References use ids.
- **Thumbnail cache** - derived PNGs under `assets/.cache/thumbnails/`; deterministic, Git-ignored,
  and regenerable from the asset and its metadata.
- **Typed API** - the implemented single service layer (`voyabon-api`) for typed project/card/deck/
  asset/template/simulation/authoring/check operations; all clients use it.
- **AI context/teaching layer** - the implemented API/MCP surface that teaches architecture, card
  design, and engineering through progressive disclosure, resources/prompts, skills, diagnostics,
  and evals; no fine-tuning (EV-71, [`documents/ai-context.md`](documents/ai-context.md)).
- **Agent Skills** - the open `SKILL.md` format: metadata, instructions, references, and optional
  scripts loaded progressively; skills are instructions, not capability grants.
- **Dual-era MCP** - serving the legacy initialize-based protocol and the modern stateless
  `2026-07-28` protocol concurrently; Voyabon keeps legacy stdio and serves the modern
  subset locally over stdio and service HTTP (P5.3).
- **Code mode** - a server-side `search`/`execute` surface where the model writes a short script
  against a generated SDK instead of making one tool call per step. P5.6 adds `voyabon-code`, the
  `code.search`/`code.execute` service methods, and service-hosted MCP `search`/`execute`. It is not
  a sandbox; exposed functions are the boundary, and scopes/approvals/audit are enforced on every
  host call.
- **Crypto-shredding** - deleting the per-object DEK (or project KEK) to make ciphertext
  unrecoverable; the deletion model for sealed objects (EV-72). Service `object.delete` removes the
  sealed object and every history revision; a forced re-key removes all prior ciphertext.
- **Recovery code** - a one-time, project-bound `VYB1-...` Crockford-base32 secret carrying a random
  256-bit key plus a checksum. It unlocks the project KEK through an optional wrap in the key
  envelope; `vault.recover` consumes the wrap, and `vault.recovery` mints a replacement while
  unlocked (EV-84).
- **Recovery share** - a `VYS1-...` Crockford-base32 fragment of the random recovery key, split 2-of-3
  with Shamir secret sharing and carrying threshold/index/project-bound checksum metadata. Any two
  shares reconstruct the recovery key; one reveals nothing; `vault.recover` consumes the wrap and
  `vault.rotateProject` re-mints the set (EV-88).
- **Service** - the authenticated local `voyabon-service` process. It binds one project to a
  Unix socket (or loopback TCP), authenticates tokens, enforces `read`/`write`/`simulate`/`admin`
  scopes, confines path parameters, holds the unlocked vault key in memory, and appends every call
  to `.voyabon/audit.jsonl`.
- **Scope** - a token capability. Scopes are independent; `admin` does not imply `read`.
- **Audit record** - one deterministic JSONL line with sequence, client, token id/name, method,
  required scopes, decision, outcome, error code, and a params hash. No timestamps or secrets.
- **AI Ops** - the human review/control plane over the authenticated service: connection/token
  scopes, approvals with structured diffs, audit tail, Agent Skills, and transcript evals. It is not
  a chat panel and never executes agent code; decisions still go through the service (EV-76).
- **Workspace** - a role-oriented layout of dockable panels (Art, Design, Code, AI Ops, Play) over
  the same documents; not a separate application.
- **DrawList** - the Phase 8 renderer input: a flat, sorted list of sprites, quads, text,
  and lights produced from a read-only render snapshot. Not an ECS. No draw-list code exists yet
  (M8.1).
- **Batcher** - groups consecutive compatible draws (same pipeline/texture/blend) into one vertex/
  index buffer and draw call; CPU quad batching is the Phase 8a baseline.
- **Pixel-perfect camera** - renders the game at a low virtual resolution with nearest filtering,
  integer scaling/letterboxing, and optional camera/sprite snapping, then upscales to the window.
- **Paper2D profile** - the Phase 8 renderer profile for layered cutout sprites, orthographic
  projection, optional depth/y-sort, normal maps, and 2D lighting quality tiers.
- **SDL_GPU** - the explicit GPU API in pinned SDL3 (Vulkan/D3D12/Metal); the M8.0 spike exercises
  it directly, and it is the planned Phase 8a backend
  behind the render2d `GpuDevice` boundary. Not used by the current GUI (still SDL_Renderer).
- **Sealed project** - a project whose documents are ciphertext at rest under `sealed/` and
  accessible through the authenticated service. Evidenced by `sealed/manifest.json`; migrated by
  `project.seal` and restored by `project.unseal`. While unlocked, the service serves the typed API
  from `.voyabon/worktree` and reseals changed files after writes (EV-86). Project-KEK rotation,
  the code-like object/project view, and diff/export adapters are delivered (EV-87).
- **Sealed working tree** - the service-owned `.voyabon/worktree` (0700 dirs / 0600 files) that
  holds plaintext project documents only while a sealed project's vault is unlocked. It is removed
  on lock, idle timeout, shutdown, and startup, and is same-UID readable while present.
- **Merge preview** - the read-only `project.mergePreview`/`voyabon merge` result of a deterministic
  three-way JSON merge: objects per key, arrays atomic, conflicts with JSON Pointer paths, and a
  `clean` flag. Applying a clean result still requires a normal typed-API write with `expectedEtag`.
- **Document history** - the content-free, audit-backed `project.history`/`voyabon history` timeline:
  `change`, document/asset target, resulting etag, actor/role, decision/outcome, approval link, and
  a computed `previous_etag` chain. It stores no document content and works for sealed projects and
  while the vault is locked; content diffs stay in `project.diff`/`object.diff`/approval previews.
- **Asset reservation** - an advisory service-owned lock (`asset.lock|unlock|lockStatus`) in
  `.voyabon/asset-locks.json` that reserves an asset id for one token and blocks other tokens'
  `asset.update|reimport|delete`; stale owners can be taken over and admins can force-unlock.
- **Role handoff** - a durable, advisory coordination record (`handoff.*`) in
  `.voyabon/handoffs.json` that targets one card/deck/template/asset at a role. A matching-role
  token accepts/declines, the assignee completes, and the creator/admin can cancel. It never locks
  an asset, grants scopes, or bypasses approvals; events appear in `project.history` via
  `handoff_id`.
- **Text projection** - a generated, code-like view of a typed object returned by the API; not the
  on-disk storage format.
- **Steam Linux Runtime 4.0 / steamrt4** - Valve's current recommended runtime container for new
  native Linux games; builds use the pinned `registry.gitlab.steamos.cloud/steamrt/steamrt4/sdk`
  image and Steamworks selects SLR 4.0 under Installation -> Linux Runtime (EV-97).
- **SteamOS** - Valve's Arch-based immutable OS for Steam Deck, Steam Machine, and Steam Frame;
  native games run in a Steam Linux Runtime container, and the Voyabon editor is distributed via
  Flatpak/Steam rather than installed into the read-only root.
- **MSVC / xwin** - Visual Studio 2026's C++ toolchain (MSVC 14.51+) is the authoritative Windows
  build; `xwin` downloads the Microsoft CRT/SDK so clang-cl 19+ can cross-build from WSL. The xwin
  MSVC STL rejects clang older than 19; llvm-mt is required for manifest linking.
- **manylinux_2_28** - the AlmaLinux 8-based build container with glibc 2.28 used for portable Linux
  release binaries; forward-compatible with newer distros and SteamOS.
- **`voyabon-platform`** - the internal Phase 9 portability layer for bounded file reads, atomic
  owner-only writes, private directories, advisory locks, owner-only appenders, OS randomness,
  process ids, best-effort memory locking/core-dump suppression, binary/UTF-8 standard streams,
  UTF-8 paths and argv, detached spawn, AF_UNIX/TCP sockets and listeners, case-insensitive path
  containment, generic file-URI paths, and per-user config/runtime directories.
  P9.0 ships the tested POSIX implementation; P9.1 builds and tests the Windows implementation
  natively with MSVC 14.52 and in hosted CI; P9.2 adds protected owner-only DACLs and the Windows
  service/MCP-HTTP transport. It is not a mutation path (EV-98/EV-100/EV-101/EV-102/EV-103).

## AI instructions for future sessions

1. Read [`documents/blueprint.md`](documents/blueprint.md) (vision), then
   [`documents/roadmap.md`](documents/roadmap.md) (future-only phases), then
   [`documents/known-issues.md`](documents/known-issues.md) (reality), then this file.
2. Do not assert unimplemented behavior as done. Planned/deferred items are labeled as such.
3. When a phase lands, remove it from the roadmap, record decisions/verification in
   `documents/AIWorkflow.md`, and update Folder structure, Core components, Current status, and
   metadata here.
4. Keep this file compact - detail goes into the roadmap, decisions into the workflow log, defects
   into known-issues.
5. Hard rule: if web search fails, do not fabricate findings from memory; say so and stop.
6. Unreal Engine study constraint: workflow/layout/connections only - never copy code or branded
   identifiers.
7. Execution environment: native WSL Linux is the primary development environment. Do not use
   Windows-side OpenCode, PowerShell, or cmd for day-to-day project commands (EV-20/EV-29/EV-30).
   Phase 9 adds MSVC/Windows, macOS, SteamOS/SLR4, and manylinux release builds (EV-97); the MSVC
   gate is the exception and runs natively or through the promoted hosted `windows-2025` workflow
   (EV-100/EV-101). Git is native: `git -C /mnt/d/Projects/MyOwnGameEngine`.
8. Phase 8a is activated (EV-95); M8.0's `voyabon-render2d-spike` and M8.1's headless
   `voyabon-render2d` library exist. Read
   [`documents/2d-renderer.md`](documents/2d-renderer.md) before any 2D renderer work; do not claim
   the pixel/paper renderers, SDL_GPU backend, sprite document schemas, editor SDL_GPU migration,
   mobile path, runtime, physics, audio, or player code exists
   (EV-68/EV-70/EV-95/EV-96). M8.2-M8.5 are paused while Phase 9 runs.
9. Do not add fine-tuning/training or a custom model as a teaching mechanism. Read
   [`documents/ai-context.md`](documents/ai-context.md); teach through context, tools, diagnostics,
   skills, and evals (EV-71). The modern MCP surface, `voyabon lsp`, project skills, the eval
   harness, the AI Ops panel, and code mode (`code.search`/`code.execute`, QuickJS-ng prototype) are
   implemented; do not claim remote OAuth, a separate isolated key-service process, an encrypted
   manifest, or a hardened WASM/Deno code runtime before implementation. The vault
   crypto/persistence, service-held key, sealed object APIs (history/diff/view), master-key and
   project-KEK rotation, one-time recovery codes and 2-of-3 Shamir shares, key
   hardening, sealed-project opt-in/migration (service-only, with an unlocked `.voyabon/worktree`
   plaintext copy), isolated-service deployment guidance, and metadata-leakage policy are implemented.
   Phase 7.1 adds the read-only JSON merge preview (EV-90), 7.2 adds advisory asset reservations,
   7.3 adds the content-free audit-backed document history (EV-91), and 7.4 adds durable role
   handoffs (EV-92); EV-94 adds the Git-plus-API review guide
   ([`documents/collaboration.md`](documents/collaboration.md)) and completes Phase 7.
10. Treat [`documents/gap-register.md`](documents/gap-register.md) as unscheduled. Do not implement
   its gaps without an explicit user decision, a new roadmap phase/exit criteria, and an `EV` entry;
   Phase 6 and Phase 7 are complete, Phase 8a is activated (M8.0/M8.1 delivered) and Phase 8b remains
   deferred; Phase 9 cross-platform builds and distribution has delivered P9.0 (EV-98) and
   completed P9.1 (EV-100/EV-101), and Phase 10 documentation/onboarding is queued
   (EV-93). Read
   [`documents/platforms.md`](documents/platforms.md) before claiming platform support
   (EV-81/EV-88/EV-89/EV-90/EV-91/EV-92/EV-93/EV-94/EV-95/EV-96/EV-97).

## Metadata

| Field | Value |
|---|---|
| Last Updated | 2026-12-13 (Phase 9 P9.2 stage 2 by EV-103: Windows AF_UNIX/TCP + MCP HTTP service transport, owner-only audit appender, case-insensitive reparse-safe containment, WER best-effort hardening, `windows-service-msvc-release` 44/44 native and hosted green; EV-102: independent `VOYABON_BUILD_VAULT`, pinned libsodium MSVC archive with `SODIUM_STATIC`, protected owner-only DACLs, `windows-vault-msvc-release` 30/30 native and hosted green; P9.1 complete by EV-101: promoted hosted `windows-2025` engine/MCP workflow, 29/29 tests, SHA-256 plain-clone checkout; EV-100: native MSVC 14.52 build, 29/29 Windows tests, cross-OS fixed-seed MCP identity, MSVC `/EHsc` and UTF-8 path fixes; EV-99: engine-only component options/presets, clang-cl+xwin cross-build, portable Wilson interval; P9.0 by EV-98: `voyabon-platform`, presets/toolchain, prebuilt-libsodium path, vault/service migrations, binary JSONL/stdio, UTF-8 argv, detached spawn, local sockets, user/runtime dirs, portable CMake gates; Phase 10 queued, EV-93; M8.1 EV-96; M8.0 EV-95; Phase 7 EV-94) |
| Last Full Scan | 2026-12-08 |
| Last Incremental Update | 2026-12-13 (P9.2 stage 2: EV-103, Windows service transport, MCP HTTP, audit appender, containment, WER best-effort hardening, 44/44 native and hosted service tests; P9.2 stage 1: EV-102, Windows vault against pinned libsodium, owner-only protected DACLs, 30/30 native tests plus a green hosted vault job; P9.1 closeout: EV-101, hosted `windows-2025` green 29/29, SHA-256 plain-clone checkout, workflow promoted to push/PR; EV-100: MSVC 14.52 engine/MCP build + 29/29 tests, `/EHsc` flag fix, `pathFromGenericUtf8`, MCP audit append/close, cross-OS fixed-seed MCP identity; EV-99: `VOYABON_BUILD_*` options, engine-only presets, clang-cl+xwin cross-build, portable Wilson interval; earlier: P9.0 EV-98; Phase 9 planning EV-97; M8.1 EV-96; M8.0 EV-95; Phase 7.4 EV-92; Phase 7 closeout EV-94; service 1.13.0; Phase 10 plan originally EV-93) |
| Git Commit | see `git log -1` |
| Project Version | 1.0.0 (post-v1.0 program) |
| Architecture Version | 23 - typed API + authenticated service/approval queue + multi-workspace editor + local dual-era MCP/teaching resources + external-editor/LSP Code workspace + Agent Skills/eval harness + AI Ops control plane + capability-bound code mode + Phase 6 vault/service object store + Phase 7 collaboration primitives + Phase 8a activation with M8.0/M8.1 + Phase 9 P9.0 portability foundation (voyabon-platform, presets, prebuilt libsodium, file-lock migrations), P9.1 complete Windows engine/MCP verification (native + hosted CI, MSVC 14.52, 29/29 tests, cross-OS fixed-seed identity), P9.2 complete vault/service gates (pinned libsodium, owner-only DACLs, AF_UNIX/TCP + MCP HTTP transport, audit appender, containment), and P9.3 complete Windows CLI/GUI/packaging (54/54 tests native and hosted, GUI-subsystem SDL_main, shared manifest, PDBs, ZIP/NSIS), and P9.4's SteamRT4 SDK container gate green natively and hosted (58/58, EV-106/EV-107; SteamOS hardware/display verification pending), with the rest of the matrix still planned (macOS arm64, manylinux, ChromeOS Crostini, hosted non-Windows CI) (EV-55/EV-56/EV-67/EV-69/EV-70/EV-71/EV-73/EV-74/EV-75/EV-76/EV-77/EV-79/EV-80/EV-82/EV-83/EV-84/EV-85/EV-86/EV-87/EV-88/EV-90/EV-91/EV-92/EV-94/EV-95/EV-96/EV-97/EV-98/EV-99/EV-100/EV-101/EV-102/EV-103/EV-104/EV-105/EV-106/EV-107); macOS/SteamOS/manylinux and the hosted non-Windows matrix are not verified; the pixel/paper renderers, SDL_GPU backend, editor migration, mobile path, Phase 8b runtime, a separate isolated key-service process, and an encrypted manifest are not implemented |
| AIHelper Version | 15.23 |
| Files Analyzed | AIHelper.md, AGENTS.md, llms.txt, README.md, CMakeLists.txt, CMakePresets.json, cmake/toolchains/windows-clangcl-xwin.cmake, cmake/verify.cmake, cmake/verify-sanitizers.cmake, cmake/verify-determinism.cmake, tests/CMakeLists.txt, documents/roadmap.md, documents/platforms.md, documents/ai-context.md, documents/2d-renderer.md, documents/known-issues.md, documents/AIWorkflow.md, documents/engine-design.md, documents/service-security.md, documents/collaboration.md, documents/mcp-conformance.md, documents/fuzzing.md, documents/blueprint.md, documents/migration-to-native-linux.md, documents/gap-register.md, skills/**, evals/**, src/platform/**, src/api/**, src/balance/**, src/code/**, src/editor/**, src/lsp/**, src/skills/**, src/eval/**, src/mcp/**, src/service/**, src/cli/src/main.cpp, src/gui/src/**, src/render2d/**, tests/{platform,gui_shell,asset,asset_browser,asset_texture,template,template_editor,balance_deck,balance_report,balance_matchup,balance_dashboard,replay_viewer,gui_interaction,lsp,code_workspace,code,service_code,ai_ops,skills,eval,mcp_http,service,service_security,service_approval,vault,render2d}_test.cpp, tests/windows_acl.hpp, tests/{cli_template,code_cli,service_cli,lsp_stdio,skills_eval}.cmake, tests/{sealed_cli,merge_cli,history_cli,handoff_cli}.sh, tests/fuzz_test.cpp, src/duel/include/voyabon/project_session.hpp, src/dsl/include/voyabon/dsl.hpp, src/replay/{include/voyabon/replay.hpp,src/replay.cpp}, src/balance/src/sensitivity.cpp, src/api/src/{index,json_merge}.cpp, src/service/src/{asset_locks,document_history,handoff,audit,tokens,server}.{hpp,cpp}, src/vault/**, CMakeLists.txt, LICENSES/libsodium.txt, THIRD_PARTY_NOTICES.md |
| Project Phase | Post-v1.0 Phase 5 complete (P5.1-P5.6) + Q-18/Q-19; Phase 6 complete (EV-88); Phase 7 complete (EV-90/EV-91/EV-92/EV-94); P5.7 external remote MCP deferred; Phase 8a activated (EV-95) with M8.0 spike and M8.1 headless core delivered (EV-96), M8.2-M8.5 paused; Phase 8b deferred; Phase 9 P9.0 delivered (EV-98), P9.1 complete (EV-100/EV-101; native and hosted Windows engine/MCP gates green, MSVC 14.52, 29/29 tests, cross-OS fixed-seed identity), P9.2 complete (EV-102/EV-103; Windows vault and service, pinned libsodium, owner-only ACLs, AF_UNIX/TCP + MCP HTTP, 30/30 and 44/44 native and hosted), and P9.3 complete (EV-104/EV-105; full Windows CLI/GUI 54/54 native and hosted, GUI-subsystem SDL_main, shared manifest, release PDBs, ZIP/NSIS package gate), and P9.4's SteamRT4 SDK container gate green natively and hosted (EV-106/EV-107; 58/58, SDL Wayland/X11/Vulkan asserted; SteamOS hardware pending); hosted non-Windows CI and macOS/SteamOS/manylinux builds pending; Phase 10 documentation/onboarding queued (EV-93) |
| Roadmap | documents/roadmap.md (future-only); Phase 8a detail/status in documents/2d-renderer.md; Phase 9 platform matrix/recipes/status in documents/platforms.md; Phase 10 documentation/onboarding plan in documents/roadmap.md; Phase 7 review guide in documents/collaboration.md |
| Decisions | documents/AIWorkflow.md (EV-01-EV-103) |
| Known issues | documents/known-issues.md |
