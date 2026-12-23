# Voyabon

An AI-native development environment and deterministic engine for card games. Artists, designers,
coders, and AI agents work on one typed project: the engine stays headless and deterministic, while
the editor provides role-specific workspaces over the same API.

**Showcase game:** CardForge - the card game built with Voyabon to demonstrate it
(`projects/cardforge/`).

**Status:** **v1.0.0 released (Phase 10 complete, EV-127; Git tag v1.0.0); post-v1.0 Phases 1-4 complete; Phase 5 P5.1-P5.6
complete; Phase 6 complete; Phase 7 complete; Phase 8a activated (M8.0/M8.1, M8.2 Sections A-F, M8.3, M8.4 paper tier, the first M8.5 mobile-path slice, the Android Gradle/SDLActivity wrapper + APK staging path, and the real Android arm64 native build + debug APK compile delivered locally; remaining iOS/on-device validation deferred to a later date after substantial project work (EV-139), hosted DXBC/MSL confirmation and hardware-GPU validation pending); Phase 9
complete (EV-122: P9.0 delivered, P9.1 complete, P9.2 complete, and P9.3 complete natively and in hosted CI (EV-98/EV-99/EV-100/
EV-101/EV-102/EV-103/EV-104/EV-105; `voyabon-platform`, presets,
portability migrations, UTF-8 argv, detached spawn, local/TCP sockets, portable CMake gates, engine-only
options, a green clang-cl+xwin cross-build, a native MSVC 14.52 build with 29/29 Windows tests, a
green hosted `windows-2025` engine/MCP workflow with 29/29 tests, byte-identical fixed-seed MCP
output across Linux x86_64 and Windows x64, a Windows vault build with pinned libsodium and
owner-only ACLs passing 30/30 tests natively and in hosted CI, a Windows service build with the
AF_UNIX/TCP + MCP HTTP transport passing 44/44 tests natively and in hosted CI (recorded pre-EV-140;
the GUI-off preset now gates the ImGui-only interaction test on GUI, expected 43 pending a re-run), the full Windows
CLI/GUI build passing 54/54 tests natively and 55/55 in the hosted full preset with a GUI-subsystem
SDL_main binary, release PDBs, and a verified ZIP + NSIS install/package gate; the hosted full
Windows job is green); P9.5's hosted `macos-26` arm64 job builds `Voyabon.app` + CLI, passes 59/59
tests, and verifies an ad-hoc signed TGZ + DMG (run 49271131063); P9.6's manylinux_2_28 build,
glibc 2.28 baseline, TGZ/DEB/RPM/AppImage packages, Flatpak manifest, and distro matrix are
implemented and green locally and in hosted CI (`linux-manylinux.yml`, run 49642468803 at
`2da9ca4`); P9.4's pinned SteamRT4 container gate is green in hosted CI (58/58, SDL
Wayland/X11/Vulkan asserted; 60/60 + install smoke in runs 49669949774/49917062527; SteamOS
hardware/display verification deferred, EV-122); P9.8's earlier 33-check CLI/MCP
cross-OS manifest gate was green in hosted run 49247597561 (33/33 identical), and EV-119 expands it
to 35 checks (adding deterministic service manifest + GUI headless smoke), decides the service/GUI
scope, defers Windows ASan with rationale, adds a SteamRT4 install smoke, and adds the docs/CI link
check; EV-120 records the hosted confirmation (35/35 identical in run 49669949707 at `efdc8ff`,
SteamRT4 install smoke in run 49669949774, docs/CI link check in run 49669949645), and EV-121
resolves the NSIS PATH caveat, retries transient Windows reads during atomic replace, and hardens
the manylinux EPEL mirror, with all four workflows green at `228a479` (35/35 identical, Windows
full 55/55 + ZIP+NSIS, manylinux 60/60 + five distro smokes); Phase 10 (1.0 completion: player/build-deploy, `voyabon init`,
real-agent acceptance, and the v1.0.0 release; EV-111) is complete (EV-127: P10.1 EV-123; P10.2/P10.3 EV-125; P10.4/P10.5 EV-127; Phase 9 complete, EV-122); Phase 11
documentation/onboarding is queued (EV-93); Phase 12 playable card-game depth is activated by
EV-142 (P12.1 showcase termination delivered EV-143; P12.2 interaction model delivered EV-144; P12.3 delivered EV-145; P12.4 card expressiveness delivered EV-146, Phase 12 complete; G-02/G-03/G-04 delivered; v1.0.0 confirmed as the
development-environment/toolchain release; platform breadth frozen).**
The deterministic card engine, replay/mass-simulation
backend, MCP server, card DSL, agent loop, and card/deck viewport are complete and
verified. Phase 1 added the typed `voyabon-api` service layer and the headless
`voyabon-editor` document/command foundation; MCP and CLI are now adapters over the API.
Phase 2 replaced the single fixed window with a dockable, role-workspace
editor shell (Home/Art/Design/Code/AI Ops/Play), document tabs, project/preview/inspector/diagnostics
panels, and workspace persistence. Phase 3 added the headless asset pipeline (deterministic
image/font import, `.meta.json` sidecars, content hashes, tags/license/source, thumbnails, reference
guards, CLI/API operations, optional card `visual` ids), the Art workspace asset browser/inspector
(filter, import, previews, metadata editing, reimport, guarded delete, reference diagnostics), and
card visual templates: `templates/*.json` model/API, template editor, card art/template bindings,
runtime fonts, nine-slice, live composed previews, full per-card overrides, MCP/CLI asset and
template tooling, and an automated headless ImGui interaction test. Phase 4 added deterministic deck
analysis and mana curves, balance reports with run-to-run deltas, a background balance dashboard, a
seat-balanced matchup matrix, and a replay viewer with tick stepping and two-run comparison. Phase 5
P5.1/P5.2/P5.3 added the authenticated local API service (`voyabon-service`), per-project scoped
tokens, deterministic audit, path/cap policy, a persistent approval queue with structured previews,
stale re-review, and exactly-once decisions, the local dual-era MCP surface, teaching
resources/prompts, and replay v3 checksums. P5.4 added `voyabon lsp` and the Code workspace. P5.5
added five shipped Agent Skills, MCP/CLI skill discovery, a transcript-based eval harness with a
held-out gate, and the AI Ops control plane (service/token status, approvals/diffs, audit, skills,
evals). P5.6 added server-side code mode: a generated SDK from `describe()`, deterministic
manifest/schema/docs search, capability-bound QuickJS-ng script execution, service
`code.search`/`code.execute`, modern MCP `search`/`execute`, and `voyabon code search|sdk|run`.
Post-Phase 5 quality items Q-18/Q-19 add balance Wilson intervals, low-sample warnings, one-card
sensitivity, and a tolerant project-wide ID index with duplicate/broken-reference findings. Phase 6
is complete: the `voyabon-vault` crypto library (Argon2id keys, KEK/DEK envelope encryption,
XChaCha20-Poly1305 secretstream, context-bound headers, crypto-shredding), its persistence layer
(canonical key-envelope JSON, passphrase unlock, atomic `0600`/`0700` sealed-object files), the
service-held project key with `vault.*`/`object.*` APIs, bounded sealed history, text/JSON diff,
master-key and project-KEK rotation, one-time project-bound recovery codes and 2-of-3 Shamir shares,
key hardening (`mlock`, core-dump suppression, idle auto-lock), opt-in sealed-project migration
(`project.sealStatus|seal|unseal`, Git-visible `sealed/` ciphertext, and a service-owned working tree
while unlocked), code-like views, diff/export, isolated-service deployment guidance, and the
metadata-leakage policy. Phase 7 is complete: 7.1 adds deterministic three-way JSON merge
previews (`project.mergePreview`, `voyabon merge`), 7.2 adds advisory
`asset.lock|unlock|lockStatus` reservations enforced on asset writes, 7.3 adds the
content-free, audit-backed `project.history`/`voyabon history` view, and 7.4 adds durable
role-targeted handoffs (`handoff.*`, `voyabon handoff`). The Git-plus-API review workflow is
documented in [`documents/collaboration.md`](documents/collaboration.md).

