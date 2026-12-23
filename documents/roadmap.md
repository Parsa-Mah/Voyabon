# Voyabon Roadmap

Forward-looking plan only. Completed work is recorded in
[`AIWorkflow.md`](AIWorkflow.md); the verified current state and defects live in
[`known-issues.md`](known-issues.md). Completed phases are removed from the active plan and may
remain only as compact exit-criteria records; update `AIHelper.md` and the relevant design docs
when a phase closes.

- **Vision source of truth:** [`blueprint.md`](blueprint.md)
- **Audit backlog (2026-12-15, EV-112):** The judge audit findings and prioritized TODO list are in
  [`known-issues.md`](known-issues.md) section 6. Phase 9 is complete (EV-122) with SteamOS
  hardware/display and actual Googlebook OS Terminal VM/device validation deferred as best-effort
  external checks; P0 output-quality gates were cleared by EV-113..EV-115, P1 post-Phase-9
  hardening (AUD-P1-01..10) was completed locally by EV-124. P3 decisions were made in EV-142
  (AUD-P3-01..03): Phase 12 playable card-game depth is activated, v1.0.0 is confirmed as the
  development-environment/toolchain release, and AUD-P2-04 status-prose consolidation + Phase 11
  are prioritized while platform breadth is frozen; EV-143 delivers Phase 12 P12.1 (the default
  CardForge match now ends by elimination), EV-144 delivers P12.2 (effect queue/ordering
  contract, priority/stack/instant timing, triggered/continuous effects), EV-145 delivers
  P12.3 (board/card entities, explicit targeting, scoped zones and sideboard, replay v6 with
  legacy readability, DSL/schema/loaders/balance/skills/evals/tests updates), and EV-146 delivers
  P12.4 (conditions, alternative costs, keywords, replay v7 with v2-v6 readability, DSL/schema/
  LSP/GUI/player/MCP/skills/evals/tests updates; Phase 12 complete); AUD-P2-03/P2-04 remain open.
- **Last updated:** 2026-12-23 (EV-146 delivers Phase 12 P12.4: conditions, alternative costs,
  keywords/abilities, replay format v7 with v2-v6 readability, DSL/schema/LSP/GUI/player/MCP/
  skills/evals/tests updates, and the six expressive CardForge showcase cards; Phase 12 complete.
  EV-145 delivered P12.3: card entities and board model, explicit entity targeting,
  graveyard/exile/discard/sideboard zones, deck sideboard loader/schema, replay format v6 with
  v2-v5 readability, balance/DSL/LSP/GUI/player/MCP/skills/evals/tests updates. EV-144 delivered
  P12.2: documented effect queue/ordering
  contract, priority/stack with instant timing, deterministic triggered/continuous effects,
  replay v5 with legacy v2-v4 readability, DSL/schema/skills/tests/evals updates. EV-143 delivered P12.1: the default CardForge showcase
  match now ends with `reason: "eliminated"` at tick 16 after rebalancing the two decks, with
  check/simulate regression gates. EV-142 records the P3 audit decisions:
  Phase 12 playable card-game depth is activated, v1.0.0 is confirmed as the development-environment/toolchain release, and
  platform breadth is frozen in favor of Phase 11/product work; EV-139 defers remaining
  Android/mobile on-device validation and the
  iOS project/build to a later date after substantial project work; delivered M8.5 Android slices
  and EV-138 compile remain, and on-device validation is no longer the next item. EV-138 verifies the real Android arm64 native build and debug Gradle APK compile locally with Temurin JDK 21, Android SDK 35, NDK r27c, and Gradle 8.12/AGP 8.9.1: arm64 `libSDL3.so`/`libmain.so` and `VoyabonActivity` compiled into a 53 MB debug APK; `platform_posix.cpp` uses `/dev/urandom` on Android API 26; the APK is not installed/launched, and iOS/on-device validation remain deferred and not claimed; 70/70 ctest, 657 GoogleTest cases); EV-136 delivers the Android Gradle/SDLActivity wrapper and APK packaging/staging script locally: `packaging/android/app/` (`VoyabonActivity` extracts bundled `assets/voyabon/` to internal storage and passes the path to `SDL_main`), `packaging/android/build-apk.sh` (SDL android-project copy + wrapper overlay + jniLibs + project/package asset staging + Gradle `assembleDebug` or `--stage-only`), and the `voyabon-android-packaging` staging gate; iOS Xcode project/build, APK install/launch, and on-device validation remain deferred and not claimed; 70/70 ctest, 657 GoogleTest cases. EV-135 delivered the first M8.5 mobile-path slice locally: SDL-free mobile profile/safe-area layout/touch mapping/lifecycle and ASTC4x4/RGBA8 texture policy in `voyabon-render2d`, `targetPlatform()` android/ios + `isMobilePlatform()`, `voyabon-player` touch/lifecycle/safe-area wiring, Android NDK preset/toolchain scaffolding, 8 mobile + 1 platform test cases. EV-134 delivers M8.4 paper tier locally: `paper.hpp`/`paper.cpp` with `QualityTier`/`LightingSettings`/`prepareLighting`, masked/unlit/lit/translucent material paths, optional normal maps on Lit sprites, Point/Global forward lights capped at 0/4/8 by Low/Medium/High tiers, new `masked.frag`/`lit.frag` shader artifacts and 30-entry hash manifest, 8 new headless tests (50 render2d tests total), and a default GPU-smoke paper scene verified on WSL llvmpipe SPIR-V; tier-2 lightmaps/shadows/post and on-device M8.5 validation (deferred by EV-139) remain, hosted Windows DXBC/macOS MSL confirmation and hardware-GPU validation remain pending. EV-133 delivers M8.3 editor SDL_GPU integration: GUI uses SDL_GPU + ImGui SDL_GPU3 with `GpuDevice`-backed `AssetTextureCache`, the Play workspace renders its read-only scene through `voyabon-play-scene`/`Renderer2D` into an offscreen ImGui image (`PlayView`, click hit routing through the rules API), and `voyabon-player` uses the direct-swapchain render2d view as its only windowed view (no SDL_Renderer fallback); new `voyabon-gui-play-view` test; local WSL X11/llvmpipe launch smoke only; hosted confirmation and hardware-GPU validation remain pending. EV-132 delivers M8.2 Section F: extended headless render2d tests to 42 cases with 1,000/2,000-sprite draw-call budgets (4 typical < 20, 40-layer worst case 40 < 50), pinned 2,000-sprite snapshot hashes and a 60-frame CPU frame budget; `voyabon-render2d-gpu-smoke` `--expect-format`/`--swapchain`/`--benchmark` modes with hidden-window swapchain validation on WSL X11/llvmpipe and local llvmpipe timing; Windows DXBC/macOS MSL smoke steps wired in hosted CI; 67/67 ctest, 638 GoogleTest cases; hosted DXBC/MSL confirmation and hardware-GPU/60 FPS validation remain pending and are not claimed. EV-131 delivered M8.2 Section E: new SDL-free `voyabon-play-scene` library (`ImageTextureCache` via stb_image + `GpuDevice`, `gui::CardRenderPlan` -> `render2d::DrawList` adapter with nine-slice/cover/contain/text layout, read-only `capturePlayScene`/`buildPlayScene` table/card scene with hit targets), shared `voyabon-gui-visuals` card composer, opt-in `voyabon-player --render2d` direct-swapchain preview with SDL_Renderer fallback and SDLGPU-off stub, and 6 headless play-scene tests. EV-130 delivered M8.2 Checkpoint 2 / Sections C+D: pinned SDL_shadercross commit `2397ead4` + artifact hashes and `LICENSES/sdl-shadercross.txt`, committed HLSL sources + SPIR-V/DXBC/DXIL/MSL artifacts with a `voyabon-render2d-shaders` hash test, optional `voyabon-render2d-sdlgpu` backend (`sdlgpu_device.hpp` PIMPL + `backend_sdlgpu.cpp`: device/swapchain helper, RGBA8 target create/resize, texture registry/upload, nearest/clamp sampler, cached blend pipelines, cycled dynamic vertex/index/transfer buffers, fence-based readback, offscreen/swapchain composite), and opt-in `voyabon-render2d-gpu-smoke` scene smoke verified on llvmpipe SPIR-V (sprites, atlas seam/bleed, bitmap text, alpha/additive/opaque blends, 96x60/100x60/96x64 letterbox sizes, scene-target resize); the window swapchain/hardware paths are not claimed verified. EV-129 delivered Checkpoint 1 / Sections A+B: `voyabon-render2d-spike --probe/--verify` on llvmpipe software Vulkan, locked decisions in [`2d-renderer.md`](2d-renderer.md) section 14.0, `CompositeLayout`, pixel snapping, embedded deterministic bitmap font + text glyph batching, and extended SDL-free `GpuDevice`/`NullDevice`/`Renderer2D` boundary with 38 headless tests. EV-128 records M8.2 research and the six-section plan. Linux-compatible baseline: SDL_GPU/Vulkan feature-minimal, lavapipe smoke + headless `NullDevice`, keep `SDL_Renderer` fallback until M8.3, no neural rendering in M8.2. EV-127 completes Phase 10 P10.4/P10.5: v1.0.0 release notes/tag/quick start/screenshot/CONTRIBUTING/SECURITY/SUPPORT and local Linux gates/cross-OS manifest/docs link checks; EV-126 confirmed hosted green for `linux-quality`, manylinux, SteamRT4, cross-platform including `windows-clangcl`; EV-125 delivers P10.2 `voyabon init` and P10.3 real-agent acceptance, builds the Flatpak manifest, re-runs MCP legacy conformance, and fixes the hosted Linux quality/manylinux gates while adding hosted `windows-clangcl`; EV-122 closes Phase 9 with hardware/display validation deferred; P9.6 Linux distro packaging complete EV-116/EV-117; hosted
  `linux-manylinux.yml` is green including the renamed `googlebook-debian-12` proxy job in run
  49650429872 at `5bfb2d2`, and run 49669949645 at `efdc8ff` confirms the EV-119 docs/CI link
  check plus five distro smokes. P9.7 Googlebook OS install/test documentation and the
  native-Android-APK decision are implemented in EV-118 (ChromeOS/Crostini dropped as a target;
  actual Googlebook OS Terminal VM validation deferred, EV-122). P9.8 in-repo verification and decisions
  are implemented in EV-119: 35-check cross-OS manifest adding deterministic service manifest +
  GUI smoke, service/GUI scope decision, Windows ASan decision, SteamRT4 install smoke, and the
  docs/CI link check (`cmake/verify-docs-links.cmake`); hosted confirmation is green in EV-120:
  cross-platform run 49669949707 at `efdc8ff` (35/35 identical, Windows full 55/55),
  SteamRT4 run 49669949774 (60/60 + install smoke), macOS run 49669949699 (60/60), and manylinux
  run 49669949645 (60/60); EV-121 resolves the NSIS PATH caveat, adds the Windows read-retry fix
  (`2ebdfae`), and hardens the manylinux EPEL mirror, re-verifying all four workflows at
  `4e5f19b`/`228a479` (35/35 identical, Windows full 55/55 + ZIP+NSIS, manylinux 60/60 + five
  distro smokes). 1.0 completion
  sequenced by EV-111: Phase 9 is complete (EV-122, with SteamOS hardware/display and actual
  Googlebook OS Terminal VM/device validation deferred as best-effort external checks); a new
  Phase 10 closes the 1.0 engine with player/build-deploy, `voyabon init`,
  a real-agent acceptance run, and a minimal release; Phase 8a M8.2/M8.3 resumes after Phase 10 as
  the 1.1 viewport; documentation/onboarding is renumbered Phase 11. P9.5 macOS arm64 complete: the
  hosted `macos-26` job builds `Voyabon.app` + CLI, passes 59/59 tests, ad-hoc signs the bundle, and
  verifies TGZ + DragNDrop DMG in run 49271131063 at `f8daf1d` (EV-110). P9.8's earlier 33-check
  CLI/MCP manifest was green in hosted run 49247597561 at `81c4eec` (33/33 identical); EV-119
  expands it to 35 checks, and the 35/35 comparison is green in hosted run 49669949707 at
  `efdc8ff` (EV-120). P9.4
  build gate green: pinned SteamRT4 SDK container
  (`verify-steamrt4.sh`, `linux-steamrt4.yml`) passes 58/58 in hosted run 49176511654 with SDL
  Wayland/X11/Vulkan asserted; EV-119 adds an installed-package smoke inside the container, green
  in hosted run 49669949774 (60/60 + install smoke, EV-120); SteamOS depot/launch documentation and a clean-config libsodium fix
  by EV-106/EV-107; Deck/Machine runtime/display verification is deferred (EV-122); P9.3 complete:
  full `windows-msvc-release` build of the CLI and GUI (GUI-subsystem SDL_main, shared
  DPI/long-path/UTF-8 manifest), 54/54 native and 55/55 hosted Windows tests, release PDBs, and
  verified ZIP + NSIS install/package output, green natively and in hosted run 49247597561 at
  `81c4eec` (EV-104/EV-105); P9.2 complete:
  Windows service transport, MCP HTTP, audit appender, and containment; `windows-service-msvc-release`
  44/44 native and hosted by EV-103; P9.2 stage 1:
  Windows vault against pinned libsodium with owner-only ACLs, 30/30 native by EV-102; P9.1 complete: native MSVC and hosted `windows-2025`
  engine/MCP gates green by EV-100/EV-101, 29/29 tests, cross-OS fixed-seed MCP identity; EV-99:
  engine/MCP component split, engine-only presets, clang-cl+xwin cross-build, portable Wilson
  interval; P9.0 foundation by
  EV-98: `voyabon-platform`, presets/toolchain, prebuilt-libsodium path, vault/service migrations,
  binary stdio, UTF-8 argv, detached spawn, local-socket primitives, portable CMake gates; Phase 9
  cross-platform builds and distribution is complete (EV-97/EV-122): Windows x64 first, then
  SteamOS/SLR4, macOS arm64, major Linux distributions, and Googlebook OS (Terminal app Debian Linux
  VM); Phase 10 (1.0
  completion and release, EV-111) follows Phase 9; documentation/onboarding renumbered Phase 11,
  EV-93;
  Phase 8a M8.1 headless renderer core delivered by EV-96 (library, draw list, camera, atlas
  metadata, CPU batcher, `NullDevice`, 26 tests); M8.0 SDL_GPU/ImGui spike delivered by EV-95;
  M8.2 Sections A-F delivered (EV-129..EV-132: `CompositeLayout`, bitmap font/text batching,
  committed shader artifacts, optional SDL_GPU backend, opt-in lavapipe smoke,
  `voyabon-play-scene` card adapter/Play scene builder, `voyabon-player --render2d` preview,
  draw-call/performance budgets, `--expect-format`/`--swapchain`/`--benchmark` GPU smoke modes,
  and hosted Windows DXBC/macOS MSL smoke steps pending confirmation; M8.3 editor SDL_GPU
  integration delivered locally in EV-133; hardware-GPU validation pending);
  Phase 7 complete with the Git-plus-API review guide, EV-94; Phase 6 complete, EV-88;
  P5.6 code mode complete; Phase 5 complete; Q-18/Q-19 complete; vault foundation + service-held
  keys/object APIs/history/diff/rotation/recovery/hardening/sealed projects delivered; gap register
  added; P5.7 deferred; EV-70/EV-71/EV-72/EV-77/EV-78/EV-79/EV-80/EV-81/EV-82/EV-83/EV-84/EV-85/
  EV-86/EV-87/EV-88/EV-89/EV-90/EV-91/EV-92/EV-93/EV-94/EV-95/EV-96/EV-97/EV-110/EV-111)
