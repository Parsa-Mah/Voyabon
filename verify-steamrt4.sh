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
        cmake -P cmake/verify-lfs.cmake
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

        echo ">>> SteamRT4 install smoke"
        install_prefix=/tmp/voyabon-steamrt4-install
        smoke_dir=/tmp/voyabon-steamrt4-smoke
        rm -rf "$install_prefix" "$smoke_dir"
        mkdir -p "$smoke_dir"
        cmake --install build-presets/steamrt4-release --prefix "$install_prefix"
        project="$install_prefix/share/voyabon/projects/cardforge"
        docs="$install_prefix/share/doc/voyabon"
        for exe in voyabon voyabon-mcp voyabon-service voyabon-gui voyabon-player; do
            if [ ! -x "$install_prefix/bin/$exe" ]; then
                echo "error: missing installed binary: $install_prefix/bin/$exe" >&2
                exit 1
            fi
        done
        for doc in LICENSE THIRD_PARTY_NOTICES.md licenses/quickjs-ng.txt \
                   licenses/libsodium.txt AIHelper.md documents/engine-design.md \
                   documents/ai-context.md skills/card-design/SKILL.md \
                   evals/cardforge-baseline.json; do
            if [ ! -f "$docs/$doc" ]; then
                echo "error: missing installed doc: $docs/$doc" >&2
                exit 1
            fi
        done
        (
            cd "$smoke_dir"
            "$install_prefix/bin/voyabon" --help >/dev/null
            "$install_prefix/bin/voyabon" check "$project" --no-compile \
                | grep -qF "\"valid\": true"
            "$install_prefix/bin/voyabon" skills validate --root "$docs/skills" \
                | grep -qF "\"valid\": true"
            "$install_prefix/bin/voyabon-service" --help >/dev/null
            "$install_prefix/bin/voyabon-mcp" </dev/null >/dev/null
            "$install_prefix/bin/voyabon-gui" --smoke "$project" >/dev/null
            "$install_prefix/bin/voyabon" build "$project" \
                --player "$install_prefix/bin/voyabon-player" \
                | grep -qF "\"valid\": true"
            "$smoke_dir/build/cardforge/bin/voyabon-player" \
                "$smoke_dir/build/cardforge" --smoke | grep -qF "\"ok\": true"
        )
        echo ">>> VERIFIED: SteamRT4 install smoke green"
    '