The 2026 research review (EV-70/EV-71/EV-72) re-baselined the remaining work: P5.3 added a **local
dual-era MCP** surface (legacy stdio plus modern `2026-07-28` with resources/prompts) while external
remote MCP/OAuth is deferred; P5.4 added the external-editor-first Code workspace and `voyabon lsp`;
P5.5 adds the five shipped Agent Skills, `list_skills`/`get_skill`, the held-out eval harness, and
the AI Ops review panel (no fine-tuning); P5.6 adds server-side code mode (generated SDK,
`code.search`/`code.execute`, capability-bound QuickJS-ng). Phase 6 delivered `voyabon-vault`
(XChaCha20-Poly1305/libsodium, per-object DEKs, Argon2id, context-bound headers, crypto-shredding)
plus key-envelope persistence, atomic sealed-object files, the service-held key, object
history/diff, master-key and project-KEK rotation, recovery codes and 2-of-3 Shamir shares,
key/idle hardening, sealed-project migration, code-like views, diff/export, isolated-service
guidance, and the metadata policy. Phase 8a is activated: the M8.0 SDL_GPU/ImGui spike runs on WSL
software Vulkan and M8.1 adds the headless `voyabon-render2d` library (draw list, camera, atlas
metadata, CPU batcher, `NullDevice`, `Renderer2D`, 26 tests). M8.2 Checkpoint 1 (EV-129) adds
`CompositeLayout`, pixel snapping, an embedded deterministic bitmap font, and text glyph batching;
Checkpoint 2 (EV-130) adds committed SPIR-V/DXBC/DXIL/MSL shader artifacts (pinned SDL_shadercross,
SHA256-checked), the optional SDL_GPU backend (`voyabon-render2d-sdlgpu`), and an opt-in lavapipe
scene smoke (`voyabon-render2d-gpu-smoke`). M8.2 Section E (EV-131) adds the SDL-free
`voyabon-play-scene` library (project image texture cache, `gui::CardRenderPlan` -> `DrawList`
adapter, read-only Play snapshot/table/card scene builder with hit targets), the shared
`voyabon-gui-visuals` card composer, and the `voyabon-player --render2d` direct-swapchain
Play view. M8.2 Section F (EV-132) adds 1,000/2,000-sprite headless
draw-call/performance budgets (42 render2d tests), `voyabon-render2d-gpu-smoke`
`--expect-format`/`--swapchain`/`--benchmark` modes, local WSL llvmpipe hidden-window swapchain
validation, and hosted Windows DXBC/macOS MSL smoke steps pending confirmation. M8.3 (EV-133)
moves the GUI to SDL_GPU + ImGui SDL_GPU3 with GPU `AssetTextureCache`, renders the Play workspace
scene through an offscreen render2d `PlayView` image, and makes the direct-swapchain render2d view
the only windowed `voyabon-player` view (no SDL_Renderer fallback). M8.4 (EV-134) adds the paper
tier locally: `paper.hpp` quality tiers, masked/unlit/lit/translucent materials, optional normal
maps on Lit sprites, Point/Global forward lights capped at 0/4/8 by Low/Medium/High tiers, new
`masked.frag`/`lit.frag` shader artifacts, 8 new headless tests (50 render2d tests total), and
default GPU-smoke paper checks verified on WSL llvmpipe SPIR-V. M8.5's first mobile slice (EV-135)
adds SDL-free mobile profile/safe-area/touch/lifecycle and ASTC4x4/RGBA8 policy, platform android/
ios identity, player mobile wiring, and Android NDK preset/toolchain foundation with 8 mobile + 1
platform tests; EV-136 adds the Android Gradle/SDLActivity wrapper (`packaging/android/app/`,
`VoyabonActivity` extracts bundled assets to internal storage) and APK packaging/staging script
(`packaging/android/build-apk.sh`, `--stage-only` staging gate); EV-138 verifies the real Android
arm64 native build and debug Gradle APK compile locally (Temurin JDK 21, Android SDK 35, NDK
r27c, Gradle 8.12/AGP 8.9.1; 53 MB debug APK, not installed/launched); local `./verify.sh` passes
70/70 ctest (757 GoogleTest cases, including the EV-144 interaction-model, EV-145 board/targeting/zone, and EV-146 condition/alternative-cost/keyword tests); the iOS Xcode project/build, APK install/launch,
and on-device profiling/60 FPS validation are deferred to a later date after substantial project
work by user decision EV-139 (2026-12-21) and not claimed (see
[`documents/mobile.md`](documents/mobile.md)). Tier-2 lightmaps/shadows/post, hosted
Windows/macOS build confirmation, and hardware-GPU/60 FPS validation remain. Phase 10 is complete;
remaining M8.5 on-device/iOS validation is deferred to a later date (EV-139) and is no longer the
next item in the 1.1 viewport. The product remains
card-game-first. Phase 8 has a detailed renderer plan in
[`documents/2d-renderer.md`](documents/2d-renderer.md). See
[`documents/ai-context.md`](documents/ai-context.md).