- **Starting point:** v1.0.0 is released (Phase 10 complete, EV-127; the v1.0.0 release tag was cut
  after release hygiene since no public tag existed; EV-111/EV-124). Phases 1-4 are complete: typed
  API/document foundation, dockable role-workspace editor shell, asset pipeline/Art browser, card
  visual templates, and the Design/balance workspace (deck analysis, reports, dashboard, matchup
  matrix, replay viewer).
  Phase 5 P5.1/P5.2 is complete: authenticated local service, scoped tokens, audit, and the
  persistent approval queue with structured diffs. P5.3 is complete: local dual-era MCP (legacy
  stdio plus a modern `2026-07-28` surface) and replay v3 checksums. P5.4 is complete: the Code
  workspace (external editors, project tree, DSL diagnostics, schema/API explorer, simulation
  controls, logs, gate shortcuts) and `voyabon lsp` over stdio. P5.5 is complete: the five shipped
  Agent Skills, `list_skills`/`get_skill`, `voyabon://skills/...` resources, the `voyabon skills`
  CLI, the transcript-based `voyabon eval` harness with a held-out gate, and the AI Ops control
  plane over service status, approvals/diffs, audit, skills, and evals. P5.6 is complete:
  server-side `code.search`/`code.execute`, a generated SDK from `describe()`, and a
  capability-bound QuickJS runtime whose host calls go through service scopes/approvals/audit.
  The post-Phase 5 quality items Q-18 (Wilson intervals, low-sample warnings, one-card
  sensitivity) and Q-19 (project-wide ID index, duplicate/broken-reference findings, rename
  coverage) are complete (EV-78). Phase 6 is complete: the pinned-libsodium `voyabon-vault`
  library implements the key hierarchy, secretstream object encryption, context-bound headers, and
  crypto-shredding (EV-79); EV-80 adds canonical key-envelope persistence, passphrase unlock, and
  atomic 0600/0700 sealed-object file I/O with fuzz coverage. EV-82 adds the service-held project
  key plus authenticated `vault.*`/`object.*` methods; EV-83 adds bounded sealed-object history,
  text/JSON diff, delete-shredding, and master-key (passphrase) rotation; EV-84 adds one-time,
  project-bound recovery codes (`vault.create`/`vault.recover`/`vault.recovery`); EV-85 adds
  key `mlock`, core-dump suppression, and idle auto-lock; EV-86 adds opt-in sealed projects
  (ciphertext in `sealed/`, a service-owned working tree while unlocked, `project.sealStatus|seal|unseal`,
  write-through resealing, and the sealed-project manifest fuzz target); EV-87 adds project-KEK
  rotation, code-like object/project views with schema diagnostics, and diff/export adapters; EV-88
  completes Phase 6 with optional 2-of-3 Shamir recovery shares, isolated-service deployment
  guidance, and the explicit metadata-leakage policy. Phase 7 is complete (EV-89/EV-90/EV-91/
  EV-92/EV-94): deterministic JSON merge previews, advisory asset reservations, content-free
  document history, durable role handoffs, and the Git-plus-API review guide in
  [`collaboration.md`](collaboration.md). Phase 8a is activated (EV-95): the M8.0 SDL_GPU/ImGui
  spike runs on WSL software Vulkan, M8.1's headless `voyabon-render2d` library is delivered
  (EV-96), M8.2 Sections A-D are delivered (EV-129/EV-130: headless pixel/text boundary,
  committed shader artifacts, optional SDL_GPU backend, opt-in lavapipe smoke), Section E is
  delivered (EV-131: `voyabon-play-scene` asset cache/card adapter/read-only Play scene builder
  and `voyabon-player --render2d` preview), and Section F is delivered (EV-132: headless
  draw-call/performance budgets, GPU smoke `--expect-format`/`--swapchain`/`--benchmark`, local
  llvmpipe swapchain validation, hosted Windows DXBC/macOS MSL smoke steps pending hosted
  confirmation), M8.3 editor SDL_GPU integration is delivered locally (EV-133: ImGui
  SDL_GPU3 GUI, GPU asset textures, offscreen render2d PlayView, direct-swapchain player), and
  M8.4 paper tier is delivered locally (EV-134: paper materials/normal maps/forward lights/quality
  tiers, paper shader artifacts, headless tests, GPU paper smoke) and the first M8.5 mobile-path
  slice is delivered locally (EV-135: mobile profile/safe-area/touch/lifecycle/ASTC policy, player
  wiring, Android preset foundation); EV-138 verifies the real Android arm64 native build + debug
  APK compile locally (APK not installed/launched); tier-2 lightmaps/shadows and hardware-GPU
  validation remain pending, while the iOS Xcode project/build and on-device M8.5 validation are
  deferred to a later date (EV-139)).
  Phase 9 cross-platform builds and
  distribution is complete (EV-97/EV-122, hardware/display validation deferred); Phase 10 (1.0
  completion and release, EV-111) is complete (EV-127: P10.1 EV-123; P10.2/P10.3 EV-125;
  P10.4/P10.5 EV-127), and Phase 11 (documentation/onboarding, EV-93) remains queued after
  Phase 10 and M8.3/M8.4.
- **Product direction:** card-game engine first. A general 2D engine is deferred to Phase 8; it is
  preserved, not cancelled, and its renderer foundation is planned in detail in
  [`2d-renderer.md`](2d-renderer.md). Phase 8a is activated (EV-95), and M8.0/M8.1 plus M8.2
  Sections A-F, M8.3, M8.4 paper tier, and the first M8.5 mobile-path slice are delivered locally
  (EV-129..EV-135; hosted DXBC/MSL confirmation and hardware-GPU validation pending; on-device
  mobile validation deferred to a later date, EV-139); Phase 8b remains deferred. Phase 9 cross-platform builds and distribution is complete (EV-122);
  Phase 10 completes the 1.0 engine and release (EV-111) and is complete (EV-127: P10.1 EV-123;
  P10.2/P10.3 EV-125; P10.4/P10.5 EV-127), Phase 11 documentation/onboarding remains queued and is
  docs-only (EV-93), and Phase 12 playable card-game depth is activated by EV-142 (G-02/G-03/G-04
  bounded; P12.1 showcase termination delivered by EV-143, P12.2 interaction model delivered by
  EV-144, P12.3 board entities/targeting/zones delivered by EV-145, P12.4 card expressiveness
  delivered by EV-146; Phase 12 complete) ahead of further platform/tooling expansion.
- **Latest completed phase:** Phase 12 (playable card-game depth, EV-142) is complete: P12.1
  showcase termination delivered (EV-143), P12.2 interaction model delivered (EV-144), P12.3
  board entities/targeting/zones delivered (EV-145), and P12.4 card expressiveness delivered
  (EV-146); Phase 11 docs/onboarding remains queued (no active phase); the
  platform matrix is frozen at current evidence (EV-142). Phase 10 (1.0 completion and release,
  EV-111) is complete (EV-127: P10.1
  player/build-deploy EV-123; P10.2 `voyabon init` and P10.3 real-agent acceptance EV-125; P10.4
  release hygiene and P10.5 verification EV-127, including the `v1.0.0` release tag). Phase 8a
  M8.2 Sections A-F are delivered (EV-129..EV-132: M8.2 research and six-section plan EV-128,
  Checkpoint 1 Sections A+B EV-129, Checkpoint 2 Sections C+D EV-130, Section E EV-131, Section F
  EV-132; hosted DXBC/MSL confirmation pending), M8.3 editor SDL_GPU integration is delivered
  locally in EV-133 (2026-12-18: SDL_GPU/ImGui SDL_GPU3 GUI, GPU asset textures, render2d
  PlayView offscreen embedding, direct-swapchain player), M8.4 paper tier is delivered locally
  in EV-134 (2026-12-18: masked/unlit/lit/translucent materials, optional normal maps, forward
  Point/Global lights capped at 0/4/8 by Low/Medium/High tiers, paper shaders/smoke/tests; tier-2
  lightmaps/shadows/post deferred; hosted Windows/macOS confirmation and hardware-GPU/60 FPS
  validation pending), the first M8.5 mobile-path slice is delivered locally in EV-135
  (2026-12-18: mobile profile/safe-area/touch/lifecycle/ASTC policy in `voyabon-render2d`, platform
  mobile identity, player wiring, Android NDK preset foundation), the Android Gradle/SDLActivity
  wrapper + APK packaging/staging script is delivered locally in EV-136 (2026-12-18:
  `packaging/android/`, `VoyabonActivity`, `build-apk.sh`, `voyabon-android-packaging` ctest staging
  gate), and EV-138 verifies the real Android arm64 native build + debug Gradle APK compile
  locally (2026-12-21: Temurin JDK 21, SDK 35, NDK r27c, Gradle 8.12/AGP 8.9.1; 53 MB debug APK,
  APK not installed/launched). Remaining M8.5 Android APK install/on-device smoke, the iOS Xcode
  project/build, on-device profiling, and 60 FPS/device validation are deferred to a later date
  after substantial project work (EV-139) and are not the next item. Phase 11
  documentation/onboarding remains queued (EV-93) after Phase 10 and a presentable viewport. Phase 9
  (cross-platform builds and distribution, EV-97) is complete (EV-122): SteamOS hardware/display and
  actual Googlebook OS Terminal VM/device validation are deferred as best-effort external checks and
  are not claimed verified. P1 audit
  hardening AUD-P1-01..10 was completed locally in EV-124, including the fixed MCP `jobs.maximum`
  cap and hosted `linux-quality.yml` workflow (EV-125 fixed the first run's clang-18/std::expected
  and manylinux quoting bugs; hosted green in run 50091534283 at `3e98304`, EV-126);
  P9.0 is delivered (EV-98) and P9.1 is complete
  (EV-99/EV-100/EV-101): the engine/MCP
  subset builds and passes 29/29 tests natively with MSVC 14.52 and in hosted `windows-2025` CI,
  with byte-identical fixed-seed MCP output on Windows x64 and Linux x86_64. P9.2 is complete
  (EV-102/EV-103): the vault builds against the pinned libsodium archive,
  owner-only ACLs are enforced for private paths, and the service now runs its AF_UNIX/TCP + MCP
  HTTP transport on Windows. `windows-vault-msvc-release` passes 30/30 and
  `windows-service-msvc-release` passes 44/44 natively and in hosted CI. P9.3 is complete
  (EV-104/EV-105): the full `windows-msvc-release` preset builds the CLI and GUI, 54/54 Windows
  tests pass natively and 55/55 in the hosted full preset, the GUI is a Windows-subsystem SDL_main
  binary with the shared manifest, and the install/package gate produces ZIP and NSIS artifacts with
  release PDBs; the hosted `windows-full` job is green in run 49247597561 at `81c4eec` (P9.3's first
  green was 49165253187). P9.4's pinned SteamRT4 SDK container gate is green in hosted run
  49176511654 (58/58, SDL Wayland/X11/Vulkan asserted) and in runs 49669949774 and 49917062527
  (60/60 + install smoke); SteamOS Deck/Machine runtime/display verification is deferred
  (EV-122). P9.5 is complete (EV-110): the hosted `macos-26` arm64 job builds `Voyabon.app` + CLI,
  passes 59/59 tests, signs the bundle ad-hoc, and verifies TGZ + DragNDrop DMG in run 49271131063
  at `f8daf1d`; notarization remains a follow-up. P9.8's earlier 33-check CLI/MCP output gate was
  green in run 49247597561 at `81c4eec`; EV-119 expands it to 35 fixed-seed outputs (adding a
  deterministic service manifest and GUI smoke) and records the remaining P9.8 decisions (service
  transport exclusion/no fixture, Windows ASan deferral, SteamRT4 install smoke, docs/CI link
  check); hosted confirmation is green in EV-120 (cross-platform run 49669949707 at `efdc8ff`,
  SteamRT4 run 49669949774, macOS run 49669949699, manylinux run 49669949645) and re-verified in
  EV-121 at `228a479` (runs 49917062206/49917062141/49917062527/49917062318 after the Windows
  read-retry, NSIS PATH, and manylinux EPEL mirror fixes). P9.6 is complete (EV-116/EV-117; hosted runs 49642468803 at `2da9ca4`, 49650429872 at
  `5bfb2d2` green, including the renamed `googlebook-debian-12` proxy job, and 49917062318 at
  `228a479`, EV-121). P9.7 is documented in
  EV-118 for Googlebook OS via its Terminal app Debian Linux VM (ChromeOS/Crostini dropped); actual
  Googlebook OS VM/device validation is deferred (EV-122). Phase 9 is complete (EV-122); every
  in-repo and hosted verification item is green, and the two deferred hardware/device checks are
  best-effort external validation, not exit gates. Phase 10 (1.0 completion and release, EV-111)
  is complete (EV-127; v1.0.0 released). Phase 8a is activated (EV-95); M8.0's SDL_GPU/ImGui spike
  and M8.1's headless `voyabon-render2d` library are delivered, M8.2 Checkpoints 1+2
  (Sections A-D) are delivered (EV-129/EV-130), Section E is delivered (EV-131), and Section F is
  delivered (EV-132: headless draw-call/performance budgets, GPU smoke
  `--expect-format`/`--swapchain`/`--benchmark`, local llvmpipe swapchain validation, hosted
  DXBC/MSL CI steps pending hosted confirmation); M8.3 editor SDL_GPU integration is delivered
  locally (EV-133); M8.4 paper tier is delivered locally (EV-134; tier-2 lightmaps/shadows remain;
  hardware-GPU verification still pending) and the first M8.5 mobile-path slice is delivered
  locally (EV-135; iOS build and on-device validation/profiling are deferred to a later date after
  substantial project work by EV-139).
  **M8.4 paper tier, the first M8.5 mobile slice, the Android Gradle/SDLActivity wrapper + APK
  staging path, and the real Android arm64 native build + debug APK compile are delivered locally
  now that M8.2/M8.3 and Phase 10 are complete
  (EV-111/EV-127/EV-132/EV-133/EV-134/EV-135/EV-136/EV-138); remaining APK install/on-device
  smoke, the iOS Xcode project/build, and on-device validation are deferred to a later date after
  substantial project work (EV-139), not the next item.** Phase 7
  (asynchronous collaboration)
  is complete: 7.1 JSON merge preview, 7.2 asset
  reservations, 7.3 audit-backed document history, 7.4 role handoffs, and the Git-plus-API review
  guide (EV-89/EV-90/EV-91/EV-92/EV-94). Phase 6 is complete (vault crypto/persistence,
  service-held keys, sealed object APIs, history/diff, master-key and project-KEK rotation,
  recovery codes and Shamir shares, key hardening, sealed-project opt-in/migration, code-like
  views, diff/export, isolated-service guidance, and metadata policy delivered), and Phase 5 and
  Q-18/Q-19 are complete. Phase 8b remains deferred until the renderer work resumes. Phase 11
  (documentation, onboarding, and project presentation) is queued after Phase 10 and a presentable
  GUI/viewport (EV-93); Phase 8b is not a prerequisite. External remote MCP remains P5.7 (deferred).
  Phase 12 (playable card-game depth, EV-142) is activated with G-02/G-03/G-04 as its bounded
  scope (P12.1 showcase termination delivered by EV-143; P12.2 interaction model delivered by
  EV-144; P12.3 board entities/targeting/zones delivered by EV-145; P12.4 card expressiveness
  delivered by EV-146; Phase 12 complete). Other unplanned gaps
  are recorded in
  [`gap-register.md`](gap-register.md) and remain unscheduled; platform breadth is frozen (EV-142).

---

## Scope and quality bar

The post-v1.0 product is an AI-native card-game development environment used by artists, designers,
coders, and AI agents. The engine stays deterministic and headless-first; the editor is a client of
the same typed API.

Every phase must preserve:

1. Deterministic simulation and byte-identical machine-readable output.
2. Headless testability: no feature requires a display to validate its models.
3. Plain-text JSON as the card project format until a project explicitly opts into sealed storage.
4. One mutation path through the typed API; MCP is a compatibility adapter.
5. Structured errors, schema export, and documented format versions.
6. `ctest`, sanitizer, determinism, formatting, and install gates green.
7. Cross-platform builds stay deterministic per architecture: Windows x64 and Linux x86_64 produce
   identical game-state checksums; macOS arm64 is verified separately (EV-97).

