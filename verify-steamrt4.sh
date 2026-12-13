#!/usr/bin/env bash
# verify-steamrt4.sh - build and test inside the pinned SteamRT4 SDK container.
#
# The SteamOS release target is built against Steam Linux Runtime 4.0, not the
# host toolchain. The SDK image supplies the Debian 13-based compiler, CMake,
# Ninja, and runtime headers; the repository is mounted at /src and the
# steamrt4-release preset is configured, built, and tested inside the container.
#
# Usage:
#   ./verify-steamrt4.sh
#
# Environment:
#   VOYABON_STEAMRT4_IMAGE   pinned sdk image (default below)
#   VOYABON_STEAMRT4_ENGINE  docker or podman (auto-detected)
#
# The pin is a dated SDK tag, not `latest`, so rebuilds are reproducible.
# Update the tag together with platforms.md and the hosted workflow.
set -euo pipefail

cd "$(dirname "$0")"

image="${VOYABON_STEAMRT4_IMAGE:-registry.gitlab.steamos.cloud/steamrt/steamrt4/sdk:4.0.20261110.268882}"
engine="${VOYABON_STEAMRT4_ENGINE:-}"

if [[ -z "$engine" ]]; then
    if command -v docker >/dev/null 2>&1; then
        engine=docker
    elif command -v podman >/dev/null 2>&1; then
        engine=podman
    else
        echo "error: neither docker nor podman is available" >&2
        exit 1
    fi
fi

if ! command -v "$engine" >/dev/null 2>&1; then
    echo "error: container engine '$engine' not found" >&2
    exit 1
fi

engine_cmd=("$engine")
mount="$PWD"

# Docker Desktop commonly runs on the Windows host with WSL integration
# disabled. In that case the Linux `docker` client cannot reach the daemon but
# `docker.exe` can; translate the bind mount to a Windows path.
if [[ "$engine" == docker ]] && ! timeout 10 docker info >/dev/null 2>&1; then
    if command -v docker.exe >/dev/null 2>&1; then
        echo ">>> docker is not reachable from WSL; using Docker Desktop (docker.exe)"
        engine_cmd=(docker.exe)
        mount="$(wslpath -w "$PWD")"
    fi
fi

echo ">>> SteamRT4 image: $image"
echo ">>> Engine: ${engine_cmd[*]}"

"${engine_cmd[@]}" run --rm --init \
    --user "$(id -u):$(id -g)" \
    -e HOME=/tmp/voyabon-steamrt4-home \
    -v "$mount:/src" \
    -w /src \
    "$image" \
    bash -lc '
        set -euo pipefail
        mkdir -p "$HOME"
        cmake --preset steamrt4-release
        cache=build-presets/steamrt4-release/CMakeCache.txt
        for feature in SDL_WAYLAND SDL_VULKAN SDL_X11; do
            if ! grep -q "^${feature}:BOOL=ON$" "$cache"; then
                echo "error: ${feature} was not enabled by the SteamRT4 SDK build" >&2
                exit 1
            fi
        done
        cmake --build --preset steamrt4-release
        ctest --preset steamrt4-release --output-on-failure
    '