See [`documents/roadmap.md`](documents/roadmap.md) for the future-only phase plan,
[`documents/known-issues.md`](documents/known-issues.md) for the verified current state, and
[`documents/AIWorkflow.md`](documents/AIWorkflow.md) for decisions and history. The card-depth
gaps G-02/G-03/G-04 were delivered in the bounded Phase 12 (EV-142; P12.1 showcase termination
delivered EV-143, P12.2 interaction model delivered EV-144, P12.3 delivered EV-145, P12.4
delivered EV-146; Phase 12 complete); other unplanned gaps (multiplayer, runtime UI, save/meta, localization, plugin/store, consented
datasets) are recorded in [`documents/gap-register.md`](documents/gap-register.md) and remain
unscheduled. Phase 6 is complete; Phase 7 (asynchronous collaboration) is complete with
7.1/7.2/7.3/7.4 and the Git-plus-API review guide. Phase 8a is activated (EV-95) with the M8.0
SDL_GPU/ImGui spike, M8.1 headless renderer core, and M8.2 Sections A-F (headless pixel/text
boundary, committed shader artifacts, optional SDL_GPU backend, opt-in lavapipe smoke,
`voyabon-play-scene` asset cache/card adapter/read-only Play scene builder, opt-in
`voyabon-player --render2d` preview, 1,000/2,000-sprite draw-call/performance budgets, GPU smoke
`--expect-format`/`--swapchain`/`--benchmark`, local WSL llvmpipe swapchain validation, and hosted
Windows DXBC/macOS MSL smoke steps pending confirmation), and M8.3 editor integration (EV-133: GUI
SDL_GPU + ImGui SDL_GPU3, GPU `AssetTextureCache`, offscreen render2d `PlayView` shown by ImGui,
direct-swapchain player as its only windowed view; 2 new play-view tests), M8.4 paper tier
(EV-134: `paper.hpp`, masked/unlit/lit/translucent materials, optional normal maps, Point/Global
forward lights capped at 0/4/8 by Low/Medium/High tiers, paper shaders/smoke/tests), and the first
M8.5 mobile-path slice (EV-135: mobile profile/safe-area/touch/lifecycle/ASTC policy, platform
mobile identity, player wiring, Android NDK preset foundation), and the Android Gradle/SDLActivity
wrapper + APK packaging/staging script (EV-136: `packaging/android/`, `VoyabonActivity` asset
extraction, `build-apk.sh`, `voyabon-android-packaging` staging gate) are delivered locally
(EV-129..EV-136), and EV-138 verifies the real Android arm64 native build + debug Gradle APK
compile locally (Temurin JDK 21, SDK 35, NDK r27c, Gradle 8.12/AGP 8.9.1; APK not
installed/launched); remaining M8.5 iOS/on-device validation is deferred to a later date after
substantial project work (EV-139), while tier-2 lightmaps/shadows/post and
hosted Windows/macOS confirmation and hardware-GPU validation remain pending (Phase 10 is
complete, EV-127). Phase 8b remains
deferred. Phase 9 cross-platform
builds and distribution (Windows x64 first, then SteamOS/SLR4, macOS arm64, major Linux, Googlebook
OS via its Terminal app's Debian Linux VM) is complete (EV-122: P9.0-P9.3 and P9.5-P9.8 delivered;
SteamOS hardware/display and actual Googlebook OS Terminal VM/device validation deferred as
best-effort external checks, not claimed verified), including the full Windows CLI/GUI, the macOS
`.app` + DMG, Linux manylinux packages/AppImage, and packaging; WSL Linux remains the only fully
supported day-to-day environment. Phase 10 (1.0 completion and release, EV-111) is complete
(EV-127; P10.1 player/build-deploy, P10.2 `voyabon init`, P10.3 real-agent acceptance, P10.4
release hygiene, and P10.5 verification delivered); M8.2 Sections A-F (EV-129..EV-132), M8.3
editor integration (EV-133), M8.4 paper tier (EV-134), the first M8.5 mobile-path slice (EV-135),
the Android Gradle/SDLActivity wrapper + APK staging path (EV-136), and the real Android arm64
native build + debug APK compile (EV-138) are delivered locally and remaining M8.5 on-device/iOS
validation is deferred to a later date after substantial project work (EV-139),
while hosted DXBC/MSL and Windows/macOS build confirmation, hardware-GPU/60 FPS validation,
and tier-2 lightmaps/shadows/post remain pending; Phase 11 documentation/onboarding with
renderer-era screenshots is queued (EV-93), and Phase 12 playable card-game depth is complete
(EV-142; P12.1 delivered EV-143; P12.2 delivered EV-144; P12.3 delivered EV-145; P12.4 delivered
EV-146; G-02/G-03/G-04 delivered; platform breadth frozen).

---

## Quick start

Linux (WSL) is the primary development environment. A build needs CMake 3.24+, Ninja, a C++23
compiler, Git, and network access on the first configure for the pinned dependencies.

```sh
git clone https://github.com/Parsa-Mah/Voyabon.git
cd Voyabon
./verify.sh                       # configure, build, and run the full ctest + docs/CI link gate

cli="$PWD/build/src/cli/voyabon"
gui="$PWD/build/src/gui/voyabon-gui"
demo="$(mktemp -d)"

# Scaffold, validate/test, package, and smoke-run a playable project
"$cli" init "$demo/my-game"
"$cli" validate "$demo/my-game"
"$cli" check "$demo/my-game"
(cd "$demo" && "$cli" build my-game)
"$demo/build/my-game/bin/voyabon-player" "$demo/build/my-game" --smoke

# Open the editor on the CardForge showcase in the Play workspace
"$gui" projects/cardforge --play
```

`voyabon init` creates a valid project, `voyabon check` compiles and simulates it, `voyabon build`
writes a deterministic package under `build/<project>/`, and the packaged player runs the fixed-seed
smoke check; `voyabon-player <project-or-package>` opens the SDL_GPU direct-swapchain render2d
Play view (`--render2d` remains accepted as a compatibility flag; GPU/window failure reports a
clear error). `voyabon-gui projects/cardforge` opens the full SDL_GPU + ImGui editor shell
(Home/Art/Design/Code/AI Ops/Play). See [RELEASE_NOTES.md](RELEASE_NOTES.md) for the v1.0.0 release notes,
[CONTRIBUTING.md](CONTRIBUTING.md), [SECURITY.md](SECURITY.md), and [SUPPORT.md](SUPPORT.md).

![Voyabon editor - CardForge Play workspace](documents/images/v1.0.0-play.png)

---

## Scope

Voyabon has three enduring pillars:

1. **Deterministic card engine** - integer game state (no floats; a reserved Q16.16 fixed-point
   utility), seeded RNG, fixed-step simulation, JSON project files, and a rules-engine-first card
   game layer.
2. **Headless simulation backend** - replay, checkpoint seeking, and parallel mass-simulation.
3. **AI-native tooling and editor** - a typed API, curated MCP compatibility, an in-process agent
   loop, and a human editor with role-specific workspaces.

### Current implementation

- Deterministic CardForge duel with mana, `damage`/`heal`/`draw` effects, self/enemy targets,
  and the P12.2 interaction model: priority/stack with instant timing, deterministic triggered
  (`card_played`/`turn_start`/`damage_taken`) and additive continuous effects, documented in
  `documents/engine-design.md` §5.4c.
- P12.3 board, targeting, and zones (`engine-design.md` §5.4d): card `kind` (`spell`/`entity`)
  and entity `health`, board entities with damage/heal/destroy/exile, explicit target selection
  (`self_entity`/`enemy_entity`, `target_id`, deterministic fizzle), discard and per-player
  graveyard/exile/discard/sideboard zones, optional deck `sideboard` files, and showcase cards
  `sentinel`, `flame_lash`, `reinforce`, `sunder`, `banish`, and `forbid`.
- P12.4 card expressiveness (`engine-design.md` §5.4e): `condition` batches over six closed
  state checks, card-level `alternative_cost` (`life`/`discard`, including alternative play
  actions and replay v7 markers), and keywords `ward N`/`hexproof`/`lifesteal`; showcase cards
  `ironclad`, `dusk_stalker`, `crimson_drain`, `execute`, `rally`, and `reckless_blast` are in
  the showdown decks.
