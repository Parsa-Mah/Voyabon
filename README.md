# Voyabon

**An AI-native, human-second card-game development environment:** a deterministic C++23 engine,
one typed API, a Dear ImGui editor, a lightweight player, a local authenticated service with a
secure object store, and a curated MCP/agent surface.

Voyabon is card-game-first. Its showcase game, **CardForge** (`projects/cardforge/`), is a
deterministic two-player duel with mana, priority/stack timing, entities and explicit targeting,
zones and sideboards, conditions, alternative costs, and keywords. The same headless rules stack
drives the editor's Play workspace, the packaged player, CLI simulation, and replay verification.

> **Hard rule - do not edit the game/demo content inside the engine:** the bundled demo/game
> content (`projects/`, especially `projects/cardforge/`) is human-owned. Agents and contributors
> working on the engine, player, docs, or tests must not edit, add, delete, rename, regenerate, or
> reformat files under `projects/` unless the user explicitly requests that exact game-content
> change; test engine behavior with temporary fixture projects. See [`AGENTS.md`](AGENTS.md) and
> EV-157/EV-158.

**Current status:** see [`documents/status.md`](documents/status.md) for the canonical phase,
platform, test-count, and deferred-check summary. In short: `v1.0.0` is released as the
development-environment/toolchain milestone, Phase 11 (documentation/onboarding), Phase 12
(playable card-game depth), the bounded Phase 13 P13.1 G-05 play-interaction slice (EV-153), and
Phase 14 G-05 runtime UI (EV-154: custom runtime UI toolkit, main menu, HUD, settings, deck
select), Phase 15 G-06 save/load, player profile, meta progression (EV-157/EV-158), bounded Phase
16 G-22/Q-08 cross-architecture determinism (EV-159; EV-165 hosted confirmation: Linux x86_64 vs
macOS arm64 47 outputs identical, big-endian untested), Phase 17 G-09 AI opponent depth
(EV-160/EV-161: deterministic difficulty/personality/archetype AI opponent, runtime Settings
controls, optional profile `opponent_ai`), Phase 18 G-08 meta formats
(EV-162/EV-163: deterministic format rules, sideboard plans, best-of-N series, sealed/draft
pools, limited deck builder, ordered-pair tournaments with typed API + CLI), Phase 19 G-16
player tutorial/onboarding (EV-166/EV-167: shared runtime UI Tutorial screen, first-run menu
hint, guided practice coach, optional profile tutorial completion), and Phase 20 G-24 Git LFS
asset storage migration (EV-168/EV-169: binary media assets tracked in Git LFS, forward-only
conversion of the nine current PNGs, CI LFS fetch, portable `voyabon-lfs-assets` gate) are
complete; Phase 8b (runtime, scene, authoring, including G-10/G-11) is active (EV-170;
milestones M8b.0-M8b.5), with M8b.0 complete (EV-172: `voyabon-runtime` +
`voyabon-runtime-render2d`, 31 M8b.0 runtime tests, runtime scene/prefab fuzz target) and M8b.1
complete (EV-173; 49 runtime tests, second runtime fuzz target), with M8b.2-M8b.5 not started;
Phase 8b research is recorded in EV-171 ([`documents/2d-runtime.md`](documents/2d-runtime.md),
[`documents/ai-first-research.md`](documents/ai-first-research.md)) and M8b.0/M8b.1 implementation
records in EV-172/EV-173 (§4.11/§4.12), and `v1`
remains the current line; platform breadth is frozen (EV-142) except web export (G-21) in scope
(EV-156). All gap-register decisions are recorded in
[`documents/gap-register.md`](documents/gap-register.md) (EV-156/EV-157/EV-158/EV-159/EV-160/EV-161/EV-162/EV-163/EV-165/EV-166/EV-167/EV-168/EV-169/EV-170/EV-171).
Deferred external checks are listed in the status file and in
[`documents/known-issues.md`](documents/known-issues.md).

## Choose your path