Not in scope for this roadmap: product networking, real-time collaborative editing, 3D, and a full
general-purpose 2D engine before Phase 8. Hosted CI for public-repository build/test gates is now in
scope (EV-97); local MCP transports and the opt-in loopback service remain in scope, and
internet-facing remote MCP is a deferred decision (P5.7).

---

## Target architecture

```
CLI / GUI / external agent / AI
        |
        +--> Typed Voyabon API
        |      |- project, card, deck, simulation, balance, matchup, replay, authoring, check services
        |      |- typed requests/responses, stable errors, versions/ETags
        |      |- document/command layer for editor clients
        |      |- auth, scopes, audit, approvals (P5.1/P5.2)
        |      |- object store (plaintext cards now; encrypted vault later)
        |
        +--> MCP adapter (curated workflow tools -> typed API)
        |      |- legacy stdio 2025-06-18 (compatibility)
        |      |- modern 2026-07-28 local HTTP (P5.3)
        |      |- resources/prompts for docs, schema, examples, skills (P5.3)
        |
        +--> Code Mode (optional; generated SDK -> typed API; P5.6)
        |
        +--> AI context/teaching layer
               |- describe() manifest with examples/invariants/errors
               |- AGENTS.md, llms.txt, AIHelper.md, documents/ai-context.md
               |- Agent Skills (SKILL.md) + evals
```

Two operating modes:

- **Embedded card mode (default):** CLI, GUI, and MCP link the typed API in-process. Card JSON stays
  plaintext and git-friendly.
- **Service mode (sealed projects):** a local API service holds the vault key; clients connect
  through authenticated calls. Raw object files are ciphertext.

Phase 9 adds an internal **`voyabon-platform`** layer for file I/O, locks, permissions/ACLs,
sockets, UTF-8 paths, random bytes, console/argv handling, and process spawn. It is shared by the
vault, service, CLI, GUI, and MCP; it is not a mutation path and does not change the typed API. The
target matrix and recipes are in [`platforms.md`](platforms.md).

---

## Phase 5 - AI Ops, Code workspace, and permissions

**Status:** P5.1/P5.2/P5.3/P5.4/P5.5/P5.6 complete
(EV-67/EV-69/EV-73/EV-74/EV-75/EV-76/EV-77). P5.7 is a deferred follow-on.

**Goal:** make coding and AI collaboration a first-class, auditable workflow, and teach agents the
project through the API/MCP instead of fine-tuning a model.

**Research baseline (2026-12-07, EV-70/EV-71):** the current MCP revision is `2026-07-28` (stateless
core, `server/discover`, per-request `_meta`, `resultType`, header-routed Streamable HTTP, resources
and prompts). Agents need progressive disclosure and workflow tools, not a one-to-one REST wrapper;
code mode reduces context but is not a sandbox; and architecture/design knowledge is best delivered
through resources, prompts, skills, diagnostics, and evals. See
[`ai-context.md`](ai-context.md) and [`mcp-conformance.md`](mcp-conformance.md).

### P5.3 - MCP adapter modernization (complete)

Delivered: legacy stdio remains (`2025-06-18`; 17 tools at P5.3, now 19 with the P5.5 skills
tools); the stdio server also answers the modern `server/discover` probe;
`voyabon-service --mcp-http` hosts the local modern
`2026-07-28` surface (`server/discover`, `_meta`, `resultType`, header/Origin validation,
deterministic tools/resources/prompts, caching hints, JSON responses) with Bearer→token
scope/approval/audit mapping. Resources and six prompts are read-only; no SSE/sessions/
subscriptions. External remote MCP/OAuth remains P5.7. See
[`mcp-conformance.md`](mcp-conformance.md), [`service-security.md`](service-security.md), and
EV-73 in [`AIWorkflow.md`](AIWorkflow.md).

### P5.5 - AI Ops and Skills

**Status:** complete (EV-75 skills/evals; EV-76 AI Ops panel; P5.6 adds code mode).

- **Delivered - Agent Skills:** `src/skills` parses `skills/<name>/SKILL.md` frontmatter, validates
  names/descriptions, loads `references/*.md` with containment/size caps, and applies project > docs >
  cwd > install precedence (first root wins). Five shipped skills: card-design, deck-tuning,
  replay-debugging, project-conventions, architecture-review.
- **Delivered - MCP/CLI:** `list_skills`/`get_skill` tools on legacy and modern surfaces;
  `voyabon://skills/<name>` and `voyabon://skills/<name>/references/<file>` resources; the
  `voyabon skills list|get|validate` CLI. `allowed-tools` remains a hint; scopes/approvals enforce.
- **Delivered - evals:** `src/eval` validates transcripts against the MCP input schemas, checks tool
  selection/required tools, check pass, turn/token budgets, and skill presence; held-out tasks are
  reported separately. `evals/` ships the baseline suite and fixture transcripts; the
  `voyabon eval list|run` CLI is the adapter. The fixture transcripts validate the harness, not
  model quality; replace them with recorded model transcripts as they become available.
- **Delivered - AI Ops panel:** a headless `AiOpsConsole` model and the AI Ops workspace panel
  provide a read-only control plane over the authenticated service: connection/token scopes,
  service/client counters, the approval queue with structured diffs and approve/reject (including
  stale re-review), the audit tail, Agent Skills with references, and the transcript eval suite
  with the held-out gate. The panel never runs agent code, embeds a model, displays secrets, or
  creates a second mutation path; token creation/revocation stays in `voyabon token`, and code mode
  is delivered separately in P5.6.

**Exit:** agents can discover and use skills/docs/schema; the eval suite runs with a held-out gate;
no skill/resource can bypass the service or approvals; the AI Ops panel exposes the control plane.

### P5.6 - Code mode (complete)

**Status:** complete (EV-77). Delivered: `voyabon-code` (generated JavaScript SDK and TypeScript
declarations from `describe()`, deterministic manifest/schema/docs search, `CodeRuntime` boundary,
capability-bound QuickJS-ng runtime), service methods `code.search`/`code.execute`, modern MCP
tools `search`/`execute` on the service surface, and the `voyabon code search|sdk|run` CLI. Every
host call is scoped by the token, dynamically write-checked, audited as a nested record, and queued
through the existing approval preview/decision path for queue-mode tokens. Limits: 64 KiB script,
32 calls (max 256), 1 s default timeout (max 5 s), 16 MiB memory, 128 KiB output (max 1 MiB). No
ambient filesystem, network, process, module loader, `std`/`os`, or timers. The interpreter remains
a prototype, not a sandbox; QuickJS-in-WASM/Wasmtime or a Deno subprocess remains the hardening
path. `voyabon code run` is the CLI execution adapter; MCP remains the compatibility surface.

### P5.7 - External remote MCP (deferred)

- Internet-facing MCP requires OAuth 2.1 as a resource server: Protected Resource Metadata,
  authorization-server discovery, PKCE, resource/audience validation, `iss` validation, and CIMD
  (DCR fallback only where needed). Add TLS, `Origin` validation, and explicit scopes per tool.
- Track client/IdP adoption; CIMD is preferred but DCR remains common in deployed servers. This is
  not part of the Phase 5 exit and should not be claimed until implemented and tested.

### Cross-cutting quality items

- Per-document undo/redo and compound commands; agent writes become reviewable change sets with
  preconditions, diffs, and rollback.
- Keep the closed DSL and add effect kinds explicitly instead of an unrestricted scripting
  runtime. (The effect queue/ordering contract was delivered in Phase 12 P12.2, EV-144:
  `engine-design.md` §5.4c; board entities, targeting, and scoped zones were delivered in
  P12.3, EV-145: §5.4d.)

**Exit criteria (Phase 5):**

- Coders can edit DSL, read diagnostics, inspect schema/API, and run checks in the editor/LSP.
- AI agents use scoped API/MCP access; every write is auditable and approvable.
- Modern local MCP works alongside the legacy stdio path; permissions are enforced by the service.
- Skills/resources/prompts teach the project without a fine-tuned model; evals cover the surface.
- Code-mode prototype is scoped, capped, and unable to bypass the service (delivered P5.6, EV-77).
- MCP remains compatible and bounded; one typed API mutation path remains.

**Depends on:** completed typed API/editor shell; Phase 3/4 workspaces.

---

## Phase 6 - Secure object store and sealed projects

**Goal:** deliver the API-mediated object store for future 2D objects and opt-in sealed card
projects.

**Status:** complete (EV-79/EV-80/EV-82/EV-83/EV-84/EV-85/EV-86/EV-87/EV-88). `voyabon-vault` delivers the
key hierarchy, secretstream object encryption, context-bound headers, crypto-shredding, canonical
key-envelope JSON with passphrase unlock and optional recovery wraps (code or Shamir shares), atomic
0600/0700 sealed-object file I/O, master-key rotation, project-KEK rotation, one-time recovery codes,
2-of-3 Shamir recovery shares, and page-level key `mlock` (22 tests plus five fuzz targets). The
service holds the unlocked project key and exposes admin
`vault.create|unlock|recover|recovery|recoveryShamir|rotate|rotateProject|lock|status` plus scoped
`object.list|read|view|write|delete|history|diff`; writes keep a bounded 20-revision sealed
history, diff supports text lines and JSON Pointer changes, delete shreds all revisions,
`vault.rotate` rewraps the project KEK under a new passphrase, `vault.rotateProject` generates a new
project KEK and rewraps every object header (with a journal for crash recovery and a fresh recovery
code or share set), recovery codes and shares can be created, consumed, or re-minted, core dumps are
disabled at service start, and an idle watchdog zeroizes the key after a configurable timeout. EV-86
adds opt-in sealed projects: `project.seal` migrates the project documents into `sealed/objects` with
a canonical manifest, `project.unseal` restores them, `project.sealStatus` reports state, and while
the vault is unlocked the service serves the typed API from an owner-only `.voyabon/worktree`,
resealing changed files after every successful write; lock, idle, shutdown, and startup remove the
working tree. EV-87 adds the code-like text/schema view (`object.view`, `project.view`),
service-mediated `project.list|read|diff`, and the `voyabon diff` / `voyabon export --plaintext` CLI
adapters. EV-88 completes Phase 6 with optional 2-of-3 Shamir recovery shares, explicit
isolated-service deployment guidance, and the metadata-leakage policy.

**Cryptography baseline (2026-12-07, EV-72):** envelope encryption with a master key, a per-project
KEK, and per-object DEKs; **XChaCha20-Poly1305** streaming encryption via libsodium
(`crypto_secretstream_xchacha20poly1305`) by default, or **XAES-256-GCM** if AES is required. Plain
AES-256-GCM with random 96-bit nonces is not the default for long-lived project keys. Passphrases
use Argon2id (`m=64 MiB, t=2, p=1` interactive baseline; tune on target hardware); AAD binds project
id, canonical object path, version/ETag, header version, and key id. Per-object DEKs make
crypto-shredding possible.

**Work items:**

- Vault library (**crypto core delivered EV-79; storage primitives EV-80**): versioned object
  header, wrapped DEK, 64 KiB secretstream chunks, key IDs, context-bound AAD, zeroized move-only
  keys, atomic encrypted-object file writes, `0600` files, `0700` directories, bounded reads, and
  vault fuzz targets.
- Key hierarchy (**primitive delivered EV-79; envelope format EV-80; recovery EV-84; hardening
  EV-85; project-KEK rotation EV-87; Shamir recovery EV-88**): master key (passphrase-derived or
  random) -> project KEK ->
  per-object DEK. Master-key rotation (rewrap the project KEK under a new passphrase) is delivered
  (EV-83); recovery wraps (a second project-KEK wrap under a random 256-bit code or 2-of-3 share set)
  are delivered (EV-84/EV-88); held keys are page-locked with `mlock` (EV-85); project-KEK rotation
  (rewrap every object DEK/header, journal-backed crash recovery, and a fresh recovery code/share
  set) is delivered (EV-87); deletion shreds every revision (EV-83).
- Passphrase unlock with Argon2id; recovery codes and Shamir shares bypass Argon2id because they are
  high entropy. On WSL, passphrase + service-held key is the default (no
  TPM/Secret Service in the current image). `mlock`, zeroize, core-dump suppression, and idle lock
  are delivered (EV-85/EV-88); an optional OS keyring/TPM is not implemented (optional, not a
  Phase 6 exit criterion).
- Recovery: one-time project-bound recovery code at project creation (delivered EV-84; opt-out via
  `recovery:false`; `recoveryMode:"shares"` for Shamir), one-shot consumption through `vault.recover`
  (code or `recoveryShares`), re-minting through `vault.recovery`/`vault.recoveryShamir`, and
  preservation across `vault.rotate`; optional Shamir 2-of-3 for teams is delivered (EV-88).
  Losing all recovery material is permanent data loss.
- Isolated local service owns the unlocked key (EV-82); agents receive only scoped API access.
  Concrete separate-user/container deployment guidance, socket/transport rules, and honest same-UID
  limits are documented in [`service-security.md`](service-security.md) section 13 (EV-88).
- Virtual object paths and object APIs: list/read/view/write/delete/diff/history are delivered
  (EV-82/EV-83/EV-87) over `.voyabon/objects` and `.voyabon/history`; `object.view` returns a
  deterministic code-like text projection, canonical JSON, the inferred project-file schema, and
  parse/schema diagnostics with line/column locations. `project.list|read|view|diff` provide the
  same view over sealed or plaintext project documents.
- Opt-in sealed mode for card projects delivered (EV-86): `project.sealStatus|seal|unseal` are
  service-only admin methods; sealing covers `project.json`, `match_config.json`, `duel.json`,
  `cards/**`, `decks/**`, `templates/**`, and `assets/**` (not the derived `assets/.cache`), caps at
  4096 files / 64 MiB per file / 512 MiB total, rejects symlinks, and stores ciphertext under
  `sealed/objects` with `sealed/manifest.json`. While unlocked, the service serves the typed API from
  `.voyabon/worktree` and reseals changed files after writes; lock/idle/shutdown/start remove the
  tree. Future actor/prefab/node objects still default to sealed storage.
- Ciphertext in Git delivered for sealed projects (EV-86): `sealed/` is not Git-ignored, so the
  manifest and object ciphertext can be committed. EV-87 adds `voyabon diff` (object revision
  history or two project documents) and `voyabon export --plaintext` (project documents or the
  object store) through authorized service calls.
- Metadata leakage: sealed-project manifest paths/sizes/hashes and `.voyabon` history paths leak by
  design; Phase 6 accepts this explicitly and documents the policy (keep the plaintext manifest for
  Git review, section 14 of [`service-security.md`](service-security.md), EV-88). An encrypted
  manifest/opaque-id scheme is not implemented.
- Threat model, OS/container isolation guidance, audit, and security tests (wrong token, tampered/
  truncated/reordered chunks, wrong AAD, path traversal, key rotation, recovery, plaintext absence,
  crypto-shredding, header-parser fuzz target). The library-level tamper/truncation/reordering/
  context/shredding tests are delivered (EV-79), the vault envelope/sealed-object fuzz targets plus
  file/permission tests are delivered (EV-80), recovery code round-trip/checksum/project/one-shot
  tests are delivered (EV-84), key `mlock`/move/reset and idle-lock tests are delivered (EV-85),
  service path/scope/rotation/delete-shredding/audit-redaction coverage is delivered (EV-82/EV-83/
  EV-84), sealed-project lifecycle/reseal/tamper/idle coverage is delivered (EV-86), EV-87 adds
  object/header rewrap, rotation-journal completion/rollback, object/project view diagnostics, and
  CLI diff/export coverage, and EV-88 adds Shamir any-two reconstruction, bad-share/duplicate/mixed
  set rejection, rotation preservation, share fuzz coverage, and documents isolation/metadata
  policy.