- Replay archive/seek and mass-simulation with deterministic aggregates; replay format v7 adds
  the `alternative_cost` play-action marker, v6 adds board/zone state and play-action/stack
  `target_id`, v5 adds explicit `pass` actions and stack/priority state, records per-tick state
  checksums, and serializes 64-bit `seed_hash` values as hex strings (v2-v6 remain readable), and
  `replay-verify`/`replay-diff` report the first divergence.
- Dual-era MCP: legacy `2025-06-18` stdio plus a local modern `2026-07-28` surface
  (`server/discover`, `_meta`, `resultType`, resources, prompts) over `voyabon-service --mcp-http`.
  Nineteen allowlisted, write-gated, audited tools; Bearer tokens map to service
  scopes/approvals. External remote MCP/OAuth is P5.7 (deferred).
- Card DSL compiler and `voyabon check` build-play-read-fix loop.
- `voyabon lsp` over stdio: compiler-backed DSL diagnostics, hover, and completion, including
  unsaved-buffer project checks; external editors and the GUI share the same compiler messages.
- Code workspace: external-editor launch, plaintext project tree, DSL diagnostics, schema/API
  explorer, deterministic simulation controls, activity log, and clipboard gate shortcuts.
- Agent Skills: five shipped `skills/<name>/SKILL.md` skills with references, project overrides,
  MCP `list_skills`/`get_skill`, and `voyabon://skills/...` resources. Skills are read-only teaching
  content; scopes and approvals remain authoritative.
- Transcript-based evals: `voyabon eval run` checks tool selection, input-schema validity, required
  tools, check pass, turn/token budgets, and skill presence; held-out tasks are gated separately.
- Headless deck analysis: quantity-weighted mana curve, average cost, declared effect totals, and
  missing-card diagnostics.
- Deterministic balance reports: win/reason distributions, per-player/card usage and effect totals,
  Wilson 95% win-rate intervals, low-sample warnings, run-to-run signed deltas, compact AI
  summaries, and atomic JSON export.
- One-card sensitivity: leave-one-card-out variants per (card, deck) pair with deterministic win-rate
  deltas.
- Project-wide ID index: duplicate ids, unresolved card/asset/template/deck/duel references, and
  malformed-file findings without failing on an invalid project.
- Seat-balanced matchup matrix across project decks, with optional mirrors.
- Replay viewer model: list archived matches, seek/step ticks, inspect hands/decks/HP/mana, and
  compare two matches at independent ticks.
- Dear ImGui + SDL3 viewport with draw-list cards, project sidebar, card editor, deck editor,
  atomic JSON save/reload, undo/redo, and diagnostics.
- Typed `voyabon-api` services with content-hash ETags, schema manifest, and atomic writes; MCP and
  CLI are adapters over it.
- Authenticated local `voyabon-service`: newline-delimited JSON-RPC over a `0600` Unix socket (or
  opt-in loopback TCP), per-project `read`/`write`/`simulate`/`admin` tokens, role presets,
  deterministic append-only audit, project-confined paths/caps, and a persistent approval queue with
  structured diffs, stale re-review, and exactly-once decisions.
- Collaboration primitives: deterministic three-way JSON merge previews
  (`project.mergePreview`, `voyabon merge`), advisory asset reservations
  (`asset.lock|unlock|lockStatus`), content-free document history (`project.history`,
  `voyabon history`), and durable role handoffs (`handoff.*`, `voyabon handoff`).
- Headless asset pipeline: deterministic image/font import into `assets/` with authoritative
  `.meta.json` sidecars, content hashes, tags/license/source, cached PNG thumbnails, reimport and
  reference guards; cards can carry `visual.template`/`visual.art` ids.
- Art workspace asset browser/inspector: filterable catalog with thumbnails, import form, art
  preview, metadata editing, reimport, reference-guarded delete, and reference diagnostics.
- Card visual templates: typed `templates/*.json`, template editor tabs, card art/template
  bindings, runtime imported fonts, nine-slice frames, full per-card overrides, live composed
  previews, and missing-reference/text-overflow diagnostics.
- Asset/template CLI and MCP adapters, plus a headless ImGui pointer-interaction gate for the
  override/save workflow.
- Headless `voyabon-editor` document tabs, selection/dirty state, and bounded undo/redo commands.
- v1.0 hardening: sanitizers, format versioning, pinned dependency hashes, packaging, and
  performance budgets.

### Post-v1.0 direction

- **Typed API first:** implemented; one service layer for project, card, deck, simulation, authoring,
  and check operations; CLI, GUI, and MCP become clients.
- **Editor workspaces:** implemented; docking, document tabs, Art, Design, Code, AI Ops, and Play
  layouts over a shared panel/document model.
- **Art pipeline:** complete through Phase 3: asset import, metadata, thumbnails, asset
  browser/inspector, card visual templates, per-card art assignment and overrides, runtime fonts,
  nine-slice, live composed previews, and CLI/MCP adapters.
- **Design and balance:** complete through Phase 4: deck search/filter and mana curve, balance
  dashboard with deterministic reports and run comparison, matchup matrix, replay viewer, and
  `voyabon balance` / `voyabon matchup` CLI adapters over the typed API. Post-Phase 5 quality
  items (Q-18/Q-19) add Wilson intervals, low-sample warnings, one-card sensitivity, and the
  project-wide ID index.
- **Permissions and AI operations:** service foundation (tokens/scopes/audit), the persistent
  approval queue/diffs (P5.1/P5.2), the local dual-era MCP + teaching resources/prompts (P5.3), the
  Code workspace/LSP (P5.4), Agent Skills/evals and the AI Ops control plane (P5.5), and server-side
  code mode (P5.6) are implemented. External remote MCP/OAuth is P5.7 (deferred).
- **AI teaching layer:** `describe()`-backed MCP resources (manifest, schema, docs, examples,
  project objects, reports), six workflow prompts, five shipped skills, and a held-out eval suite.
  No fine-tuning. The repository also ships [`AGENTS.md`](AGENTS.md) and [`llms.txt`](llms.txt) for
  coding agents; see [`documents/ai-context.md`](documents/ai-context.md).
- **Secure object store:** Phase 6 delivered as `voyabon-vault` - Argon2id master keys,
  project-KEK/per-object-DEK envelope encryption, XChaCha20-Poly1305 secretstream, context-bound
  versioned headers, and crypto-shredding (EV-79), plus canonical key-envelope JSON, passphrase
  unlock, and atomic `0600`/`0700` sealed-object files with bounded reads (EV-80). The service holds
  the unlocked key (EV-82) and exposes admin
  `vault.create|unlock|recover|recovery|recoveryShamir|rotate|rotateProject|lock|status` and scoped
  `object.list|read|view|write|delete|history|diff`; writes keep a 20-revision sealed history, diff
  is text/JSON-aware, delete shreds all revisions, master-key rotation rewraps the KEK without
  re-encrypting objects, project-KEK rotation rewraps every object header with journal-backed crash
  recovery, one-time project-bound recovery codes and 2-of-3 Shamir shares can be created, consumed,
  or re-minted, held keys
  are page-locked, core dumps are disabled, and an idle watchdog zeroizes the key (EV-83/EV-84/
  EV-85/EV-87/EV-88). EV-86 adds opt-in sealed projects: `project.seal` migrates project documents into
  `sealed/objects` with a canonical manifest, the service serves the typed API from an owner-only
  `.voyabon/worktree` while unlocked and reseals changed files after writes, and `project.unseal`
  restores the plaintext tree. EV-87 adds the code-like object/project view with schema and
  line/column diagnostics, plus `voyabon diff` and `voyabon export --plaintext`. EV-88 adds the
  isolated-service deployment guidance and the explicit metadata-leakage policy; a separate isolated
  key process and an encrypted manifest are not implemented.
