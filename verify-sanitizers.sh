#!/usr/bin/env bash
# verify-sanitizers.sh - build + test the suite under ASan/UBSan and TSan.
#
# Thin wrapper for cmake/verify-sanitizers.cmake. ASan+UBSan and TSan are
# mutually exclusive, so each gets its own build directory (both are gitignored
# via build-*/). The sanitizer flags apply to first-party targets only.
#
# Usage:
#   ./verify-sanitizers.sh
#
# Exits non-zero if either sanitizer build or any test fails.
set -euo pipefail

cmake="${CMAKE:-cmake}"

if ! command -v "$cmake" >/dev/null 2>&1; then
    echo "error: cmake not found on PATH" >&2
    exit 1
fi

# Always run from the repository root, regardless of caller's cwd.
cd "$(dirname "$0")"

exec "$cmake" -P cmake/verify-sanitizers.cmake
