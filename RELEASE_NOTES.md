# Voyabon v1.0.0 release notes

**Release date:** 2026-12-17

> Historical release record. For current post-v1.0 phase state, screenshots, test counts, and
> deferred checks, see [`documents/status.md`](documents/status.md) and [`README.md`](README.md).

Voyabon is an AI-native card-game development environment: a deterministic C++23 engine, a typed
API, a Dear ImGui editor, a lightweight player, and a secure object store. The v1.0.0 release closes
the design -> make -> test -> build -> deploy loop for a playable card-game project.

## Highlights

- **Deterministic card engine and analysis.** `voyabon-core` provides integer game state (plus a
  reserved Q16.16 fixed-point utility), seeded RNG, canonical JSON, and a fixed-step tick; `voyabon-duel` is the CardForge duel rules
  layer with mana ramp and `damage`/`heal`/`draw` effects. Replay logs use JSONL format v4 with hex
  64-bit fields and checksums (v2/v3 numeric logs remain readable); balance reports, matchup
  matrices, one-card sensitivity, and the project ID index are headless and deterministic.
- **Typed API as the single mutation path.** `voyabon-api` covers project, card, deck, asset,
  template, simulation, authoring, check, and package operations with content-hash ETags, atomic
  writes, structured errors, and a schema manifest. CLI, GUI, MCP, and code mode are adapters over
  the same API.
- **Dear ImGui editor.** A dockable shell with Home, Art, Design, Code, AI Ops, and Play
  workspaces: document tabs, card/deck editors with ETag-aware saves, asset browser and card visual
  templates, balance dashboard and replay viewer, DSL diagnostics and schema explorer, AI Ops
  approval/audit/skills/evals views, and Play.
- **Lightweight player and deterministic packaging (P10.1).** `voyabon-player` is a separate,
  read-only presentation over `voyabon-player-core` with an SDL3 minimal play view and a fixed-seed
  `--smoke` JSON check. `voyabon build <project>` (`api::Client::buildPackage`) writes only
  `build/<project>/{bin,project,build-manifest.json}` with no wall-clock timestamp, never edits
  project documents, and excludes `.voyabon` and `assets/.cache`. The packaged player smoke checksum
  matches the CLI fixed-seed simulation. `voyabon-gui --play` opens the Play workspace directly.
- **Project scaffolding and real-agent acceptance (P10.2/P10.3).** `voyabon init <dir> [--name NAME]`
  (`api::initProject`) scaffolds and validates a playable project and rejects non-empty, non-directory,
  or symlink targets. The recorded real-agent design -> deploy run lives in
  `evals/design-to-deploy.json` and its transcript, verified by the `voyabon-acceptance-eval` gate.
- **Authenticated local service and vault.** `voyabon-service` provides authenticated JSON-RPC over
  UDS or loopback TCP (protocol 2, service 1.13.0) with read/write/simulate/admin scopes, approvals,
  deterministic audit, project-wide mutation serialization, and bounded timeouts/workers. The Phase
  6 vault uses Argon2id master keys, project KEKs and per-object DEKs, XChaCha20-Poly1305 sealed
  objects, recovery codes, 2-of-3 Shamir shares, rotation, and service-only sealed projects with
  Git-visible ciphertext.
- **Collaboration primitives (Phase 7 complete).** Deterministic three-way JSON merge previews,
  advisory asset reservations, content-free audit-backed document history, and durable role handoffs,
  documented in `documents/collaboration.md`. Locks and handoffs are advisory at the service
  boundary; they are not a second authority.
- **AI teaching layer, MCP, and code mode.** Dual-era MCP: legacy `2025-06-18` stdio plus the
  service-hosted modern `2026-07-28` HTTP surface with 19 curated tools, resources, prompts, five
  shipped Agent Skills, and transcript-based evals. Server-side code mode exposes a generated SDK,
  deterministic search, and a capability-bound QuickJS-ng runtime. Code mode is not a process
  sandbox; its boundary is the exposed host-function/SDK list plus service scopes, approvals, and
  audit.
- **General 2D renderer foundation (Phase 8a partial).** The M8.0 SDL_GPU/ImGui diagnostic spike and
  the M8.1 headless `voyabon-render2d` library (draw list, camera, atlas metadata, CPU batcher,
  `NullDevice`, `Renderer2D`) exist. The pixel/GPU backends, editor SDL_GPU migration, and mobile
  path are future work (M8.2-M8.5); M8.2/M8.3 are the 1.1 viewport.

