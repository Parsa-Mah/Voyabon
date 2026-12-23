# Platform Support and Build Matrix

**Status (2026-12-23):** Phase 9 (cross-platform builds and distribution, EV-97) is complete
(EV-122) with SteamOS hardware/display and actual Googlebook OS Terminal VM/device validation
deferred as best-effort external checks; Phase 10 (1.0 completion and release, EV-111) is complete
(EV-127: P10.1 delivered, EV-123; P10.2 `voyabon init` and P10.3 real-agent acceptance delivered,
EV-125; P10.4 release hygiene and P10.5 verification delivered, EV-127); Phase 8a M8.2
Sections A-D (headless pixel/text boundary, committed shaders, optional SDL_GPU backend, opt-in
lavapipe smoke), Section E (`voyabon-play-scene` asset cache/card adapter/read-only Play scene
builder, opt-in `voyabon-player --render2d` preview; the SDL_Renderer fallback was removed in M8.3),
Section F
(headless 1,000/2,000-sprite draw-call/performance budgets, GPU smoke
`--expect-format`/`--swapchain`/`--benchmark`, local WSL llvmpipe hidden-window swapchain
validation, Windows DXBC/macOS MSL smoke steps wired into hosted CI pending confirmation), and
M8.3 editor integration (SDL_GPU + ImGui SDL_GPU3 GUI, `GpuDevice`-backed `AssetTextureCache`,
offscreen render2d `PlayView` shown in ImGui, direct-swapchain `voyabon-player` as its only
windowed view; local WSL X11/llvmpipe launch smoke only), and M8.4 paper tier (materials, optional
normal maps, Point/Global forward lights capped at 0/4/8 by Low/Medium/High tiers, paper shader
artifacts, 50 render2d tests, default GPU-smoke paper checks on WSL llvmpipe SPIR-V), and the first
M8.5 mobile-path slice (SDL-free mobile profile/safe-area/touch/lifecycle and ASTC4x4/RGBA8 texture
policy, platform android/ios identity, player lifecycle/touch/safe-area/Android-`libmain.so`
wiring, `android-arm64-release` NDK preset/toolchain foundation, 8 mobile + 1 platform tests;
`documents/mobile.md`) and the Android Gradle/SDLActivity wrapper + APK packaging/staging script
(`packaging/android/`, staging ctest `voyabon-android-packaging`) are delivered locally
(EV-129..EV-136), EV-138 verifies the real Android arm64 native build + debug Gradle APK
compile locally (Temurin JDK 21, SDK 35, NDK r27c, Gradle 8.12/AGP 8.9.1; APK not installed or
launched), and EV-141 verifies the same build path offline from cached official archives with
network disabled. Current local suite: 70/70 ctest, 757 GoogleTest cases. Hosted Windows/macOS
confirmation (including the GUI/player builds and DXBC/MSL smoke steps), hardware-GPU/60 FPS
validation, and tier-2 lightmaps/shadows/post remain pending; by user decision EV-139 (2026-12-21)
the iOS Xcode project/build, APK install/launch, and on-device mobile validation/profiling are
deferred to a later date after substantial project work (not claimed, not the next item);
Phase 11 documentation/onboarding remains queued. Platform breadth is frozen at current evidence
(EV-142): no new platform scope; deferred SteamOS/Googlebook/Android/iOS/hardware-GPU external
checks stay deferred, and Phase 11/Phase 12 are ordered ahead of further platform/tooling
expansion (Phase 12 playable card-game depth is complete; P12.1 showcase termination delivered
EV-143, P12.2 interaction model delivered EV-144, P12.3 delivered EV-145, P12.4 delivered EV-146).
**P9.0 foundation is delivered** (EV-98), **P9.1 is
complete** (EV-99/EV-100/EV-101), **P9.2 is complete** (EV-102/EV-103), and **P9.3 is complete
(native and hosted)** (EV-104/EV-105): the internal
`voyabon-platform` library, `CMakePresets.json`, the clang-cl+xwin toolchain file, the
prebuilt-libsodium path, UTF-8 argv, detached spawn, local/TCP socket primitives, user/runtime
directories, the vault/service migrations, engine-only component options, and a portable Wilson
interval exist. `windows-engine-msvc-release` configures, builds, and passes 29/29 tests natively on
Windows 11 with MSVC 14.52 + Ninja and in hosted `windows-2025-vs2026` CI; the same engine/MCP
subset's fixed-seed MCP output is byte-identical to Linux x86_64. The clang-cl+xwin cross-build also exists and was
re-verified with clang-19 + xwin 0.10 in EV-125, which added the hosted `windows-clangcl` job. The
hosted engine/MCP workflow is green and promoted to `main` pushes and pull requests. P9.2 adds a separate `VOYABON_BUILD_VAULT` component, the pinned libsodium 1.0.22 MSVC x64
archive, owner-only protected DACLs, the Windows AF_UNIX/TCP service transport, Windows MCP HTTP,
audit storage via the platform appender, reparse-safe case-insensitive containment, and best-effort
WER hardening; `windows-vault-msvc-release` passes 30/30 and `windows-service-msvc-release` passed
44/44 natively (EV-103; pre-EV-140 — the ImGui-only interaction test is now GUI-gated, expected 43
pending a re-run). The hosted vault and service jobs were green at that recorded state. P9.3 adds the full Windows CLI and GUI:
`windows-msvc-release` builds the whole product and passes 54/54 tests natively and 55/55 in the
hosted full preset, the GUI is a Windows GUI-subsystem SDL_main binary with the shared
per-monitor-v2 DPI/long-path/UTF-8 manifest, release PDBs are installed, and the install/package gate
produces ZIP and NSIS artifacts. The hosted `windows-full` job is green in run 49247597561 at
`81c4eec` (P9.3's first green was 49165253187, EV-105), and re-verified with both ZIP and NSIS in
run 49911023222 at `4e5f19b` after the NSIS PATH fix (EV-121). P9.4's pinned SteamRT4 SDK
container build+ctest is green in run 49176511654 (58/58, SDL Wayland/X11/Vulkan asserted; EV-107)
and in runs 49669949774/49917062527 (60/60 + install smoke, EV-120/EV-121); its hardware/display
validation is deferred (EV-122).
P9.5 adds the hosted `macos-26` arm64 gate: the full product builds, 59/59 tests pass, and the job
produces an ad-hoc signed `Voyabon.app` + TGZ/DMG (run 49271131063 at `f8daf1d`, EV-110; 60/60 in
hosted runs 49669949699 and 49917062141, EV-120/EV-121). P9.6's
Linux distro packaging gate is complete (EV-116/EV-117): the pinned derived
manylinux_2_28 image builds the full product (SDL Wayland/X11/Vulkan enabled), passes 60/60 ctest,
checks the glibc 2.28 symbol baseline and static libstdc++/libgcc, and produces TGZ/DEB/RPM/AppImage
packages plus a Flatpak manifest (built locally in EV-125; added PNG icon + flatpak-builder skip-list
fixes; not built in hosted CI); the Ubuntu 24.04/Debian 12/Fedora 43/Arch/Googlebook-Terminal
Debian 12 userland container matrix is green locally and hosted in `linux-manylinux.yml` runs
49642468803 at
`2da9ca4` (the Debian 12 proxy job was named `crostini` at that run and is renamed `googlebook` in
EV-118), 49669949645 at `efdc8ff` (EV-120), and 49917062318 at `228a479` after the EPEL mirror
hardening (EV-121). P9.7 targets **Googlebook OS** through its Terminal app Debian Linux VM: install/test
documentation and the Android/APK decision are recorded in [`googlebook.md`](googlebook.md) (EV-118);
ChromeOS/Crostini is no longer a Phase 9 target. EV-122 closes Phase 9: SteamOS Deck/Machine
runtime/display verification and actual Googlebook OS Terminal VM/device validation are deferred as
best-effort external validation and are not claimed verified. P9.8 automates the
same-architecture cross-OS output gate: `tests/cross_os_determinism.cmake` now hashes **35**
fixed-seed outputs on Linux x86_64 and Windows x64 (CLI surface, deterministic service manifest,
MCP stdio/audit, and GUI headless smoke; EV-119 added the last two after 33/33 was green in hosted
run 49247597561 at `81c4eec`), and `tests/compare_cross_os_manifests.cmake` compares the manifests
in a dedicated CI job. P9.8's in-repo scope, service/GUI scope decision, Windows ASan decision,
SteamRT4 install smoke, and docs/CI link check are implemented/decided in EV-119; their hosted
confirmation is green in run 49669949707 at `efdc8ff` (35/35 identical; Windows full 55/55, Linux
manifest 35 hashed), run 49669949774 (SteamRT4 60/60 + install smoke), and run 49669949645
(manylinux 60/60, docs/CI link check, five distro smokes) (EV-120); EV-121 re-verified the matrix
after the Windows read-retry (`2ebdfae`), NSIS PATH (`4e5f19b`), and manylinux EPEL mirror
(`228a479`) fixes (runs 49911023222/49911022789/49911022696 at `4e5f19b` and
49917062206/49917062141/49917062527/49917062318 at `228a479`). Only WSL Linux is supported for
day-to-day work today. This document defines the intended matrix, the pinned toolchains, the build
recipes, the distribution format, and the honest limits. Phase 9 exit is recorded in EV-122; do not
claim SteamOS hardware/display or actual Googlebook OS device/windowed-GUI verification until a
real run is recorded in [`AIWorkflow.md`](AIWorkflow.md).

> **CI matrix note (2026-12-21, EV-117/EV-118/EV-119/EV-120/EV-121/EV-124/EV-125/EV-132/EV-140):** Hosted evidence comes only from jobs defined in
> `.github/workflows/`: `windows-engine.yml` (`windows-engine`, `windows-vault`, `windows-service`,
> `windows-full`, `windows-clangcl`, `linux-cross-os`, `cross-os-determinism`; all green in runs 49669949707 at `efdc8ff`, 49917062206 at `228a479` (Windows ZIP+NSIS and 35/35 identical), and 50091533998 at `3e98304` (EV-126; `windows-clangcl` added in EV-125)),
> `macos-arm64.yml` (`macos-arm64`; green in runs 49669949699 and 49917062141), `linux-steamrt4.yml` (`steamrt4`;
> green in runs 49669949774 and 49917062527 including the EV-119 install smoke), `linux-manylinux.yml` (`manylinux` and `distro`; green
> in runs 49669949645 and 49917062318 including the EV-119 docs/CI link check and five distro smokes, and in run 49650429872 at `5bfb2d2`, where
> the Debian 12 proxy job renamed `googlebook` in EV-118 passed), and the EV-124-defined `linux-quality.yml`
> (first hosted run at `07d61d7` failed at clang-18/std::expected and a manylinux quoting bug, both
> fixed in EV-125; **green** in hosted run 50091534283 at `3e98304`, EV-126). `windows-clangcl`
> (added in EV-125) is **green** in hosted run 50091533998 at `3e98304` (EV-126).
> Every job listed in section 4 is defined in `.github/workflows/`; hosted evidence is limited to
> the recorded runs above. EV-132 adds explicit GPU shader smoke steps to `windows-full` (DXBC) and
> `macos-arm64` (MSL); those workflow edits are not yet hosted-confirmed. EV-140's build-graph
> changes (service-client split, headless SDL3/ImGui gating) are locally verified on WSL Linux only;
> hosted/other-platform re-runs are pending, and the GUI-off `windows-service` preset drops the
> ImGui-only interaction test (expected 43 tests vs the recorded 44/44 pre-EV-140). Local `./verify*.sh`
> gates remain the day-to-day gate; hosted `linux-quality` and `windows-clangcl` are now confirmed
> green (EV-126).

Related documents: [`roadmap.md`](roadmap.md) (Phases 9-11), [`engine-design.md`](engine-design.md)
(build/platform architecture), [`mobile.md`](mobile.md) (M8.5 mobile path and build status),
[`googlebook.md`](googlebook.md) (Googlebook OS Terminal install/test),
[`known-issues.md`](known-issues.md) (platform gaps),
[`service-security.md`](service-security.md) (transport/permissions), and
[`migration-to-native-linux.md`](migration-to-native-linux.md) (historical environment).

---

## 1. Support tiers

| Tier | Target | Architecture | Status |
|---|---|---|---|
| **Verified today** | WSL Linux (Ubuntu 24.04), GCC 13.3, CMake 3.28, Ninja | x86_64 | Current local gate (`./verify.sh`, sanitizers, determinism, install) |
| **Tier A - release gate** | Windows 10 1809+/11 | x64 | Phase 9 P9.1 complete: engine/MCP subset verified natively and in hosted CI (MSVC 14.52, 29/29 tests, cross-OS fixed-seed identity); P9.2 complete: vault (30/30) and service (44/44, AF_UNIX/TCP, MCP HTTP; pre-EV-140 test set — GUI-off presets now expect 43 after gating the ImGui-only test, pending re-run) verified natively and in hosted CI with owner-only ACLs; P9.3 complete: full CLI/GUI (54/54 native and 55/55 hosted tests, GUI-subsystem SDL_main, shared manifest, release PDBs, ZIP+NSIS package gate) natively and in hosted run 49247597561; P9.8 cross-OS manifest gate was green in that run (33/33); EV-119 expands it to 35 checks including service manifest + GUI smoke, confirmed in hosted runs 49669949707 at `efdc8ff` and 49917062206 at `228a479` (35/35 identical, EV-120/EV-121), with ZIP+NSIS re-verified in runs 49911023222/49917062206 after the NSIS PATH fix (EV-121) |
| **Tier A - release gate (build/package verified; runtime/display deferred)** | SteamOS 3.9+ via Steam Linux Runtime 4.0 | x86_64 | Phase 9 P9.4 complete for exit (EV-122): steamrt4 SDK container build+ctest **green** (58/58, hosted run 49176511654, SDL Wayland/X11/Vulkan asserted; 60/60 + install smoke in hosted runs 49669949774 and 49917062527, EV-120/EV-121); Steamworks/depot/Flatpak path documented; SteamOS Deck/Machine runtime/display verification deferred best-effort external validation (not claimed verified) |
| **Tier A - release gate** | macOS 14+ | arm64 | Phase 9 P9.5 complete: hosted `macos-26` arm64 build, 59/59 tests, `Voyabon.app` + CLI, ad-hoc signed TGZ/DMG (run 49271131063, EV-110; 60/60 in runs 49669949699 and 49917062141, EV-120/EV-121); notarization pending |
| **Tier A - release gate** | Major Linux distributions | x86_64 | Phase 9 P9.6 complete (EV-116/EV-117): pinned manylinux_2_28 build+ctest 60/60, glibc 2.28 baseline, static libstdc++/libgcc, TGZ/DEB/RPM/AppImage, Flatpak manifest; distro matrix green locally and hosted in runs 49642468803 at `2da9ca4`, 49669949645 at `efdc8ff` (EV-120), and 49917062318 at `228a479` after EPEL mirror hardening (60/60 + docs/CI link check + five distro smokes, EV-121) |
| **Tier B - best effort** | Windows on ARM, Linux arm64 | arm64 | After Tier A; not started |
| **Tier B - best effort** | macOS x86_64 | x86_64 | Optional legacy; macOS 27 ended Intel support |
| **Tier C - convenience (userland proxy verified; device validation deferred)** | Googlebook OS (Terminal app Debian Linux VM) | x86_64 (arm64 not built) | Phase 9 P9.7 complete for exit (EV-118/EV-122): install/test documented and native-APK decision recorded; Debian 12 userland proxy green in P9.6/run 49642468803 and as `googlebook-debian-12` in run 49650429872; actual Googlebook OS Terminal VM/device and windowed-GUI validation deferred best-effort external validation (not claimed verified) |
| **Tier C - future (M8.5 slices delivered locally; Android build/APK compile verified; iOS/on-device validation deferred)** | Android / iOS mobile path (SDL_GPU player) | arm64 (Android arm64-v8a preset; iOS arm64 not wired) | M8.5 first slice delivered locally (EV-135): SDL-free mobile profile/safe-area/touch/lifecycle + ASTC policy, platform android/ios identity, player mobile wiring, `android-arm64-release` NDK preset/toolchain; Android Gradle/SDLActivity wrapper + APK packaging/staging script delivered locally (EV-136: `packaging/android/`, `VoyabonActivity` extracts bundled assets, staging gate green); **real Android arm64 native build + debug Gradle APK compile verified locally (EV-138: Temurin JDK 21, SDK 35, NDK r27c, Gradle 8.12/AGP 8.9.1; `VoyabonActivity` compiled into a 53 MB debug APK; APK not installed/launched) and offline from cached official archives (EV-141; network disabled)**; iOS Xcode project/build, APK install/launch, and on-device validation/profiling deferred/not claimed (see [`mobile.md`](mobile.md)); native Googlebook OS APK still requires a separate decision/EV |

ChromeOS/Crostini is no longer a Phase 9 target (EV-118: Googlebook OS replaces it); legacy ChromeOS
devices are outside the support matrix.

Feature parity (planned): the CLI, MCP server, GUI, service, and vault are Tier A on all release-gate
targets with documented platform differences; SteamOS and Googlebook OS are build/package/container
verified at 1.0, with runtime/display and device/windowed-GUI behavior deferred external validation
(EV-122). Phase 10 P10.1 (EV-123) adds `voyabon-player` and deterministic `build/<project>/`
packaging; the install/package smokes build and smoke a player package on every Phase 9 platform
(Windows, macOS, SteamRT4, manylinux/Linux, Googlebook userland proxy, local install). The full
standalone runtime remains Phase 8b work and is not part of Phase 9.

---

## 2. Toolchains and baselines

| Target | Compiler | SDK / runtime | Notes |
|---|---|---|---|
| WSL Linux (current) | GCC 13.3 (Ubuntu 24.04) | glibc 2.39 | Existing local gate |
| Windows x64 | MSVC 14.51+ (Visual Studio 2026 18.11+); clang-cl 19+ (20.1.2 tested) + xwin for WSL-local | UCRT, Windows SDK 10.0.26100 | Static CRT `/MT`; `_WIN32_WINNT=0x0A00`; `/utf-8`, `/permissive-`, `/Zc:__cplusplus`; `llvm-mt` for cross-build manifests |
| SteamOS / SLR4 | SDK compiler in the pinned steamrt4 container | Steam Runtime 4 userspace; Vulkan; Wayland | Build in the container; never link host libraries |
| macOS arm64 | Xcode 27 / Apple Clang 21 | macOS 14+ deployment target; Metal | `.app` bundle; ad-hoc signing now |
| Major Linux | GCC 14 toolset in manylinux_2_28 | glibc 2.28 | Static `libstdc++`/`libgcc`; dynamic glibc |
| Googlebook OS | manylinux binary in the Terminal app Debian Linux VM; Debian 12 CI proxy | glibc 2.28 package floor | `.deb`/tarball; VM Debian/glibc and graphics backend not yet verified (deferred, EV-122) |
| Build tool | CMake 3.24+ (4.5.x compatibility is a Phase 9 gate), Ninja | - | `nlohmann/json` 3.11.3 needs a CMake 4 compatibility bypass or update |

C++23 baseline: `<expected>` is the only C++23 library feature used in `src/`; `std::span` and
`std::bit_cast` are C++20. This is supported by GCC 13+, MSVC 14.3x+, and current Apple libc++.
There is no `std::print`/`std::format`/`std::ranges` dependency.

---

## 3. Build recipes

### 3.1 Current WSL/Linux gate

```sh
./verify.sh
cmake -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
./verify-sanitizers.sh
./verify-determinism.sh
./verify-install.sh
```

The shell gates are thin wrappers over portable CMake scripts: `cmake -P cmake/verify.cmake`,
`cmake -P cmake/verify-sanitizers.cmake`, and `cmake -P cmake/verify-determinism.cmake`.
`cmake/verify.cmake` also runs the portable docs/CI link check (`cmake -P
cmake/verify-docs-links.cmake`, EV-119). The sanitizer script rejects Windows/MSVC: MSVC ASan
requires the dynamic CRT (`/MD`/`/MDd`), while the Windows release line and pinned libsodium
archive use static `/MT`; Windows ASan is therefore **not** part of Phase 9 (EV-119 decision) and
Windows coverage relies on the full ctest + package smoke gates. The
install/package
smoke remains a POSIX bash gate (`./verify-install.sh`); Windows has the separate
`cmake/verify-windows-package.cmake` gate and Linux distro packaging has the
`./verify-manylinux.sh` container gate (P9.6). The service-adapter CLI shell gates
(`tests/{handoff,merge,history,sealed}_cli.sh`) are registered only on Unix; their service behavior is
covered by the C++ suites on Windows (P9.3, EV-104).

### 3.2 Windows x64 (MSVC, authoritative)

Prerequisites: Visual Studio 2026 18.11+ with "Desktop development with C++" (MSVC 14.51+, Windows
SDK 10.0.26100), CMake 4.x, Ninja, Git.

```sh
cmake --preset windows-engine-msvc-release
cmake --build --preset windows-engine-msvc-release
ctest --preset windows-engine-msvc-release --output-on-failure
```

`windows-engine-msvc-release` is the P9.1 engine/MCP subset: it sets
`VOYABON_BUILD_SERVICE=OFF`, `VOYABON_BUILD_VAULT=OFF`, and
`VOYABON_BUILD_RENDER2D_SDLGPU=OFF` (so no libsodium, vault, service, CLI, GUI, or SDL_GPU
backend targets and no SDL3/ImGui fetch/build; a true headless configure — AUD-P2-02/EV-140) and
lets the Windows engine gate run independently. P9.2 stage 1 adds
`windows-vault-msvc-release` for the vault:

```sh
cmake --preset windows-vault-msvc-release
cmake --build --preset windows-vault-msvc-release
ctest --preset windows-vault-msvc-release --output-on-failure
```

That preset sets `VOYABON_BUILD_SERVICE=OFF`, `VOYABON_BUILD_VAULT=ON`, and CLI/GUI off. P9.2 stage 2
adds `windows-service-msvc-release` for the transport and service-backed suites:

```sh
cmake --preset windows-service-msvc-release
cmake --build --preset windows-service-msvc-release
ctest --preset windows-service-msvc-release --output-on-failure
```

It enables the service and vault, keeps the CLI/GUI off, and builds the AF_UNIX/TCP transport, the
MCP HTTP server, the token/audit stores, approvals, asset locks, handoffs, and sealed-project tests.
A Windows configure without `VOYABON_SODIUM_ROOT` fetches the pinned official
`libsodium-1.0.22-msvc.zip` (SHA-256
`3e03a726fac4bc09cb61d8f29d658ef7a5eca0811de59082130414f7ca2e4279`) and links the
`x64/Release/v143/static` library with `SODIUM_STATIC`; the archive uses the static `/MT` CRT. Set
`VOYABON_SODIUM_ROOT` to override it for MinGW, other architectures, or offline builds. The engine
preset was exercised on 2026-12-13 on Windows 11 with VS 2026 Community (MSVC 14.52.37025), Windows
SDK 10.0.26100, CMake 4.3.1, and Ninja: configure, build, and ctest 29/29 passed (EV-100). The
hosted `windows-2025-vs2026` runner reproduces the same configure, build, and 29/29 result (EV-101).
The vault preset passed 30/30 natively with the same toolchain (EV-102); its hosted
`windows-vault` job is green on `windows-2025-vs2026` (run 49118803176 at `703caf3`). The service
preset passed 44/44 natively (EV-103; pre-EV-140 — the ImGui-only interaction test is now gated on
GUI, so the current GUI-off preset expects 43 pending a re-run); its hosted `windows-service` job
was green at that recorded state (run 49148009631 at `5ac85cc`).

P9.3 adds the full product preset (CLI + GUI + service + vault):

```sh
cmake --preset windows-msvc-release
cmake --build --preset windows-msvc-release
ctest --preset windows-msvc-release --output-on-failure
cmake -DVOYABON_BUILD_DIR=<build-dir> -DVOYABON_EXPECT_PDBS=ON \
      -P cmake/verify-windows-package.cmake
```

The full preset builds core through the GUI and passes **54/54 tests** natively on Windows 11 with
MSVC 14.52.37025, CMake 4.4.4, and Ninja (EV-104) and **55/55** in hosted run 49247597561 at
`81c4eec` (the added test is the P9.8 manifest). Four POSIX-only CLI shell gates
(`voyabon-handoff-cli`, `voyabon-merge-cli`, `voyabon-history-cli`, `voyabon-sealed-cli`) are not
registered on Windows; their underlying service behavior is covered by the cross-platform C++
suites. `voyabon-gui` is a Windows GUI-subsystem binary driven by SDL3's header-only `SDL_main`;
CLI and GUI embed `cmake/windows/voyabon.manifest` (per-monitor-v2 DPI, long-path awareness, UTF-8
active code page, Win10/11 supportedOS). Standard streams are put in binary/UTF-8 mode at startup
(`configureStandardStreams`), and arguments are reconstructed as UTF-8 from the wide command line.
Both are built with static `/MT` and release PDBs; a project
path with non-ASCII characters passes `voyabon check` and `voyabon-gui --smoke`.

`cmake/verify-windows-package.cmake` installs into `<build>/_package-smoke/install`, runs the
installed CLI help/check, GUI smoke, and MCP help, requires the four PDBs, and generates packages.
CPack always emits a ZIP; it adds an NSIS installer when `makensis` is on PATH (install it in CI, or
set `VOYABON_MAKENSIS_EXECUTABLE`/`VOYABON_MAKENSIS`). The P9.3 runs produced
`voyabon-1.0.0-Windows-AMD64.zip` (32 MiB) and a 21 MiB NSIS installer with SHA-256 sidecars
(EV-104). The hosted `windows-full` job reproduces configure/build/ctest 55/55, the package smoke,
and the artifact upload; it is green in run 49247597561 at `81c4eec` (P9.3's first green was
49165253187, EV-105), and re-verified with ZIP+NSIS in runs 49911023222 at `4e5f19b` and
49917062206 at `228a479` after appending the NSIS directory to `GITHUB_PATH` (EV-121).

### 3.3 Windows x64 from WSL (clang-cl + xwin, convenience)

Prerequisites: Clang 19+ (20.1.2 tested; the xwin MSVC STL rejects older clang), LLD, `llvm-mt`,
`xwin` (downloads the Microsoft CRT/SDK; accept the Microsoft license), CMake 4.x, Ninja, and Wine
for smoke tests.

```sh
xwin --accept-license splat --output ~/.xwin
cmake --preset windows-engine-clangcl-xwin-release
cmake --build --preset windows-engine-clangcl-xwin-release
ctest --preset windows-engine-clangcl-xwin-release --output-on-failure
```

This is a developer convenience path, not the release gate. The engine/MCP configure and build are
green and produce x64 PE binaries (including `voyabon-mcp.exe` and the Windows platform layer);
P9.1's native MSVC gate has since built and executed the same tests directly on Windows (EV-100).
The clang-cl path was re-verified in EV-125 with clang-19 + xwin 0.10 (PE32+ `voyabon-mcp.exe`,
`voyabon-core-tests.exe`, `voyabon-mcp-tests.exe`) and promoted to the hosted `windows-clangcl` job
in `.github/workflows/windows-engine.yml` (green in run 50091533998, EV-126). The full MSVC CLI/GUI preset remains the release gate
(EV-104); the clang-cl full service/CLI/GUI presets are not verified. Wine remains an alternative
smoke runner, but Wine 9 could not initialize in the current WSL image; native Windows execution
makes it unnecessary for the engine gate.

### 3.4 SteamOS / Steam Linux Runtime 4.0

Prerequisites: Podman or Docker on Linux; Docker Desktop on Windows (WSL integration is optional:
the script falls back to `docker.exe`); the pinned SteamRT4 SDK image.

```sh
# Pinned dated SDK tag (Debian 13 base, SLR4); not `latest`.
IMAGE=registry.gitlab.steamos.cloud/steamrt/steamrt4/sdk:4.0.20261110.268882
docker pull "$IMAGE"

./verify-steamrt4.sh          # configure + build + ctest inside the SDK container
```

`verify-steamrt4.sh` mounts the repository at `/src`, runs the `steamrt4-release` preset with the
container's compiler/CMake/Ninja, asserts SDL Wayland/X11/Vulkan, runs `ctest`, and installs the
runtime into a temporary prefix to smoke the installed CLI/check/skills/service/MCP/GUI paths and
packaged docs (EV-119). Use `VOYABON_STEAMRT4_IMAGE` to test another
pinned tag and `VOYABON_STEAMRT4_ENGINE=docker|podman` to select the engine. Do not link host
libraries or use a host-built CMake/Ninja; the SDK is the release toolchain.
`.github/workflows/linux-steamrt4.yml` runs the same gate on `ubuntu-24.04`; it is green in hosted
run 49176511654 (8m49s, 58/58) and asserts SDL Wayland/X11/Vulkan, and in runs 49669949774 at
`efdc8ff` and 49917062527 at `228a479` with 60/60 tests and the EV-119 install smoke (EV-120/EV-121).
SteamOS hardware/display verification (Deck or Machine) is deferred as best-effort external
validation (EV-122; not claimed verified).

The SDK image is the SLR4 release toolchain; the container gate builds and tests the headless
product. Display/gamescope/Vulkan behavior is unverified until a SteamOS desktop or Deck run is
recorded.

In Steamworks, set a Linux launch option and select **Steam Linux Runtime 4.0** under
Installation -> Linux Runtime. For an editor app, stage the installed `bin/` tree (CLI, GUI,
service, MCP) as the depot content and launch `voyabon-gui`; a future packaged player artifact
(Phase 10) would pass the project path as a launch argument. The editor on SteamOS is distributed as
a Flatpak (recommended) or as a Steam app using SLR4; the immutable root is not an install target.
Flatpak
packaging is P9.6. Steam Frame (arm64) is a later portability target and uses the SDK's
`arm64-on-amd64` image for cross-builds, not this x86_64 gate.

### 3.5 macOS arm64

Prerequisites: Apple-silicon Mac or `macos-26` CI runner, Xcode 27, CMake 4.x, Ninja.

```sh
cmake --preset macos-arm64-release
cmake --build --preset macos-arm64-release
ctest --preset macos-arm64-release --output-on-failure
```

Output: `Voyabon.app` (macOS 14+ deployment target, custom Info.plist) + CLI in a TGZ and a
DragNDrop DMG, ad-hoc signed. The package smoke signs the build-tree bundle, installs it, runs the
installed CLI and GUI smoke, builds both packages, mounts the DMG, and re-verifies the packaged
signature and GUI smoke:

```sh
cmake -DVOYABON_BUILD_DIR=build-presets/macos-arm64-release \
      -P cmake/verify-macos-package.cmake
```

The hosted `macos-26` job is green (59/59, run 49271131063; 60/60 in runs 49669949699 at
`efdc8ff` and 49917062141 at `228a479`, EV-120/EV-121). Notarization (Developer ID + hardened
runtime) is a follow-up that requires an Apple Developer account.

### 3.6 Major Linux distributions (manylinux_2_28)

Build in a pinned derived manylinux_2_28 container (AlmaLinux 8, glibc 2.28, GCC 14 toolset) to
maximize forward compatibility; `cmake/toolchains/manylinux_2_28.Dockerfile` adds Ninja, CPack
DEB/RPM tools, squashfs-tools, AppStream/desktop validation, and SDL3 Wayland/X11/Vulkan/OpenGL
headers on top of `quay.io/pypa/manylinux_2_28_x86_64:2026.12.11-1`.

```sh
./verify-manylinux.sh                # manylinux build + packages + distro matrix
./verify-manylinux.sh --build-only   # build + TGZ/DEB/RPM/AppImage only
./verify-manylinux.sh --matrix-only  # package smoke in distro containers
```

Inside the container the script configures, builds, and tests `manylinux-release`, asserts
`SDL_WAYLAND`, `SDL_VULKAN`, and `SDL_X11` were enabled, verifies every runtime executable against
the glibc 2.28 symbol baseline and that `libstdc++`/`libgcc_s` are statically linked, then writes
TGZ/DEB/RPM packages with CPack and the AppImage with `packaging/linux/build-appimage.sh` (pinned
appimagetool 1.9.1 with SHA256 verification) into `build-presets/manylinux-release/_packages/`,
plus SHA256 sidecars. The DEB depends on `libc6 (>= 2.28)`; the RPM uses automatic glibc symbol
requirements. The install tree also carries the desktop entry, AppStream metainfo, and scalable icon
under `share/applications`, `share/metainfo`, and `share/icons/hicolor/scalable/apps`.

Artifacts: `voyabon-1.0.0-Linux-x86_64.tar.gz`, `voyabon_1.0.0_amd64.deb`,
`voyabon-1.0.0-1.x86_64.rpm`, `Voyabon-1.0.0-x86_64.AppImage`, and `.sha256` sidecars. The Flatpak
manifest is `packaging/flatpak/org.voyabon.Voyabon.yml` (freedesktop 25.08 SDK; build with
`flatpak-builder --user --install --force-clean build-flatpak
packaging/flatpak/org.voyabon.Voyabon.yml`). It was built locally in EV-125 inside an Ubuntu 24.04
container (`--disable-rofiles-fuse` where FUSE is unavailable) after fixing `skip` entries to
explicit relative paths, installing a 128x128 PNG icon alongside the SVG, and having the Flatpak
`post-install` remove the SVG that AppStream 1.0.2 `appstreamcli compose` cannot read. Steam builds
are separate and use the steamrt4 SDK.

The distro matrix runs the artifacts in pinned containers: Ubuntu 24.04 (`.deb` + AppImage),
Debian 12 (`.deb` + tarball), Fedora 43 (`.rpm` + tarball), Arch (tarball + AppImage), and the
Googlebook OS Terminal Debian userland proxy (Debian 12 container; `.deb` + tarball). Each
container installs or extracts the
package and runs the packaged `voyabon`, `voyabon-service`, `voyabon-mcp`, and `voyabon-gui --smoke`
checks without network access. Local verification passed on 2026-12-15, and the hosted
`linux-manylinux.yml` workflow is green in run 49642468803 at `2da9ca4` (EV-117), run 49669949645 at
`efdc8ff` (EV-120), and run 49917062318 at `228a479` (EV-121; the Dockerfile now uses Rackspace's
EPEL mirror with dnf retries after `mirrors.kernel.org` timed out on hosted runners).

### 3.7 Googlebook OS (Terminal Debian Linux VM)

Googlebook OS (codenamed Aluminium OS) is the Android-based desktop OS that replaces consumer
ChromeOS; per EV-118 it is the P9.7 target and ChromeOS/Crostini is no longer supported. Its
Terminal app provides a Debian Linux VM: install the manylinux_2_28 `.deb` or extract the tarball
inside it, then run `packaging/linux/googlebook-verify.sh` and the manual smoke commands. The
packages need glibc 2.28+; the P9.6 Debian 12 container (glibc 2.36) proxies the Terminal userland
until an actual Googlebook OS run records the VM's Debian/glibc version and graphics backend.

```sh
./verify-manylinux.sh --distro googlebook   # Debian 12 userland proxy smoke
packaging/linux/googlebook-verify.sh --tarball <voyabon-*.tar.gz>   # inside the Terminal VM
```

See [`googlebook.md`](googlebook.md) for the full install/test procedure, validation checklist,
limits, and the native-editor-APK decision. Actual Googlebook OS hardware/Terminal VM
verification is deferred as best-effort external validation (EV-122; not claimed verified).

---

## 4. CI matrix

GitHub Actions is the release gate because the repository is public: standard runners are free for
public repositories and do not consume included compute minutes. Do not use larger runners (they are
billed even for public repositories).

| Workflow / job | Runner | Purpose |
|---|---|---|
| `linux-quality.yml` / `quality` | `ubuntu-24.04` | Hosted gate for the normal Linux suite (`verify-sanitizers.sh`, `verify-determinism.sh`, `verify-install.sh`, docs/CI link check); **green** in hosted run 50091534283 at `3e98304` (EV-126): the first run at `07d61d7` passed sanitizers and failed cross-build determinism because Ubuntu 24.04 clang-18 + libstdc++ 13 lacks `std::expected` under C++23, fixed in EV-125 by installing clang-19 |
| `linux-manylinux.yml` / `manylinux` | `ubuntu-24.04` + Docker | P9.6 pinned manylinux_2_28 build, ctest, glibc 2.28 baseline, TGZ/DEB/RPM/AppImage via `verify-manylinux.sh --build-only`; **green** in hosted runs 49642468803 at `2da9ca4`, 49650429872 at `5bfb2d2`, 49669949645 at `efdc8ff` (EV-117/EV-118/EV-120), 49917062318 at `228a479` (EV-121), and 50091533900 at `3e98304` (EV-126; confirms the EV-125 quoting fix + PNG icon); EV-119 docs/CI link check green in the last runs |
| `linux-manylinux.yml` / `distro` | `ubuntu-24.04` + Docker matrix | P9.6 packaged smoke in Ubuntu 24.04, Debian 12, Fedora 43, Arch, and the Googlebook OS Terminal Debian 12 userland proxy container via `verify-manylinux.sh --distro`; **green** in hosted runs 49642468803, 49650429872, 49669949645, and 49917062318 (all five jobs; proxy job renamed `googlebook` in EV-118 and confirmed green as `googlebook-debian-12`) |
| `linux-steamrt4.yml` / `steamrt4` | `ubuntu-24.04` + Docker | P9.4 SLR4 build + ctest via `verify-steamrt4.sh`; **green** in run 49176511654 (58/58, EV-107), runs 49669949774 at `efdc8ff` and 49917062527 at `228a479` (60/60 + EV-119 installed-package smoke, EV-120/EV-121), and run 50091533893 at `3e98304` (EV-126) |
| `windows-engine.yml` / `windows-engine` | `windows-2025` | P9.1 engine/MCP subset, **green** (29/29, EV-101); also green in runs 49669949707 at `efdc8ff` and 49917062206 at `228a479` (EV-120/EV-121); runs on `main` pushes and PRs |
| `windows-engine.yml` / `windows-vault` | `windows-2025` | P9.2 vault subset with pinned libsodium and ACL tests (30/30 native); **green** in run 49118803176 (EV-102) and runs 49669949707 at `efdc8ff` and 49917062206 at `228a479` (EV-120/EV-121) |
| `windows-engine.yml` / `windows-service` | `windows-2025` | P9.2 service/vault subset (AF_UNIX/TCP, MCP HTTP, 44/44 native recorded pre-EV-140; GUI-off preset expected 43 after gating the ImGui-only test, pending re-run); **green** in run 49148009631 (EV-103) and runs 49669949707 at `efdc8ff` and 49917062206 at `228a479` (EV-120/EV-121) |
| `windows-engine.yml` / `windows-full` | `windows-2025` | P9.3 full build, ctest, ZIP/NSIS, artifact upload; **green** in run 49247597561 (EV-109), run 49669949707 at `efdc8ff` (55/55 + 35-check manifest + ZIP package gate; NSIS skipped because `makensis` was not on PATH, EV-120), runs 49911023222 at `4e5f19b` and 49917062206 at `228a479` (EV-121), and run 50091533998 at `3e98304` (EV-126); emits the Windows cross-OS manifest; EV-132 adds a DXBC GPU shader smoke step (hosted confirmation pending) |
| `windows-engine.yml` / `linux-cross-os` | `ubuntu-24.04` | P9.8 full-product release build (GUI built with Unix console SDL) and 35-check cross-OS manifest (CLI, service manifest, MCP, GUI smoke); 33-check version **green** in run 49247597561 (EV-109); 35-check version **green** in runs 49669949707 at `efdc8ff` and 49917062206 at `228a479` (35 outputs hashed, EV-120/EV-121) |
| `windows-engine.yml` / `cross-os-determinism` | `ubuntu-24.04` | downloads both manifests, compares every label/hash, and reports mismatches; **green** in run 49247597561 (33/33 identical, EV-109) and runs 49669949707 at `efdc8ff` and 49917062206 at `228a479` (35/35 identical, EV-120/EV-121) |
| `windows-engine.yml` / `windows-clangcl` | `ubuntu-24.04` | Hosted clang-cl+xwin engine/MCP cross-build (`clang-19`, `lld-19`, `llvm-19`, pinned xwin 0.10.0 tarball with SHA256); configures/builds `windows-engine-clangcl-xwin-release` and verifies PE artifacts; **green** in hosted run 50091533998 at `3e98304` (EV-126); locally verified with clang-19 + xwin 0.10 |
| `macos-arm64.yml` / `macos-arm64` | `macos-26` | Xcode 27 full build, ctest, ad-hoc signed `.app` + TGZ/DMG; **green** in run 49271131063 (EV-110) and runs 49669949699 at `efdc8ff` and 49917062141 at `228a479` (60/60, EV-120/EV-121); run 50091533771 at `3e98304` was cancelled before start because no hosted runner was acquired (capacity, not code; EV-126); EV-132 adds an MSL GPU shader smoke step (hosted confirmation pending) |

Artifacts: upload release binaries to GitHub Releases; keep Actions artifacts short-lived (for
example 7 days) to stay within the Free plan's storage allowance. The local `./verify.sh` gate stays
authoritative for day-to-day development. The hosted `linux-quality` workflow
(`.github/workflows/linux-quality.yml`) runs the sanitizer, determinism, install/package, and
docs/CI link gates; it is **green** in hosted run 50091534283 at `3e98304` (EV-126) after EV-125
fixed the first run's clang-18/std::expected and manylinux `verify-manylinux.sh` quoting failures.

The P9.8 cross-OS gate lives in `.github/workflows/windows-engine.yml` alongside the Windows jobs:
`windows-full` and `linux-cross-os` each run `tests/cross_os_determinism.cmake` and upload a
`cross-os-*.txt` manifest plus the captured outputs; `cross-os-determinism` downloads both and runs
`tests/compare_cross_os_manifests.cmake`. The first attempt failed at configure because the Linux
job still fetches SDL3 and the runner lacks X11/Wayland development headers; the job passes
`-DSDL_UNIX_CONSOLE_BUILD=ON` and (EV-119) builds `voyabon-cli`, `voyabon-mcp-server`, and the
headless-smoke GUI (`voyabon-gui`) so the manifest covers the full product surface. The Windows
checkout disables `core.autocrlf` so the skill reference byte counts match the LF Linux checkout.
The manifest now has **35** checks (EV-119): the CLI command surface
(validate/schema/run/check/compile/simulate/balance/sensitivity/matchup/index/assets/templates/code/
merge/history/archive/replay/skills/eval), `voyabon service manifest`, the MCP stdio session plus
audit log, and `voyabon-gui --smoke` JSON. The prior 33-check CLI/MCP gate was green in hosted run
49247597561 at `81c4eec` (33/33 identical); the 35-check manifest and comparison are **green** in
hosted runs 49669949707 at `efdc8ff` and 49917062206 at `228a479` (35/35 identical, EV-120/EV-121). **Scope decision (EV-119):** the live service transport is excluded
because tokens are random by design; the deterministic service schema is covered by `service
manifest` and the transport/audit behavior is covered by the cross-platform C++/CLI service suites.
No deterministic service fixture is added. The GUI is no longer excluded: its `--smoke` JSON output
is deterministic and now part of the manifest, alongside ctest/package GUI smoke gates.

The first hosted engine gate (`windows-engine.yml`) failed before setup because of the SHA-256
mismatch described below; the second run (commit `2898a7b`) was green: configure, 432 build steps,
and 29/29 ctest on `windows-2025-vs2026` with MSVC 14.52 (EV-101). The workflow is promoted to
`push` on `main`, every `pull_request`, and manual dispatch, with per-ref concurrency cancellation.
P9.2 stage 1 adds a `windows-vault` job using the same checkout and MSVC setup; it fetches the
pinned libsodium archive and runs the 30-test vault preset (EV-102). Both Windows jobs passed in run
49118803176 at commit `703caf3`. Stage 2 adds a `windows-service` job for the 44-test service preset
(EV-103); it is green in run 49148009631 at commit `5ac85cc`. P9.3 adds a `windows-full` job: NSIS is
installed with Chocolatey (and its directory appended to `GITHUB_PATH`, EV-121), the full preset
configures/builds/tests, the package smoke gate runs with
`VOYABON_EXPECT_PDBS=ON`, and the ZIP/NSIS artifacts are uploaded. It is green in run 49165253187 at
commit `f5d968b` (11m41s, EV-105), and ZIP+NSIS was re-verified in runs 49911023222 at `4e5f19b`
and 49917062206 at `228a479` (EV-121). P9.4 adds `linux-steamrt4.yml`, which runs
`verify-steamrt4.sh` on `ubuntu-24.04`; the script pulls the pinned SDK image and runs the
configure/build/ctest inside it. It is green in run 49176511654 (8m49s, 58/58, EV-107), in run
49669949774 at `efdc8ff` (60/60 plus the EV-119 installed-package smoke, EV-120), and in run
49917062527 at `228a479` (EV-121). The four hosted
workflows also passed on the same commit (manylinux run 49669949645, macOS run 49669949699,
cross-platform run 49669949707), and all four were green again at `4e5f19b`/`228a479` after the
EV-121 fixes (cross-platform 49917062206, macOS 49917062141, SteamRT4 49917062527, manylinux
49917062318).

The repository uses Git's SHA-256 object format. `actions/checkout` initializes a SHA-1 repository
and then cannot fetch the 64-character commit id (it treats it as a missing ref), so
`windows-engine.yml` replaces checkout with a plain `git clone` plus `git fetch origin "$GITHUB_REF"`
and `git checkout FETCH_HEAD`. Fresh clones negotiate the object format from the server. Keep this
workaround (or re-test a checkout release that negotiates SHA-256) in every future workflow.

---

## 5. Determinism scope

- **Same-architecture cross-OS gate (Phase 9 exit):** fixed seeds, replays, and canonical JSON must
  produce identical checksums on Windows x64 and Linux x86_64. P9.1 proved the engine/MCP subset:
  an MCP session with `initialize`, a fixed-seed `run_simulation` (16 matches, one job, seed
  override 424242), and `check_project` with simulation produced byte-identical 4,955-byte stdout on
  both systems (EV-100). P9.8 automates the broader gate: `tests/cross_os_determinism.cmake` now
  hashes 35 fixed-seed outputs (CLI surface, generated reports/cards/logs, deterministic service
  manifest, MCP stdio + audit log, and GUI `--smoke` JSON), and the hosted `cross-os-determinism`
  job compares the Linux and Windows manifests. The 33-check CLI/MCP version was green in hosted
  run 49247597561 at `81c4eec` (33/33 identical); EV-119 adds service manifest + GUI smoke (35
  checks), and the 35/35 comparison is green in hosted run 49669949707 at `efdc8ff` (EV-120). The MCP
  `jobs.maximum` is a fixed cap of 64 on every runner (EV-124), so the schema no longer depends on
  hardware concurrency. Live service transport is excluded by decision (random tokens); no
  deterministic service fixture is added.
- **arm64:** macOS arm64 is verified on a native `macos-26` runner (P9.5); Linux/Windows arm64 are
  Tier B.
- **Cross-architecture bitwise identity (Q-08):** remains open. The fixed-point/integer design
  targets it, but no proof exists yet.
- The platform layer must preserve binary-mode I/O (LF, no CRLF translation), UTF-8 paths, canonical
  `/` separators in JSON, locale-independent integer parsing, and stable ordering.

---

## 6. Platform limits (honest)

- **Windows permissions:** NTFS ACLs are not `0600`/`0700`. P9.2 stage 1 creates private files,
  directories, and lock files with a protected DACL naming only the current user; inherited ACEs are
  blocked. Administrators/SYSTEM can bypass them, and same-user processes remain outside the service
  boundary. Existing directories are validated but not re-ACLed, matching POSIX.
- **Windows service transport:** AF_UNIX is available on Windows 10 1803+; `sun_path` is UTF-8 and
  limited to 108 bytes, so the default socket lives under the per-user `%LOCALAPPDATA%` runtime
  directory with a hashed name. A loopback TCP listener (`127.0.0.1`/`::1`) and the MCP HTTP
  endpoint are also implemented and tested.
- **Windows core-dump suppression:** best effort. The service suppresses error dialogs and asks WER
  not to show UI, reports `dump_policy_best_effort`, and does not claim the Linux
  `RLIMIT_CORE`/`PR_SET_DUMPABLE` fail-closed behavior.
- **Windows path containment:** P9.2 uses `weakly_canonical` plus component-wise, case-insensitive
  `pathIsWithin`; junction/symlink escapes are rejected and covered by a service test. Lexical
  comparison alone is insufficient.
- **Windows file replacement:** `writeFileAtomic` uses `MoveFileEx` with bounded retries, and
  `readFileBounded` retries transient sharing errors (up to 100 x 1 ms) so concurrent readers
  observe one complete version (EV-121).
- **Windows CLI/GUI surface:** the four collaboration/sealed CLI shell gates are POSIX-only and
  skipped on Windows (the underlying behavior is covered by the cross-platform C++ service suites);
  the Windows GUI is a GUI-subsystem binary, so `--smoke`/`--help` output only reaches redirected
  handles (ctest/CI) and not a double-click launch. External-editor launch runs through a hidden
  `cmd.exe /c`, so `VISUAL`/`EDITOR` should name a GUI-capable editor or a `.cmd` shim on PATH.
  NSIS packaging requires `makensis` at configure time; ZIP is always produced. Hosted CI appends
  the Chocolatey NSIS directory to PATH after install (EV-121).
- **macOS signing:** P9.5 signs the `.app` ad-hoc with `codesign --sign -` and verifies the
  signature in the installed and DMG-packaged bundles. Ad-hoc builds still trigger Gatekeeper
  warnings until notarization is added.
- **macOS service:** `SO_NOSIGPIPE` replaces `MSG_NOSIGNAL`; `sockaddr_un` carries `sun_len`; UDS
  paths are limited (about 104 bytes), so test temp paths must stay short. P9.5 implements the
  `sun_len`, `_NSGetExecutablePath`, and libsodium deployment-target fixes; the same POSIX service
  and vault suites run on macOS (60/60 in hosted runs 49669949699 and 49917062141, EV-120/EV-121).
- **SteamOS:** immutable root; use Flatpak/Steam for the editor and the SLR4 container for builds.
  The pinned SteamRT4 SDK image is required (the registry may be blocked by corporate networks);
  the container gate is headless, so gamescope/Wayland/Vulkan/GPU behavior is unverified and its
  Deck/Machine validation is deferred as best-effort external work (EV-122). Renderer hardware-GPU
  verification is separate and still pending (EV-132 validates the hidden-window swapchain path
  locally on WSL X11/llvmpipe; EV-133 adds a local launch smoke of the SDL_GPU GUI `--play` and
  direct-swapchain player on WSL X11/llvmpipe, liveness only; Windows DXBC and macOS MSL smoke
  steps are wired into the hosted workflows but await a hosted run, and the M8.3 GUI/player
  (plus M8.4 masked/lit shader paths)
  changes have not yet been confirmed in hosted Windows/macOS builds).
- **Googlebook OS:** supported through the Terminal app's Debian Linux VM, with variable GPU
  acceleration; native Googlebook OS/editor Android APK support is a separate port, not a build
  flag, and is not scheduled. The M8.5 Android player APK path is delivered/verified separately
  (EV-135/EV-136/EV-138). ChromeOS/Crostini is dropped as a Phase 9 target (EV-118). Actual Terminal VM/device
  validation (VM Debian/glibc, graphics backend, windowed GUI) is deferred best-effort external
  work (EV-122; not claimed verified).
- **Linux packaging:** DEB/RPM/AppImage packages are built only from the manylinux_2_28 preset; the
  glibc floor is 2.28 with static `libstdc++`/`libgcc` and static SDL3/QuickJS/libsodium, and the
  GUI/audio stack uses SDL's dynamically loaded X11/Wayland/Vulkan/OpenGL libraries. The Flatpak
  manifest is built locally in EV-125 (Ubuntu 24.04 container + freedesktop 25.08 SDK, PNG icon
  for AppStream) but not built in hosted CI; the Googlebook OS Terminal userland is proxied
  in a Debian 12 container; actual Googlebook OS hardware/VM verification is deferred (EV-122),
  not claimed verified.
- **Code mode/vault:** code mode remains a capability-bound QuickJS prototype, not a sandbox; the
  vault's same-user and metadata limits are unchanged on every OS.

---

## 7. Validation checklist per platform

Phase 9 exit (EV-122) treats steps 1-6 as complete for Windows, macOS, major Linux, and the
SteamOS/Googlebook build/package/proxy paths; SteamOS Deck/Machine display checks and actual
Googlebook OS Terminal VM/device checks (including windowed GUI) remain deferred best-effort
external validation and must not be reported as passed until recorded per step 7.

1. Configure, build, and run `ctest` (documented skips allowed only for OS-specific tests).
2. Run the engine/API/MCP/CLI smoke paths on the showcase project.
3. Run the service/vault/approval/asset-lock/handoff/sealed-project tests.
4. Run the headless GUI smoke (`voyabon-gui --smoke`) and, on a desktop, a windowed launch.
5. Compare fixed-seed checksums against Linux x86_64 (same architecture) with
   `tests/cross_os_determinism.cmake` / `tests/compare_cross_os_manifests.cmake`; the hosted
   `cross-os-determinism` job does this for the CLI/MCP surface.
6. Install/package the artifact into a clean prefix/home and run it there.
7. Record the verification in `AIWorkflow.md` and update the support matrix above.
