# Mobile Path (M8.5, Phase 8a)

**Status (2026-12-21):** The M8.5 mobile path has three local slices: the presentation/player/build
foundation in [EV-135](AIWorkflow.md) (SDL-free mobile presentation helpers in
`voyabon-render2d`, lifecycle and touch/safe-area wiring in `voyabon-player`, mobile target
identity in `voyabon-platform`, ASTC4x4 sampled-texture support in the `GpuDevice` boundary, an
Android NDK CMake preset, and headless tests), the Android Gradle/SDLActivity wrapper plus APK
packaging/staging path in [EV-136](AIWorkflow.md) (`packaging/android/app/`,
`packaging/android/build-apk.sh`, and the `voyabon-android-packaging` staging gate), and
[EV-138](AIWorkflow.md), which verifies a real Android arm64 native build and a debug Gradle APK
compile locally using official toolchains (Temurin JDK 21, Android SDK platform/build-tools 35,
NDK r27c, Gradle 8.12/AGP 8.9.1), and [EV-141](AIWorkflow.md), which verifies the same native +
APK path fully offline from cached official archives with network forced off. The debug APK (`org.voyabon.player`, arm64-v8a, minSdk 26,
target/compileSdk 35, `VoyabonActivity` in `classes.dex`, `libSDL3.so`/`libmain.so` plus
`assets/voyabon/`) built successfully; it has **not** been installed or run on a device/emulator,
and no on-device profiling or 60 FPS/device-coverage measurements have been made. **By user
decision [EV-139](AIWorkflow.md) (2026-12-21), the remaining Android APK install/launch and
on-device validation, the iOS Xcode project/build, and the on-device profiling/60 FPS/device-
coverage measurements are deferred to a later date after substantial project work; they are not
the next active work item and are not claimed verified.** This document records the decisions,
what exists now, and what remains.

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
  32/64-bit host semantics). The Android app wrapper reuses SDL3's `android-project` Gradle
  wrapper/glue (AGP 8.9.1, Gradle 8.12, compile/target SDK 35, min SDK 26) and adds a
  `VoyabonActivity` subclass; it packages prebuilt native libraries rather than invoking
  `externalNativeBuild` (EV-136). EV-138 built the path with NDK r27c (`27.2.12479018`, clang
  18.0.3), SDK platform/build-tools 35, Temurin JDK 21.0.13.1+2, Gradle 8.12/AGP 8.9.1, CMake
  4.2.3, and Ninja 1.13.2. iOS needs Xcode + the SDL3 xcframework and `SDL_main.h` in the player
  entry point; no iOS project file is checked in yet.

## 2. What exists now (EV-135/EV-136/EV-138)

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
| Build path | `CMakePresets.json` (`android-arm64-release`), `cmake/toolchains/android-ndk.cmake`, root `CMakeLists.txt` | Component subset preset (`SERVICE`/`VAULT`/`CLI`/`GUI` off, `PLAYER`/`RENDER2D_SDLGPU` on, `VOYABON_BUILD_TESTS=OFF`), SDL shared on Android, NDK toolchain wrapper with a clear error when `ANDROID_NDK_HOME`/`ANDROID_NDK_ROOT` is missing. Build verified locally in EV-138 and offline in EV-141. |
| Android wrapper | `packaging/android/app/build.gradle`, `app/src/main/AndroidManifest.xml`, `app/src/main/java/org/voyabon/player/VoyabonActivity.java`, `app/src/main/res/values/strings.xml` | `VoyabonActivity extends SDLActivity`; on the first `getArguments()` call (SDL thread) it extracts bundled `assets/voyabon/` into `getFilesDir()/voyabon` and passes that path as the single `SDL_main` argument; the player auto-detects a package (`build-manifest.json`) or project (`project.json`) and stays read-only. Manifest requires Vulkan, launches `VoyabonActivity`, and the app module packages prebuilt `jniLibs` + `assets/voyabon` with no `externalNativeBuild`. |
| APK packaging | `packaging/android/build-apk.sh` | Copies SDL3's `android-project` (Gradle wrapper, `org.libsdl.app` Java glue/resources), removes upstream `app/jni`, overlays the Voyabon wrapper, substitutes the CMake version into `versionName`, copies `libSDL3.so`/`libmain.so` from the `android-arm64-release` build (or `--native-lib-dir` / `--skip-native-build`) into `jniLibs/arm64-v8a`, stages a project or package under `assets/voyabon` (excluding `.git`, `.voyabon`, `assets/.cache`, and a package's host `bin/`), and runs `./gradlew --no-daemon assembleDebug` to produce `dist/voyabon-player-android-arm64-debug.apk` by default. `--stage-only` validates staging without NDK/SDK/Java when `--native-lib-dir DIR` (or `--skip-native-build` on an existing build) is used; otherwise the native step still requires the NDK. Prerequisite errors (NDK, SDL android-project, Android SDK, Java) are explicit. |
| Tests | `tests/mobile_test.cpp`, `tests/platform_test.cpp`, `tests/android_packaging.sh` | 8 mobile GoogleTest cases + 1 platform identity case + the `voyabon-android-packaging` bash staging gate (syntax/usage/error checks, project/package staging with fake native libs, version/manifest/Java/exclusion assertions); suite total 70 ctest / 702 GoogleTest cases locally. |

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