## Platform and distribution status

- **WSL Linux (Ubuntu 24.04, GCC 13.3, CMake 3.28, Ninja)** is the verified day-to-day development
  environment and the authoritative local gate.
- **Windows x64:** full CLI/GUI/service/vault product builds and passes its test/package gates with
  MSVC 14.52 and in hosted CI; the clang-cl+xwin engine/MCP cross-build is also verified. Packages
  are ZIP and NSIS with SHA-256 sidecars.
- **macOS arm64:** the full product, `Voyabon.app` + CLI, TGZ, and ad-hoc signed DMG build and pass
  their gate (last hosted green at `228a479`, EV-121; the EV-126 hosted rerun was cancelled by
  GitHub-hosted runner capacity). Notarization remains a follow-up requiring an Apple Developer
  account.
- **Major Linux:** manylinux_2_28 packages (glibc 2.28 baseline, static libstdc++/libgcc) build and
  pass the distro smoke matrix as TGZ, DEB, RPM, and AppImage; a Flatpak manifest builds locally
  (not in hosted CI).
- **SteamOS / Steam Linux Runtime 4.0:** the pinned SteamRT4 SDK container build, tests, and install
  smoke pass. SteamOS hardware/display verification is deferred as a best-effort external check and
  is not claimed verified.
- **Googlebook OS:** install/test documentation and the no-native-APK decision target the Terminal
  app's Debian Linux VM; the Debian 12 userland proxy passes. Actual VM/device/windowed-GUI
  validation is deferred and not claimed verified. ChromeOS/Crostini is not a target.
- The 35-check same-architecture cross-OS manifest gate hashes fixed-seed CLI, deterministic service
  manifest, MCP stdio/audit, and GUI headless smoke outputs across Linux x86_64 and Windows x64.
  Live service transport is excluded by decision; cross-architecture determinism (Q-08) remains open.

## Verification

The v1.0.0 release hygiene and verification passes are recorded in `documents/AIWorkflow.md`
(EV-127). They rerun the local Linux/WSL gates: `./verify.sh` (configure/build, **65/65 ctest**,
616 GoogleTest cases, docs/CI link check), `./verify-sanitizers.sh` (ASan+UBSan and TSan, 65/65
each), `./verify-determinism.sh` (`-O0` vs `-O2` byte identity plus clang++), `./verify-install.sh`
(install/package + player smoke), and the local cross-OS manifest generation (35 outputs hashed).
The README quick start was exercised end to end from a clean source snapshot. This release has no
new platform matrix; hosted confirmation of the release-hygiene commit follows the push.

## Known limitations

- The player package is a local `build/<project>/` directory; it is not a Steam/store submission,
  notarized installer, or hosted distribution service. `initProject` and `buildPackage` are local
  API/CLI operations, not service/MCP methods.
- External remote MCP/OAuth (P5.7) is deferred; the modern MCP surface is local loopback HTTP or the
  legacy stdio server. `voyabon-service` is a policy/audit boundary, not an OS sandbox, and
  `documents/service-security.md` records its threat model and same-UID limits (sealed-project
  working trees and manifests are plaintext as documented).
- The editor renders game content through ImGui draw lists and SDL_Renderer today; the general 2D
  pixel renderer and SDL_GPU editor migration are not implemented. The Phase 11 README/onboarding
  rewrite with renderer-era visuals is queued after M8.2/M8.3.
- macOS notarization, SteamOS hardware/display validation, and actual Googlebook OS Terminal
  VM/device validation are external follow-ups not claimed in this release.

## Getting started and links

- [README.md](README.md) - quick start, build/test, install/package, and workspace overview.
- [documents/roadmap.md](documents/roadmap.md) - phase plan and exit criteria.
- [documents/known-issues.md](documents/known-issues.md) - verified current state, gaps, and the
  judge audit backlog.
- [documents/platforms.md](documents/platforms.md) - platform support matrix and build recipes.
- [CONTRIBUTING.md](CONTRIBUTING.md), [SECURITY.md](SECURITY.md), and [SUPPORT.md](SUPPORT.md).

Voyabon is licensed under Apache-2.0. See [LICENSE](LICENSE) and
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
