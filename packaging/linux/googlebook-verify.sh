#!/usr/bin/env bash
# googlebook-verify.sh - verify the Voyabon packages in the Googlebook OS
# Terminal app's Debian Linux VM or a Debian userland container (P9.7).
#
# Usage:
#   packaging/linux/googlebook-verify.sh                 verify installed /usr package
#   packaging/linux/googlebook-verify.sh --tarball FILE  extract + verify a tarball
#   packaging/linux/googlebook-verify.sh --deb FILE      install + verify a .deb
#
# Options:
#   --project PATH    project to check (default: packaged CardForge)
#   -h, --help        show this help
#
# --deb uses dpkg with sudo when not root. The script reports environment
# details but can also run in a plain Debian 12 userland for smoke testing; it
# does not install anything from the network.
set -euo pipefail

usage() {
    sed -n '2,16p' "$0" | sed 's/^# \{0,1\}//'
}

mode=installed
artifact=""
project=""
while [ "$#" -gt 0 ]; do
    case "$1" in
        --tarball)
            if [ "$#" -lt 2 ]; then
                echo "error: --tarball needs a file" >&2
                exit 2
            fi
            mode=tarball
            artifact="$2"
            shift
            ;;
        --deb)
            if [ "$#" -lt 2 ]; then
                echo "error: --deb needs a file" >&2
                exit 2
            fi
            mode=deb
            artifact="$2"
            shift
            ;;
        --project)
            if [ "$#" -lt 2 ]; then
                echo "error: --project needs a path" >&2
                exit 2
            fi
            project="$2"
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            echo "error: unknown argument: $1" >&2
            usage >&2
            exit 2
            ;;
    esac
    shift
done

fail() {
    echo "error: $*" >&2
    exit 1
}

run_root() {
    if [ "$(id -u)" -eq 0 ]; then
        "$@"
    elif command -v sudo >/dev/null 2>&1; then
        sudo "$@"
    else
        fail "root or sudo is required for: $*"
    fi
}

work="${TMPDIR:-/tmp}/voyabon-googlebook-smoke"
home="${TMPDIR:-/tmp}/voyabon-googlebook-smoke-home"
rm -rf "$work" "$home"
mkdir -p "$work"
export HOME="$home"
mkdir -p "$HOME"

root=""
case "$mode" in
    installed)
        ;;
    tarball)
        [ -f "$artifact" ] || fail "tarball not found: $artifact"
        tar -xzf "$artifact" -C "$work"
        root="$(find "$work" -mindepth 1 -maxdepth 1 -type d -print -quit)"
        [ -n "$root" ] || fail "tarball has no top-level directory"
        ;;
    deb)
        [ -f "$artifact" ] || fail "deb not found: $artifact"
        echo ">>> Installing $artifact"
        run_root dpkg -i --path-include="/usr/share/doc/voyabon/*" "$artifact" >/dev/null
        ;;
esac

if [ -n "$root" ]; then
    bin="$root/usr/bin"
    docs="$root/usr/share/doc/voyabon"
    default_project="$root/usr/share/voyabon/projects/cardforge"
else
    bin="/usr/bin"
    docs="/usr/share/doc/voyabon"
    default_project="/usr/share/voyabon/projects/cardforge"
fi
project="${project:-$default_project}"

echo ">>> Voyabon Googlebook OS Terminal / Debian userland verification"
if [ -r /etc/os-release ]; then
    # shellcheck disable=SC1091
    . /etc/os-release
    echo "os: ${PRETTY_NAME:-unknown}"
fi
echo "arch: $(uname -m)"
if command -v ldd >/dev/null 2>&1; then
    echo "glibc: $(ldd --version | head -n 1)"
fi
echo "WAYLAND_DISPLAY=${WAYLAND_DISPLAY:-<unset>} DISPLAY=${DISPLAY:-<unset>}"
if [ -d /dev/dri ]; then
    echo "dri: $(ls /dev/dri | tr '\n' ' ')"
else
    echo "dri: none"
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
[ -d "$project" ] || fail "project not found: $project"

# The MCP server writes its default audit log relative to cwd.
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
echo ">>> VERIFIED: Googlebook OS Terminal userland smoke green"
