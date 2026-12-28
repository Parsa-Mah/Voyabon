#!/usr/bin/env bash
# verify-manylinux.sh - Phase 9 P9.6 manylinux_2_28 build, packages, and distro matrix.
#
# Default (no arguments):
#   1. Build the pinned derived manylinux_2_28 image
#      (cmake/toolchains/manylinux_2_28.Dockerfile).
#   2. Inside the container: configure/build/test the manylinux-release preset,
#      assert SDL Wayland/X11/Vulkan were enabled, assert the glibc 2.28 baseline
#      and static libstdc++/libgcc, build the TGZ/DEB/RPM packages and AppImage,
#      and verify package contents + SHA256 sidecars.
#   3. On the host: run the distro matrix containers (Ubuntu 24.04, Debian 12,
#      Fedora 43, Arch, and the Googlebook OS Terminal Debian userland proxy)
#      installing or extracting the artifacts and running the packaged smoke.
#
# Usage:
#   ./verify-manylinux.sh                 # full build + distro matrix
#   ./verify-manylinux.sh --build-only    # manylinux build + packaging only
#   ./verify-manylinux.sh --matrix-only   # distro matrix against existing packages
#   ./verify-manylinux.sh --distro NAME   # one distro: ubuntu|debian|fedora|arch|googlebook
#
# Environment:
#   VOYABON_MANYLINUX_IMAGE   derived image tag (default below)
#   VOYABON_CONTAINER_ENGINE  docker or podman (auto-detected)
#   VOYABON_DISTRO_UBUNTU, VOYABON_DISTRO_DEBIAN, VOYABON_DISTRO_FEDORA,
#   VOYABON_DISTRO_ARCH, VOYABON_DISTRO_GOOGLEBOOK  image overrides
#
# The base image and AppImage tool are pinned; update the tags/SHA256 here,
# CMakePresets.json, packaging/linux/build-appimage.sh, and platforms.md together.
set -euo pipefail

cd "$(dirname "$0")"

mode=all
single_distro=""
while [ "$#" -gt 0 ]; do
    case "$1" in
        --build-only)
            mode=build
            ;;
        --matrix-only)
            mode=matrix
            ;;
        --distro)
            if [ "$#" -lt 2 ]; then
                echo "error: --distro needs a name" >&2
                exit 2
            fi
            mode=distro
            single_distro="$2"
            shift
            ;;
        -h|--help)
            sed -n '2,30p' "$0"
            exit 0
            ;;
        *)
            echo "error: unknown argument: $1" >&2
            exit 2
            ;;
    esac
    shift
done

image="${VOYABON_MANYLINUX_IMAGE:-voyabon-manylinux_2_28:2026.12.11-1}"
engine="${VOYABON_CONTAINER_ENGINE:-}"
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

if ! command -v cmake >/dev/null 2>&1; then
    echo "error: cmake not found (required for the Git LFS asset check)" >&2
    exit 1
fi
cmake -P cmake/verify-lfs.cmake

engine_cmd=("$engine")
mount="$PWD"
# Docker Desktop in WSL: the Linux docker client may be unable to reach the
# daemon while docker.exe can; translate the bind mount to a Windows path.
if [[ "$engine" == docker ]] && ! timeout 10 docker info >/dev/null 2>&1; then
    if command -v docker.exe >/dev/null 2>&1; then
        echo ">>> docker is not reachable from WSL; using Docker Desktop (docker.exe)"
        engine_cmd=(docker.exe)
        mount="$(wslpath -w "$PWD")"
    fi
fi

ensure_image() {
    local name="$1"
    if ! "${engine_cmd[@]}" image inspect "$name" >/dev/null 2>&1; then
        echo ">>> Pulling $name"
        "${engine_cmd[@]}" pull "$name"
    fi
}

ensure_derived_manylinux_image() {
    echo ">>> Building derived manylinux image: $image"
    "${engine_cmd[@]}" build -t "$image" - < cmake/toolchains/manylinux_2_28.Dockerfile
}

