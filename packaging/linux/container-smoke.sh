#!/usr/bin/env bash
# container-smoke.sh - install/extract the manylinux packages inside one Linux
# distribution container and run the packaged smoke checks.
#
# Runs inside the container as root with the repository/artifacts mounted at
# /src (read-only). Invoked by verify-manylinux.sh; not meant to be run on the
# host directly.
#
# Usage:
#   packaging/linux/container-smoke.sh <mode>
# Modes: ubuntu | debian | fedora | arch | googlebook
set -euo pipefail

if [ "$#" -ne 1 ]; then
    echo "usage: $0 <ubuntu|debian|fedora|arch|googlebook>" >&2
    exit 2
fi
mode="$1"
pkgdir="${VOYABON_PACKAGE_DIR:-/src/build-presets/manylinux-release/_packages}"
export HOME=/tmp/voyabon-smoke-home
mkdir -p "$HOME"

fail() {
    echo "error: $*" >&2
    exit 1
}

# Runs the packaged binaries from a prefix that contains usr/bin and usr/share.
smoke_prefix() {
    local root="$1"   # prefix containing usr/bin, usr/share (empty for /usr system install)
    local bin project docs
    if [ -n "$root" ]; then
        bin="$root/usr/bin"
        project="$root/usr/share/voyabon/projects/cardforge"
        docs="$root/usr/share/doc/voyabon"
    else
        bin="/usr/bin"
        project="/usr/share/voyabon/projects/cardforge"
        docs="/usr/share/doc/voyabon"
    fi
    for exe in voyabon voyabon-mcp voyabon-service voyabon-gui voyabon-player; do
        [ -x "$bin/$exe" ] || fail "missing executable: $bin/$exe"
    done
    for doc in LICENSE THIRD_PARTY_NOTICES.md licenses/quickjs-ng.txt \
               licenses/libsodium.txt AIHelper.md documents/engine-design.md \
               documents/ai-context.md skills/card-design/SKILL.md \
               evals/cardforge-baseline.json; do
        [ -f "$docs/$doc" ] || fail "missing packaged doc: $docs/$doc"
    done
    [ -f "$root/usr/share/applications/org.voyabon.Voyabon.desktop" ] ||
        fail "missing desktop entry"
    [ -f "$root/usr/share/metainfo/org.voyabon.Voyabon.metainfo.xml" ] ||
        fail "missing AppStream metadata"
    [ -f "$root/usr/share/icons/hicolor/scalable/apps/org.voyabon.Voyabon.svg" ] ||
        fail "missing icon"

    # The repository mount is read-only; run from a writable temp directory
    # because the MCP server writes its default audit log relative to cwd.
    local work=/tmp/voyabon-smoke-work
    mkdir -p "$work"
    (
        cd "$work"
        "$bin/voyabon" --help >/dev/null
        "$bin/voyabon" check "$project" --no-compile | grep -q '"valid": true'
        "$bin/voyabon" skills validate --root "$docs/skills" | grep -q '"valid": true'
        "$bin/voyabon-service" --help >/dev/null
        "$bin/voyabon-mcp" </dev/null >/dev/null
        "$bin/voyabon-gui" --smoke "$project" >/dev/null
        rm -rf "$work/build"
        "$bin/voyabon" build "$project" --player "$bin/voyabon-player" \
            | grep -qF '"valid": true'
        "$work/build/cardforge/bin/voyabon-player" \
            "$work/build/cardforge" --smoke | grep -qF '"ok": true'
    )
    echo ">>> smoke OK ($bin)"
}

smoke_tarball() {
    local archive
    archive="$(find "$pkgdir" -maxdepth 1 -name 'voyabon-*.tar.gz' -print -quit)"
    [ -n "$archive" ] || fail "tarball not found in $pkgdir"
    local work=/tmp/voyabon-tarball
    rm -rf "$work"
    mkdir -p "$work"
    tar -xzf "$archive" -C "$work"
    local top
    top="$(find "$work" -mindepth 1 -maxdepth 1 -type d -print -quit)"
    [ -n "$top" ] || fail "tarball has no top-level directory"
    # The Linux package install prefix is /usr, so the archive contains usr/.
    smoke_prefix "$top"
}

smoke_deb() {
    local deb
    deb="$(find "$pkgdir" -maxdepth 1 -name 'voyabon_*.deb' -print -quit)"
    [ -n "$deb" ] || fail "deb not found in $pkgdir"
    # libc6 is installed in every target userland; failing on any other
    # dependency here is the intended package-dependency check (no network).
    # The Debian/Ubuntu container images exclude /usr/share/doc/* via dpkg cfg;
    # re-include Voyabon's docs so the packaged documentation is smoke-tested.
    dpkg -i --path-include="/usr/share/doc/voyabon/*" "$deb" >/dev/null
    smoke_prefix ""
}

smoke_rpm() {
    local rpm
    rpm="$(find "$pkgdir" -maxdepth 1 -name 'voyabon-*.rpm' -print -quit)"
    [ -n "$rpm" ] || fail "rpm not found in $pkgdir"
    rpm -i "$rpm"
    smoke_prefix ""
}

smoke_appimage() {
    local appimage
    appimage="$(find "$pkgdir" -maxdepth 1 -name 'Voyabon-*.AppImage' -print -quit)"
    [ -n "$appimage" ] || fail "AppImage not found in $pkgdir"
    (cd "$pkgdir" && sha256sum -c "$(basename "$appimage").sha256" >/dev/null)
    local work=/tmp/voyabon-appimage
    rm -rf "$work"
    mkdir -p "$work"
    # GitHub artifact downloads do not preserve executable bits, and /src is
    # mounted read-only; copy to the writable work dir and restore +x.
    cp "$appimage" "$work/Voyabon.AppImage"
    chmod +x "$work/Voyabon.AppImage"
    # Extract instead of FUSE-mounting: CI containers do not provide /dev/fuse.
    (cd "$work" && ./Voyabon.AppImage --appimage-extract >/dev/null)
    local root="$work/squashfs-root"
    [ -x "$root/AppRun" ] || fail "AppImage has no AppRun"
    "$root/AppRun" "$root/usr/share/voyabon/projects/cardforge" --smoke >/dev/null
    VOYABON_APPIMAGE_ENTRY=cli "$root/AppRun" check \
        "$root/usr/share/voyabon/projects/cardforge" --no-compile | grep -q '"valid": true'
    echo ">>> AppImage smoke OK"
}

case "$mode" in
    ubuntu)
        smoke_deb
        smoke_appimage
        ;;
    debian)
        smoke_deb
        smoke_tarball
        ;;
    googlebook)
        # The Googlebook OS Terminal app provides a Debian Linux VM; the
        # Debian 12 container (glibc 2.36) proxies its userland path. Test both
        # the tarball and the .deb.
        smoke_tarball
        smoke_deb
        ;;
    fedora)
        smoke_rpm
        smoke_tarball
        ;;
    arch)
        # Arch uses the portable tarball / AppImage rather than DEB/RPM.
        smoke_tarball
        smoke_appimage
        ;;
    *)
        fail "unknown distro mode: $mode"
        ;;
esac
echo ">>> VERIFIED: $mode package smoke green"
