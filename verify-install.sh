#!/usr/bin/env bash
# verify-install.sh - Q-05 install/package smoke test.
#
# Installs the build-tree targets into a temporary prefix, runs the installed
# CLI/MCP/GUI smoke checks, builds the TGZ package with CPack, and checks that
# the license bundle is present and no test-only dependency leaked in.
#
# Usage:
#   ./verify-install.sh [install-prefix]
#
# Environment:
#   BUILD_DIR   build directory (default: build)
#   CMAKE       cmake executable (default: cmake)
#   CPACK       cpack executable (default: cpack)
#
# The source project is never modified. The temporary prefix is removed on
# exit unless an explicit prefix was passed.
set -euo pipefail

cmake="${CMAKE:-cmake}"
cpack="${CPACK:-cpack}"
build="${BUILD_DIR:-build}"

if ! command -v "$cmake" >/dev/null 2>&1; then
    echo "error: cmake not found on PATH" >&2
    exit 1
fi
if ! command -v "$cpack" >/dev/null 2>&1; then
    echo "error: cpack not found on PATH" >&2
    exit 1
fi

# Always run from the repository root, regardless of caller's cwd.
cd "$(dirname "$0")"

cleanup=0
if [ "$#" -gt 0 ]; then
    prefix="$1"
    rm -rf "$prefix"
    mkdir -p "$prefix"
else
    prefix="$(mktemp -d "${TMPDIR:-/tmp}/voyabon-install-XXXXXX")"
    cleanup=1
fi
trap 'if [ "$cleanup" -eq 1 ]; then rm -rf "$prefix"; fi' EXIT

echo ">>> Building installable targets"
"$cmake" -B "$build" -G Ninja
"$cmake" --build "$build"

echo ">>> Installing to $prefix"
"$cmake" --install "$build" --prefix "$prefix"

project="$prefix/share/voyabon/projects/cardforge"
for binary in voyabon voyabon-mcp voyabon-service voyabon-gui; do
    test -x "$prefix/bin/$binary" || {
        echo "error: missing installed binary: $prefix/bin/$binary" >&2
        exit 1
    }
done
test -f "$prefix/share/doc/voyabon/LICENSE"
test -f "$prefix/share/doc/voyabon/THIRD_PARTY_NOTICES.md"
test -f "$prefix/share/doc/voyabon/licenses/sdl3.txt"
test ! -d "$prefix/include"
test ! -d "$prefix/lib"

echo ">>> Running installed binaries"
"$prefix/bin/voyabon" --help >/dev/null
"$prefix/bin/voyabon" check "$project" --no-compile >/dev/null
"$prefix/bin/voyabon-service" --help >/dev/null
"$prefix/bin/voyabon-gui" --smoke "$project" >/dev/null
"$prefix/bin/voyabon-mcp" </dev/null >/dev/null

echo ">>> Packaging with CPack"
package_dir="$prefix/packages"
rm -rf "$package_dir"
"$cpack" --config "$build/CPackConfig.cmake" -G TGZ -B "$package_dir" >/dev/null
archive="$(find "$package_dir" -maxdepth 1 -name '*.tar.gz' -print -quit)"
test -n "$archive"
test -f "$archive.sha256"
(cd "$package_dir" && sha256sum -c ./*.sha256 >/dev/null)

listing="$(tar -tzf "$archive")"
grep -q '/bin/voyabon$' <<<"$listing"
grep -q '/bin/voyabon-mcp$' <<<"$listing"
grep -q '/bin/voyabon-service$' <<<"$listing"
grep -q '/bin/voyabon-gui$' <<<"$listing"
grep -q '/THIRD_PARTY_NOTICES.md$' <<<"$listing"
grep -q '/licenses/dear-imgui.txt$' <<<"$listing"
if grep -qE 'gtest|gmock' <<<"$listing"; then
    echo "error: test-only dependency leaked into the package" >&2
    exit 1
fi

echo ">>> VERIFIED: install + package green ($archive)"
