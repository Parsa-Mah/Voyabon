#!/usr/bin/env bash
# verify.sh - local verification: build + run the full ctest gate.
#
# This project has no hosted CI on purpose (no service that can run out of
# free minutes) - the gate runs locally, and before any feature work.
#
# Usage:
#   ./verify.sh [config]      # config defaults to Release
#
# Override the toolchain explicitly via environment variables:
#   CMAKE=/path/to/cmake CTEST=/path/to/ctest ./verify.sh Release
#
# Exits non-zero if the build fails or any test fails.
set -euo pipefail

config="${1:-Release}"

# Resolve the toolchain. PATH is tried first; if cmake is unavailable (this
# project runs from WSL, where CMake lives in the Windows-hosted install),
# fall back to the known Windows path.
cmake="${CMAKE:-cmake}"
ctest="${CTEST:-ctest}"
if ! command -v "$cmake" >/dev/null 2>&1 && [ -x "/mnt/c/Program Files/CMake/bin/cmake.exe" ]; then
    cmake="/mnt/c/Program Files/CMake/bin/cmake.exe"
fi
if ! command -v "$ctest" >/dev/null 2>&1 && [ -x "/mnt/c/Program Files/CMake/bin/ctest.exe" ]; then
    ctest="/mnt/c/Program Files/CMake/bin/ctest.exe"
fi
if ! command -v "$cmake" >/dev/null 2>&1 && [ ! -x "$cmake" ]; then
    echo "error: cmake not found (PATH and /mnt/c/Program Files/CMake/bin)" >&2
    exit 1
fi
if ! command -v "$ctest" >/dev/null 2>&1 && [ ! -x "$ctest" ]; then
    echo "error: ctest not found (PATH and /mnt/c/Program Files/CMake/bin)" >&2
    exit 1
fi

# Always run from the repository root, regardless of caller's cwd.
cd "$(dirname "$0")"

echo ">>> Building ($config)"
"$cmake" --build build --config "$config"

echo ">>> Running tests ($config) - ctest is the single gate before feature work"
"$ctest" --test-dir build -C "$config" --output-on-failure

echo ">>> VERIFIED: build + tests green"
