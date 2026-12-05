#!/usr/bin/env bash
# verify-determinism.sh - Q-03: prove determinism across build configurations.
#
# The normal ctest gates compare repeated runs of ONE binary. This gate builds
# the same source under different optimization levels and compares the outputs
# byte-for-byte:
#   -O0 (Debug) vs -O2 (RelWithDebInfo) with the default compiler
#   g++ vs clang++ (only when clang++ is on PATH)
#
# A second machine/architecture can be covered by pointing
# VOYABON_SECOND_CLI_BIN at a `voyabon` binary built there; it is compared
# against the local -O2 build. Cross-architecture determinism remains unproven
# until that check is actually run (see documents/known-issues.md).
#
# Usage:
#   ./verify-determinism.sh
#   VOYABON_SECOND_CLI_BIN=/path/to/voyabon ./verify-determinism.sh
#
# Exits non-zero if any build fails or any output differs.
set -euo pipefail

cmake="${CMAKE:-cmake}"

if ! command -v "$cmake" >/dev/null 2>&1; then
    echo "error: cmake not found on PATH (expected native Linux cmake)" >&2
    exit 1
fi

# Always run from the repository root, regardless of caller's cwd.
cd "$(dirname "$0")"

project="$PWD/projects/cardforge"
gate="$PWD/tests/cross_build_determinism.cmake"
o0_bin="$PWD/build-det-o0/src/cli/voyabon"
o2_bin="$PWD/build-det-o2/src/cli/voyabon"

configure_and_build() {
    local dir="$1"
    local label="$2"
    shift 2
    echo ">>> Configuring ${label} (${dir})"
    "$cmake" -B "$dir" -G Ninja "$@"
    echo ">>> Building ${label} (voyabon-cli)"
    "$cmake" --build "$dir" --target voyabon-cli
}

compare() {
    local a="$1"
    local b="$2"
    local label="$3"
    echo ">>> Comparing ${label}"
    CLI_BIN_A="$a" CLI_BIN_B="$b" CLI_PROJECT="$project" "$cmake" -P "$gate"
}

# 1. Optimization levels: -O0 vs -O2 with the default compiler.
configure_and_build build-det-o0 "-O0 (Debug)" -DCMAKE_BUILD_TYPE=Debug
configure_and_build build-det-o2 "-O2 (RelWithDebInfo)" -DCMAKE_BUILD_TYPE=RelWithDebInfo
compare "$o0_bin" "$o2_bin" "-O0 vs -O2"

# 2. Second compiler: clang++ vs g++, when available. clang is optional tooling;
#    the gate is still meaningful without it.
if command -v clang++ >/dev/null 2>&1; then
    configure_and_build build-det-clang "clang++ -O2" \
        -DCMAKE_BUILD_TYPE=RelWithDebInfo \
        -DCMAKE_CXX_COMPILER=clang++
    compare "$o2_bin" "$PWD/build-det-clang/src/cli/voyabon" "g++ vs clang++"
else
    echo ">>> SKIP second compiler: clang++ not found on PATH"
fi

# 3. Optional external binary (for a second machine/architecture).
if [[ -n "${VOYABON_SECOND_CLI_BIN:-}" ]]; then
    compare "$o2_bin" "$VOYABON_SECOND_CLI_BIN" "host -O2 vs external binary"
else
    echo ">>> SKIP external/architecture check: VOYABON_SECOND_CLI_BIN not set"
fi

echo ">>> VERIFIED: cross-build determinism gate green"