## 3. Build path (native CMake; Android build + debug APK compile verified locally; iOS deferred, EV-139)

### Android (native build + debug APK compile verified locally, EV-138; install/launch deferred, EV-139)

Prerequisites: Android SDK 35+, Android NDK r27+ (minimum SDL API 21; preset targets API 26),
JDK 17+ (Gradle 8.12 / AGP 8.9.1 from SDL's project), and an SDL3 `android-project` directory
(fetched by the preset under `build-presets/android-arm64-release/_deps/sdl3-src/android-project`;
`build-apk.sh` also checks `build/_deps/sdl3-src/android-project`, or pass `--sdl-android-project
DIR`).

```sh
# 1. Native build (also run by build-apk.sh unless --skip-native-build/--native-lib-dir)
export ANDROID_NDK_HOME=/path/to/android-ndk
cmake --preset android-arm64-release
cmake --build --preset android-arm64-release

# 2. Stage + build the debug APK (needs ANDROID_HOME or ANDROID_SDK_ROOT and java on PATH)
export ANDROID_HOME=/path/to/android-sdk
packaging/android/build-apk.sh projects/cardforge
# -> dist/voyabon-player-android-arm64-debug.apk
```

**Offline build (EV-141; network not required):** the Android path is verified offline with the
toolchain and caches kept outside the repo under `$HOME/android-tools` and `~/.gradle`.
`$HOME/android-tools/offline-cache/` holds the official archives plus `SHA256SUMS`;
`$HOME/android-tools/cmake-deps/` holds extracted SDL3 3.4.22, nlohmann/json 3.11.3, googletest
1.15.2, QuickJS-ng 0.18.0, and stb sources; `$HOME/android-tools/offline-env.sh` exports the
toolchain paths; `$HOME/android-tools/OFFLINE-BUILD.md` is the full local guide. These files are
not committed. A fresh offline configure/build and APK build use:

```sh
source "$HOME/android-tools/offline-env.sh"
cmake --preset android-arm64-release \
  -DFETCHCONTENT_FULLY_DISCONNECTED=ON \
  -DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON="$HOME/android-tools/cmake-deps/nlohmann_json" \
  -DFETCHCONTENT_SOURCE_DIR_GOOGLETEST="$HOME/android-tools/cmake-deps/googletest" \
  -DFETCHCONTENT_SOURCE_DIR_SDL3="$HOME/android-tools/cmake-deps/sdl3" \
  -DFETCHCONTENT_SOURCE_DIR_STB="$HOME/android-tools/cmake-deps/stb" \
  -DFETCHCONTENT_SOURCE_DIR_QUICKJS_NG="$HOME/android-tools/cmake-deps/quickjs_ng"
cmake --build --preset android-arm64-release
packaging/android/build-apk.sh projects/cardforge \
  --sdl-android-project "$HOME/android-tools/cmake-deps/sdl3/android-project"
```

The `FETCHCONTENT_SOURCE_DIR_*` flags are only needed for a fresh build tree; an existing
configured `build-presets/android-arm64-release` retains them. For an explicit Gradle offline
run, stage with `--stage-only` and invoke `./gradlew --no-daemon --offline assembleDebug` in the
staging directory.

The preset disables service/vault/CLI/GUI/tests and builds the native player/renderer libraries
using the NDK toolchain. `packaging/android/build-apk.sh` copies SDL3's `android-project`, overlays
the Voyabon Gradle/SDLActivity wrapper from `packaging/android/app/`, copies `libSDL3.so` and
`libmain.so` into `app/src/main/jniLibs/arm64-v8a/`, stages the project/package under
`app/src/main/assets/voyabon/`, and runs `./gradlew --no-daemon assembleDebug` in the staging
directory (`build/android/voyabon-player/` by default). Useful flags: `--output FILE`,
`--work-dir DIR`, `--skip-native-build`, `--native-lib-dir DIR`, `--stage-only`,
`--sdl-android-project DIR`. A package input stages `build-manifest.json` + `project/` and skips
the host `bin/`; a raw project input stages its project documents/assets. The wrapper extracts
`assets/voyabon/` into the app's internal files directory on first start and passes that path to
`SDL_main`.

EV-138 verified the documented path on WSL Linux with official toolchains installed outside the
repo: `cmake --preset android-arm64-release` + `cmake --build --preset android-arm64-release`
produced `libSDL3.so` (11 MB) and `libmain.so` (43 MB; both ELF 64-bit ARM aarch64 shared objects
for Android 26 built by NDK r27c), and `packaging/android/build-apk.sh projects/cardforge`
completed Gradle `assembleDebug` (33 tasks, 4m16s) producing a 53 MB debug APK
(`dist/voyabon-player-android-arm64-debug.apk`). `aapt2 dump badging` reports package
`org.voyabon.player`, versionName `1.0.0`, minSdk 26, target/compileSdk 35, launchable activity
`org.voyabon.player.VoyabonActivity`, required `android.hardware.vulkan.version`, and native-code
`arm64-v8a`; `apkanalyzer` confirms `VoyabonActivity` in `classes.dex`, and the APK contains
`lib/arm64-v8a/libSDL3.so`, `lib/arm64-v8a/libmain.so`, and the project `assets/voyabon/` tree.
Java compilation produced
`build/android/voyabon-player/.../compileDebugJavaWithJavac/classes/org/voyabon/player/VoyabonActivity.class`.
The first Android compile found `getrandom()` undeclared for API 26 bionic; EV-138 guards that
Linux fast path with `!defined(__ANDROID__)` in `src/platform/src/platform_posix.cpp`, so Android
falls through to the existing `/dev/urandom` path (desktop Linux keeps `getrandom()`). Only
non-fatal warnings remain: Java source/target 8 deprecation warnings from the SDL glue and CMake
4.2.3 deprecation warnings inside NDK toolchain files. The APK has **not** been installed or
launched on a device/emulator; build outputs (`build-presets/`, `build/android/`, `dist/`) and the
local toolchain are not committed.

### iOS (documented, not started; deferred, EV-139)

Requires macOS + Xcode 15+ and the pinned SDL3 xcframework; `main.cpp` already includes
`<SDL3/SDL_main.h>` when targeting iOS/Android. A future Xcode project links the static
`voyabon-player`/renderer libraries (or a shared framework), bundles a project/package as app
resources, and supplies the `UILaunchScreen` Info.plist key (otherwise iOS limits the resolution).
No iOS preset, project file, or build has been added or verified.

## 4. Validation and remaining work

Delivered locally and verified on WSL Linux only:

- `./verify.sh`: 70/70 ctest, 702 GoogleTest cases, docs/CI link check. The 70th test is
  `voyabon-android-packaging` (EV-136), which runs the staging gate without an NDK/SDK/Java.
- `./verify-sanitizers.sh` (ASan+UBSan and TSan, 70/70 each), `./verify-determinism.sh` (17
  fixed-seed outputs identical `-O0`/`-O2` and `g++`/`clang++`; external architecture check skipped
  because `VOYABON_SECOND_CLI_BIN` was not set), `./verify-install.sh` (install smoke + CPack TGZ).
- `voyabon-render2d-gpu-smoke` on WSL llvmpipe SPIR-V: unchanged scene/paper hashes after the
  texture-format refactor; ASTC upload is not exercised there.
- EV-138 real Android toolchain verification (tested with official tools installed under
  `$HOME/android-tools`, not committed): Temurin JDK 21.0.13.1+2; SDK cmdline-tools 19.0 with
  `platforms;android-35` and `build-tools;35.0.0`; NDK r27c (`27.2.12479018`, clang 18.0.3);
  Gradle 8.12 and AGP 8.9.1; CMake 4.2.3 and Ninja 1.13.2. `cmake --preset android-arm64-release`
  + build succeeded after the `randomBytes()` Android API 26 fix; `build-apk.sh projects/cardforge`
  built the 53 MB debug APK; `aapt2`/`apkanalyzer` and the compiled `VoyabonActivity.class`
  confirmed the manifest, Java class, arm64 native libraries, and staged project. The APK was not
  installed or launched; the host `voyabon-platform` and `voyabon-android-packaging` tests were
  re-run after the platform fix.
- EV-141 verified the Android build path offline with network forced off (HTTP/HTTPS proxies and
  Java system proxies pointed at dead `127.0.0.1:9`): a fresh configure/build with
  `FETCHCONTENT_FULLY_DISCONNECTED=ON` and the cached `cmake-deps` sources produced the arm64
  `libSDL3.so`/`libmain.so`, and Gradle `--offline assembleDebug` completed 33 tasks in 14s with
  a 53 MB debug APK; the default `build-apk.sh` path with network blocked also passed. Official
  downloads: `platform-35_r02.zip` (64,273,788 B, SHA1 `0bb560a90a7a2cbd0dd8348224d518b638fe7949`),
  `build-tools_r35_linux.zip` (61,958,799 B, SHA1 `2cfaa0bbb2336e9ec18ed3ecea84fa2e2af607bc`),
  and `platform-tools_r37.0.3-linux.zip` (9,571,024 B, SHA1
  `e1579b288a7ae4e9bc28dedec6a154d78b3c04ed`) matched size+SHA1 in `dl.google.com`
  `repository2-3.xml`; the Gradle, cmdline-tools, and five CMake FetchContent archives also
  matched their official/pinned checksums. No emulator/system image or on-device validation was
  added.
- `cmake --preset android-arm64-release` without an NDK fails with the clear `ANDROID_NDK_HOME`
  error from `cmake/toolchains/android-ndk.cmake`; `packaging/android/build-apk.sh` without an
  NDK fails with the same clear error, and `--stage-only` with fake native libraries stages both a
  project (exclusions/version/Java/manifest/jniLibs checked) and a package (host `bin/` excluded)
  cleanly. These missing-toolchain error checks remain valid; real Android compile/APK verification
  is recorded above (EV-138).
- `git diff --check` clean; the touched lines follow the surrounding clang-format style, but a
  whole-file clang-format dry-run on `platform_posix.cpp` still reports pre-existing unrelated
  drift (as noted for earlier tasks).

Remaining M8.5 work (deferred to a later date after substantial project work by user decision
[EV-139](AIWorkflow.md), 2026-12-21; deferred external checks, not claimed verified and no longer
the next active work item):

1. Create the iOS Xcode project with the SDL3 xcframework and run a real Xcode/Metal build. On
   Android, install and launch the EV-138 debug APK (not yet installed or run).
2. On-device smoke on agreed target devices: project/package load, Play tap input (cards/End turn),
   rotation/portrait layout, notch safe area, background/resume, low-memory cleanup, terminate.
3. Measure 60 FPS target at 1080p output / 480x270 internal target and record device coverage
   (Android Vulkan vs driver variance; iOS Metal). Use RenderDoc (Android), Arm Performance Studio,
   and the Xcode Metal debugger; document fallback if a target misses 60 FPS.
4. Decide whether ASTC asset cooking/KTX packaging and a GLES3/bgfx fallback are needed based on
   measured coverage; neither is implemented.

## 5. Limits

- EV-138 verified compile/package only on WSL Linux with host-installed tools: the debug APK has
  not been installed or launched on an emulator/device, and no iOS Xcode project/build exists yet.
  Build outputs, the local Android toolchain, and the offline cache under `$HOME/android-tools`
  are not committed.
- `randomBytes()` on Android API 26 falls back to `/dev/urandom` because bionic does not expose
  `getrandom()` there; desktop Linux keeps the `getrandom()` fast path.
- The player still loads project/package paths from the filesystem; the Android wrapper extracts
  the bundled `assets/voyabon/` tree into the app's internal files directory on startup (one
  bundled project per APK; no arbitrary device-storage picker/SAF import and no in-APK virtual
  filesystem).
- Touch routing supports tap activation (`FINGER_DOWN`) only; no drag/pinch/gesture handling, and
  the editor GUI is desktop-only.
- ASTC4x4 creation is implemented in `NullDevice` and `SdlGpuDevice`, but no asset pipeline emits
  ASTC blocks and no GPU/device ASTC test has run. Non-block-aligned ASTC descriptors are rejected.
- `MobileLifecycle` tracks the common OS app states; iOS inactive/resign-active is folded into
  `Background`, and pause/resume of audio or background saves does not exist (no runtime yet).
- EV-139 (2026-12-21, user decision): remaining Android APK install/launch and on-device
  validation, the iOS Xcode project/build, and on-device profiling/60 FPS/device coverage are
  deferred to a later date after substantial project work; delivered EV-135/EV-136/EV-138 work is
  not reverted. EV-141 later confirmed the official Android SDK/NDK/JDK/Gradle/CMake hosts are
  reachable and cached the toolchain offline; the local SDK still has no emulator/system image,
  and no APK install/launch or on-device validation was run.
- Hardware-GPU/60 FPS, hosted Windows/macOS confirmation, and tier-2 paper lightmaps/shadows/post
  remain pending from earlier milestones and are unchanged by EV-135/EV-136/EV-138/EV-139.