- **Collaboration (Phase 7 complete):** `project.mergePreview` returns a
  deterministic three-way JSON merge with JSON Pointer conflicts (read-only; applying a clean merge
  still uses `expectedEtag`), `voyabon merge` exposes it locally and through the service, and
  `asset.lock|unlock|lockStatus` keep the advisory `.voyabon/asset-locks.json` reservation store
  (0600, flock-guarded, stale-owner takeover, admin force-unlock) enforced on
  `asset.update|reimport|delete`. `project.history` returns a bounded, content-free audit timeline
  with actor/role, action, document/asset, etag chain, and approval links; `voyabon history` exposes
  it locally or through the service. 7.4 adds durable role handoffs
  (`handoff.create|list|get|accept|decline|complete|cancel`, `.voyabon/handoffs.json`) with
  matching-role acceptance, admin force, and `handoff_id` history links. Locks and handoffs are
  advisory and do not cover embedded API or same-UID access. The full Git-plus-API review workflow
  is in [`documents/collaboration.md`](documents/collaboration.md).
- **General 2D engine:** Phase 8a is activated (EV-95); M8.0's SDL_GPU/ImGui spike
  (`src/render2d/voyabon-render2d-spike`), M8.1's headless `voyabon-render2d` library, and M8.2
  Sections A-F (EV-129..EV-132: `CompositeLayout`, bitmap font/text batching, committed
  SPIR-V/DXBC/DXIL/MSL shader artifacts, optional `voyabon-render2d-sdlgpu` backend, opt-in
  `voyabon-render2d-gpu-smoke` with `--expect-format`/`--swapchain`/`--benchmark`, 1,000/2,000-
  sprite headless draw-call/performance budgets, `voyabon-play-scene` image cache/card
  adapter/read-only Play scene builder, opt-in `voyabon-player --render2d` preview, local WSL
  llvmpipe hidden-window swapchain validation, and hosted Windows DXBC/macOS MSL smoke steps
  pending confirmation), M8.3 editor integration (EV-133: SDL_GPU/ImGui SDL_GPU3 GUI, GPU
  `AssetTextureCache`, offscreen render2d `PlayView` shown in ImGui, direct-swapchain player), and
  M8.4 paper tier (EV-134: `paper.hpp` quality tiers, masked/unlit/lit/translucent materials,
  optional normal maps on Lit sprites, Point/Global forward lights capped at 0/4/8 by
  Low/Medium/High tiers, `masked.frag`/`lit.frag` artifacts, 50 render2d tests, default GPU-smoke
  paper checks) exist locally; 1.1 viewport in progress (M8.5 mobile path delivered locally,
  Android arm64 native build + debug APK compile verified EV-138, iOS/on-device validation
  deferred to a later date after substantial project work by EV-139). Phase 8b remains deferred;
  tier-2 lightmaps/shadows/post, hosted confirmation, and hardware-GPU/60 FPS validation remain.
  The renderer plan is in
  [`documents/2d-renderer.md`](documents/2d-renderer.md).
- **1.0 completion:** Phase 10 is complete (EV-111; P10.1 player/build-deploy delivered, EV-123;
  P10.2 `voyabon init` and P10.3 real-agent acceptance delivered, EV-125; P10.4 release hygiene
  and P10.5 verification delivered, EV-127), closing the development-environment/toolchain 1.0
  definition (framing confirmed by EV-142) with the player/build-deploy path, `voyabon init`, a
  recorded real-agent design -> deploy run, and the tagged v1.0.0 release. The viewport work (M8.3/M8.4 and the first M8.5 mobile slice delivered
  locally; Android native build + debug APK compile verified EV-138; remaining M8.5 on-device/iOS
  validation deferred to a later date by EV-139) is 1.1, not 1.0.
- **Documentation and onboarding:** queued as Phase 11 after Phase 10's 1.0 release, the Phase 8a
  M8.2/M8.3/M8.4 renderer/editor integration, and a presentable GUI/viewport. The README will mix
  Godot-style quick starts, visuals, and community sections with Unreal-style source-build, branch,
  platform, and licensing detail; screenshots must come from the real renderer, not mockups.
  EV-142 prioritizes this rewrite and AUD-P2-04 canonical status/count consolidation.
- **Playable card-game depth:** Phase 12 is complete (EV-142; G-02/G-03/G-04 in scope): P12.1
  showcase termination is delivered (EV-143), P12.2 is delivered (EV-144: effect queue/ordering
  contract, priority/stack and instant timing, deterministic triggered/continuous effects), P12.3
  is delivered (EV-145: board entities, explicit targeting, graveyard/exile/discard/sideboard
  zones, replay v6, balance formats v2/v4), and P12.4 is delivered (EV-146: conditions,
  alternative costs, keywords, replay v7, showcase expressive cards). Platform breadth is
  frozen; other gaps stay unscheduled.

### Explicitly out of scope for now

- A full general 2D scene/asset editor before Phase 8b.
- Networking and real-time collaborative editing.
- Hosted CI beyond the free public-repo standard runners in Phase 9 (no paid CI/larger runners).
- A database-backed event log.

---

## Documents

All project documents live in [`documents/`](documents/).

| Document | Purpose |
|---|---|
| [`documents/blueprint.md`](documents/blueprint.md) | The research vision and architectural rationale |
| [`documents/roadmap.md`](documents/roadmap.md) | Future-only phase plan, exit criteria, risks |
| [`documents/ai-context.md`](documents/ai-context.md) | AI teaching/context layer: resources/prompts/skills/evals, no fine-tuning |
| [`documents/known-issues.md`](documents/known-issues.md) | Verified current state, defects, quality gaps |
| [`documents/gap-register.md`](documents/gap-register.md) | Gap register: unscheduled gaps and scope guardrails (not a roadmap); G-02/G-03/G-04 delivered in Phase 12 (EV-144/EV-145/EV-146) |
| [`documents/engine-design.md`](documents/engine-design.md) | Engine, API, editor, and security architecture |
| [`documents/2d-renderer.md`](documents/2d-renderer.md) | Phase 8 2D renderer plan (Phase 8a activated; M8.0/M8.1, M8.2 Sections A-F, M8.3, M8.4 paper tier, the first M8.5 mobile slice, and the Android arm64 native build + debug APK compile delivered locally; hosted DXBC/MSL and hardware-GPU validation pending; remaining M8.5 iOS/on-device validation deferred to a later date by EV-139) |
| [`documents/mobile.md`](documents/mobile.md) | M8.5 mobile path: decisions, delivered slices, Android build/APK verification status, and deferred iOS/on-device validation |
| [`documents/platforms.md`](documents/platforms.md) | Phase 9 platform support matrix, toolchains, build recipes, distribution, determinism scope, limits |
| [`documents/googlebook.md`](documents/googlebook.md) | Phase 9 P9.7 Googlebook OS Terminal app Debian Linux VM install/test, validation checklist, APK decision |
| [`documents/service-security.md`](documents/service-security.md) | Authenticated service, tokens/scopes, approval queue, audit, path policy, threat model |
| [`documents/collaboration.md`](documents/collaboration.md) | Git-plus-API review workflow, merge previews, asset reservations, history/diffs, role handoffs |
| [`documents/AIWorkflow.md`](documents/AIWorkflow.md) | Append-only decision and event log |
| [`documents/mcp-conformance.md`](documents/mcp-conformance.md) | MCP subset, tool surface, trust boundary |
| [`documents/fuzzing.md`](documents/fuzzing.md) | Deterministic mutation fuzz gate |
| [`documents/migration-to-native-linux.md`](documents/migration-to-native-linux.md) | WSL/Linux migration history + multi-OS addendum |

