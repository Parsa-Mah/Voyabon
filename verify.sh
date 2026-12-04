#!/usr/bin/env bash
# verify.sh - local verification: configure, build, run the full ctest gate.
#
# This project runs on native WSL Linux (EV-29: cut Windows out of the equation
# except as a file repository). Build and test run natively, toolchain from
# PATH (cmake, ctest, ninja, g++). No hosted CI - the gate is local, and no
# feature work proceeds on a red ctest.
#
# Usage:
#   ./verify.sh
#
# Override the toolchain explicitly via environment variables:
#   CMAKE=/path/to/cmake CTEST=/path/to/ctest ./verify.sh
#
# Exits non-zero if the build fails or any test fails.
set -euo pipefail

cmake="${CMAKE:-cmake}"
ctest="${CTEST:-ctest}"

if ! command -v "$cmake" >/dev/null 2>&1; then
    echo "error: cmake not found on PATH (expected native Linux cmake)" >&2
    exit 1
fi
if ! command -v "$ctest" >/dev/null 2>&1; then
    echo "error: ctest not found on PATH (expected native Linux ctest)" >&2
    exit 1
fi

# Always run from the repository root, regardless of caller's cwd.
cd "$(dirname "$0")"

echo ">>> Configuring (native Linux, Ninja single-config)"
"$cmake" -B build -G Ninja

echo ">>> Building (Release)"
"$cmake" --build build

echo ">>> Running tests - ctest is the single gate before feature work"
"$ctest" --test-dir build --output-on-failure

echo ">>> VERIFIED: build + tests green"