| I am... | Start here |
|---|---|
| **New to Voyabon** | [Quick start](#quick-start) -> `voyabon init` -> open CardForge in the editor |
| **Evaluating the project** | [Screenshots](#screenshots), [What is in the box](#what-is-in-the-box), [`RELEASE_NOTES.md`](RELEASE_NOTES.md), [`documents/status.md`](documents/status.md) |
| **A contributor** | [Build, test, and install](#build-test-and-install), [`CONTRIBUTING.md`](CONTRIBUTING.md), [`documents/engine-design.md`](documents/engine-design.md) |
| **Working on a card project or agent** | [`documents/ai-context.md`](documents/ai-context.md), [`skills/`](skills/), [`evals/`](evals/), [`AGENTS.md`](AGENTS.md) |
| **Looking for the architecture** | [Architecture](#architecture), [`documents/engine-design.md`](documents/engine-design.md), [`documents/2d-renderer.md`](documents/2d-renderer.md), [`documents/2d-runtime.md`](documents/2d-runtime.md) |

## Screenshots

All images below are captured from the real SDL_GPU + ImGui editor and render2d paths, not
mockups or design comps. The Art workspace image uses a scratch copy of CardForge with a sample
pixel-art asset and template loaded; the Paper2D image is rendered through `Renderer2D` with
lit sprites, forward lights, and nearest 2x composite.

| CardForge in the Play workspace | Design workspace with card editor |
|---|---|
| ![CardForge Play workspace](documents/images/phase11-play.png) | ![Design workspace card editor](documents/images/phase11-design.png) |
| **Art workspace with sample asset/template** | **Code workspace and DSL diagnostics** |
| ![Art workspace with sample asset and template](documents/images/phase11-art.png) | ![Code workspace and DSL diagnostics](documents/images/phase11-code.png) |
| **AI Ops control plane** | **Editor Home workspace** |
| ![AI Ops control plane](documents/images/phase11-ai-ops.png) | ![Editor Home workspace](documents/images/phase11-home.png) |

**Representative pixel-art / Paper2D-style scene** (real `voyabon-render2d` output):

![Paper2D pixel-art scene rendered with render2d](documents/images/phase11-paper2d.png)

## Quick start

The primary development environment is **Linux, including WSL**. Install the build tools and
GUI/Vulkan development packages first (Ubuntu/Debian names shown; adapt for your distribution):

```sh
sudo apt-get update
sudo apt-get install -y build-essential cmake ninja-build git git-lfs pkg-config \
  autoconf automake libtool \
  libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev \
  libxtst-dev libxss-dev libwayland-dev wayland-protocols libxkbcommon-dev \
  libgl1-mesa-dev libegl1-mesa-dev libvulkan-dev
```

Binary media assets (screenshots, the app icon, and future art/audio/fonts) are stored in Git
LFS; the compiled render2d shader artifacts stay in plain Git. Git LFS 2.12+ is required for this
SHA-256 repository (verified with 3.8.1). Install Git LFS and run `git lfs install` once per
machine before cloning; in an existing clone run `git lfs install --local` and `git lfs pull`
(the `voyabon-lfs-assets` gate reports unresolved pointer files with instructions):

```sh
git lfs install                   # once per machine; required for Git LFS media assets
```

Clone, build, run the full gate, and open the editor on the showcase project:

```sh
git clone https://github.com/Parsa-Mah/Voyabon.git
cd Voyabon
./verify.sh                       # configure + build + ctest + docs/status/link checks

./build/src/gui/voyabon-gui projects/cardforge --play
```

The first configure downloads the pinned dependencies and needs network access. On WSL, a
working WSLg/X11/Wayland display and a Vulkan driver are required for windowed launch; software
Vulkan (lavapipe) works for local smoke checks. Headless checks do not need a display:

```sh
./build/src/gui/voyabon-gui projects/cardforge --smoke
./build/src/cli/voyabon check projects/cardforge
```

### Scaffold, test, package, and run a project

```sh
cli="$PWD/build/src/cli/voyabon"
demo="$(mktemp -d)"

"$cli" init "$demo/my-game"
"$cli" validate "$demo/my-game"
"$cli" check "$demo/my-game"
(cd "$demo" && "$cli" build my-game)
"$demo/build/my-game/bin/voyabon-player" "$demo/build/my-game" --smoke
```

`voyabon init` scaffolds a playable project; `voyabon check` compiles DSL cards and simulates a
fixed-seed match; `voyabon build` writes a deterministic package under `build/<project>/` plus
`build-manifest.json` with no wall-clock timestamp. The packaged player is read-only presentation
over the duel rules API and has a fixed-seed `--smoke` check that matches CLI simulation.

### Useful entry points

```sh
# CLI (headless runner over the typed API)
./build/src/cli/voyabon --help

# Editor workspaces: home, art, design, code, ai-ops, play
./build/src/gui/voyabon-gui projects/cardforge --workspace design

# Player (direct-swapchain render2d view)
./build/src/player/voyabon-player projects/cardforge

# Local authenticated service + modern MCP HTTP
./build/src/service/voyabon-service projects/cardforge --help
```

See [`documents/platforms.md`](documents/platforms.md) for presets, packaging, and platform
recipes, and [`documents/ai-context.md`](documents/ai-context.md) for the agent-facing API/MCP
teaching surface.

## What is in the box

- **Deterministic card engine (`voyabon-core`, `voyabon-duel`).** Integer duel game state (no
  floats; Q16.16 `Fixed` is used by `voyabon-runtime`), seeded RNG, fixed-step simulation,
  canonical JSON, and the CardForge rules layer: mana ramp, `damage`/`heal`/`draw`, priority/stack with instant timing,
  deterministic triggered/continuous effects, board entities with explicit targeting and fizzle,
  graveyard/exile/discard/sideboard zones, conditions, alternative costs, and keywords
  (`ward`, `hexproof`, `lifesteal`).
- **Headless 2D runtime (`voyabon-runtime` + `voyabon-runtime-render2d`, Phase 8b M8b.0/M8b.1).**
  SDL-free deterministic fixed-point entity/component world, transform hierarchy, scene/prefab
  format 1 canonical JSON/validation/expansion, programmatic input actions plus action events,
  60 Hz step loop with seeded RNG and FNV-1a 64 state checksum, integer fixed-step accumulator,
  fixed-point 2D physics (box/OBB/circle, sequential impulses, queries/raycast), typed
  sprite/atlas/animation documents with deterministic atlas packing/cache-path derivation,
  animation playback/events, embedded tilemaps, CPU particles, audio command boundary
  (`NullAudioBackend` + optional SDL3 adapter), reference guards, and read-only snapshot bridge
  to `render2d::DrawList` (legacy unrotated-quad path + resolver sprite overload).
  M8b.2-M8b.5 authoring/standalone/G-10/G-11 are not started. See
  [`documents/2d-runtime.md`](documents/2d-runtime.md) §4.11/§4.12, EV-172/EV-173.
- **Meta formats (`voyabon-duel`, typed API, CLI).** Deterministic deck-format rules, sideboard
  plans, best-of-N series (per-game sideboards), sealed and draft limited pools, limited deck
  building, and ordered-pair round-robin tournaments (`voyabon format-check`, `series`, `sealed`,
  `draft`, `tournament`; read-only `format.*`/`meta.*` API methods).
- **Replay and simulation backend (`voyabon-replay`, `voyabon-balance`).** JSONL archives with
  per-tick checksums, checkpoint seek, replay verification/divergence, deterministic mass
  simulation, balance reports with Wilson intervals and one-card sensitivity, matchup matrices,
  and replay inspection. Replay format v7 reads v2-v6 logs.
- **Typed API and mutation path (`voyabon-api`).** Project, card, deck, asset, template,
  simulation, check, package, collaboration, and authoring operations with content-hash ETags,
  atomic writes, structured errors, and schema export. CLI, GUI, MCP, and code mode are adapters.
- **Editor (`voyabon-gui`).** Dear ImGui docking shell on SDL_GPU with Home, Art, Design, Code,
  AI Ops, and Play workspaces; document tabs, card/deck/template editors, asset browser and
  composer, balance dashboard, replay viewer, DSL diagnostics, schema/API explorer, AI Ops
  control plane, and an offscreen render2d Play scene with the shared runtime UI toolkit screens
  (main menu, in-match HUD, settings incl. AI opponent options, deck select,
  campaign/collection/profile hooks, Tutorial screen and guided practice coach); ImGui remains
  editor chrome; seat 1 is played by the deterministic AI opponent.
- **Player, persistence, and packaging (`voyabon-player`, `voyabon build`).** A read-only player
  over project documents presenting a direct-swapchain render2d view, runtime UI screens
  (profile summary, Continue, Campaign, Collection, deck select with locked decks, settings,
  Tutorial with guided practice coach), deterministic seat-1 AI opponent
  (difficulty/personality/archetype; normal/balanced/midrange remains legacy-equivalent greedy),
  per-project player profile and autosaved match in the user data root (`--data-dir`), optional
  `campaign.json` progression/unlocks, optional profile tutorial completion, deterministic
  `build/<project>/` packages, and fixed-seed smoke checks.
- **Service, vault, and collaboration (`voyabon-service`, `voyabon-vault`).** Authenticated local
  JSON-RPC over a `0600` Unix socket or loopback TCP, scoped tokens, approvals, deterministic
  audit, project-wide mutation serialization, Argon2id/XChaCha20-Poly1305 vault primitives,
  service-held keys, recovery codes and 2-of-3 Shamir shares, sealed projects, merge previews,
  advisory asset locks, document history, and role handoffs. The service is a policy/audit
  boundary, not an OS sandbox.
- **Agent surface.** Dual-era MCP (legacy `2025-06-18` stdio plus local modern `2026-07-28`
  HTTP), five shipped Agent Skills, transcript-based evals, server-side code mode with a
  generated SDK and capability-bound QuickJS-ng runtime, and an append-only decision log.
- **2D renderer (`voyabon-render2d`).** Presentation-only headless draw list/camera/batcher,
  committed SPIR-V/DXBC/DXIL/MSL shader artifacts, optional SDL_GPU backend, paper-tier
  materials/normal maps/forward lights and quality tiers, read-only `voyabon-play-scene`, the
  shared runtime UI toolkit/screens (main menu, HUD, settings, deck select, campaign/collection,
  tutorial/onboarding coach; ImGui stays editor UI), and the mobile profile/safe-area/touch/lifecycle foundation. The
  headless runtime (Phase 8b M8b.0/M8b.1: `voyabon-runtime` + `voyabon-runtime-render2d` and
  optional `voyabon-runtime-audio-sdl`) is delivered (EV-172/EV-173); Phase 8b (including
  G-10/G-11) is active (EV-170; milestones M8b.0-M8b.5) with M8b.0 and M8b.1 complete;
  M8b.2-M8b.5 not started.

## Documentation map

| Document | What it covers |
|---|---|
| [`documents/status.md`](documents/status.md) | Canonical current status, phase state, test/artifact counts, and deferred external checks |
| [`documents/roadmap.md`](documents/roadmap.md) | Future-only phase plan, exit criteria, dependencies, and risks |
| [`documents/known-issues.md`](documents/known-issues.md) | Verified current state, known limits, defects, and audit backlog |
| [`documents/engine-design.md`](documents/engine-design.md) | Engine, typed API, editor, service, vault, renderer, and data-format design |
| [`documents/ai-context.md`](documents/ai-context.md) | How the API/MCP teaches agents: schemas, resources, skills, prompts, evals |
| [`documents/platforms.md`](documents/platforms.md) | Platform support matrix, toolchains, presets, packaging, and determinism scope |
| [`documents/mobile.md`](documents/mobile.md) | Mobile profile, Android build/APK path, and deferred on-device/iOS validation |
| [`documents/2d-renderer.md`](documents/2d-renderer.md) | Renderer research, architecture, shader artifacts, paper tier, budgets, and runtime UI toolkit/screens (§18) |
| [`documents/2d-runtime.md`](documents/2d-runtime.md) | Phase 8b runtime/scene/authoring research, delivered M8b.0/M8b.1 contracts (§4.11/§4.12), external projects/licenses, papers, and system surveys |
| [`documents/ai-first-research.md`](documents/ai-first-research.md) | Creator/AI/engine communication, intent/back-briefing, token-efficiency research, and proposals |
| [`documents/collaboration.md`](documents/collaboration.md) | Git-plus-API review workflow, merge previews, locks, history, handoffs |
| [`documents/service-security.md`](documents/service-security.md) | Service/Vault trust boundaries, tokens/scopes, approvals, audit, threat model |
| [`documents/mcp-conformance.md`](documents/mcp-conformance.md) | MCP subset, protocol evolution, tools/resources/prompts, and limits |
| [`documents/gap-register.md`](documents/gap-register.md) | Gap decisions and scope guardrails (decision aid, not a roadmap) |
| [`documents/AIWorkflow.md`](documents/AIWorkflow.md) | Append-only events and decisions (`EV-01` onward) |
| [`RELEASE_NOTES.md`](RELEASE_NOTES.md) | `v1.0.0` release record |
| [`CONTRIBUTING.md`](CONTRIBUTING.md), [`SECURITY.md`](SECURITY.md), [`SUPPORT.md`](SUPPORT.md) | Contribution, vulnerability reporting, and support policy |
| [`AIHelper.md`](AIHelper.md), [`AGENTS.md`](AGENTS.md), [`llms.txt`](llms.txt) | Compact project knowledge, repository agent instructions, and HTTP docs index |

## Architecture

```text
core       deterministic state, Q16.16 Fixed (runtime), RNG, canonical JSON, tick
  |- duel       CardForge rules, effects, priority/stack, entities, zones
  |- replay     JSONL archive v7, checkpoint seek, verify/diff
  |- balance    deck analysis, reports, matchups, sensitivity
  |- runtime    M8b.0/M8b.1 world/transform/scene/prefab/input/physics/animation/tilemaps/
  |    |          particles/assets/audio-command-boundary/step/checksum
  |    |- runtime-render2d   read-only snapshot -> DrawList bridge
  |    |- runtime-audio-sdl  optional SDL3 adapter (runtime stays SDL-free)
api        typed project/card/deck/asset/template/simulation/check/package client
  |- editor     headless document tabs, undo/redo, command stack
  |- gui        Dear ImGui + SDL_GPU editor, workspaces, PlayView
  |- cli, dsl, lsp, mcp, code, agent, skills, eval
player     read-only presentation over duel/replay/platform + render2d
service    auth, scopes, approvals, audit, serialization, sealed projects, modern MCP HTTP
vault      Argon2id, KEK/DEK envelopes, XChaCha20-Poly1305 sealed objects, recovery
platform   internal portability: files, locks, ACLs, sockets, UTF-8 argv, spawn
render2d   headless draw list/camera/batcher + paper tier + optional SDL_GPU backend
           |- play-scene   read-only Play snapshot/card adapter
```

Rules and invariants:

- `voyabon-api` is the single mutation path; adapters do not write game state themselves.
- `voyabon-duel` owns `getLegalActions()`/`applyAction()`; `voyabon-core` only exposes `advance`.
- No floating point in game state; seeded RNG only; plain-text JSON projects are the default;
  sealed projects are opt-in and service-only.
- Platform-specific code lives behind `voyabon-platform`; public `render2d` headers stay SDL-free.
- `voyabon-service` is a policy/audit boundary, not an OS sandbox; code mode is capability-bound,
  not a process sandbox.

## Build, test, and install

```sh
./verify.sh                         # configure + build + full ctest + status/docs/CI link checks
cmake -B build -G Ninja             # configure only
cmake --build build                 # build
ctest --test-dir build --output-on-failure
./verify-sanitizers.sh              # ASan+UBSan / TSan (Linux)
./verify-determinism.sh             # -O0 vs -O2 byte identity (Linux)
./verify-install.sh                 # install/package + packaged player smoke (Linux)
cmake -P cmake/verify-status.cmake  # canonical status/test-count check
cmake -P cmake/verify-docs-links.cmake
cmake -P cmake/verify-lfs.cmake     # Git LFS rules/pointer check
```

Additional gates and recipes:

- **SteamRT4:** `./verify-steamrt4.sh` (pinned SDK container, ctest + installed package smoke).
- **manylinux:** `./verify-manylinux.sh` (manylinux_2_28 build/packages + distro smoke matrix;
  `--build-only`, `--matrix-only`, `--distro NAME` select stages).
- **Windows:** presets for engine/MCP, vault, service, and full CLI/GUI; package smoke:
  `cmake -DVOYABON_BUILD_DIR=<build> -DVOYABON_EXPECT_PDBS=ON -P
  cmake/verify-windows-package.cmake`.
- **macOS:** `cmake -DVOYABON_BUILD_DIR=<build> -P cmake/verify-macos-package.cmake` (ad-hoc
  signed `.app`, TGZ, DMG; notarization remains a follow-up).
- **Cross-OS determinism:** `tests/cross_os_determinism.cmake` hashes the fixed CLI/MCP/service/
  GUI-smoke outputs plus one entry per CardForge DSL card (current count in
  [`documents/status.md`](documents/status.md): 47 with GUI smoke, 46 without); compare manifests
  with `tests/compare_cross_os_manifests.cmake`.
- **Install bundle:** `cmake --install build --prefix /tmp/voyabon` installs CLI/GUI/player,
  showcase project, docs/licences; `cpack --config build/CPackConfig.cmake -G TGZ -B dist` builds
  a relocatable TGZ. Static library/header install is intentionally not provided yet.

**Platform summary:** WSL Linux is the fully supported day-to-day environment. Windows x64,
macOS arm64, SteamRT4, major Linux packaging, and the Googlebook OS Terminal Debian VM docs/proxy
are built and gated at the recorded level; SteamOS hardware/display and actual Googlebook OS
VM/device validation are deferred external checks and not claimed verified. Android arm64 native
and debug APK compile are verified locally; APK install/launch, on-device profiling, and iOS
build/on-device validation are deferred. See [`documents/platforms.md`](documents/platforms.md)
and [`documents/status.md`](documents/status.md).

### Branch and release policy

- Development happens on `main`; there is no long-lived release branch or backport matrix.
- Releases are cut as annotated Git tags. The current release is `v1.0.0` (see
  [`RELEASE_NOTES.md`](RELEASE_NOTES.md)).
- `v1.0.0` is confirmed as the **development-environment/toolchain release** (EV-142), not a claim
  of commercial card-game completeness. Phase 12 is the bounded playable card-depth gate.
- Platform breadth is frozen (EV-142): existing recorded checks are maintained, and new native
  platform scope requires an explicit user decision. Web export (G-21) is in product scope
  (EV-156) but unscheduled, with no web backend chosen yet; console export and store distribution
  remain deferred. Same-architecture cross-OS determinism is gated (hosted-green, EV-151); bounded
  Phase 16/EV-159 wires the macOS arm64 manifest into the same gate for x86_64-vs-arm64
  cross-architecture comparison (hosted-green EV-165, 47 outputs identical; big-endian remains
  untested).

## Known limitations

See [`documents/known-issues.md`](documents/known-issues.md) for the full verified state and
audit backlog. Highlights:

- Plaintext projects are ordinary local files; sealed projects are opt-in and service-only, and
  the unlocked working tree/manifest metadata have documented same-UID limits.
- External remote MCP/OAuth is deferred; the modern MCP surface is local HTTP or stdio.
- The editor has no embedded code editor or general scene/actor editor; Phase 8b (runtime, scene,
  authoring, including G-10/G-11) is active (EV-170; milestones M8b.0-M8b.5) with M8b.0 complete
  (EV-172) and M8b.1 complete (EV-173), M8b.2-M8b.5 not started, and tier-2
  lightmaps/shadows/post and Linux hardware Vulkan validation remain pending. Player persistence
  keeps one autosave slot in the UI (named slots exist in `PlayerStore`), collection is
  read-only, match-save `state_checksum`/project fingerprint are FNV-1a 64 integrity checks (not
  authentication) while profiles are structurally validated JSON without a checksum, and GUI
  Play does not load a player profile (AI settings and tutorial completion are session-only
  there). G-09 AI opponent depth is bounded: hard lookahead evaluates at most 16 candidates plus
  one legacy-greedy reply, easy mistakes are deliberate, and simulation/balance/CLI/MCP keep the
  legacy greedy policy unless using the duel API directly. G-16 tutorial copy is generic English
  (no per-project tutorial authoring/DSL or rewards), practice uses selected decks and the
  current AI policy and never autosaves or changes match stats, and controls remain
  mouse/touch-only (Escape/R only keys).
- Windows D3D12 hardware-GPU renderer validation is recorded (EV-152: AMD Radeon 8050S smoke,
  hidden-window swapchain, and offscreen benchmark at 0.28-0.48 ms/frame for 1,000-2,000 sprites);
  interactive GUI/player hardware validation is recorded on the same Windows D3D12 hardware
  (EV-155: runtime UI screens, settings/deck select, card/entity play, menu/restart keys; no
  interactive/vsync-capped FPS measurement); hosted Windows DXBC/macOS MSL shader smoke is
  confirmed on virtual/software-backed devices (EV-151); macOS notarization requires an Apple
  Developer account.
- The staged Android APK is not installed/launched and has no on-device profiling/60 FPS evidence.

## Contributing, security, and license

- Contributions: [`CONTRIBUTING.md`](CONTRIBUTING.md). Run the relevant tests, keep changes
  focused, record decisions in [`documents/AIWorkflow.md`](documents/AIWorkflow.md), and keep
  `git diff --check` clean.
- Security: do not open public issues for vulnerabilities; follow [`SECURITY.md`](SECURITY.md).
- Support and bug-report checklist: [`SUPPORT.md`](SUPPORT.md).
- License: Apache-2.0, see [`LICENSE`](LICENSE). Third-party notices and verbatim license texts are
  in [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) and [`LICENSES/`](LICENSES/).