[`AIHelper.md`](AIHelper.md) (project root) is the compact, durable knowledge base for AI assistants.
[`AGENTS.md`](AGENTS.md) provides repository instructions for coding agents, and [`llms.txt`](llms.txt)
is a compact docs index for agents that discover documentation over HTTP.

---

## Workspace

```
documents/   # vision, future roadmap, design, decisions, known issues
src/
  core/      # deterministic library: integer state, reserved Q16.16 utility, RNG, loader, schema
  duel/      # CardForge game layer
  replay/    # JSONL archive, checkpoint seek, mass simulation
  balance/   # headless deck analysis, balance reports, matchup matrix
  eval/      # transcript-based evals with a held-out gate
  skills/    # Agent Skills parser/discovery with references
  code/      # code mode: generated SDK, manifest/docs search, QuickJS-ng runtime
  mcp/       # MCP server + curated tools + security harness
  dsl/       # card DSL compiler
  lsp/       # card DSL language server over stdio
  agent/     # build-play-read-fix loop
  cli/       # "voyabon" headless runner over the typed API
  gui/       # Dear ImGui + SDL_GPU viewport/editor (PlayView offscreen render2d)
  api/       # typed service layer: project/card/deck/asset/simulation/check/schema
  service/   # authenticated local JSON-RPC service: tokens, scopes, audit, approvals, dispatch
  vault/     # libsodium crypto primitives: keys, envelopes, sealed objects, recovery
  editor/    # headless document tabs, selection, dirty state, command stack
  render2d/  # headless DrawList/Camera2D/batcher + paper profile + shaders + optional SDL_GPU backend/smoke + M8.0 spike
  platform/  # internal portability layer: files, locks, sockets, spawn, argv/stdio, paths (P9.0)
tests/       # GoogleTest suites + determinism/transport/fuzz/performance gates
projects/    # game projects; cardforge/ is the showcase
verify.sh    # local gate: configure, build, ctest (wraps cmake/verify.cmake)
verify-sanitizers.sh   # ASan+UBSan and TSan builds + tests (portable CMake script)
verify-determinism.sh  # cross-build determinism (portable CMake script)
verify-install.sh      # install + CPack package smoke (POSIX)
LICENSES/    # verbatim third-party license texts
```

---

## Build and test