- Pin libsodium (URL + SHA256 `URL_HASH`, ISC license, `LICENSES/`/`THIRD_PARTY_NOTICES.md`).
  **Delivered EV-79**: libsodium 1.0.22 (`adbdd8f1...`), ISC license bundled, built through a local
  autotools `ExternalProject`.

**Exit criteria:**

- Raw sealed files are ciphertext; unauthorized file readers get nothing useful. (Delivered for
  opt-in sealed projects by EV-86; `.voyabon/worktree` is plaintext while unlocked and documented.)
- Authorized API clients can read/edit a code-like view and validate it. (Delivered by EV-87:
  `object.view` and `project.view` return the text projection, canonical JSON, inferred schema, and
  line/column diagnostics; writes still go through the typed API or `object.write`.)
- Key loss/recovery, rotation, crypto-shredding, and Git/diff workflows are documented and tested.
  (Master-key rotation, project-KEK rotation, recovery codes and 2-of-3 Shamir shares,
  crypto-shredding, sealed ciphertext in Git, `voyabon diff`, and `voyabon export --plaintext` are
  delivered.)
- Honest limits documented: root/key theft, same-UID malware, TPM absence on WSL, and backup
  retention are out of scope unless isolated. ([`service-security.md`](service-security.md)
  sections 9, 13, and 14 record the threat model, deployment guidance, and metadata policy.)

**Depends on:** completed typed API; Phase 5 auth/service.

---

## Phase 7 - Asynchronous collaboration

**Status:** complete (2026-12-12, EV-89/EV-90/EV-91/EV-92/EV-94). 7.1 (deterministic JSON merge
preview and conflict reporting), 7.2 (persistent binary-asset reservations), 7.3 (audit-backed
document history), 7.4 (durable role handoffs), and the Git-plus-API review guide
([`collaboration.md`](collaboration.md)) are delivered. Content ETags/optimistic write
preconditions, atomic writes, approval stale re-review, audit, sealed-object history/diff, and
`project.diff` were already in place. The section is retained here as the Phase 7 exit-criteria
record; completed work is logged in [`AIWorkflow.md`](AIWorkflow.md).

**Goal:** let multiple people work on one project without silent overwrites.

**Work items:**

- Object versions/ETags and optimistic concurrency across documents. (Delivered for
  card/deck/asset/template writes; project config documents remain read-only through
  `project.mergePreview`/Git.)
- Conflict detection and merge guidance for JSON objects. (Delivered 7.1: `mergeJsonDocuments`,
  `project.mergePreview`, and `voyabon merge`; applying a clean merge still uses `expectedEtag`.)
- Locks/reservations for binary assets. (Delivered 7.2: `asset.lock|unlock|lockStatus`, a
  `.voyabon/asset-locks.json` store, stale-owner takeover, admin force-unlock, and enforcement on
  `asset.update|reimport|delete`.)
- Audit/history views and semantic diffs. (Delivered 7.3: `project.history` and `voyabon history`
  expose a bounded, content-free audit timeline with actor/role, action, document/asset, etag
  chain, and approval links; `project.diff`, `object.history|diff`, and approval previews provide
  the content diffs.)
- Async role handoff workflows (artist -> designer -> coder -> AI). (Delivered 7.4:
  `handoff.create|list|get|accept|decline|complete|cancel`, a durable
  `.voyabon/handoffs.json` store, role-targeted acceptance, admin force, and audit/history
  linkage; handoffs are advisory and do not lock assets or bypass approvals.)
- Documentation for Git plus API-based review. (Delivered EV-94:
  [`collaboration.md`](collaboration.md) covers ETag write discipline, merge previews and applying
  clean results, asset reservations, history/diffs, approvals, role handoffs, sealed-project review,
  and the remaining advisory limits.)

**Exit criteria:**

- Multiple users can edit asynchronously through Git/API without silent data loss. (Delivered:
  content ETags/`expectedEtag`, merge previews, approval stale re-review, and asset reservations.)
- Conflicts are reported with actionable context. (Delivered: deterministic JSON Pointer conflicts
  with base/local/remote values in `project.mergePreview`/`voyabon merge`.)
- Sealed projects still work. (Delivered: merge/history/diff/export run through the service for
  sealed documents; history and handoffs work while locked; sealed lifecycle tests cover reseal,
  tamper refusal, and idle cleanup.)

**Depends on:** Phase 5 auth/audit; Phase 6 object store.

---

## Phase 8 - General 2D engine and renderer (Phase 8a activated; Phase 8b deferred)

**Status:** Phase 8a activated 2026-12-12 (EV-95); Phase 8b remains deferred. M8.0 is delivered:
`src/render2d` contains a standalone SDL_GPU/ImGui spike (`voyabon-render2d-spike`) that proves the
device, swapchain, offscreen target, nearest composite, and pixel readback on WSL software Vulkan.
M8.1 is delivered (EV-96): the SDL-free `voyabon-render2d` library adds the draw list, camera, atlas
metadata, stable sort/cull, CPU quad batcher, `NullDevice`, `Renderer2D`, and 26 deterministic
headless tests. M8.2 research and the six-section plan are recorded in EV-128; Checkpoint 1
(Sections A+B: preflight/locked decisions, `CompositeLayout`, pixel snapping, embedded bitmap text
batching, and extended headless device/pass boundary) is delivered in EV-129 (38 render2d tests),
and Checkpoint 2 (Sections C+D: committed shader artifacts with checked hashes, optional SDL_GPU
backend, and opt-in lavapipe scene smoke with pixel readback) is delivered in EV-130 (2026-12-18).
Section E is delivered in EV-131 (2026-12-18): the SDL-free `voyabon-play-scene`
library (project image texture cache, `gui::CardRenderPlan` -> `render2d::DrawList` adapter,
read-only Play snapshot/scene builder with hit targets), shared `voyabon-gui-visuals` card
composer, and opt-in `voyabon-player --render2d` direct-swapchain preview with SDL_Renderer
fallback. Section F is delivered in EV-132 (2026-12-18): extended headless render2d draw-call/
performance budgets for 1,000-2,000-sprite scenes (typical 4 < 20, worst case 40 < 50), pinned
2,000-sprite snapshots, GPU smoke `--expect-format`/`--swapchain`/`--benchmark` modes, local
hidden-window swapchain validation on WSL X11/llvmpipe, and Windows DXBC/macOS MSL smoke steps
wired into hosted CI (first hosted confirmation pending). M8.3 editor integration is delivered
locally in EV-133 (2026-12-18): GUI SDL_GPU + ImGui SDL_GPU3, `GpuDevice`-backed
`AssetTextureCache`, offscreen render2d `PlayView` shown in ImGui, and direct-swapchain
`voyabon-player` as the only windowed view (no SDL_Renderer fallback). M8.4 paper tier is delivered
locally in EV-134 (2026-12-18): `paper.hpp` profile/quality tiers, masked/unlit/lit/translucent
material paths, optional normal maps on Lit sprites, Point/Global forward lights capped at 0/4/8
by Low/Medium/High tiers, `masked.frag`/`lit.frag` artifacts, 8 new headless tests (50 render2d
tests total), and default GPU-smoke paper checks verified on WSL llvmpipe SPIR-V. The first M8.5
mobile-path slice is delivered locally in EV-135 (2026-12-18): SDL-free mobile profile/safe-area/
touch/lifecycle and ASTC4x4/RGBA8 policy, platform mobile identity, player touch/lifecycle/safe-area
wiring, Android NDK preset/toolchain foundation, and 9 new test cases (657 GoogleTest cases);
EV-136 adds the Android Gradle/SDLActivity wrapper + APK packaging/staging script and the
`voyabon-android-packaging` staging gate (70/70 ctest), and EV-138 verifies the real Android
arm64 native build + debug Gradle APK compile locally (Temurin JDK 21, SDK 35, NDK r27c, Gradle
8.12/AGP 8.9.1; arm64 `libSDL3.so`/`libmain.so` + `VoyabonActivity` in a 53 MB debug APK;
`platform_posix.cpp` uses `/dev/urandom` on Android API 26; APK not installed/launched). The iOS
Xcode project/build, APK install/on-device smoke, on-device profiling, and 60 FPS/device coverage
are deferred to a later date after substantial project work (EV-139) and not claimed. Hardware-GPU/60 FPS validation remains pending and is not
claimed; tier-2 lightmaps/shadows/post, the remaining M8.5 mobile work (deferred to a later date
by EV-139), and every Phase 8b system do not exist yet.
This section is the phase-level contract; the full technical plan is
[`2d-renderer.md`](2d-renderer.md) and the mobile slice/status is in [`mobile.md`](mobile.md).
Phase 8a was activated by an explicit user decision recorded in
[`AIWorkflow.md`](AIWorkflow.md) (EV-95); Phase 10 (1.0 completion and release, EV-111) is complete
(EV-127), M8.2 Sections A-F (EV-129..EV-132), M8.3 (EV-133), M8.4 paper tier (EV-134), the first
M8.5 mobile slice (EV-135), and the Android native build + debug APK compile (EV-138) are delivered
locally; remaining M8.5 iOS/on-device validation is deferred to a later date after substantial
project work (EV-139), while hosted DXBC/MSL confirmation and hardware-GPU validation remain pending.

**Goal:** extend Voyabon beyond card games with a GPU-accelerated general 2D engine while keeping
the deterministic core and card product intact. Phase 8a delivers a 2D renderer suitable for pixel
art and "Paper2D-ish" layered sprites, integrated into the Play workspace as the game-content
renderer. Phase 8b later adds the runtime, scene/authoring model, physics, audio, animation,
tilemaps, and standalone player.

**Planning decisions:**

- `voyabon-render2d` is presentation-only. It consumes a read-only render snapshot and never mutates
  core/duel state. Presentation floats are allowed; game state stays fixed-point/integer.
- The renderer boundary is a flat, headless-testable `DrawList` (sprites, quads, text, lights), not a
  full ECS. A scene/actor model can feed the same list later.
- First backend: SDL_GPU (Vulkan/D3D12/Metal) behind a small `GpuDevice` interface, with a headless
  `NullDevice`. ImGui remains the editor UI and moves to the pinned SDL_GPU3 backend. The exact
  backend API is `ImGui_ImplSDLGPU3_*`; `ImGui_ImplSDLGPU3_PrepareDrawData` is mandatory before the
  render pass, and `ImTextureID` is `SDL_GPUTexture*` (ImGui >= 1.92.2).
- MVP batching is CPU-side quad batching with deterministic sorting and atlas pages. Vertex pulling
  is the planned next step for very high sprite counts; compute-first batching is rejected for the
  mobile baseline. Godot 4.6's 2D renderer overhaul (1.1x-7x GPU-bound from batching changes)
  supports this ordering.
- Pixel art uses a low-resolution render target (for example 480x270 or 640x360) with nearest
  filtering, integer scaling/letterboxing, and a nearest composite. Paper2D-ish rendering is a
  profile of the same renderer: masked/unlit/lit/translucent materials, optional normal maps, 2D
  lights, depth/y-sort, and quality tiers.
- The existing typed API, document/command layer, asset pipeline, permissions, and secure object
  store are reused. Sprites/atlases extend the asset pipeline; there is no second mutation path.
- Mobile is a first-class target with quality tiers. SDL_GPU is Vulkan-only on Android; iOS uses
  Metal. Android coverage is broader than the earlier "limited" wording: >85% of active phones
  support Vulkan, 81.5% support the 2025 Vulkan profile, >50% of new Unity games use Vulkan, and
  nearly 100% of Android 14+ devices provide Vulkan 1.1. Older/low-end devices and feature-profile
  variance still justify a GLES3 or bgfx decision at activation. SDL_GPU has no WebGPU backend;
  web remains a separate backend decision.
- Linux compatibility (EV-128): SDL_GPU is Vulkan-only on Linux and has no OpenGL backend. Target
  its baseline Vulkan feature set only (no optional extensions/ray tracing/mesh shaders/descriptor
  buffers/Roadmap-2026 requirement; RGBA8, nearest sampling, two passes), keep headless `NullDevice`
  tests plus an opt-in lavapipe scene smoke, and report a clear error if `SDL_CreateGPUDevice`
  fails (M8.3 removed the SDL_Renderer GUI/player fallback). No neural rendering/upscaling in
  M8.2; new-GPU/neural papers are recorded in EV-128/2d-renderer.md for context only.

**Activation decisions (EV-95):** the "main renderer" is game content only and ImGui stays the
editor UI; desktop/WSL comes first; M8.5 (EV-135) decided to stay SDL_GPU-only (Vulkan Android,
Metal iOS) with no GLES3/bgfx fallback; lighting starts at
tier 0/1 (baked plus forward normal-mapped sprites); sprite/atlas/animation document paths are
decided as `sprites/`, `atlases/`, and `animations/`; and the first integration renders game content
offscreen into an ImGui image while
direct swapchain presentation remains for Play/player.

**Phase 8a - 2D renderer foundation (first activatable slice):**

- **M8.0 spike (delivered 2026-12-12; hardware-GPU run pending):** SDL_GPU device/swapchain, ImGui
  SDL_GPU3 backend, one textured quad, offscreen target + nearest composite; verified on WSL
  llvmpipe software Vulkan. The 2026-12-07 probe found `/dev/dri/card0` + `renderD128` and Mesa
  Vulkan ICDs, but no `vulkaninfo`; a real SDL_GPU device probe is still required on hardware.
- **M8.1 headless core (delivered 2026-12-12):** `DrawList`, `Camera2D`, culling, painter's-order
  sorting, CPU quad batcher, atlas metadata, `NullDevice`, `Renderer2D`, deterministic tests. The
  exit criterion is met: 1,000 sprites batch in one call and the vertex/index streams have pinned
  deterministic snapshots.
- **M8.2 pixel renderer (1.1; delivered locally 2026-12-18; Sections A-F delivered EV-129..EV-132;
  hosted DXBC/MSL confirmation and hardware-GPU/60 FPS validation pending):** low-res RGBA8
  target, nearest composite, integer scale/letterbox, camera/sprite snap, bitmap text, pinned
  SDL_shadercross sources/artifacts (SPIR-V/DXBC/DXIL/MSL, selected via
  `SDL_GetGPUShaderFormats`), optional SDL_GPU backend with blend pipelines and opt-in lavapipe
  scene smoke, Play card/table rendering as a read-only scene producer (`voyabon-play-scene`)
  plus opt-in direct-swapchain preview/demo (`voyabon-player --render2d`; editor embedding stays
  M8.3). Work is split into sections A-F across three checkpoints: A preflight/locked decisions +
  B headless pixel/composite/text batching (delivered EV-129); C shader artifacts + D SDL_GPU
  backend/pixel composite (delivered EV-130); E Play scene/font + player preview (delivered
  EV-131); F validation/performance/cross-platform checks/docs (delivered EV-132: 42 headless
  render2d tests with 1,000/2,000-sprite draw-call budgets, pinned 2,000-sprite snapshots, GPU
  smoke `--expect-format`/`--swapchain`/`--benchmark`, local llvmpipe swapchain validation, hosted
  Windows DXBC/macOS MSL smoke steps pending hosted confirmation). Full plan in
  [`2d-renderer.md`](2d-renderer.md) section 14.
- **M8.3 editor integration (1.1; delivered locally 2026-12-18 in EV-133):** replaced
  SDL_Renderer with SDL_GPU in the GUI (shared `SdlGpuDevice` + `ImGui_ImplSDL_GPU3`), migrated
  `AssetTextureCache` to `GpuDevice`/native texture ids, embedded the read-only Play scene in an
  offscreen `PlayView` texture shown by ImGui with click hit routing, and made the direct-swapchain
  render2d view the only windowed `voyabon-player` view. Local `./verify.sh` 68/68 ctest (640
  GoogleTest cases at M8.3; 648 after M8.4; 69/69 and 657 after the M8.5 slice, EV-135;
  70/70 after the EV-136 Android packaging staging gate),
  sanitizers, determinism, install/package smoke, and WSL X11/llvmpipe launch smoke are green;
  hosted Windows/macOS confirmation and hardware-GPU/60 FPS validation remain pending.
