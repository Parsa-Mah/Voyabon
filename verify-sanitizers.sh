#!/usr/bin/env bash
# verify-sanitizers.sh - build + test the suite under ASan/UBSan and TSan.
#
# ASan+UBSan and TSan are mutually exclusive, so each gets its own build
# directory (both are gitignored via build-*/). The sanitizer flags apply to
# first-party targets only; FetchContent dependencies are built normally.
#
# Usage:
#   ./verify-sanitizers.sh
#
# Exits non-zero if either sanitizer build or any test fails.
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

echo ">>> [1/2] Configuring ASan+UBSan build (build-asan)"
"$cmake" -B build-asan -G Ninja -DVOYABON_SANITIZE=address,undefined

echo ">>> [1/2] Building ASan+UBSan"
"$cmake" --build build-asan

echo ">>> [1/2] Testing ASan+UBSan"
"$ctest" --test-dir build-asan --output-on-failure

echo ">>> [2/2] Configuring TSan build (build-tsan)"
"$cmake" -B build-tsan -G Ninja -DVOYABON_SANITIZE=thread

echo ">>> [2/2] Building TSan"
"$cmake" --build build-tsan

# TSan and high-entropy ASLR (vm.mmap_rnd_bits=32, common on newer kernels)
# are incompatible: the runtime aborts with "unexpected memory mapping".
# Disabling ASLR for the test process (inherited by every child) is the
# non-invasive workaround - no system-wide sysctl change is required.
tsan_ctest=("$ctest" --test-dir build-tsan --output-on-failure)
if command -v setarch >/dev/null 2>&1; then
    echo ">>> [2/2] Testing TSan (ASLR disabled via setarch -R)"
    tsan_ctest=(setarch "$(uname -m)" -R "${tsan_ctest[@]}")
else
    echo ">>> [2/2] Testing TSan"
fi
"${tsan_ctest[@]}"

echo ">>> VERIFIED: ASan+UBSan and TSan builds + tests green"