The verified development environment is **native WSL Linux**. Phase 9 (cross-platform builds and
distribution, EV-97; complete in EV-122) targets Windows x64 (MSVC 14.51+/VS 2026; clang-cl 19+ (20 tested) + xwin from
WSL), SteamOS via the pinned steamrt4 SDK and Steam Linux Runtime 4.0, macOS arm64 (Xcode 27), major
Linux (manylinux_2_28), and Googlebook OS through its Terminal app's Debian Linux VM (ChromeOS
Crostini dropped in EV-118; no native Googlebook OS/editor Android APK scheduled). P9.0 (EV-98) added the `voyabon-platform` library,
`CMakePresets.json`, and portable CMake gate scripts; P9.1 (EV-99/EV-100/EV-101) added engine-only
component options/presets, a green clang-cl+xwin engine/MCP cross-build, a native MSVC 14.52
engine/MCP build with 29/29 Windows tests, and a promoted hosted `windows-2025` engine/MCP workflow
that also passes 29/29, with byte-identical fixed-seed MCP output on Windows x64 and Linux x86_64.
P9.2 stage 1 (EV-102) adds a separate vault component, the pinned libsodium MSVC archive, owner-only
protected DACLs, and a native `windows-vault-msvc-release` gate with 30/30 tests (the hosted
`windows-vault` job is also green). Stage 2 (EV-103) adds platform TCP/listener, owner-only appender,
case-insensitive containment, and the Windows service/MCP-HTTP transport; the
`windows-service-msvc-release` preset passed 44/44 natively, and its hosted job was green in EV-103
(pre-EV-140; the ImGui-only interaction test is now GUI-gated, so the current GUI-off preset is
expected to register 43 tests pending a Windows re-run). P9.3
(EV-104) adds the full Windows CLI/GUI build: the GUI is a Windows GUI-subsystem SDL_main binary
with the shared DPI/long-path/UTF-8 manifest, `windows-msvc-release` passes 54/54 tests natively
and 55/55 in the hosted full preset, release PDBs are installed, and
`cmake/verify-windows-package.cmake` produces and verifies ZIP and NSIS packages; the hosted
`windows-full` job is green in run 49247597561 at `81c4eec` (P9.3's first green was 49165253187).
P9.4's pinned SteamRT4 SDK container gate (`./verify-steamrt4.sh` and `linux-steamrt4.yml`) is green
in hosted run 49176511654 (58/58, SDL Wayland/X11/Vulkan asserted) and in runs
49669949774/49917062527 (60/60 + install smoke); SteamOS Deck/Machine and display/gamescope/Vulkan
verification are deferred as best-effort external validation (EV-122; not claimed verified).
P9.5 adds the hosted `macos-26` arm64 gate:
`macos-arm64-release` builds the full product (59/59 tests), ships `Voyabon.app` with the CLI,
signs the bundle ad-hoc, and `cmake/verify-macos-package.cmake` verifies the installed layout, TGZ,
and a mounted DragNDrop DMG; it is green in run 49271131063 at `f8daf1d`. Notarization remains a
follow-up requiring an Apple Developer account. P9.8's cross-OS gate was green in hosted run
49247597561 as 33 CLI/MCP checks; EV-119 expands `tests/cross_os_determinism.cmake` to 35 fixed-seed
outputs (adds deterministic `service manifest` and `voyabon-gui --smoke` JSON), keeps live service
transport excluded by decision (random tokens; covered by platform suites), decides Windows ASan is
out of Phase 9 (static `/MT` vs MSVC ASan dynamic CRT), adds a SteamRT4 installed-package smoke,
and adds the portable docs/CI link check (`cmake/verify-docs-links.cmake`, wired into `./verify.sh`
and `linux-manylinux.yml`); EV-120 records the hosted confirmation: 35/35 identical manifest in run
49669949707 at `efdc8ff`, SteamRT4 install smoke (60/60) in run 49669949774, and docs/CI link check
in run 49669949645. EV-121 fixes the Windows transient read race during atomic replace (`2ebdfae`)
and NSIS PATH (`4e5f19b`) and switches the manylinux image to Rackspace's EPEL mirror with dnf
retries (`228a479`); all four workflows are green at `228a479` (cross-platform 49917062206:
Windows full 55/55 + ZIP+NSIS, 35/35 identical; macOS 49917062141: 60/60; SteamRT4 49917062527:
60/60 + install smoke; manylinux 49917062318: 60/60 + docs/CI link check + five distro smokes).
Phase 9 is complete (EV-122): SteamOS hardware/display and actual Googlebook OS Terminal VM/device
validation are deferred as best-effort external checks and are not claimed verified. P9.7
install/test steps and the no-native-APK decision are documented in
[`documents/googlebook.md`](documents/googlebook.md) (EV-118). The renamed `googlebook-debian-12`
hosted proxy job is green in run 49650429872 at `5bfb2d2`. Recipes are documented in
[`documents/platforms.md`](documents/platforms.md).

- **One command:** `./verify.sh` - configure (Ninja), build, run the full `ctest` gate, and run the
  docs/CI link check (`cmake/verify-docs-links.cmake`).
- **SteamRT4:** `./verify-steamrt4.sh` - build + ctest + installed-package smoke inside the pinned
  `steamrt4/sdk:4.0.20261110.268882` container; `VOYABON_STEAMRT4_IMAGE` overrides the pin.
- **macOS:** `cmake -DVOYABON_BUILD_DIR=build-presets/macos-arm64-release -P
  cmake/verify-macos-package.cmake` - ad-hoc sign `Voyabon.app`, install, smoke the CLI/GUI, build
  TGZ + DMG, and verify the mounted package.
- **Googlebook OS:** inside the Terminal app's Debian Linux VM, run `packaging/linux/googlebook-verify.sh`
  (or `--tarball`/`--deb`) to smoke an installed/extracted package; the Debian 12 userland proxy is
  `./verify-manylinux.sh --distro googlebook`.
- **Portable gates:** `cmake -P cmake/verify.cmake` (same build+ctest+docs links), plus
  `cmake -P cmake/verify-docs-links.cmake`, `cmake/verify-sanitizers.cmake`, and
  `cmake/verify-determinism.cmake`; the shell scripts wrap them.
- **Manual:** `cmake -B build -G Ninja && cmake --build build && ctest --test-dir build --output-on-failure`
- **Presets:** `linux-debug`, `linux-release`, `linux-asan`, `linux-tsan` (verified), the Windows
  engine/vault/service subsets, the full `windows-msvc-release` preset (verified natively 54/54 and
  hosted 55/55 + ZIP/NSIS package gate), and `macos-arm64-release` (verified hosted 59/59 + signed
  `.app`/DMG); `steamrt4-release` is verified in the pinned container (58/58),
  `windows-clangcl-xwin-release` is green locally and in hosted `windows-clangcl` (run 50091533998,
  EV-126) for the engine/MCP cross-build, and `manylinux-release` is verified locally and hosted in
  the pinned container (packages, run 49642468803; 50091533900 in EV-126).
- **Sanitizers:** `./verify-sanitizers.sh` - ASan+UBSan (`build-asan`) and TSan (`build-tsan`).
- **Cross-build determinism:** `./verify-determinism.sh` - `-O0` vs `-O2` byte identity, optional
  clang++ and `VOYABON_SECOND_CLI_BIN`.
- **Cross-OS manifests:** `cmake -DCROSS_OS_CLI_BIN=... -DCROSS_OS_MCP_BIN=... -DCROSS_OS_GUI_BIN=...
  -P tests/cross_os_determinism.cmake` writes 35 output hashes (34 without the GUI smoke); compare
  two manifests with `-DMANIFEST_A=... -DMANIFEST_B=... -P
  tests/compare_cross_os_manifests.cmake` (also the hosted `cross-os-determinism` job).
- **Schema:** `./build/src/cli/voyabon schema [--kind ...]`.
- **Assets:** `./build/src/cli/voyabon asset import <project> --source art.png --id my-art` and
  `asset list|get|update|reimport|delete|references|thumbnail`.
- **Merge preview:** `voyabon merge <project> --base FILE --local FILE --remote FILE` (local) or
  `--path PATH --token T` (service); prints `clean`/`merged`/`conflicts` and exits non-zero on
  conflicts. Applying the merged JSON still uses the normal typed-API write with `expectedEtag`.
- **Document history:** `voyabon history <project> [--path PATH | --asset ID] [--limit N]
  [--before SEQ] [--format json|text] [--audit-log FILE] [--token T]`; local mode reads the audit
  log, service mode calls `project.history`.
- **Role handoffs:** `voyabon handoff list <project> --mine --token T`;
  `voyabon handoff create <project> --kind card|deck|template|asset --id ID
  --to-role ROLE [--note TEXT] [--etag ETAG] --token T`;
  `voyabon handoff get|accept|decline|complete|cancel <project> <id> --token T`;
  admin decisions accept `--force`.
- **Templates:** `./build/src/cli/voyabon template create <project> --file template.json` and
  `template list|get|update|delete|references`.
- **Balance:** `./build/src/cli/voyabon balance <project> --matches 64 [--jobs J] [--baseline PATH]`
  `[--report PATH] [--log PATH]`.
- **Matchups:** `./build/src/cli/voyabon matchup <project> --matches 8 [--decks all|a,b] [--mirrors]`
  `[--report PATH]`.
- **Sensitivity:** `./build/src/cli/voyabon sensitivity <project> --matches 64 [--jobs J] [--cards a,b]`
  (one leave-one-card-out variant per card/deck pair).
- **Project index:** `./build/src/cli/voyabon index <project>` (duplicate ids and unresolved
  references; exits non-zero when findings exist).
- **Language server:** `./build/src/cli/voyabon lsp [--project <project>]` (stdio Content-Length
  JSON-RPC; diagnostics, hover, completion for `cards/*.dsl`).
- **Editor:** `./build/src/gui/voyabon-gui <project> [--workspace home|art|design|code|ai-ops|play]`.
  The Design workspace shows the Balance and Replay panels; the Code workspace shows external-editor
  launch, project tree, DSL diagnostics, schema/API explorer, simulation controls, log, and gates.
- **Service:** `./build/src/service/voyabon-service <project> [--socket PATH|--listen 127.0.0.1:PORT]`
  `[--mcp-http 127.0.0.1:PORT] [--mcp-http-workers N] [--mcp-http-timeout-ms N]`
  `[--mcp-docs-root PATH] [--mcp-examples PATH]`
  `[--connection-idle-timeout-ms N] [--vault-idle-timeout-ms N]` (defaults: connection idle
  300000 ms; vault auto-lock 900000 ms, 0 disables auto-lock);
  `voyabon token create|list|revoke`, `voyabon service status|socket|manifest|shutdown`, and
  `voyabon approval list|get|approve|reject`. Vault/object/handoff calls use
  `voyabon service call <project> --method vault.status|vault.create|vault.rotate|vault.rotateProject|object.list|object.view|project.list|project.read|project.view|project.diff|project.history|project.mergePreview|asset.lock|asset.unlock|asset.lockStatus|handoff.create|handoff.list|handoff.get|handoff.accept|handoff.decline|handoff.complete|handoff.cancel|...`
  `--token TOKEN [--params JSON|--params-file PATH]`; sealed files live under `.voyabon/objects`
  with bounded history under `.voyabon/history`. Sealed projects use
  `project.sealStatus|project.seal|project.unseal` (admin for the latter two); their ciphertext
  lives under `sealed/` and the unlocked working tree under `.voyabon/worktree`. The modern MCP endpoint is `POST /mcp`; port 0
  binds an ephemeral port and the startup JSON reports it.
- **Diff/export:** `voyabon diff <project> --token T --path PATH [--from ETAG] [--to ETAG]`
  diffs sealed object revisions; `--left PATH --right PATH` diffs two project documents.
  `voyabon export --plaintext <project> --out DIR --token T [--kind project|objects] [--path PATH]`
  writes decrypted project documents or object-store content.
- **MCP:** `./build/src/mcp/voyabon-mcp [--allow-write] [--allowed-tools name,...]
  [--skills-root PATH]` (legacy stdio plus the modern `server/discover` probe; use the service
  `--mcp-http` for the full modern surface).
- **Skills:** `./build/src/cli/voyabon skills list|get <name>|validate`
  `[--root PATH] [--project PATH]`.
- **Evals:** `./build/src/cli/voyabon eval list <suite.json>` and
  `voyabon eval run <suite.json> [--transcripts PATH] [--project PATH] [--skills-root PATH]`.
- **Replay diagnosis:** `voyabon replay-verify <log> --project P [--match ID]` and
  `voyabon replay-diff <log-a> <log-b> --project P [--match-a ID] [--match-b ID]`.
- **Code mode:** `voyabon code search <project> [--query TEXT] [--kinds methods,schemas,docs]`,
  `voyabon code sdk [--format js|ts]`, and
  `voyabon code run <project> (--script TEXT|--script-file PATH) --token T` (search/sdk are local;
  run uses the authenticated service and its scopes/approval queue).
- **Fuzzing:** `./build/tests/voyabon-fuzz-tests`; see [`documents/fuzzing.md`](documents/fuzzing.md).
- **Performance:** ctest `voyabon-performance`.
- **Formatting:** `cmake --build build --target format` or `format-check`.
- **Install/package:** `./verify-install.sh`.

The current Linux suite is 70 ctest tests / 757 GoogleTest cases plus the determinism, transport,
fuzz, performance, service, merge, asset-lock, document-history, handoff, approval, vault service,
sealed project, MCP HTTP, LSP stdio, skills/eval, code mode, AI Ops, and GUI smoke gates. The
default gate includes the `voyabon-render2d-shaders` hash check (30 files), the 50-case
`voyabon-render2d` suite (with 1,000/2,000-sprite draw-call/performance budgets and M8.4 paper
material/lighting tests), the 8-case `voyabon-mobile` suite, the `voyabon-android-packaging`
staging gate, `voyabon-play-scene` tests, and the M8.3 `voyabon-gui-play-view` tests;
`ctest` must be green before feature work. `voyabon-render2d-gpu-smoke` includes the paper smoke
checks and adds opt-in `--expect-format`/`--swapchain`/`--benchmark` modes for the GPU smoke and
local measurements.

Hosted CI now covers the Windows engine/MCP, vault, service, and full package gates (with a DXBC
GPU shader smoke step wired); the macOS arm64 `.app`/DMG gate (with an MSL GPU shader smoke step
wired); the SteamRT4 container build; and the Linux CLI/MCP cross-OS manifest; the first hosted
DXBC/MSL smoke run is pending confirmation. The local `./verify.sh` gate remains authoritative for
the Linux sanitizer, determinism, and install checks.

**Language and build system:** C++23, CMake >=3.24 (4.5.x compatibility is a Phase 9 gate) + Ninja;
per-platform presets are defined in `CMakePresets.json` (Linux, Windows, and macOS verified;
SteamRT4 and manylinux gates in progress). Dependencies: nlohmann/json (MIT), GoogleTest
(BSD-2-Clause), Dear ImGui docking branch (MIT, pinned commit), SDL3 (zlib), stb (public domain /
MIT, pinned commit; asset image probing and thumbnails), QuickJS-ng (MIT, pinned; code-mode
runtime), libsodium 1.0.22 (ISC; Phase 6 vault crypto; Windows fetches the pinned MSVC x64 static
archive, with `VOYABON_SODIUM_ROOT` as the override), and SDL_shadercross commit `2397ead4` (Zlib;
build-time-only offline shader compiler for the committed render2d artifacts). All dependency
archives are pinned with a SHA256 `URL_HASH`.

**Naming conventions:** international C++ style (Google/LLVM) - PascalCase types, camelCase
functions, snake_case files, lowercase namespaces. No Unreal Engine style.

---

## Install and package

The `Runtime` install component contains the executables, the CardForge showcase, and the
README/LICENSE/third-party notice bundle:

```sh
cmake --install build --prefix /tmp/voyabon
/tmp/voyabon/bin/voyabon check /tmp/voyabon/share/voyabon/projects/cardforge --no-compile
/tmp/voyabon/bin/voyabon-gui --smoke /tmp/voyabon/share/voyabon/projects/cardforge
```

Build a relocatable TGZ package with a SHA256 checksum:

```sh
cpack --config build/CPackConfig.cmake -G TGZ -B dist
```

`./verify-install.sh` is the local release check. Static library/header installation is
intentionally not provided until there is a supported embedding API.

Linux distribution packages (manylinux_2_28, glibc 2.28 baseline) are built and smoke-tested in
containers with `./verify-manylinux.sh`:

```sh
./verify-manylinux.sh                # manylinux build + TGZ/DEB/RPM/AppImage + distro matrix
./verify-manylinux.sh --build-only   # packages under build-presets/manylinux-release/_packages/
```

The Flatpak manifest is `packaging/flatpak/org.voyabon.Voyabon.yml`.

---

## Execution environment

**WSL Linux is the verified development environment.** OpenCode, builds, tests, git, and day-to-day
commands run natively in WSL. The workspace stays on the Windows `D:\Projects\MyOwnGameEngine` drive
(visible as `/mnt/d/Projects/MyOwnGameEngine`) as a file repository. Phase 9 adds multi-OS release
builds (MSVC 2026 on Windows/CI, clang-cl+xwin from WSL, Xcode 27 on macOS, steamrt4/manylinux
containers) without moving day-to-day work out of WSL; see
[`documents/platforms.md`](documents/platforms.md). LM Studio runs on the Windows host and is reached
from WSL over localhost. Details: [`AIHelper.md`](AIHelper.md) and
[`documents/AIWorkflow.md`](documents/AIWorkflow.md).

---

## License

Apache-2.0. See [LICENSE](LICENSE). Copyright 2026 Voyabon contributors.