- **M8.4 paper tier (1.1; delivered locally 2026-12-18 in EV-134):** masked/unlit/lit/translucent
  materials, optional normal maps on Lit sprites, forward normal-mapped Point/Global 2D lights
  (4-8 per roadmap; implemented caps 0/4/8 for Low/Medium/High tiers), optional depth/y-sort (the
  existing painter's-order `layer`/`order`/`ySort` path), and quality tiers. Documented paper
  profile and API in `documents/2d-renderer.md` section 16; 8 new headless tests (50 render2d
  total) and default GPU-smoke paper checks verified on WSL llvmpipe SPIR-V. Tier 2 (screen-space
  lightmap with hard/soft shadow geometry, shaped lights, or light fields later) and post-processing
  remain future quality-tier work and are not implemented; deferred 2D G-buffers are not a fit for
  alpha-blended sprite art. Hosted Windows DXBC/macOS MSL confirmation and hardware-GPU validation
  remain pending; M8.5 mobile has no build yet at M8.4 (Low tier adds no forward lights and M8.4
  adds no new render pass).
- **M8.5 mobile (first slice delivered locally 2026-12-18 in EV-135):** SDL-free mobile presentation
  core (`mobile.hpp`/`mobile.cpp`: Low 480x270 default, Medium 640x360, High 960x540, portrait swap,
  safe-area-aware composite layout, logical/normalized touch mapping, thread-safe lifecycle state
  machine, ASTC4x4/RGBA8 format policy + `GpuDevice::supportsTextureFormat` + sampled-only ASTC
  create/upload), `voyabon-platform` android/ios target identity, `voyabon-player` event-watch
  lifecycle handling, finger-down tap routing, safe-area layout, fullscreen mobile window, Android
  `libmain.so` target + `<SDL3/SDL_main.h>`, `android-arm64-release` NDK preset/toolchain wrapper,
  and 9 new headless tests (8 mobile + 1 platform; 657 GoogleTest cases). Decision
  (EV-135): stay SDL_GPU-only (Vulkan Android, Metal iOS), no GLES3/bgfx fallback in M8.5; RGBA8
  baseline, ASTC4x4 optional sampled-only (no asset cooking yet). Android Gradle/SDLActivity
  wrapper + APK packaging/staging (EV-136): `packaging/android/app/` (`VoyabonActivity` extracts
  bundled assets to internal files and passes the path to `SDL_main`), `packaging/android/build-apk.sh`
  (SDL android-project copy, wrapper overlay, jniLibs, project/package asset staging, optional
  Gradle `assembleDebug`, `--stage-only`), and the `voyabon-android-packaging` staging gate
  (70/70 ctest). EV-138 verifies the real Android arm64 native build + debug Gradle APK compile
  locally (2026-12-21): Temurin JDK 21, Android SDK 35, NDK r27c, Gradle 8.12/AGP 8.9.1;
  `libSDL3.so`/`libmain.so` (ARM aarch64 Android 26) and `VoyabonActivity` compiled into a 53 MB
  debug APK (`org.voyabon.player`, minSdk 26/target/compileSdk 35, Vulkan required, assets staged);
  `src/platform/src/platform_posix.cpp` guards `getrandom()` with `!defined(__ANDROID__)` so API
  26 uses `/dev/urandom`. The APK was not installed/launched. Build path details and remaining
  work are in [`mobile.md`](mobile.md).
  **Pending/deferred (not claimed verified):** APK install/launch and on-device smoke, iOS Xcode
  project/build, on-device profiling (RenderDoc/Arm Performance Studio/Xcode Metal), agreed
  target-device 60 FPS/coverage measurements, and ASTC device validation; by user decision EV-139
  (2026-12-21) this remaining mobile validation is deferred to a later date after substantial
  project work and is no longer the next active item.

**Phase 8b - runtime, scene, and authoring (after Phase 8a and Phases 5-7):**

- Entity/component scene model, transform hierarchy, scenes, prefabs.
- Runtime: fixed-step loop integration, input actions, collision/physics, audio, animation,
  particles, tilemaps.
- Authoring: scene hierarchy, inspector, asset browser, viewport/gizmos, play-in-editor.
- Standalone player target.

**Exit criteria (Phase 8a):**

- `voyabon-render2d` is the game-content renderer in the Play workspace; ImGui remains editor UI.
- Pixel-art scenes at 480x270/640x360 internal resolution render crisply at common window sizes;
  paper mode renders masked/lit sprites with a documented quality tier.
- SDL_GPU is the only game-viewport backend; no SDL_Renderer dependency remains in the game view.
- Renderer logic is headless-tested; `ctest`, sanitizer, determinism, format, and install gates green.
- Desktop 60 FPS at 1080p output with the internal low-res target on the reference machine; mobile
  target devices meet the agreed frame budget (recorded at activation).
- No change to deterministic game state or existing card JSON formats.

**Exit criteria (full Phase 8):** defined at full-phase activation; at minimum scenes/prefabs are
authorable end-to-end, the runtime supports the listed systems, play-in-editor works, and the API/
security/asset boundaries are preserved.

**Depends on:** completed foundation and Phases 3-7 for full Phase 8. The gate was satisfied and
Phase 8a was activated by an explicit user decision and roadmap update (EV-95); Phase 8b still
requires Phase 8a to complete. Activation must not weaken determinism, headless testing, the typed
API mutation path, or the MCP/service trust boundaries.

---

## Phase 9 - Cross-platform builds and distribution (complete, EV-122; hardware/display validation deferred)

**Status:** P9.0 foundation delivered 2026-12-12/13 (EV-98) and P9.1 complete 2026-12-13
(EV-99/EV-100/EV-101): the internal `voyabon-platform` library,
`CMakePresets.json`, the clang-cl+xwin toolchain, the prebuilt-libsodium path, CRT/stdio/UTF-8 fixes,
UTF-8 argv, detached spawn, local sockets, user/runtime directories, portable CMake gates, the
vault/service migrations, engine-only component options, and a portable Wilson interval are in
place. `windows-engine-msvc-release` builds and passes 29/29 tests natively with MSVC 14.52, and the
fixed-seed MCP output matches Linux x86_64 byte-for-byte. The promoted hosted `windows-2025`
engine/MCP workflow is green (29/29) and now runs on `main` pushes and pull requests. P9.2 delivered
the vault (EV-102) and service (EV-103) stages: `VOYABON_BUILD_VAULT` is independent of the service,
the pinned libsodium MSVC archive and protected owner-only DACLs are in place, and the service now
uses the platform AF_UNIX/TCP/MCP-HTTP transport, the audit appender, case-insensitive containment,
and best-effort WER hardening. `windows-vault-msvc-release` passes 30/30 and
`windows-service-msvc-release` passes 44/44 natively and the hosted `windows-service` job is green.
P9.3 delivered the full Windows CLI and GUI (EV-104/EV-105): the GUI is a Windows-subsystem SDL_main
binary with the shared per-monitor-v2 DPI/long-path/UTF-8 manifest, both executables carry release
PDBs, `windows-msvc-release` passes 54/54 natively and 55/55 in the hosted full preset, and the
install/package gate produces ZIP and NSIS artifacts. The hosted `windows-full` job is green in run
49247597561 at `81c4eec`. P9.5 delivered the macOS arm64 gate (EV-110): the hosted `macos-26` job
builds the full product (59/59 tests), ships `Voyabon.app` with the CLI, signs the bundle ad-hoc,
and verifies TGZ + DragNDrop DMG in run 49271131063 at `f8daf1d`; notarization is a follow-up. P9.4
is complete for Phase 9 exit (EV-122): the pinned SteamRT4 SDK container gate is green (60/60 +
install smoke; hosted runs 49669949774 and 49917062527, SDL Wayland/X11/Vulkan asserted) and the
Steamworks/SLR4/Flatpak install path is documented; SteamOS 3.9+ runtime/display verification on
Deck/Machine is deferred as best-effort external validation and not claimed verified. P9.7 is
complete for Phase 9 exit (EV-122): install/test documentation and the native-Android-APK decision
are recorded in EV-118 (ChromeOS is no longer a target), the Debian 12 userland proxy is green, and
actual Googlebook OS Terminal VM/device validation is deferred as best-effort external validation
and not claimed verified. P9.8's in-repo verification scope and decisions are implemented in EV-119
(35-check manifest adding deterministic service manifest + GUI smoke, service/GUI scope decision,
Windows ASan deferral, SteamRT4 install smoke, docs/CI link check); hosted confirmation is green in
EV-120 (cross-platform run 49669949707 at `efdc8ff`, 35/35 identical; SteamRT4 run 49669949774;
macOS run 49669949699; manylinux run 49669949645) and re-verified in EV-121 at `228a479` (runs
49917062206/49917062141/49917062527/49917062318). EV-122 closes Phase 9 on 2026-12-17 with only
WSL Linux fully supported for day-to-day work today and the two hardware/device checks deferred.
The 2026-12-15 judge audit backlog (`known-issues.md` section 6, EV-112) P0 output-quality gates
were cleared by EV-113..EV-115; P1 hardening AUD-P1-01..10 is completed locally in EV-124 (hosted
`linux-quality` workflow defined; EV-125 fixed its first run and EV-126 records hosted green).
Phase 8a's M8.2 Sections A-F are delivered (EV-129..EV-132; hosted DXBC/MSL confirmation and
hardware-GPU validation pending), M8.3 editor integration is delivered locally (EV-133), and M8.4
paper tier is delivered locally (EV-134), the first M8.5 mobile slice is delivered locally
(EV-135), and the real Android arm64 native build + debug APK compile are verified locally
(EV-138; APK not installed/launched); tier-2 lightmaps/shadows remain pending, while the iOS build
and on-device M8.5 validation are deferred to a later date (EV-139);
Phase 8b remains deferred. Documentation/onboarding is renumbered Phase 11 (EV-93).

