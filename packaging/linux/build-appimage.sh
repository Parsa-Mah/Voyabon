#!/usr/bin/env bash
# build-appimage.sh - build the Voyabon Linux AppImage from an install tree.
#
# The AppImage bundles the installed runtime (CLI, MCP, service, GUI), the
# CardForge showcase, docs/skills/evals, and a desktop entry + icon. The
# appimagetool release is pinned by URL and SHA256; it is downloaded into a
# cache directory and never committed.
#
# Usage:
#   packaging/linux/build-appimage.sh <install-prefix> <output-dir>
#
# Environment:
#   VOYABON_APPIMAGETOOL       path to a pre-downloaded appimagetool binary
#   VOYABON_APPIMAGETOOL_URL   override download URL (default pinned below)
#   VOYABON_APPIMAGETOOL_SHA256 override expected SHA256 (default pinned below)
#   VOYABON_APPIMAGETOOL_CACHE cache dir (default: ~/.cache/voyabon)
#   VOYABON_APPIMAGE_RUNTIME   path to a pre-downloaded type2-runtime binary
#   VOYABON_APPIMAGE_RUNTIME_URL / _SHA256  override the pinned runtime
#
# The install prefix is the result of `cmake --install <build> --prefix <dir>`
# (so it contains bin/, share/, etc.). Output is
# <output-dir>/Voyabon-<version>-<arch>.AppImage plus a .sha256 sidecar.
set -euo pipefail

if [ "$#" -ne 2 ]; then
    echo "usage: $0 <install-prefix> <output-dir>" >&2
    exit 2
fi

repo="$(cd "$(dirname "$0")/../.." && pwd)"
prefix="$(cd "$1" && pwd)"
output="$2"
mkdir -p "$output"
output="$(cd "$output" && pwd)"

version="$(sed -n 's/^project(voyabon VERSION \([^ ]*\).*/\1/p' "$repo/CMakeLists.txt" | head -n 1)"
if [ -z "$version" ]; then
    echo "error: could not determine the project version from CMakeLists.txt" >&2
    exit 1
fi
arch="${VOYABON_APPIMAGE_ARCH:-$(uname -m)}"
if [ "$arch" != "x86_64" ] && [ "$arch" != "aarch64" ]; then
    echo "error: unsupported AppImage architecture: $arch" >&2
    exit 1
fi

disabled="${VOYABON_APPIMAGE_DISABLED:-0}"
if [ "$disabled" = 1 ]; then
    echo "AppImage packaging disabled (VOYABON_APPIMAGE_DISABLED=1)"
    exit 0
fi

if [ ! -x "$prefix/bin/voyabon-gui" ] || [ ! -x "$prefix/bin/voyabon" ] || \
   [ ! -x "$prefix/bin/voyabon-player" ]; then
    echo "error: install prefix is missing voyabon-gui/voyabon/voyabon-player: $prefix" >&2
    exit 1
fi

cache="${VOYABON_APPIMAGETOOL_CACHE:-${XDG_CACHE_HOME:-$HOME/.cache}/voyabon}"
mkdir -p "$cache"

download_pinned() {
    local label="$1" url="$2" expected_sha="$3" dest="$4"
    if [ ! -f "$dest" ]; then
        echo ">>> Downloading $label"
        if command -v curl >/dev/null 2>&1; then
            curl -fsSL --retry 3 -o "$dest.download" "$url"
        elif command -v wget >/dev/null 2>&1; then
            wget -qO "$dest.download" "$url"
        else
            echo "error: curl or wget is required to download $label" >&2
            exit 1
        fi
        mv "$dest.download" "$dest"
    fi
    if [ -n "$expected_sha" ]; then
        local actual_sha
        actual_sha="$(sha256sum "$dest" | awk '{print $1}')"
        if [ "$actual_sha" != "$expected_sha" ]; then
            echo "error: $label SHA256 mismatch: got $actual_sha, expected $expected_sha" >&2
            rm -f "$dest"
            exit 1
        fi
    fi
}

tool="${VOYABON_APPIMAGETOOL:-}"
default_url="https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage"
default_sha="ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0"
runtime_url="https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64"
runtime_sha="2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d"
runtime="${VOYABON_APPIMAGE_RUNTIME:-}"
if [ -n "${VOYABON_APPIMAGE_RUNTIME_URL:-}" ] || [ -n "${VOYABON_APPIMAGE_RUNTIME_SHA256:-}" ]; then
    runtime_url="${VOYABON_APPIMAGE_RUNTIME_URL:-$runtime_url}"
    runtime_sha="${VOYABON_APPIMAGE_RUNTIME_SHA256:-}"
