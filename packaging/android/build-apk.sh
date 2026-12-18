#!/usr/bin/env bash
# build-apk.sh - stage and build a Voyabon Android APK (M8.5, EV-136).
#
# Copies SDL3's android-project glue, overlays the Voyabon Gradle/SDLActivity
# wrapper (packaging/android/app), copies the native libSDL3.so/libmain.so
# libraries built by the android-arm64-release preset, bundles a project or
# package under assets/voyabon, and runs the Gradle wrapper to build a debug
# APK. Run with --stage-only to validate staging without an NDK/SDK/Gradle.
#
# Usage:
#   packaging/android/build-apk.sh <project-or-package> [options]
#
# Options:
#   --output FILE              output APK (default: dist/voyabon-player-android-arm64-debug.apk)
#   --work-dir DIR             staging directory (default: build/android/voyabon-player)
#   --skip-native-build        reuse the existing android-arm64-release build
#   --native-lib-dir DIR       use prebuilt libSDL3.so/libmain.so from DIR (implies --skip-native-build)
#   --stage-only               stage the Gradle project/assets without running Gradle
#   --sdl-android-project DIR  override SDL's android-project source directory
#   -h, --help                 show this help
#
# Environment:
#   ANDROID_NDK_HOME / ANDROID_NDK_ROOT  Android NDK r27+ (for the native build)
#   ANDROID_HOME / ANDROID_SDK_ROOT      Android SDK 35+ (for Gradle)
#   CMAKE                                cmake executable (default: cmake)
#   JAVA_HOME / PATH                     JDK 17+ for Gradle/AGP 8.9.1
#   VOYABON_SDL_ANDROID_PROJECT          override SDL's android-project directory
#   VOYABON_ANDROID_BUILD_DIR            native preset build dir (default: build-presets/android-arm64-release)
set -euo pipefail

usage() {
    cat <<'EOF'
Usage: packaging/android/build-apk.sh <project-or-package> [options]

Options:
  --output FILE              output APK (default: dist/voyabon-player-android-arm64-debug.apk)
  --work-dir DIR             staging directory (default: build/android/voyabon-player)
  --skip-native-build        reuse the existing android-arm64-release build
  --native-lib-dir DIR       use prebuilt libSDL3.so/libmain.so from DIR (implies --skip-native-build)
  --stage-only               stage the Gradle project/assets without running Gradle
  --sdl-android-project DIR  override SDL's android-project source directory
  -h, --help                 show this help
EOF
}

fail() {
    echo "error: $*" >&2
    exit 1
}

repo="$(cd "$(dirname "$0")/../.." && pwd)"
project_input=""
output="${repo}/dist/voyabon-player-android-arm64-debug.apk"
work_dir="${repo}/build/android/voyabon-player"
skip_native_build=0
native_lib_dir=""
stage_only=0
sdl_android_project="${VOYABON_SDL_ANDROID_PROJECT:-}"

while [ "$#" -gt 0 ]; do
    case "$1" in
        --output)
            [ "$#" -ge 2 ] || fail "--output needs a file"
            output="$2"
            shift
            ;;
        --work-dir)
            [ "$#" -ge 2 ] || fail "--work-dir needs a directory"
            work_dir="$2"
            shift
            ;;
        --skip-native-build)
            skip_native_build=1
            ;;
        --native-lib-dir)
            [ "$#" -ge 2 ] || fail "--native-lib-dir needs a directory"
            native_lib_dir="$2"
            skip_native_build=1
            shift
            ;;
        --stage-only)
            stage_only=1
            ;;
        --sdl-android-project)
            [ "$#" -ge 2 ] || fail "--sdl-android-project needs a directory"
            sdl_android_project="$2"
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        --*)
            echo "error: unknown option: $1" >&2
            usage >&2
            exit 2
            ;;
        *)
            if [ -n "$project_input" ]; then
                echo "error: multiple project/package paths given" >&2
                usage >&2
                exit 2
            fi
            project_input="$1"
            ;;
    esac
    shift
done

if [ -z "$project_input" ]; then
    usage >&2
    exit 2
fi
[ -d "$project_input" ] || fail "project or package directory not found: $project_input"
project_abs="$(cd "$project_input" && pwd)"
if [ -f "$project_abs/build-manifest.json" ]; then
    project_kind="package"
elif [ -f "$project_abs/project.json" ]; then
    project_kind="project"
else
    fail "input must be a Voyabon project (project.json) or package (build-manifest.json): $project_input"
fi

if [ -z "$sdl_android_project" ]; then
    for candidate in \
        "$repo/build/_deps/sdl3-src/android-project" \
        "$repo/build-presets/android-arm64-release/_deps/sdl3-src/android-project"; do
        if [ -d "$candidate" ]; then
            sdl_android_project="$candidate"
            break
        fi
    done
fi
if [ -z "$sdl_android_project" ] || [ ! -d "$sdl_android_project" ]; then
    fail "SDL android-project source not found${sdl_android_project:+: $sdl_android_project} (configure once to fetch SDL3 or pass --sdl-android-project DIR)"
fi
sdl_android_project="$(cd "$sdl_android_project" && pwd)"
for required in \
    gradlew \
    settings.gradle \
    build.gradle \
    app/build.gradle \
    app/src/main/java/org/libsdl/app/SDLActivity.java; do
    [ -e "$sdl_android_project/$required" ] || \
        fail "SDL android-project is missing $required: $sdl_android_project"
done

