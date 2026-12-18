# Mobile Path (M8.5, Phase 8a)

**Status (2026-12-18):** The first M8.5 slice is delivered locally in
[EV-135](AIWorkflow.md): SDL-free mobile presentation helpers (`voyabon-render2d`), lifecycle and
touch/safe-area wiring in `voyabon-player`, mobile target identity in `voyabon-platform`, ASTC4x4
sampled-texture support in the `GpuDevice` boundary, an Android NDK CMake preset, and headless
tests. **No Android or iOS build has been compiled or run on a device/emulator in this
environment** (no NDK, Xcode, emulator, or physical hardware is available); the Gradle/SDLActivity
project wrapper, iOS Xcode project, on-device profiling, and the 60 FPS/device-coverage exit
measurements remain deferred external checks and are not claimed verified. This document records
the decisions, what exists now, and what remains.

The 2D renderer plan and Phase 8a scope live in [`2d-renderer.md`](2d-renderer.md) (section 8 is
the mobile strategy and section 17 records this slice); phase ordering is in
[`roadmap.md`](roadmap.md).

## 1. Decisions (EV-135)

- **Backend:** stay on **SDL_GPU** — Vulkan on Android, Metal on iOS. No GLES3 or bgfx fallback is
  added in M8.5. SDL_GPU has no OpenGL backend; unsupported devices get a clear error from
  `SdlGpuDevice::create` instead of a hidden fallback. Revisit a GLES3/bgfx backend only by an
  explicit user decision and new EV entry if measured Android coverage requires it.
- **Quality tier and resolution:** mobile defaults to `QualityTier::Low` (`kDefaultMobileQualityTier`):
  480x270 internal scene target, forward lights disabled (0), no post-processing, no HDR/MSAA/mipmaps,
  and no new render pass beyond the existing scene + composite pair. `Medium` = 640x360 with up to 4
  Point/Global forward lights; `High` = 960x540 with up to 8. Portrait swaps width and height
  (270x480 / 360x640 / 540x960). Tiers remain configuration of the same renderer.
- **Textures:** RGBA8 (`TextureFormat::RGBA8`) is the universal baseline on every backend.
  `TextureFormat::ASTC4x4` (4x4 blocks, 16 bytes per block, block-aligned dimensions, sampled-only)
  is the optional mobile compression format; `selectMobileTextureFormat(astcSupported, preferAstc)`
  picks ASTC4x4 only when the backend reports support and the caller prefers compression, and RGBA8
  otherwise. `SdlGpuDevice::supportsTextureFormat` queries `SDL_GPUTextureSupportsFormat`; ASTC
  upload is implemented through the shared texture path, but no ASTC asset cooking/import pipeline
  exists yet and ASTC rendering has not been validated on a device.
- **Safe area:** visual/interactable content is composed inside the display's safe area while the
  full output clears (letterbox bars may extend into the unsafe region). Safe-area insets are
  physical pixels derived from `SDL_GetWindowSafeArea`; touch and mouse coordinates map through the
  same effective `CompositeLayout`.
- **Build baseline:** Android arm64-v8a (`ANDROID_PLATFORM=android-26`, NDK r27+), SDL3 built shared
  for Android (`SDL_SHARED=ON`), and `voyabon-player` built as the `main` shared library so
  SDLActivity can resolve `SDL_main`. Desktop builds are unchanged (static SDL3, executable player,
  32/64-bit host semantics). iOS needs Xcode + the SDL3 xcframework and `SDL_main.h` in the player
  entry point; no iOS project file is checked in yet.

## 2. What exists now (EV-135)

