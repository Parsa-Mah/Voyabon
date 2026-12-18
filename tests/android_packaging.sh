#!/usr/bin/env bash
# android_packaging.sh - local staging gate for the Android Gradle/SDLActivity
# wrapper and APK packaging script (M8.5, EV-136).
#
# This does not need an Android SDK/NDK or Java: it stages with prebuilt fake
# native libraries through --stage-only and checks the generated Gradle
# project, assets bundle, exclusions, version substitution, and error paths.
#
# Usage: tests/android_packaging.sh <source-dir> <sdl-android-project> <work-dir>
set -euo pipefail

if [ "$#" -ne 3 ]; then
    echo "usage: $0 <source-dir> <sdl-android-project> <work-dir>" >&2
    exit 2
fi

source_dir="$1"
sdl_android_project="$2"
work="$3"
script="$source_dir/packaging/android/build-apk.sh"

[ -f "$script" ] || { echo "error: missing $script" >&2; exit 1; }
[ -d "$sdl_android_project" ] || \
    { echo "error: SDL android-project not found: $sdl_android_project" >&2; exit 1; }

rm -rf "$work"
mkdir -p "$work"

fail() {
    echo "error: $*" >&2
    exit 1
}

assert_file() {
    [ -f "$1" ] || fail "expected file missing: $1"
}

assert_absent() {
    [ ! -e "$1" ] || fail "expected path absent: $1"
}

assert_contains() {
    grep -q -- "$2" "$1" || fail "expected '$2' in $1"
}

assert_not_contains() {
    if grep -q -- "$2" "$1"; then
        fail "unexpected '$2' in $1"
    fi
}

run_expect() {
    local expected="$1"
    shift
    set +e
    "$@" >"$work/last-output.txt" 2>&1
    local rc=$?
    set -e
    if [ "$rc" -ne "$expected" ]; then
        cat "$work/last-output.txt" >&2
        fail "expected exit $expected, got $rc for: $*"
    fi
}

bash -n "$script"

# Usage and input validation errors.
run_expect 2 bash "$script"
assert_contains "$work/last-output.txt" "Usage:"
run_expect 2 bash "$script" --bogus
run_expect 1 bash "$script" "$work/missing-project" --stage-only \
    --native-lib-dir "$work/no-libs" --sdl-android-project "$sdl_android_project" \
    --work-dir "$work/stage-missing"
assert_contains "$work/last-output.txt" "not found"

fake_libs="$work/fake-libs"
mkdir -p "$fake_libs"
printf 'fake-sdl3\n' >"$fake_libs/libSDL3.so"
printf 'fake-main\n' >"$fake_libs/libmain.so"

# Raw project fixture: exclusions must drop .git, .voyabon, and assets/.cache.
project_fixture="$work/fixture-project"
mkdir -p "$project_fixture/cards" "$project_fixture/assets/.cache" \
    "$project_fixture/.voyabon" "$project_fixture/.git"
printf '{"format_version":1,"id":"fixture","name":"Fixture"}\n' \
    >"$project_fixture/project.json"
printf '{"id":"strike"}\n' >"$project_fixture/cards/strike.json"
printf 'keep\n' >"$project_fixture/assets/keep.txt"
printf 'stale\n' >"$project_fixture/assets/.cache/stale.bin"
printf 'secret\n' >"$project_fixture/.voyabon/secret"
printf 'git\n' >"$project_fixture/.git/config"

bash "$script" "$project_fixture" --stage-only --native-lib-dir "$fake_libs" \
    --sdl-android-project "$sdl_android_project" --work-dir "$work/stage-project"

stage="$work/stage-project"
for expected in \
    gradlew \
    settings.gradle \
    build.gradle \
    gradle/wrapper/gradle-wrapper.jar \
    app/build.gradle \
    app/proguard-rules.pro \
    app/src/main/AndroidManifest.xml \
    app/src/main/java/org/libsdl/app/SDLActivity.java \
    app/src/main/java/org/voyabon/player/VoyabonActivity.java \
    app/src/main/res/values/styles.xml \
    app/src/main/res/values/strings.xml \
    app/src/main/jniLibs/arm64-v8a/libSDL3.so \
    app/src/main/jniLibs/arm64-v8a/libmain.so \
    app/src/main/assets/voyabon/project.json \
    app/src/main/assets/voyabon/cards/strike.json \
    app/src/main/assets/voyabon/assets/keep.txt; do
    assert_file "$stage/$expected"
done
[ -x "$stage/gradlew" ] || fail "staged gradlew is not executable"
cmp -s "$fake_libs/libSDL3.so" "$stage/app/src/main/jniLibs/arm64-v8a/libSDL3.so" || \
    fail "libSDL3.so was not copied into jniLibs"
cmp -s "$fake_libs/libmain.so" "$stage/app/src/main/jniLibs/arm64-v8a/libmain.so" || \
    fail "libmain.so was not copied into jniLibs"
assert_absent "$stage/app/jni"
assert_absent "$stage/app/src/main/assets/voyabon/.git"
assert_absent "$stage/app/src/main/assets/voyabon/.voyabon"
assert_absent "$stage/app/src/main/assets/voyabon/assets/.cache"

assert_contains "$stage/app/build.gradle" 'namespace = "org.voyabon.player"'
assert_contains "$stage/app/build.gradle" 'versionName "1.0.0"'
assert_not_contains "$stage/app/build.gradle" '@VOYABON_VERSION@'
assert_not_contains "$stage/app/build.gradle" 'externalNativeBuild'
assert_contains "$stage/app/src/main/AndroidManifest.xml" \
    'android:name="org.voyabon.player.VoyabonActivity"'
assert_contains "$stage/app/src/main/AndroidManifest.xml" \
    'android.hardware.vulkan.version'
assert_contains "$stage/app/src/main/res/values/strings.xml" '>Voyabon<'
assert_contains "$stage/app/src/main/java/org/voyabon/player/VoyabonActivity.java" \
    'extends SDLActivity'
assert_contains "$stage/app/src/main/java/org/voyabon/player/VoyabonActivity.java" \
    'getArguments()'

# Package fixture: manifest + project tree staged, host bin/ excluded.
package_fixture="$work/fixture-package"
mkdir -p "$package_fixture/project" "$package_fixture/bin"
printf '{"format_version":1,"layout":{"player":"bin/voyabon-player","project":"project"}}\n' \
    >"$package_fixture/build-manifest.json"
printf '{"format_version":1,"id":"fixture","name":"Fixture"}\n' \
    >"$package_fixture/project/project.json"
printf 'host-binary\n' >"$package_fixture/bin/voyabon-player"

bash "$script" "$package_fixture" --stage-only --native-lib-dir "$fake_libs" \
    --sdl-android-project "$sdl_android_project" --work-dir "$work/stage-package"

package_stage="$work/stage-package"
assert_file "$package_stage/app/src/main/assets/voyabon/build-manifest.json"
assert_file "$package_stage/app/src/main/assets/voyabon/project/project.json"
assert_absent "$package_stage/app/src/main/assets/voyabon/bin"
assert_absent "$package_stage/app/src/main/assets/voyabon/project.json"

# Bad SDL android-project path fails with a clear error.
run_expect 1 bash "$script" "$project_fixture" --stage-only \
    --native-lib-dir "$fake_libs" --sdl-android-project "$work/no-sdl" \
    --work-dir "$work/stage-bad-sdl"
assert_contains "$work/last-output.txt" "SDL android-project"

echo "ANDROID PACKAGING STAGE GATE PASS"