version="$(sed -n 's/^project(voyabon VERSION \([^ ]*\).*/\1/p' "$repo/CMakeLists.txt" | head -n 1)"
[ -n "$version" ] || fail "could not determine the Voyabon version from CMakeLists.txt"
case "$version" in
    *[!0-9.]*|"") fail "unsupported Voyabon version for Android versionName: $version" ;;
esac

sdl_lib=""
main_lib=""
if [ -n "$native_lib_dir" ]; then
    [ -d "$native_lib_dir" ] || fail "native library directory not found: $native_lib_dir"
    native_lib_dir="$(cd "$native_lib_dir" && pwd)"
    sdl_lib="$native_lib_dir/libSDL3.so"
    main_lib="$native_lib_dir/libmain.so"
    [ -f "$sdl_lib" ] || fail "libSDL3.so not found in --native-lib-dir: $native_lib_dir"
    [ -f "$main_lib" ] || fail "libmain.so not found in --native-lib-dir: $native_lib_dir"
else
    if [ "$skip_native_build" -eq 0 ]; then
        if [ -z "${ANDROID_NDK_HOME:-}" ] && [ -z "${ANDROID_NDK_ROOT:-}" ]; then
            fail "Android NDK not found. Set ANDROID_NDK_HOME to an NDK r27+ install (see documents/mobile.md)."
        fi
        cmake_bin="${CMAKE:-cmake}"
        command -v "$cmake_bin" >/dev/null 2>&1 || fail "cmake not found on PATH (set CMAKE=...)"
        echo ">>> Configuring native Android build (android-arm64-release)"
        ( cd "$repo" && "$cmake_bin" --preset android-arm64-release )
        echo ">>> Building native Android libraries (android-arm64-release)"
        ( cd "$repo" && "$cmake_bin" --build --preset android-arm64-release )
    fi
    build_dir="${VOYABON_ANDROID_BUILD_DIR:-$repo/build-presets/android-arm64-release}"
    [ -d "$build_dir" ] || \
        fail "native build directory not found: $build_dir (build the android-arm64-release preset first)"
    sdl_lib="$(find "$build_dir" -type f -name libSDL3.so -print -quit 2>/dev/null || true)"
    main_lib="$(find "$build_dir" -type f -name libmain.so -print -quit 2>/dev/null || true)"
    [ -n "$sdl_lib" ] || \
        fail "native library libSDL3.so not found under $build_dir (build the android-arm64-release preset first)"
    [ -n "$main_lib" ] || \
        fail "native library libmain.so not found under $build_dir (build the android-arm64-release preset first)"
fi

case "$work_dir" in
    /*) ;;
    *) work_dir="$PWD/$work_dir" ;;
esac
rm -rf "$work_dir"
mkdir -p "$work_dir"
cp -R "$sdl_android_project/." "$work_dir/"
# Upstream android-project includes externalNativeBuild scaffolding and a
# placeholder app; our native libraries come from the CMake preset instead.
rm -rf "$work_dir/app/jni" "$work_dir/app/src/main/assets"
cp -R "$repo/packaging/android/app/." "$work_dir/app/"

sed "s/@VOYABON_VERSION@/$version/g" "$work_dir/app/build.gradle" >"$work_dir/app/build.gradle.tmp"
mv "$work_dir/app/build.gradle.tmp" "$work_dir/app/build.gradle"
if grep -q "@VOYABON_VERSION@" "$work_dir/app/build.gradle"; then
    fail "could not substitute the version into the staged app build.gradle"
fi
chmod +x "$work_dir/gradlew"

libs_dir="$work_dir/app/src/main/jniLibs/arm64-v8a"
mkdir -p "$libs_dir"
cp "$sdl_lib" "$libs_dir/libSDL3.so"
cp "$main_lib" "$libs_dir/libmain.so"

assets_dir="$work_dir/app/src/main/assets/voyabon"
mkdir -p "$assets_dir"
exclude_args=(
    --exclude='./.git'
    --exclude='./.voyabon'
    --exclude='./assets/.cache'
    --exclude='./project/assets/.cache'
)
if [ "$project_kind" = "package" ]; then
    # The package's bin/ holds the host player; the APK ships libmain.so.
    exclude_args+=(--exclude='./bin')
fi
( cd "$project_abs" && tar "${exclude_args[@]}" -cf - . ) | tar -C "$assets_dir" -xf -

echo ">>> Staged Android project: $work_dir ($project_kind: $project_input)"

if [ "$stage_only" -eq 1 ]; then
    echo "Android APK build skipped (--stage-only)"
    exit 0
fi

android_sdk="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-}}"
if [ -z "$android_sdk" ]; then
    fail "Android SDK not found. Set ANDROID_HOME (or ANDROID_SDK_ROOT) to an Android SDK 35+ install (see documents/mobile.md)."
fi
[ -d "$android_sdk" ] || fail "Android SDK directory not found: $android_sdk"
command -v java >/dev/null 2>&1 || fail "java not found on PATH (JDK 17+ is required for Gradle/AGP 8.9.1)"

echo ">>> Building debug APK with Gradle"
( cd "$work_dir" && ANDROID_HOME="$android_sdk" ./gradlew --no-daemon assembleDebug )

built_apk="$work_dir/app/build/outputs/apk/debug/app-debug.apk"
[ -f "$built_apk" ] || fail "Gradle finished but the debug APK was not found: $built_apk"
mkdir -p "$(dirname "$output")"
output_dir="$(cd "$(dirname "$output")" && pwd)"
output="$output_dir/$(basename "$output")"
cp "$built_apk" "$output"
echo ">>> Built Android APK: $output"