| Area | Files | Behavior |
|---|---|---|
| Platform identity | `src/platform/include/voyabon/platform.hpp`, `src/platform/src/platform_{posix,win32}.cpp` | `targetPlatform()` returns `android`/`ios` in addition to `linux`/`macos`/`windows`; `isMobilePlatform()` is true on Android/iOS. |
| Mobile profile | `render2d/mobile.hpp`, `render2d/src/mobile.cpp` | `MobileOrientation`, `mobileOrientationForSize`, `MobileProfile`/`mobileProfile(tier, orientation)` (480x270 / 640x360 / 960x540, swapped in portrait; caps 0/4/8; post off). |
| Safe area + layout | same | `SafeAreaInsets`, `safeAreaRect`, `safeAreaInsetsFromWindowRect` (logical window rect -> physical insets, clamped/rounded), `computeMobileCompositeLayout` (scene centered inside safe area, full output size preserved). |
| Input mapping | same | `mapLogicalPointToVirtual` (SDL mouse logical points via window logical size + dpi) and `mapNormalizedPointToVirtual` (SDL3 finger x/y in 0..1) both map through the frame's `CompositeLayout`; half-open viewport rejection. |
| Texture policy | `render2d/gpu_device.hpp`, `backend_null.cpp`, `backend_sdlgpu.cpp`, `sdlgpu_device.hpp` | `TextureFormat::ASTC4x4`, `textureFormatByteSize`/`textureFormatName`, `GpuDevice::supportsTextureFormat`, sampled-only ASTC create/upload path, `selectMobileTextureFormat`; RGBA8 path unchanged. |
| Lifecycle | `render2d/mobile.hpp`, `mobile.cpp` | Thread-safe `MobileLifecycle` (`Foreground`/`Background`/`Terminated`) with `renderAllowed()`, `terminated()`, `onWillEnterBackground()`, `onWillEnterForeground()`/`onDidEnterForeground()`, `onLowMemory()`, `consumeResourceRelease()`, `onTerminating()`. |
| Renderer integration | `render2d/renderer.hpp`, `render2d/src/renderer.cpp` | `RenderOptions::safeArea` uses the safe-area layout when valid and falls back to the regular layout otherwise; `Renderer2D::releaseSceneTarget()` drops the owned scene target for low-memory/background cleanup. |
| Player host | `src/player/src/render2d_view.cpp`, `src/player/src/main.cpp`, `src/player/CMakeLists.txt` | Signal-safe-ish `SDL_AddEventWatch` lifecycle callback feeds `MobileLifecycle`; loop pauses rendering in background, clears `ImageTextureCache` + releases the scene target on low-memory requests, exits on terminate; finger-down tap routes Play card/EndTurn hits through the same path as mouse; window uses fullscreen on Android/iOS; safe area from `SDL_GetWindowSafeArea`; Android builds `libmain.so`, mobile entry includes `SDL_main.h`. |
| Build path | `CMakePresets.json` (`android-arm64-release`), `cmake/toolchains/android-ndk.cmake`, root `CMakeLists.txt` | Component subset preset (`SERVICE`/`VAULT`/`CLI`/`GUI` off, `PLAYER`/`RENDER2D_SDLGPU` on, `VOYABON_BUILD_TESTS=OFF`), SDL shared on Android, NDK toolchain wrapper with a clear error when `ANDROID_NDK_HOME`/`ANDROID_NDK_ROOT` is missing. |
| Tests | `tests/mobile_test.cpp`, `tests/platform_test.cpp` | 8 mobile GoogleTest cases + 1 platform identity case; suite total 69 ctest / 657 GoogleTest cases locally. |

Lifecycle mapping in the player host:

| SDL event | `MobileLifecycle` call | Result |
|---|---|---|
| `SDL_EVENT_WILL_ENTER_BACKGROUND` / `DID_ENTER_BACKGROUND` | `onWillEnterBackground()` | state `Background`; render loop skips frames and delays 16 ms |
| `SDL_EVENT_WILL_ENTER_FOREGROUND` / `DID_ENTER_FOREGROUND` | `onWillEnterForeground()` / `onDidEnterForeground()` | state `Foreground`; rendering resumes |
| `SDL_EVENT_LOW_MEMORY` | `onLowMemory()` | next loop iteration clears the image texture cache and releases the owned scene target |
| `SDL_EVENT_TERMINATING` | `onTerminating()` | state `Terminated` (sticky); loop exits and cleans up |

SDL requires the `TERMINATING`/`LOW_MEMORY`/background/foreground events to be handled in an event
watch callback, so the watch only updates atomic state; GPU resource cleanup happens on the render
loop thread.

## 3. Build path (native CMake; packaging wrappers pending)

