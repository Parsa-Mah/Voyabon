#!/usr/bin/env bash
# verify-determinism.sh - Q-03: prove determinism across build configurations.
#
# Thin wrapper for cmake/verify-determinism.cmake. The gate builds the same
# source at -O0 and -O2 and compares every fixed-seed CLI output byte-for-byte;
# clang++ and an external same-architecture binary extend it when available.
#
# Usage:
#   ./verify-determinism.sh
#   VOYABON_SECOND_CLI_BIN=/path/to/voyabon ./verify-determinism.sh
#
# Exits non-zero if any build fails or any output differs.
set -euo pipefail

cmake="${CMAKE:-cmake}"

if ! command -v "$cmake" >/dev/null 2>&1; then
    echo "error: cmake not found on PATH" >&2
    exit 1
fi

# Always run from the repository root, regardless of caller's cwd.
cd "$(dirname "$0")"

exec "$cmake" -P cmake/verify-determinism.cmake