**Goal:** make Voyabon buildable, testable, packageable, and distributable on Windows x64, SteamOS
via Steam Linux Runtime 4.0, macOS arm64, major Linux distributions, and Googlebook OS (through
its Terminal app's Debian Linux VM; ChromeOS/Crostini dropped in EV-118),
while preserving determinism, headless testing, the typed API mutation path, and the service/MCP
trust boundaries. Build recipes, the target matrix, and the honest limits are in
[`platforms.md`](platforms.md).

**Priority order:** Windows x64 -> SteamOS/SLR4 -> macOS arm64 -> major Linux distributions ->
Googlebook OS. Windows is the first release gate; SteamOS is the second; macOS is third; Linux
packaging is fourth; Googlebook OS is the final convenience target.

**Target matrix:**

| Target | Arch | Toolchain / baseline | Artifacts |
|---|---|---|---|
| Windows 10 1809+/11 | x64 | MSVC 14.51+ (VS 2026), UCRT, static CRT `/MT`, Windows SDK 10.0.26100; clang-cl 19+ (20 tested) + xwin for WSL-local builds | ZIP + NSIS, PDBs |
| SteamOS 3.9+ / SLR 4.0 | x86_64 | pinned steamrt4 SDK container, Vulkan/Wayland | Steam depot; Flatpak/tarball editor |
| macOS 14+ | arm64 | Xcode 27/Apple Clang 21, Metal, `.app`/DMG | ad-hoc signed now; notarization later |
| Major Linux | x86_64 | manylinux_2_28 (glibc 2.28), GCC 14 | TGZ, DEB, RPM, AppImage, Flatpak |
| Googlebook OS | x86_64/arm64 | manylinux x86_64 in Terminal app Debian Linux VM; no native Googlebook OS/editor APK | `.deb`/tarball; Googlebook OS/editor APK unscheduled; M8.5 Android player APK path delivered/verified separately (EV-135/EV-136/EV-138) |

**Decisions (EV-97):** MSVC 2026 is authoritative for Windows and clang-cl+xwin is the WSL-local
convenience path; Windows 10 1809+ is the floor (a November 2026 Steam survey report still showed
~21.7% of Windows PCs on Windows 10); the first Windows artifact is `voyabon-mcp` + engine because
CLI/GUI link
`voyabon-service`; the Windows service uses AF_UNIX (Windows 10 1803+) with a short
`%LOCALAPPDATA%` path and a loopback-TCP fallback; SteamOS builds against SLR4, not host libraries;
macOS 27 ended Intel support, so arm64/macOS 14+ is the durable path and ad-hoc signing comes first;
Linux release builds use manylinux_2_28 for glibc reach; Googlebook OS is supported through its
Terminal app's Debian Linux VM and ChromeOS/Crostini is dropped (EV-118); GitHub
Actions public-repo standard runners are the CI gate (free); determinism is same-architecture
cross-OS (x86_64 Windows/Linux; arm64 macOS separately).

**Workstreams:**

- **P9.0 Foundation (started, EV-98):** add the internal `voyabon-platform` library (atomic writes,
  bounded reads, owner-only permissions/ACLs, file locks, temp/user dirs, random bytes, process ids,
  memory locking, core-dump policy, console/argv UTF-8, detached process spawn, sockets); fix LLP64
  (`long`/`std::stoul`), binary-mode file I/O (replay JSONL, LSP/MCP stdio), UTF-8 paths, locale
  parsing, and canonical separators; add explicit `Threads::Threads` linkage; bump CMake to >=3.24
  (test 4.5.x) and add presets/toolchain files; replace the libsodium autotools-only path with
  per-platform targets (Windows prebuilt `/MT` archive, MinGW archive, existing Linux/macOS
  autotools); keep built-in `FetchContent_Populate` compatibility or convert ImGui/stb to interface
  targets; make POSIX-only tests guard/skip on Windows and convert the bash gates to
  CMake/portable equivalents. **Delivered:** platform library + tests (file I/O, locks, randomness,
  process helpers, UTF-8 argv, detached spawn, local sockets, user/runtime directories), CMake 3.24
  + presets + xwin toolchain, prebuilt-libsodium root path, binary JSONL/stdio, vault/service
  file-lock migrations, LLP64-safe unsigned parsing, Windows-side test guards, and portable CMake
  gates (`cmake/verify.cmake`, `cmake/verify-sanitizers.cmake`, `cmake/verify-determinism.cmake`;
  the shell scripts are wrappers). **Remaining:** ACLs, the service/GUI socket migration, Windows
  shell-adapter/install gate equivalents, and actual Windows/macOS/container builds.
- **P9.1 Windows MCP + engine (complete, EV-99/EV-100/EV-101):** MSVC x64 build of
  core/duel/replay/balance/dsl/lsp/skills/eval/code/agent/api/editor/mcp; binary stdio;
  `voyabon-mcp` running on Windows; engine/unit tests. **Delivered:** `VOYABON_BUILD_SERVICE|CLI|GUI`
  component options with an engine/MCP-only configuration (no libsodium), `linux-engine-release`,
  `windows-engine-msvc-release`, and `windows-engine-clangcl-xwin-release` presets, Windows test
  guards, and a portable unsigned-128 Wilson interval (MSVC has no `__int128`). The clang-cl 20 +
  xwin engine/MCP configure and build succeed and produce x64 PE binaries, including the Windows
  platform layer. A native MSVC 14.52 + Ninja build passes 29/29 Windows tests; the fixed-seed MCP
  simulation/check session is byte-identical to Linux x86_64 (4,955 bytes, EV-100). The hosted
  `windows-2025-vs2026` workflow is green (29/29, EV-101) and promoted to `main` pushes and pull
  requests; its checkout uses a plain clone because `actions/checkout` cannot fetch this
  repository's SHA-256 commit. The Windows service is now delivered by P9.2 and the CLI/GUI by
  P9.3; Windows is a build/package-verified Phase 9 platform (hosted full gate green; Phase 9
  complete, EV-122).
- **P9.2 Windows service/vault (complete, EV-102/EV-103):** Winsock transport (AF_UNIX or
  TCP), token store under `%LOCALAPPDATA%`, owner-only ACLs, `LockFileEx`, atomic `MoveFileEx`
  writes, bounded reads, reparse-point-safe containment, `BCryptGenRandom`/libsodium RNG, and a
  core-dump best-effort policy; service/vault/approval/asset-lock/handoff/sealed-project tests.
  **Delivered:** the separate `VOYABON_BUILD_VAULT` component, the pinned official libsodium 1.0.22
  MSVC x64 archive with `SODIUM_STATIC`, owner-only protected DACLs for private files/directories/
  lock files/sockets, UTF-8 vault error paths, and a native vault gate (30/30, EV-102; hosted job
  green). Stage 2 adds platform `TcpListener`/TCP connect/readable-wait/send-timeout primitives, the
  owner-only `FileAppender`, `pathIsWithin`, socket-path inspection/removal, the AF_UNIX/TCP service
  transport, the Windows MCP HTTP server, audit storage via the platform appender, case-insensitive
  reparse-safe containment, worktree cleanup before idle-lock status, WER no-UI best-effort
  hardening, and the full service-backed suites (44/44 native and hosted, EV-103).
- **P9.3 Windows CLI + GUI + packaging (complete, EV-104/EV-105):** UTF-8 argv reconstructed from
  the wide command line, console UTF-8, SDL_main GUI subsystem, external-editor spawn through the
  platform, DPI/long-path/UTF-8 manifest, ZIP + NSIS, PDBs; full Windows x64 gate. **Delivered:**
  `windows-msvc-release` builds core through GUI (54/54 native and 55/55 hosted; four POSIX-only CLI
  shell gates are documented skips), the GUI is a Windows GUI-subsystem binary with `SDL_main`, both
  executables embed
  the shared manifest, `spawnDetached`/editor quoting/config-directory portability is fixed, release
  PDBs are installed, CPack emits ZIP and NSIS when `makensis` is present, and
  `cmake/verify-windows-package.cmake` installs and smoke-runs the installed CLI/GUI/MCP before
  checking the packages. The hosted `windows-full` job is green in run 49165253187 at `f5d968b`,
  and ZIP+NSIS was re-verified in runs 49911023222 at `4e5f19b` and 49917062206 at `228a479`
  after the NSIS PATH fix (EV-121).
- **P9.4 SteamOS/SLR4 (complete for Phase 9 exit, EV-122; hardware/display verification deferred):** pinned steamrt4 SDK
  container/preset; build + ctest in-container; Wayland/gamescope/Vulkan; Steam depot layout/launch
  options and SLR 4.0 selection; Flatpak (or Steam app) editor; Steam Deck/Machine verification;
  Steam Frame arm64 note. **Delivered:** `verify-steamrt4.sh` and
  `.github/workflows/linux-steamrt4.yml` pin
  `registry.gitlab.steamos.cloud/steamrt/steamrt4/sdk:4.0.20261110.268882`, mount the repository at
  `/src`, assert SDL Wayland/X11/Vulkan, and run the `steamrt4-release` configure/build/ctest gate;
  the hosted job is green in run 49176511654 (58/58) and in runs 49669949774 at `efdc8ff` and
  49917062527 at `228a479` (60/60 + install smoke, EV-120/EV-121), and the docs name the
  SLR4/Steam depot/Flatpak path. Deck/Machine and display/gamescope/Vulkan verification are
  deferred as best-effort external validation (EV-122) and are not claimed verified.
- **P9.5 macOS arm64 (complete, EV-110):** Xcode 27 preset, macOS 14+ deployment target, Metal,
  `.app`/DMG, ad-hoc signing; service/vault POSIX/macOS fixes; CI `macos-26`. **Delivered:**
  `.github/workflows/macos-arm64.yml` and `cmake/verify-macos-package.cmake`; BSD
  `sockaddr_un.sun_len`, `_NSGetExecutablePath` skills discovery, and a libsodium build at the same
  deployment target; `Voyabon.app` with a custom Info.plist (bundle id, high-DPI,
  LSMinimumSystemVersion) installed at the package root; ad-hoc `codesign`; TGZ + DragNDrop DMG;
  and a package smoke that mounts the DMG and re-verifies the packaged signature and headless GUI
  smoke. Green in hosted run 49271131063 at `f8daf1d` (59/59 tests); 60/60 in runs 49669949699 at
  `efdc8ff` and 49917062141 at `228a479` (EV-120/EV-121).
- **P9.6 Linux distro packaging (complete, EV-116/EV-117):**
  manylinux_2_28 release build; CPack DEB/RPM/TGZ; AppImage; Flatpak; Ubuntu/Debian/Fedora/Arch/
  Debian userland-proxy matrix; glibc baseline documentation. **Delivered:** `cmake/toolchains/manylinux_2_28.Dockerfile`
  (pinned `quay.io/pypa/manylinux_2_28_x86_64:2026.12.11-1`, GCC 14 toolset, DEB/RPM/AppImage tools,
  SDL Wayland/X11/Vulkan headers), `verify-manylinux.sh` (builds on the container filesystem, runs
  ctest 60/60, asserts SDL features, checks the glibc 2.28 symbol baseline plus static
  libstdc++/libgcc, builds TGZ/DEB/RPM/AppImage with SHA256 sidecars, then runs pinned distro
  containers), `packaging/linux/build-appimage.sh` (pinned appimagetool 1.9.1 and type2-runtime
  20251108 with SHA256 verification), `packaging/flatpak/org.voyabon.Voyabon.yml`, desktop
  entry/AppStream/icon install, and `.github/workflows/linux-manylinux.yml` (implementation + distro
  matrix jobs; green in runs 49642468803 at `2da9ca4` (EV-117), 49669949645 at `efdc8ff` (EV-120),
  and 49917062318 at `228a479` after the Rackspace EPEL mirror and dnf retry hardening (EV-121)).
  Local matrix: Ubuntu 24.04 (`.deb` + AppImage), Debian 12
  (`.deb` + tarball), Fedora 43 (`.rpm` + tarball), Arch (tarball + AppImage), Googlebook OS
  Terminal Debian 12 userland proxy (historical job name `crostini`; `.deb` + tarball). Actual
  Googlebook OS testing remains P9.7.
- **P9.7 Googlebook OS (complete for Phase 9 exit, EV-118/EV-122; actual device validation deferred):** support the Android-based Googlebook OS
  successor to ChromeOS through its Terminal app's Debian Linux VM; `.deb`/tarball install/test,
  graphics-backend/GPU recording, device/VM validation checklist; record the Android decision;
  no editor APK in this phase. ChromeOS/Crostini is dropped as a target. **Delivered:** `documents/
  googlebook.md`, `packaging/linux/googlebook-verify.sh`, and the Debian 12 proxy mode/job renamed
  `googlebook`; actual Googlebook OS Terminal VM/device validation is deferred as best-effort
  external validation (EV-122) and is not claimed verified.
- **P9.8 Verification (in-repo scope implemented and decided, EV-119; hosted confirmation green in
  EV-120):** same-architecture cross-OS checksum gate (Windows x64 vs Linux x86_64;
  macOS arm64 separate), Windows ASan option decided, fuzzing on new platforms, headless GUI smoke,
  install/package smoke per OS, and a doc/CI link check.
  **Implemented:** the cross-OS manifest now has **35 checks** (was 33 in the hosted run
  49247597561 at `81c4eec`, 33/33 identical): the CLI surface
  (validate/schema/run/check/compile/simulate/balance/sensitivity/matchup/index/assets/templates/
  code/merge/history/archive/replay/skills/eval), generated reports/cards/logs, deterministic
  `voyabon service manifest`, MCP stdio + audit log, and `voyabon-gui --smoke` JSON. `windows-full`
  and `linux-cross-os` build the GUI (Unix console SDL on Linux) and pass both GUI/CLI/MCP binaries;
  `linux-cross-os` is now a full-product manifest job. Local 35-check manifests are repeatable; the
  hosted 35-check comparison is **green** in runs 49669949707 at `efdc8ff` and 49917062206 at
  `228a479` (35/35 identical, EV-120/EV-121). **Decision - service/GUI scope:** GUI `--smoke` is
  deterministic JSON and is now included; the live service transport stays out of the manifest
  because tokens are random by design, and no deterministic service fixture is added (the
  deterministic schema is covered by `service manifest`, transport/audit by cross-platform
  service suites). **Decision - Windows ASan:** not added to Phase 9 because MSVC ASan requires the
  dynamic CRT while the Windows release line and pinned libsodium archive use static `/MT`;
  Windows relies on the full ctest + package smoke gates. **Fuzzing:** the deterministic
  `voyabon-fuzz` ctest target already runs on Windows full, macOS arm64, SteamRT4, and manylinux
  suites; EV-119 re-verified an extended 1000-iteration local run (13 tests passed). **Headless GUI
  smoke:** covered by `voyabon-gui-smoke` ctest on every full preset, the package smokes, and the
  new cross-OS manifest entry. **Install/package smoke:** Windows/macOS/manylinux and `verify-install`
  were covered; EV-119 adds a SteamRT4 container install smoke (installed CLI/check/skills/service/
  MCP/GUI + packaged docs). **Doc/CI link check:** `cmake/verify-docs-links.cmake` validates
  relative Markdown links and `.github/workflows/*.yml` references; wired into `cmake/verify.cmake`
  and `linux-manylinux.yml`; fixed seven broken `AIHelper.md` links in `AIWorkflow.md` (30 files,
  282 relative links, 22 workflow references pass). The MCP `jobs.maximum` was host-dependent
  (4x hardware concurrency) and was fixed to the constant cap 64 in EV-124; EV-127 delivered the
  P10.4 release tag, notes, quick start, screenshot, and root release docs.
  **Hosted confirmation (EV-120):** cross-platform run 49669949707 at `efdc8ff` (all six jobs green:
  35/35 identical manifest, Windows full 55/55 + 35-check manifest + ZIP package gate; NSIS was
  skipped in this run because `makensis` was not found on PATH), SteamRT4 run 49669949774 (60/60 +
  install smoke), macOS run 49669949699 (60/60), and manylinux run 49669949645 (60/60 + docs/CI
  link check + five distro smokes). **EV-121 follow-up:** the Windows read-retry (`2ebdfae`), NSIS
  PATH (`4e5f19b`), and manylinux EPEL mirror (`228a479`) fixes resolved the caveat and CI flakes:
  cross-platform runs 49911023222 at `4e5f19b` and 49917062206 at `228a479` (35/35 identical;
  Windows full 55/55 + 35-check manifest + ZIP+NSIS package gate), macOS runs 49911022789 and
  49917062141 (60/60), SteamRT4 runs 49911022696 and 49917062527 (60/60 + install smoke), and
  manylinux run 49917062318 (60/60 + docs/CI link check + five distro smokes). **Phase 9 closeout
  (EV-122):** no in-repo or hosted scope remains open; the external P9.4 SteamOS hardware/display
  and P9.7 Googlebook OS Terminal VM/device validation are deferred as best-effort external checks,
  not exit gates, and are not claimed verified.

**Exit criteria:**

- Windows x64 release artifacts for `voyabon-mcp`, `voyabon-service`, `voyabon` CLI, and
  `voyabon-gui`, built with MSVC and green tests with documented skips; fixed-seed outputs match
  Linux x86_64. P9.3 produces ZIP/NSIS artifacts with 54/54 tests locally and 55/55 hosted, and the
  `windows-full` job is green (run 49247597561). P9.8's CLI/MCP cross-OS manifest gate was green
  in that run (33/33 identical); EV-119 expands it to 35 checks (service manifest + GUI smoke),
  resolves the service/GUI scope and Windows ASan decisions, and the 35-check hosted comparison is
  green in runs 49669949707 at `efdc8ff` and 49917062206 at `228a479` (EV-120/EV-121), with
  Windows ZIP+NSIS re-verified in runs 49911023222/49917062206 (EV-121).
- SteamOS: steamrt4-built binaries build, test (60/60 ctest), and install-smoke in the pinned SLR4
  SDK container with SDL Wayland/X11/Vulkan enabled; Steamworks launch/runtime selection and an
  editor install path (Flatpak or Steam) documented. **Met for Phase 9 exit (EV-122):** SteamOS
  3.9+ runtime/display verification on Deck/Machine (gamescope/Wayland/Vulkan/GPU) is deferred as
  best-effort external validation and is not claimed verified.
- macOS arm64: `.app` + CLI built with Xcode 27, ctest green, ad-hoc signed DMG; notarization is
  recorded as a follow-up requiring an Apple Developer account. **Met (EV-110):** hosted run
  49271131063 at `f8daf1d` builds `Voyabon.app` + CLI, passes 59/59 tests, signs ad-hoc, and
  verifies TGZ + DMG; 60/60 in hosted runs 49669949699 and 49917062141 (EV-120/EV-121).
- Linux: manylinux_2_28 TGZ/DEB/RPM/AppImage (and Flatpak manifest) with a green distro matrix.
  **Met (EV-116/EV-117):** glibc 2.28 baseline, 60/60 ctest, packages + Flatpak manifest, and the
  five-container matrix green locally and hosted (runs 49642468803 at `2da9ca4`, 49669949645 at
  `efdc8ff`, and 49917062318 at `228a479`, EV-117/EV-120/EV-121).
- Googlebook OS: Terminal app Debian Linux install/test documented; native Googlebook OS/editor
  APK decision recorded; Debian 12 userland proxy smoke green. **Met for Phase 9 exit (EV-118/EV-122):**
  `documents/googlebook.md` + `packaging/linux/googlebook-verify.sh`; actual Googlebook OS Terminal
  VM/device validation and windowed GUI behavior are deferred as best-effort external validation
  and are not claimed verified.
- CI: Windows/macOS/Linux matrix and steamrt4/manylinux container jobs green on public-repo runners.
  The manylinux workflow is green in runs 49642468803 at `2da9ca4` and 49650429872 at `5bfb2d2`
  (including the renamed `googlebook-debian-12` proxy job); EV-119's docs/CI link check and
  SteamRT4 install smoke are green in hosted runs 49669949645 and 49669949774 at `efdc8ff`
  (EV-120). All four workflows were re-verified at `228a479` after the EV-121 fixes:
  cross-platform 49917062206, macOS 49917062141, SteamRT4 49917062527, and manylinux 49917062318.
- `documents/platforms.md` and all affected docs/EVs updated; no second mutation path; determinism/
  headless/API/trust boundaries preserved.

**Exit sign-off:** Phase 9 is complete as of 2026-12-17 (EV-122). All in-repo, container, hosted,
and package gates are green; SteamOS hardware/display validation on Deck/Machine and actual
Googlebook OS Terminal VM/device validation are deferred as best-effort external checks and are not
claimed verified. Phase 10 (1.0 completion and release, EV-111) is complete (EV-127: P10.1
player/build-deploy EV-123; P10.2 `voyabon init` and P10.3 real-agent acceptance EV-125; P10.4
release hygiene and P10.5 verification EV-127, with the `v1.0.0` tag cut). **Depends on:** Phase 8a M8.1
(delivered, EV-96) for the renderer core; Phases 1-7 complete; CMake
>=3.24 (4.5.x compatibility is a Phase 9 gate); GitHub Actions public-repo standard runners; a Steamworks account/app id
only for actual Steam distribution; an Apple Developer account only for notarization.

**Risks:** the Windows service/vault port is the largest work item; Windows ACL/path-containment
semantics differ from 0600/0700 and case-sensitive lexical checks; macOS signing/notarization is an
external dependency; SteamOS is immutable and the editor needs Flatpak/Steam; the SDL_GPU shader path
needs DXBC (D3D12), DXIL, and MSL/METALLIB via SDL_shadercross; LLP64/CRLF/UTF-8 bugs can silently
break byte-identical output; the CI policy change must be recorded honestly.

---

## Phase 10 - 1.0 completion and release (complete, EV-127; v1.0.0 released)

**Status:** Complete (EV-127): P10.1 (player and deterministic build/deploy packaging) is delivered
(EV-123); P10.2 (`voyabon init` scaffolding) and P10.3 (real-agent acceptance) are delivered
(EV-125); P10.4 (release hygiene: v1.0.0 tag, release notes, clean-checkout quick start, real
screenshot, `CONTRIBUTING.md`/`SECURITY.md`/`SUPPORT.md`) and P10.5 (full local verification:
`./verify.sh`, sanitizers, determinism, install/player package smoke, cross-OS manifest, docs/CI
link check) are delivered (EV-127). This phase completes the 1.0 definition: a minimalistic full-feature engine plus GUI that
an AI can use to design and make elements, test, build, and deploy a playable project. It adds no
viewport or renderer; M8.2/M8.3/M8.4 remain the 1.1 viewport work (M8.4 paper tier delivered
locally in EV-134).

No local or remote `v1.0.0` Git tag existed before P10.4 (rechecked 2026-12-17, EV-124). Because
no public tag existed, the P10.4 release cut is the annotated `v1.0.0` tag (if a public tag had
existed, this release would have been v1.1.0 and the viewport v1.2.0). The work and exit criteria
are unchanged either way.

**Goal:** close the AI loop end-to-end. Today AI can design, make, test, and compile project content,
but no player/export path turns a finished project into a runnable package. This phase adds that
path, proves it with a recorded real-agent run, and ships a minimal, tagged release.

**Work items:**

- **P10.1 Player and build/deploy (delivered, EV-123):** added a separate lightweight
  `voyabon-player` (`voyabon-player-core` headless model + SDL3 minimal play view; `--smoke`
  fixed-seed JSON) and `voyabon-gui --play`; loads a project + `duel.json`, runs the existing
  fixed-step duel loop through the rules API, and reports structured missing-duel/asset errors.
  `voyabon build <project> [--player PATH]` packages `build/<project>/` with the player binary,
  project documents, assets (without `.voyabon`/`assets/.cache`), and a deterministic
  `build-manifest.json` carrying engine version, project content hash, target platform/arch, fixed
  seed/config, and no wall-clock timestamp. Packaging writes only under `build/` and never edits
  project documents. Tests cover load/play smoke, missing asset/duel errors, manifest contents,
  package smoke, and fixed-seed player checksum equality with the CLI simulation; the Windows,
  macOS, SteamRT4, manylinux, and local install/package smokes build and smoke the player package.
- **P10.2 Project scaffolding (delivered, EV-125):** added `voyabon init <dir> [--name NAME]`
  (`api::initProject()`) writing `project.json`, `match_config.json`, `duel.json`,
  `cards/strike.json`, and `decks/starter.json`, refusing non-empty/non-directory/symlink targets,
  and validating the scaffold; covered by API tests and the `voyabon-init-cli` gate
  (init -> validate -> check -> simulate).
- **P10.3 Real-agent acceptance (delivered, EV-125):** recorded a real-model OpenCode run
  (`opencode-go/deepseek-v4.1-flash`, session `ses_d7cbe380dffeR7pmBqaN3XRJvV`, 2026-12-17) in
  `evals/design-to-deploy.json` + `evals/transcripts/design-to-deploy.json`: MCP `create_card` for
  two new cards, `check_project`, service `deck.update`, simulate, balance, `voyabon build`, and a
  passing packaged `voyabon-player --smoke`. Non-fatal failures are recorded; the
  `voyabon-acceptance-eval` gate verifies the transcript.
- **P10.4 Release hygiene (delivered, EV-127):** the host-dependent MCP `jobs.maximum` was fixed at
  64 in EV-124; cut the annotated `v1.0.0` tag; wrote [`RELEASE_NOTES.md`](../RELEASE_NOTES.md);
  added a minimal README quick start and verified it from a clean checkout; captured a real
  CardForge Play screenshot (`documents/images/v1.0.0-play.png`); added minimal `CONTRIBUTING.md`,
  `SECURITY.md`, and `SUPPORT.md`. The full README rewrite remains Phase 11.
- **P10.5 Verification (delivered, EV-127):** ran the full local gate on the 1.0 WSL Linux platform
  (`./verify.sh`, sanitizers, determinism, install/player package smoke), the local cross-OS
  manifest, and the doc/CI link check. No new platform matrix was added.

**Exit criteria:**

- AI completes design -> make -> test -> build -> deploy on the 1.0 platform(s), recorded and
  reproducible.
- A tagged release exists with a downloadable player/package and a working quick start.
- The player package builds and runs on every 1.0 platform; a platform that cannot build or run it
  is explicitly not a 1.0 platform.
- No viewport/renderer dependency, no second mutation path, and determinism, headless testing, and
  the API/trust boundaries are preserved.
- `ctest`, sanitizer, determinism, and install gates are green for the supported platform(s).

**Exit sign-off:** Phase 10 is complete as of 2026-12-17 (EV-127): the real-agent design ->
deploy run is recorded and reproducible (EV-125), the annotated `v1.0.0` tag and release notes exist,
the quick start was verified from a clean checkout, and the local WSL Linux gates plus player
package/install smoke, cross-OS manifest, and docs/CI link check are green. The full README/onboarding
rewrite stays Phase 11; deferred external checks remain best-effort and are not claimed verified.

**Depends on:** Phase 9's exit sign-off (complete in EV-122: all platform build/package gates and
P9.8 verification are green, with SteamOS hardware/display and actual Googlebook OS Terminal
VM/device validation deferred best-effort external checks) and P1 audit hardening in
`known-issues.md` section 6 (AUD-P1-01..10 completed locally in EV-124; EV-125 fixed the EV-124
hosted `linux-quality` run's clang-18/std::expected and manylinux quoting bugs, and EV-126 records
hosted green in run 50091534283 at `3e98304`). The P0 gates were cleared
by EV-113..EV-115. The player is presentation over the existing engine
and reuses the Phase 9 toolchains. Phase 11 depends on this phase and M8.3.