### Android (preset wired, unverified)

Prerequisites: Android SDK 35+, Android NDK r27+ (minimum SDL API 21; preset targets API 26),
Gradle wrapper/project (not checked in yet), and Java for the SDLActivity glue.

```sh
export ANDROID_NDK_HOME=/path/to/android-ndk
cmake --preset android-arm64-release
cmake --build --preset android-arm64-release
```

The preset disables service/vault/CLI/GUI/tests and builds the native player/renderer libraries
using the NDK toolchain. `cmake --preset android-arm64-release` was only verified on WSL for its
clear missing-NDK error; no Android cross-compile has been run. The Gradle app module that copies
SDL's `android-project`, loads `libSDL3.so`/`libmain.so`, and packages a project's assets as an
APK is the next M8.5 build-path step.

### iOS (documented, not started)

Requires macOS + Xcode 15+ and the pinned SDL3 xcframework; `main.cpp` already includes
`<SDL3/SDL_main.h>` when targeting iOS/Android. A future Xcode project links the static
`voyabon-player`/renderer libraries (or a shared framework), bundles a project/package as app
resources, and supplies the `UILaunchScreen` Info.plist key (otherwise iOS limits the render
resolution). No iOS preset, project file, or build has been added or verified.

## 4. Validation and remaining work

Delivered locally and verified on WSL Linux only:

- `./verify.sh`: 69/69 ctest, 657 GoogleTest cases, docs/CI link check (35 files, 368 relative
  links, 32 workflow references).
- `./verify-sanitizers.sh` (ASan+UBSan and TSan, 69/69 each), `./verify-determinism.sh` (17
  fixed-seed outputs identical `-O0`/`-O2` and `g++`/`clang++`; external architecture check skipped
  because `VOYABON_SECOND_CLI_BIN` was not set), `./verify-install.sh` (install smoke + CPack TGZ).
- `voyabon-render2d-gpu-smoke` on WSL llvmpipe SPIR-V: unchanged scene/paper hashes after the
  texture-format refactor; ASTC upload is not exercised there.
- `cmake --preset android-arm64-release` without an NDK fails with the clear `ANDROID_NDK_HOME`
  error from `cmake/toolchains/android-ndk.cmake` (no Android compile was run).
- `git diff --check` clean; new/changed files checked with clang-format 21.1.8 (the repo-wide
  `format-check` target still reports pre-existing unrelated drift).

Remaining M8.5 work (deferred external checks; not claimed verified):

1. Android Gradle/SDLActivity wrapper and APK packaging; verify the `android-arm64-release` native
   build with a real NDK; iOS Xcode project with the SDL3 xcframework.
2. On-device smoke on agreed target devices: project/package load, Play tap input (cards/End turn),
   rotation/portrait layout, notch safe area, background/resume, low-memory cleanup, terminate.
3. Measure 60 FPS target at 1080p output / 480x270 internal target and record device coverage
   (Android Vulkan vs driver variance; iOS Metal). Use RenderDoc (Android), Arm Performance Studio,
   and the Xcode Metal debugger; document fallback if a target misses 60 FPS.
4. Decide whether ASTC asset cooking/KTX packaging and a GLES3/bgfx fallback are needed based on
   measured coverage; neither is implemented.

## 5. Limits

- The player still loads project/package paths from the host filesystem; Android asset-directory
  path resolution and APK resource loading are not implemented.
- Touch routing supports tap activation (`FINGER_DOWN`) only; no drag/pinch/gesture handling, and
  the editor GUI is desktop-only.
- ASTC4x4 creation is implemented in `NullDevice` and `SdlGpuDevice`, but no asset pipeline emits
  ASTC blocks and no GPU/device ASTC test has run. Non-block-aligned ASTC descriptors are rejected.
- `MobileLifecycle` tracks the common OS app states; iOS inactive/resign-active is folded into
  `Background`, and pause/resume of audio or background saves does not exist (no runtime yet).
- Hardware-GPU/60 FPS, hosted Windows/macOS confirmation, and tier-2 paper lightmaps/shadows/post
  remain pending from earlier milestones and are unchanged by EV-135.