run_manylinux_build() {
    ensure_derived_manylinux_image
    echo ">>> Running manylinux_2_28 build + package gate"
    "${engine_cmd[@]}" run --rm --init \
        --user "$(id -u):$(id -g)" \
        -e HOME=/tmp/voyabon-manylinux-home \
        -e VOYABON_APPIMAGETOOL_CACHE=/tmp/voyabon-manylinux-home/.cache/voyabon \
        -v "$mount:/src" \
        -w /src \
        "$image" \
        bash -lc '
            set -euo pipefail
            mkdir -p "$HOME"

            # Build on the container filesystem, not the bind mount: on Docker
            # Desktop/WSL the mounted Windows drive is dramatically slower for
            # object-file I/O. Only the finished package artifacts are copied
            # back to the repository.
            work=/tmp/voyabon-manylinux-src
            rm -rf "$work"
            mkdir -p "$work"
            tar -C /src \
                --exclude="./.git" \
                --exclude="./.opencode" \
                --exclude="./build" \
                --exclude="./build-*" \
                --exclude="./cross-build-gate" \
                -cf - . | tar -C "$work" -xf -
            cd "$work"

            cmake -P cmake/verify-lfs.cmake
            cmake --preset manylinux-release
            cache=build-presets/manylinux-release/CMakeCache.txt
            for feature in SDL_WAYLAND SDL_VULKAN SDL_X11; do
                if ! grep -q "^${feature}:BOOL=ON$" "$cache"; then
                    echo "error: ${feature} was not enabled by the manylinux build" >&2
                    exit 1
                fi
            done
            cmake --build --preset manylinux-release
            ctest --preset manylinux-release --output-on-failure
            cmake -DVOYABON_BUILD_DIR="$work/build-presets/manylinux-release" \
                  -DVOYABON_REQUIRE_CTEST=ON -P cmake/verify-status.cmake

            stage="$work/build-presets/manylinux-release/_stage"
            pkgdir="$work/build-presets/manylinux-release/_packages"
            rm -rf "$stage" "$pkgdir"
            mkdir -p "$stage" "$pkgdir"

            echo ">>> Building TGZ/DEB/RPM packages with CPack"
            for generator in TGZ DEB RPM; do
                cpack --config build-presets/manylinux-release/CPackConfig.cmake \
                    -G "$generator" -B "$pkgdir"
            done
            (cd "$pkgdir" && sha256sum -c ./*.sha256 >/dev/null)

            echo ">>> Installing staging tree and building AppImage"
            cmake --install build-presets/manylinux-release --prefix "$stage"
            packaging/linux/build-appimage.sh "$stage" "$pkgdir"
            (cd "$pkgdir" && sha256sum -c ./*.sha256 >/dev/null)

            echo ">>> Checking glibc 2.28 baseline and static C++ runtime"
            for exe in voyabon voyabon-mcp voyabon-service voyabon-gui voyabon-player; do
                bin="$stage/bin/$exe"
                if [ ! -x "$bin" ]; then
                    echo "error: missing staged binary: $bin" >&2
                    exit 1
                fi
                max_glibc="$(objdump -T "$bin" \
                    | sed -n "s/.*GLIBC_\\([0-9][0-9.]*\\).*/\\1/p" \
                    | sort -Vu | tail -n 1)"
                if [ -n "$max_glibc" ] && \
                   [ "$(printf "%s\\n%s\\n" "$max_glibc" 2.28 | sort -V | tail -n 1)" != "2.28" ]; then
                    echo "error: $exe needs GLIBC_$max_glibc (baseline is 2.28)" >&2
                    exit 1
                fi
                needs="$(readelf -d "$bin" | grep NEEDED || true)"
                if grep -qE "libstdc\\+\\+|libgcc_s" <<<"$needs"; then
                    echo "error: $exe dynamically links libstdc++/libgcc_s:" >&2
                    echo "$needs" >&2
                    exit 1
                fi
                if ! grep -q "libc.so.6" <<<"$needs"; then
                    echo "error: $exe does not dynamically link glibc as expected" >&2
                    exit 1
                fi
            done

            echo ">>> Smoke-testing the installed player package"
            smoke_dir=/tmp/voyabon-manylinux-player-smoke
            rm -rf "$smoke_dir"
            mkdir -p "$smoke_dir"
            (
                cd "$smoke_dir"
                "$stage/bin/voyabon" build "$stage/share/voyabon/projects/cardforge" \
                    --player "$stage/bin/voyabon-player" | grep -qF "\"valid\": true"
                "$smoke_dir/build/cardforge/bin/voyabon-player" \
                    "$smoke_dir/build/cardforge" --smoke | grep -qF "\"ok\": true"
            )

            echo ">>> Checking package contents"
            deb="$(find "$pkgdir" -maxdepth 1 -name "voyabon_*.deb" -print -quit)"
            rpm="$(find "$pkgdir" -maxdepth 1 -name "voyabon-*.rpm" -print -quit)"
            tgz="$(find "$pkgdir" -maxdepth 1 -name "voyabon-*.tar.gz" -print -quit)"
            appimage="$(find "$pkgdir" -maxdepth 1 -name "Voyabon-*.AppImage" -print -quit)"
            for artifact in "$deb" "$rpm" "$tgz" "$appimage"; do
                if [ -z "$artifact" ]; then
                    echo "error: missing expected package artifact in $pkgdir" >&2
                    ls -l "$pkgdir" >&2
                    exit 1
                fi
            done

            tgz_listing="$(tar -tzf "$tgz")"
            deb_listing="$(dpkg-deb -c "$deb")"
            rpm_listing="$(rpm -qlp "$rpm")"
            for listing in "$tgz_listing" "$deb_listing" "$rpm_listing"; do
                for required in bin/voyabon bin/voyabon-mcp bin/voyabon-service \
                                bin/voyabon-gui bin/voyabon-player \
                                share/doc/voyabon/THIRD_PARTY_NOTICES.md \
                                share/doc/voyabon/licenses/quickjs-ng.txt \
                                share/doc/voyabon/licenses/libsodium.txt \
                                share/doc/voyabon/documents/images/v1.0.0-play.png \
                                share/icons/hicolor/128x128/apps/org.voyabon.Voyabon.png \
                                share/voyabon/projects/cardforge/project.json \
                                share/applications/org.voyabon.Voyabon.desktop \
                                share/metainfo/org.voyabon.Voyabon.metainfo.xml; do
                    if ! grep -q "$required" <<<"$listing"; then
                        echo "error: package missing $required" >&2
                        exit 1
                    fi
                done
                if grep -qE "gtest|gmock" <<<"$listing"; then
                    echo "error: test-only dependency leaked into a package" >&2
                    exit 1
                fi
            done

            echo ">>> manylinux packages:"
            ls -lh "$pkgdir"

            out="/src/build-presets/manylinux-release/_packages"
            rm -rf "$out"
            mkdir -p "$out"
            cp -a "$pkgdir/." "$out/"
        '
}

run_distro() {
    local distro="$1"
    local distro_image
    case "$distro" in
        ubuntu)
            distro_image="${VOYABON_DISTRO_UBUNTU:-ubuntu@sha256:168a88cc61bdd95c8f871e3903d4e0a525e340c2b28a70dadd6d1503ecc7c391}"
            ;;
        debian)
            distro_image="${VOYABON_DISTRO_DEBIAN:-debian@sha256:e67eeead736ff7bbe258ef088bff683635c561b1fcfefad0806c1df4ab49ce0e}"
            ;;
        fedora)
            distro_image="${VOYABON_DISTRO_FEDORA:-quay.io/fedora/fedora@sha256:540a478fc25d266a6c63f13050b6dfd6232e9937c8af9025e7eb3c4e6e7d8a51}"
            ;;
        arch)
            distro_image="${VOYABON_DISTRO_ARCH:-quay.io/archlinux/archlinux@sha256:b0be0ce094b3a2c604b53694d03aa5aabb8d35897271cf7ba23bfdd81386a4f7}"
            ;;
        googlebook)
            distro_image="${VOYABON_DISTRO_GOOGLEBOOK:-debian@sha256:e67eeead736ff7bbe258ef088bff683635c561b1fcfefad0806c1df4ab49ce0e}"
            ;;
        *)
            echo "error: unknown distro '$distro' (expected ubuntu|debian|fedora|arch|googlebook)" >&2
            exit 2
            ;;
    esac
    ensure_image "$distro_image"
    echo ">>> Distro smoke: $distro ($distro_image)"
    "${engine_cmd[@]}" run --rm --init \
        -e VOYABON_PACKAGE_DIR=/src/build-presets/manylinux-release/_packages \
        -v "$mount:/src:ro" \
        -w /src \
        "$distro_image" \
        bash /src/packaging/linux/container-smoke.sh "$distro"
}

if [[ "$mode" == all || "$mode" == build ]]; then
    run_manylinux_build
fi
if [[ "$mode" == all || "$mode" == matrix ]]; then
    for distro in ubuntu debian fedora arch googlebook; do
        run_distro "$distro"
    done
fi
if [[ "$mode" == distro ]]; then
    run_distro "$single_distro"
fi
echo ">>> VERIFIED: manylinux_2_28 build/packages/distro matrix green"
