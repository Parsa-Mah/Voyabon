#!/usr/bin/env bash
# Regenerates the committed M8.2 render2d shader artifacts (Section C).
#
# The toolchain is pinned in documents/2d-renderer.md section 14.0:
#   SDL_shadercross commit 2397ead46af80e99ee859d07738b06075d93f930
#   (archive SHA256 f4264ecdde501f082e01a6bdaad910251643b93b8f695f948be04d167733e839)
#
# The CLI needs SDL3, SPIRV-Cross, DXC (DXIL), and libvkd3d-utils (DXBC) at
# generation time only; none of them is a runtime dependency of the project.
# Point SHADERCROSS at the built CLI or put `shadercross` on PATH, then run from
# anywhere:
#   SHADERCROSS=/path/to/shadercross ./src/render2d/shaders/generate.sh
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
cd "$here"

shadercross_bin="${SHADERCROSS:-shadercross}"
if ! command -v "$shadercross_bin" >/dev/null 2>&1; then
    echo "error: shadercross CLI not found (set SHADERCROSS=/path/to/shadercross)" >&2
    exit 1
fi

mkdir -p compiled

compile() {
    local source="$1"
    local destination_format="$2"
    local stage="$3"
    local extension="$4"
    local output="compiled/${source%.hlsl}.${extension}"
    "$shadercross_bin" "$source" \
        -s HLSL -d "$destination_format" -t "$stage" -e main -o "$output"
    if [ "$extension" = "msl" ]; then
        # Shadercross leaves blank lines at EOF; keep committed text artifacts tidy.
        awk 'BEGIN { blanks = 0 }
             /^[[:space:]]*$/ { blanks++; next }
             { while (blanks > 0) { print ""; blanks-- } print }' "$output" > "${output}.tmp"
        mv "${output}.tmp" "$output"
    fi
}

for shader in sprite.vert sprite.frag masked.frag lit.frag composite.vert composite.frag; do
    case "$shader" in
        *.vert) stage="vertex" ;;
        *.frag) stage="fragment" ;;
    esac
    compile "${shader}.hlsl" SPIRV "$stage" spv
    compile "${shader}.hlsl" DXBC "$stage" dxbc
    compile "${shader}.hlsl" DXIL "$stage" dxil
    compile "${shader}.hlsl" MSL "$stage" msl
done

sha256sum \
    composite.frag.hlsl composite.vert.hlsl lit.frag.hlsl masked.frag.hlsl \
    sprite.frag.hlsl sprite.vert.hlsl \
    compiled/composite.frag.dxbc compiled/composite.frag.dxil \
    compiled/composite.frag.msl compiled/composite.frag.spv \
    compiled/composite.vert.dxbc compiled/composite.vert.dxil \
    compiled/composite.vert.msl compiled/composite.vert.spv \
    compiled/lit.frag.dxbc compiled/lit.frag.dxil \
    compiled/lit.frag.msl compiled/lit.frag.spv \
    compiled/masked.frag.dxbc compiled/masked.frag.dxil \
    compiled/masked.frag.msl compiled/masked.frag.spv \
    compiled/sprite.frag.dxbc compiled/sprite.frag.dxil \
    compiled/sprite.frag.msl compiled/sprite.frag.spv \
    compiled/sprite.vert.dxbc compiled/sprite.vert.dxil \
    compiled/sprite.vert.msl compiled/sprite.vert.spv \
    > shaders.hashes

echo "render2d shader artifacts regenerated; hashes in src/render2d/shaders/shaders.hashes"
