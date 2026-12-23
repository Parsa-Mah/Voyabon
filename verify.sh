#!/usr/bin/env bash
# verify.sh - local verification: configure, build, run the full ctest gate,
# docs/CI link check, and canonical status/test-count check.
#
# Thin wrapper for cmake/verify.cmake, the portable implementation used by all
# hosts. The gate is still local; no feature work proceeds on a red ctest.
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

if ! command -v "$cmake" >/dev/null 2>&1; then
    echo "error: cmake not found on PATH" >&2
    exit 1
fi

# Always run from the repository root, regardless of caller's cwd.
cd "$(dirname "$0")"

exec "$cmake" -P cmake/verify.cmake