fi

# The pinned SHA256s are for x86_64; aarch64 packaging uses explicit
# VOYABON_APPIMAGETOOL/VOYABON_APPIMAGE_RUNTIME paths or matching overrides.
if [ "$arch" = "aarch64" ]; then
    url="${VOYABON_APPIMAGETOOL_URL:-https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-aarch64.AppImage}"
    expected_sha="${VOYABON_APPIMAGETOOL_SHA256:-}"
    runtime_url="${VOYABON_APPIMAGE_RUNTIME_URL:-https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-aarch64}"
    runtime_sha="${VOYABON_APPIMAGE_RUNTIME_SHA256:-}"
    if [ -z "$runtime_sha" ] && [ -z "$runtime" ]; then
        echo "error: set VOYABON_APPIMAGE_RUNTIME_SHA256 for an aarch64 runtime download" >&2
        exit 1
    fi
    if [ -z "$expected_sha" ] && [ -z "$tool" ]; then
        echo "error: set VOYABON_APPIMAGETOOL_SHA256 for an aarch64 appimagetool download" >&2
        exit 1
    fi
else
    url="${VOYABON_APPIMAGETOOL_URL:-$default_url}"
    expected_sha="${VOYABON_APPIMAGETOOL_SHA256:-$default_sha}"
fi

if [ -z "$tool" ]; then
    tool="$cache/appimagetool-$arch"
    download_pinned "appimagetool 1.9.1 ($arch)" "$url" "$expected_sha" "$tool"
fi
if [ ! -f "$tool" ]; then
    echo "error: appimagetool not found: $tool" >&2
    exit 1
fi
if [ -n "$expected_sha" ]; then
    actual_sha="$(sha256sum "$tool" | awk '{print $1}')"
    if [ "$actual_sha" != "$expected_sha" ]; then
        echo "error: appimagetool SHA256 mismatch: got $actual_sha, expected $expected_sha" >&2
        exit 1
    fi
fi
chmod +x "$tool"

if [ -z "$runtime" ]; then
    runtime="$cache/type2-runtime-$arch"
    download_pinned "AppImage type2 runtime ($arch)" "$runtime_url" "$runtime_sha" "$runtime"
fi
if [ ! -f "$runtime" ]; then
    echo "error: AppImage runtime not found: $runtime" >&2
    exit 1
fi
chmod +x "$runtime"

work="$(mktemp -d "${TMPDIR:-/tmp}/voyabon-appimage-XXXXXX")"
trap 'rm -rf "$work"' EXIT
appdir="$work/Voyabon.AppDir"
mkdir -p "$appdir/usr"
cp -a "$prefix/bin" "$prefix/share" "$appdir/usr/"
install -m 0644 "$repo/packaging/linux/org.voyabon.Voyabon.desktop" \
    "$appdir/org.voyabon.Voyabon.desktop"
install -m 0644 "$repo/packaging/linux/org.voyabon.Voyabon.svg" \
    "$appdir/org.voyabon.Voyabon.svg"
ln -s org.voyabon.Voyabon.svg "$appdir/.DirIcon"
install -m 0755 "$repo/packaging/linux/AppRun" "$appdir/AppRun"

# AppStream validation is best-effort: the metadata itself is versioned and
# XML validates in verify-manylinux.sh; some hosts do not ship appstreamcli.
if command -v appstreamcli >/dev/null 2>&1; then
    appstreamcli validate --no-net \
        "$appdir/usr/share/metainfo/org.voyabon.Voyabon.metainfo.xml" >/dev/null || {
        echo "error: AppStream metadata validation failed" >&2
        exit 1
    }
fi
if command -v desktop-file-validate >/dev/null 2>&1; then
    desktop-file-validate "$appdir/org.voyabon.Voyabon.desktop"
fi

out="$output/Voyabon-$version-$arch.AppImage"
rm -f "$out" "$out.sha256"
echo ">>> Building AppImage: $out"
# appimagetool itself ships as an AppImage; extract-and-run avoids requiring
# FUSE inside containers/CI as well as on minimal hosts. The pinned type2
# runtime is supplied explicitly so appimagetool does not fetch a moving
# "continuous" runtime. appimagetool's bundled mksquashfs defaults to zstd.
APPIMAGE_EXTRACT_AND_RUN=1 ARCH="$arch" "$tool" \
    --runtime-file "$runtime" --no-appstream "$appdir" "$out"
chmod +x "$out"
(cd "$output" && sha256sum "$(basename "$out")" > "$(basename "$out").sha256")
echo ">>> AppImage ready: $out"