**Risks:** player packaging is a new per-platform matrix even though it reuses Phase 9 toolchains;
the real-agent acceptance run may expose tool or documentation gaps; the version tag depends on
whether `v1.0.0` is already public; "deploy" means a local self-contained package, not Steam/store
submission or notarization.

---

## Phase 11 - Documentation, onboarding, and project presentation (queued; EV-93)

**Status:** Queued and not started. Prerequisites are satisfied at the recorded local level: Phase
10's 1.0 release (EV-127) and Phase 8a M8.2/M8.3/M8.4 renderer/editor integration
(EV-129..EV-134) are delivered, so the README can show real renderer-era screenshots rather than
mockups or placeholder images. EV-142 prioritizes this rewrite and AUD-P2-04 status-prose
consolidation ahead of further platform/tooling expansion. Phase 8b runtime/scene work is not a
prerequisite; if 8b materially changes the visuals, refresh the screenshots before closing Phase 11.
This phase remains docs-only.

**Goal:** Turn the repository front door into a beginner-friendly, visually convincing, technically
complete onboarding path. Use Godot's approachable product/quick-start style together with Unreal's
source-onboarding rigor: a clear pitch, real screenshots, the shortest path to a running editor, and
the platform, build, branch/release, licensing, and contribution details a source user needs.

**Work items:**

- Rewrite the README around a short pitch, a current screenshot/GIF of the editor and Play viewport,
  status/maturity and supported platforms, a quick start, feature highlights, a docs map, the
  workspace/architecture summary, build/test/install commands, branch/release policy, known
  limitations, contributing, security, and license.
- Add a "choose your path" router for new users, evaluators, contributors, and AI agents.
- Capture fresh screenshots/GIFs from the Phase 8 renderer and viewport: CardForge in Play, the
  editor shell, Art/Design/Code/AI Ops workspaces, and a representative pixel-art/Paper2D scene.
- Review and refresh the onboarding files delivered in Phase 10 (`CONTRIBUTING.md`, `SECURITY.md`,
  `SUPPORT.md`; EV-127); add `CODE_OF_CONDUCT.md` only if external contributions are opened. State
  the contribution policy honestly if the project remains single-maintainer.
- Execute AUD-P2-04 alongside the rewrite (EV-142): establish one canonical status/test-count
  source and remove repeated status paragraphs across `AIHelper.md`, `AGENTS.md`, `README.md`,
  `roadmap.md`, `known-issues.md`, `engine-design.md`, `gap-register.md`, and `AIWorkflow.md`.
- Add the Unreal-style technical sections: supported platforms and prerequisites, source vs binary
  use, branch/release policy (currently `main`-only), license and third-party notices, known
  limitations, and troubleshooting.
- Keep long-form material in `documents/` and link it; the README stays a front door, not the
  manual.
- Verify every command and link from a clean checkout, and refresh test counts, phase claims, and
  screenshots before closing.

**Exit criteria:**

- A new user can clone, build, run the test gate, launch the GUI, and open CardForge using only the
  README quick start.
- The README contains current Phase 8 renderer/editor screenshots or a GIF, not mockups.
- The README covers status, supported platforms, features, quick start, build/test, install,
  documentation, contributing, security, license, and limitations.
- Technical source-onboarding detail is present or linked: prerequisites, platform matrix,
  branch/release policy, license/third-party notices, and known limits.
- All links and commands pass a docs check; no stale counts or phase claims remain.
- No runtime/API behavior change; `./verify.sh`, `git diff --check`, and a link check are green.

**Depends on:** Phase 10's 1.0 release, Phase 8a M8.2/M8.3 renderer/editor integration, Phase 9
cross-platform distribution, and a presentable GUI/viewport. Phase 8b is not required; refresh the
screenshots before closing if 8b changes the visuals. The phase is docs-only and must not add a
second mutation path, runtime behavior, or unplanned engine scope.

---

## Phase 12 - Playable card-game depth (activated EV-142; P12.1 delivered EV-143, P12.2 delivered EV-144, P12.3 delivered EV-145, P12.4 delivered EV-146; complete)

**Status:** Activated by user decision EV-142 (AUD-P3-01). It is a bounded card-game depth phase.
P12.1 (showcase termination) is delivered (EV-143): the default CardForge `check`/simulate match
now ends with `reason: "eliminated"` at tick 16, with check/simulate regression gates. P12.2
(effect queue/ordering contract and interaction model, G-02) is delivered (EV-144): the ordering
contract is documented in `engine-design.md` §5.4c and enforced by priority/stack resolution with
instant timing, deterministic triggered/continuous effects, replay format v5, card `timing`,
schema/DSL/LSP/skills/evals updates, and interaction tests. P12.3 (board/card entities, explicit
entity targeting, and graveyard/exile/discard/sideboard zones, G-03) is delivered (EV-145):
`engine-design.md` §5.4d records the model and compatibility contract; entity cards enter the
board with health, targeted entity effects need explicit target ids with deterministic fizzle,
zones and deck sideboards load/serialize/replay in format v6 (v2-v5 readable), and CardForge adds
`sentinel`, `flame_lash`, `reinforce`, `sunder`, `banish`, and `forbid` with deck sideboards.
P12.4 (card expressiveness, G-04) is delivered (EV-146): `engine-design.md` §5.4e records
conditions, alternative costs, and keywords (ward/hexproof/lifesteal), card JSON/DSL/schema/
MCP/LSP/GUI/player/replay v7 updates, and CardForge adds `ironclad`, `dusk_stalker`,
`crimson_drain`, `execute`, `rally`, and `reckless_blast`; the default showcase match ends by
elimination at tick 19. Online multiplayer (G-01), meta formats (G-08/G-14), runtime
UI/save/localization (G-05/G-06/G-07), Phase 8b, and all other gap-register items remain
unscheduled, and platform breadth is frozen (EV-142). v1.0.0 is the development-environment/
toolchain release (EV-127/EV-142); playable card-game completeness is this phase's gate, not a
retroactive 1.0 change.

**Goal:** Make CardForge a credibly playable deterministic showcase and extend the duel with real
card-game interaction depth in bounded, testable increments, while keeping the typed API as the
single mutation path and preserving determinism, headless-first testing, and replay compatibility.

**Work items:**

- **P12.1 - Make the showcase match terminate and play credibly.** **Delivered EV-143.** Rebalanced
  the showcase decks only (no rule or policy changes): at EV-143 `fireball-main-1` was an 8-card
  curve (3 Spark, 3 Fireball, 2 Sword Attack) and `fireball-main-2` gained one Spark (2 Insight, 3
  Siphon, 1 Mend, 2 Fireball, 1 Sacrifice, 1 Spark). The default `voyabon check
  projects/cardforge`/simulate match ended `reason: "eliminated"` at tick 16 (`player-2` wins,
  final HP 0/4) with no `undecided-match` warning and no timeouts in the 8-match simulation;
  CLI/player/replay/balance outputs remain consistent and deterministic. EV-145 later rebalanced
  the decks again and added sideboards and the new showcase cards (default match still eliminated
  at tick 16). `tests/check_determinism.cmake` and `tests/cli_determinism.cmake` assert
  elimination with no `undecided-match` warning or `timeout` result/winner.
- **P12.2 - Effect queue/ordering contract and card interaction model (G-02).** **Delivered
  EV-144.** Documented the deterministic effect queue/ordering contract in `engine-design.md`
  §5.4c and added card `timing` (`sorcery` default, `instant`), LIFO priority/stack resolution with
  explicit `pass` actions and implicit auto-pass when no affordable instant exists (legacy
  behavior/checksums unchanged for legacy cards), closed trigger events (`card_played`,
  `turn_start`, `damage_taken`) with APNAP/played-order deterministic ordering, additive clamped
  continuous modifiers, structured resolution bounds, replay format v5 with v2-v4 readability,
  DSL/schema/LSP/MCP/skills/evals updates, and duel/replay/DSL/LSP/agent/MCP/fuzz tests. The
  default CardForge showcase match stays elimination at tick 16.
- **P12.3 - Board/card entities, targeting, and zones (G-03).** **Delivered EV-145.** Added card
  `kind` (`spell` default/`entity` with bounded `health`), board entities (`BoardEntity`) with
  damage/heal/destroy/exile behavior, static trigger/continuous abilities active from board as
  well as the played pile, explicit entity targeting (`self_entity`/`enemy_entity`, `target_id` in
  actions/stack/replay; one target scope per card, deterministic fizzle, targetless cards
  unplayable), discard and the per-player graveyard/exile/discard/sideboard zones, optional deck
  `sideboard` loader/schema/API support, replay format v6 with v2-v5 readability and version-gated
  vocabulary, updated greedy policy (entity health + effective target impact + target tie-break),
  balance deck/report metrics (formats v2/v4 with legacy readability), DSL/LSP/schema/GUI/player/
  MCP/skills/evals updates, six new showcase cards, and duel/replay/loader/API/MCP/editor/play-
  scene/fuzz tests. The default showcase match ends `reason: "eliminated"` at tick 16.
- **P12.4 - Card expressiveness (G-04).** **Delivered EV-146.** Added `condition` records over
  six closed state checks (`self_hp_at_most`, `enemy_hp_at_most`, `self_controls_entity`,
  `enemy_controls_entity`, `self_hand_at_least`, `enemy_hand_at_least`), card-level
  `alternative_cost` (`life`/`discard` payment instead of mana with explicit legal-action modes
  and replay marker), and static keywords (`ward N`, `hexproof`, `lifesteal`) to the shared
  effect model, DSL (`condition`, `alt_cost`, `keyword`), and schema; added CardForge cards
  `ironclad`, `dusk_stalker`, `crimson_drain`, `execute`, `rally`, and `reckless_blast` with deck
  updates; bumped replay format to v7 with v2-v6 readability/version gates; updated DSL/LSP/schema/
  MCP/service/GUI/player/balance/fuzz tests, skills, and evals. The default showcase match still
  ends `reason: "eliminated"` (tick 19, `player-2`) and exercises lifesteal, hexproof, ward, a
  condition, and an alternative-cost play.
- **Cross-cutting:** extend headless unit/golden tests, fuzz targets, replay/state format versions
  and backward-read migration tests, determinism gates, `voyabon check`, and the acceptance eval/
  skills that teach card effects; keep `getLegalActions`/`applyAction` as the rules API and all
  adapters over the typed API. EV-144 added the interaction-model duel/replay/DSL/LSP/agent/MCP
  tests, the `Fuzz.DuelStateJson` target (19 targets total), replay v5 with v4 migration test,
  `card-design` skill/reference + eval task for interaction cards, and the `voyabon check`
  interaction-DSL simulation test. EV-145 adds board/entity/target/zone tests across duel,
  replay (v6 archive/seek/verify + v5 readability/vocabulary rejection), loaders/API, MCP/HTTP,
  LSP, editor, play-scene, balance and fuzz corpus, a seventh held-out card-design eval task, and
  `voyabon check` still finishes the default showcase match by elimination. EV-146 adds
  condition/alternative-cost/keyword tests across duel, replay (v7 archive/seek/verify + v6
  readability/vocabulary rejection), DSL, schema, loaders/API, MCP/HTTP approvals, LSP, editor,
  composer/effect lines, balance and fuzz corpus, plus an eighth task (held out) in the card-design eval suite.

**Exit criteria:**

- Default CardForge `check`/simulate ends decisively (no `undecided-match`/`max_ticks` warning), and
  the existing packaged player/Play view can run the upgraded match loop; no new runtime-UI/
  menus/settings/deck-select scope is added (G-05 remains unscheduled).
- The effect queue/ordering contract is documented and enforced deterministically; priority/stack,
  instant timing, and triggered/continuous effects work with tests.
- Board/card entities, targeting, and the scoped zones exist in state/schema/loaders/replay and
  CardForge cards exercise them.
- Conditions, alternative costs, and keywords/abilities are representable in schema/DSL and
  demonstrated in CardForge.
- Determinism/replay/balance/fuzz tests and `./verify.sh` are green; format changes are versioned
  with backward-read/migration tests.
- No second mutation path; no new platform scope; no gap outside G-02/G-03/G-04 is pulled in
  without a new EV.

**Depends on:** v1.0.0 (EV-127) and the typed API/duel/replay/balance stack; not on Phase 8b or
Phase 8a mobile validation. Phase 11 docs/onboarding remains queued and can proceed before or
alongside this phase.

---

## Gap register (all gaps unscheduled; G-02/G-03/G-04 delivered in Phase 12; do not start new gaps)

[`gap-register.md`](gap-register.md) records gaps that are **not** planned by this roadmap:
multiplayer/cross-play, runtime game UI, save/meta progression, localization, meta formats, AI
opponent depth, plugin/store ecosystem, accessibility, consented dataset pipelines, and related
polish. The card-depth gaps G-02 (card interaction model), G-03 (board/card entities, targeting,
zones), and G-04 (card expressiveness) were accepted by EV-142 into the bounded Phase 12 above; all
other register items remain unscheduled.

**Nothing else is scheduled.** Phase 7 is complete; Phase 8a is activated (EV-95) with M8.0/M8.1
and M8.2 Sections A-F delivered (EV-129..EV-132; hosted DXBC/MSL confirmation and hardware-GPU validation pending) and
Phase 8b remains deferred; Phase 9 (cross-platform builds and distribution, EV-97) is
complete (EV-122; SteamOS hardware/display and actual Googlebook OS Terminal VM/device validation
deferred as best-effort external checks); Phase 10 (1.0 completion and release, EV-111) is complete
(EV-127; P10.1 EV-123; P10.2/P10.3 EV-125; P10.4/P10.5 EV-127), Phase 11 (documentation/onboarding,
EV-93) is queued, and Phase 12 (playable card-game depth, EV-142) is activated with only
G-02/G-03/G-04 in scope (P12.1 delivered EV-143; P12.2 delivered EV-144; P12.3 delivered EV-145;
P12.4 delivered EV-146; Phase 12 complete); EV-142 freezes platform
breadth. The register is a decision aid, not
scope: it must not delay the card product or expand Phase 8. Accepting any further gap requires a
user decision, an `EV` entry, a new phase with exit criteria, and a roadmap update.

The Phase 8a/8b, Phase 9, Phase 10, Phase 11, and Phase 12 work items above are unchanged by this
register, except the EV-142 activation of G-02/G-03/G-04 into Phase 12. The register does not add
audio, animation, scene authoring, runtime UI, save/load, localization, networking, platform support,
or store distribution to them.

The activation questions are recorded there: multiplayer scope, duel vs full TCG (EV-142 chose
bounded playable card depth, not multiplayer or meta formats), shipping platforms, game UI
strategy, privacy/telemetry, extension model, and asset storage.

---

## Dependencies and constraints

- New dependencies must be pinned by URL and SHA256 `URL_HASH`; update
  `THIRD_PARTY_NOTICES.md` and `LICENSES/` in the same commit.
- Dear ImGui docking branch `5635ee04` is already pinned; bump only with a commit + hash. The pinned
  commit contains the SDL_GPU3 backend (`ImGui_ImplSDLGPU3_Init`/`NewFrame`/`PrepareDrawData`/
  `RenderDrawData`) and `ImGui_ImplSDL3_InitForSDLGPU`; `ImTextureID` is `SDL_GPUTexture*` since
  1.92.2, so Phase 8a does not require an ImGui bump.
- SDL 3.4.22 is the current stable and is already pinned; the first Phase 8a backend uses SDL_GPU.
  SDL 3.6 is not released; do not chase it for Phase 8a. SDL_GPU still has no WebGPU backend.
- `SDL_shadercross` (Zlib) is pinned to commit `2397ead4` and generated the committed M8.2
  SPIR-V/DXBC/DXIL/MSL shader artifacts offline; it is a build-time-only tool, not linked at
  runtime, and its notice/license live in `THIRD_PARTY_NOTICES.md` and `LICENSES/`.
- Phase 6 added **libsodium 1.0.22** (ISC) for XChaCha20-Poly1305 secretstream, Argon2id, and
  memory/zeroization helpers; it is pinned by URL + SHA256 and built by a private autotools
  `ExternalProject` (EV-79). Licenses/notices were updated in the same change.
- Phase 9 (EV-97) requires CMake >=3.24 (4.5.x compatibility is a Phase 9 gate;
  `nlohmann/json` 3.11.3's old `cmake_minimum_required` needs a compatibility bypass or dependency
  update), explicit `Threads::Threads` linkage, and an internal `voyabon-platform` library. Windows
  uses the pinned libsodium 1.0.22 prebuilt MSVC archive (`/MT`, `SODIUM_STATIC`) or the MinGW
  archive; Linux/macOS keep the autotools build. CI uses GitHub Actions public-repo standard runners
  (`windows-2025`, `macos-26`, `ubuntu-24.04/26.04`) plus steamrt4/manylinux container jobs; larger
  runners and private-repository minutes are excluded.
- SteamOS builds use the pinned `registry.gitlab.steamos.cloud/steamrt/steamrt4/sdk` container and
  target Steam Linux Runtime 4.0; Linux release builds use manylinux_2_28 (glibc 2.28). The macOS
  target is arm64/macOS 14+ with Xcode 27 and ad-hoc signing until notarization is available.
- P5.6 code mode uses QuickJS-ng v0.18.0 (MIT, pinned URL + SHA256) behind a `CodeRuntime`
  interface. The runtime is capability-bound with no ambient filesystem/network/std/os modules.
  QuickJS-in-WASM under Wasmtime or a Deno subprocess remains the hardening path and requires its
  own pin/license/eval entry if adopted.
- `AGENTS.md` and `llms.txt` are documentation-only agent context files; they add no runtime
  dependency.
- `stb_image`/`stb_image_write` are pinned for Phase 3 asset probing/thumbnails; `stb_truetype`
  is reserved for card-template font rendering and is not yet added.
- The card JSON format stays backward compatible; sealed projects are opt-in. `visual` is
  optional so existing cards and ETags are unchanged.
- No phase may weaken determinism, headless testing, the typed API mutation path, or the existing
  MCP/service trust boundaries. Phase 8a must keep the renderer presentation-only.

## Risks and open decisions

| Risk / decision | Why it matters | Status |
|---|---|---|
| Card art binaries in Git | Assets are not diff-friendly and may grow. | Phase 3 foundation stores binaries unchanged in Git (EV-61); Git LFS/content-addressed store remains an open decision |
| Role permissions in a local app | UI gating is not security. | Enforce at the API service from Phase 5 |
| MCP 2026-07-28 migration uplift | The stateless protocol removes the handshake/session shape; hand-rolled servers need real work. | Addressed in P5.3: legacy stdio kept; modern local HTTP is a separate protocol path behind the service; no in-place rewrite |
| External remote MCP auth | OAuth 2.1/CIMD/PRM is a large surface, and deployed clients still mix DCR/CIMD. | Defer to P5.7; local loopback token mapping is explicitly non-OAuth; add external auth only with its own threat model |
| Code-mode escape | The interpreter is not a sandbox; the exposed functions are the boundary. | Delivered P5.6 (EV-77): capability-bound QuickJS-ng, no ambient FS/network/process/std/os/timers, scopes inside every host function, caps/audit, approval for writes; harden with WASM/Wasmtime or Deno if the threat model grows |
| AI context rot / eval gap | More docs/tools can reduce accuracy; unmeasured tools regress silently. | Progressive disclosure, fewer workflow tools, held-out evals, transcript review, token/turn budgets |
| Key isolation on WSL | Same-user access defeats encryption; WSL has no TPM/Secret Service here. | Passphrase + service-held key default; optional keyring/TPM; separate service user/container guidance and the metadata policy are documented ([`service-security.md`](service-security.md) sections 13-14, EV-88); same-UID limits remain |
| Vault crypto misuse | Nonce reuse/long-lived plain GCM keys and poor recovery can lose data. | XChaCha20-Poly1305/XAES, per-object DEKs, Argon2id, AAD, recovery codes, KATs/tamper tests |
| 2D scope creep | The card product must ship first. | Phase 8a is activated (EV-95) with M8.0/M8.1, M8.2 Sections A-F (EV-129..EV-132), M8.3 editor integration (EV-133), M8.4 paper tier (EV-134), the first M8.5 mobile slice (EV-135), and the Android native build + debug APK compile (EV-138) delivered locally; Phase 10 is complete (EV-127); M8.5 on-device/iOS validation is deferred to a later date after substantial project work (EV-139), while Phase 8b remains gated on the renderer work |
| 1.0 deploy gap | AI can design, make, test, and compile project content, but the Play view is editor-only and no player/export path produces a runnable game. | Phase 10 (EV-111): `voyabon-player` and deterministic `build/<project>/` packaging delivered (EV-123), `voyabon init` and a recorded real-agent design -> deploy run delivered (EV-125); Phase 10 is complete (EV-127) with the tagged v1.0.0 release, release notes/quick start/screenshot/root release docs, and full local verification |
| Documentation/onboarding gap | The README is long, has no visual proof, and mixes phase history with onboarding; screenshots taken before the renderer would be stale. | Phase 11 (EV-93) after Phase 10 and Phase 8a M8.3/M8.4 (delivered locally, EV-133/EV-134): README rewrite with real renderer-era screenshots, quick start, TOC, contribution/security, and source-onboarding detail; EV-142 prioritizes AUD-P2-04 canonical status/count consolidation alongside it |
| Unplanned gap scope creep | The register lists large, high-demand gaps; implementing them all would delay the card product and Phase 11. | `gap-register.md` keeps them unscheduled; only G-02/G-03/G-04 were accepted into the bounded Phase 12 by EV-142; any further acceptance needs an EV and a new phase |
| Playable card-depth scope creep | G-02/G-03/G-04 are large (L/XL) and could displace Phase 11 or pull in multiplayer/formats/runtime UI. | Phase 12 is bounded to the CardForge showcase and those three gaps in incremental slices (EV-142); G-01/G-08/G-14 and other gaps stay unscheduled; Phase 8b remains deferred |
| SDL_GPU Android coverage | Vulkan is broad on modern devices but feature profiles and low-end drivers vary. | >85% active Vulkan, 81.5% VP2025, >50% new Unity games; M8.5 (EV-135) stays SDL_GPU-only with no GLES3/bgfx fallback; revisit only with measured coverage and an explicit EV |
| ImGui/SDL_GPU migration | The migration touches all editor rendering and texture handling. | M8.0 spike delivered (WSL software Vulkan); M8.3 migration delivered locally (EV-133: shared SDL_GPU device, GPU asset textures, PlayView ImGui image, direct-swapchain player); hosted build confirmation and hardware verification pending |
| Shader toolchain | SPIR-V (Vulkan), DXBC/DXIL (D3D12), and MSL/METALLIB (Metal) must be produced reliably; ImGui's SDL_GPU3 backend uses DXBC on D3D12. | SDL_shadercross (Zlib) pinned with committed offline artifacts/hashes/licenses (EV-130); EV-132 adds `--expect-format` Windows DXBC/macOS MSL smoke steps in hosted CI (confirmation pending) |
| Windows service/vault port | The service/vault are the largest POSIX surface (UDS, `flock`, `0600`/`0700`, `O_NOFOLLOW`, `/dev/urandom`, core dumps). | Phase 9 P9.2: AF_UNIX/TCP, ACLs, `LockFileEx`, `MoveFileEx`, reparse-point-safe containment; documented same-user limits |
| Windows path/ACL semantics | NTFS is case-insensitive and supports junctions/8.3 names; `0600`/`0700` do not map to ACLs. | Final-path, case-insensitive containment; explicit owner-only DACLs; traversal/reparse tests |
| macOS signing/notarization | Gatekeeper blocks unsigned apps; notarization needs an Apple Developer account. | Ad-hoc signing now; notarization is a recorded follow-up, not a Phase 9 exit blocker |
| SteamOS immutable root | `/usr` is read-only and updates are atomic; system package installs do not persist. | Editor via Flatpak/Steam; builds in steamrt4/Distrobox; no host-library linking |
| SteamOS/Googlebook hardware validation | No local SteamOS/Googlebook hardware or VM is available; support claims must not outrun verification. | P9.4 container and P9.7 Debian 12 proxy gates are green; SteamOS Deck/Machine display and actual Googlebook OS Terminal VM/device/windowed-GUI validation are deferred as best-effort external checks (EV-122) and are not claimed verified |
| Cross-OS determinism | LLP64 (`long`), CRLF text mode, UTF-8 paths, and locale parsing can silently change output. | Fix in P9.0; same-arch checksum gate; cross-architecture remains Q-08 |
| Hosted CI policy | EV-27 accepted local-only CI; cross-OS support needs repeatable builds. | EV-97 allows free public-repo GitHub Actions standard runners; record the change and keep the local gate authoritative |
| 2D mobile fill rate | Overdraw and extra passes dominate 2D mobile cost. | Low-res target, batching, no HDR/MSAA by default, quality tiers; profile on device |

## How phase completion is tracked

When a phase is done:

1. Remove the completed phase from the active plan (a short exit-criteria record may remain).
2. Record the decisions/verification in `AIWorkflow.md`.
3. Update `AIHelper.md`, `engine-design.md`, `known-issues.md`, and (for platform work)
   `platforms.md` plus its support matrix.
4. Run the phase's gate (for Phase 9, each target's build/test/package gate; for Phase 10, the
   player/package, real-agent acceptance, and release gates) and commit.
