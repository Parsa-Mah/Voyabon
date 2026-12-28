#!/usr/bin/env bash
# verify-install.sh - Q-05 install/package smoke test.
#
# Installs the build-tree targets into a temporary prefix, runs the installed
# CLI/MCP/GUI smoke checks, builds the TGZ package with CPack, and checks that
# the license bundle is present and no test-only dependency leaked in.
#
# Usage:
#   ./verify-install.sh [install-prefix]
#
# Environment:
#   BUILD_DIR   build directory (default: build)
#   CMAKE       cmake executable (default: cmake)
#   CPACK       cpack executable (default: cpack)
#
# The source project is never modified. The temporary prefix is removed on
# exit unless an explicit prefix was passed.
set -euo pipefail

cmake="${CMAKE:-cmake}"
cpack="${CPACK:-cpack}"
build="${BUILD_DIR:-build}"

if ! command -v "$cmake" >/dev/null 2>&1; then
    echo "error: cmake not found on PATH" >&2
    exit 1
fi
if ! command -v "$cpack" >/dev/null 2>&1; then
    echo "error: cpack not found on PATH" >&2
    exit 1
fi

# Always run from the repository root, regardless of caller's cwd.
cd "$(dirname "$0")"

echo ">>> Checking Git LFS assets"
"$cmake" -P cmake/verify-lfs.cmake

cleanup=0
if [ "$#" -gt 0 ]; then
    prefix="$1"
    rm -rf "$prefix"
    mkdir -p "$prefix"
else
    prefix="$(mktemp -d "${TMPDIR:-/tmp}/voyabon-install-XXXXXX")"
    cleanup=1
fi
trap 'if [ "$cleanup" -eq 1 ]; then rm -rf "$prefix"; fi' EXIT

# The installed-binary checks change directory; keep the prefix absolute.
prefix="$(cd "$prefix" && pwd)"

echo ">>> Building installable targets"
"$cmake" -B "$build" -G Ninja
"$cmake" --build "$build"

echo ">>> Installing to $prefix"
"$cmake" --install "$build" --prefix "$prefix"

project="$prefix/share/voyabon/projects/cardforge"
for binary in voyabon voyabon-mcp voyabon-service voyabon-gui voyabon-player; do
    test -x "$prefix/bin/$binary" || {
        echo "error: missing installed binary: $prefix/bin/$binary" >&2
        exit 1
    }
done
test -f "$prefix/share/doc/voyabon/LICENSE"
test -f "$prefix/share/doc/voyabon/THIRD_PARTY_NOTICES.md"
test -f "$prefix/share/doc/voyabon/licenses/sdl3.txt"
test -f "$prefix/share/doc/voyabon/licenses/quickjs-ng.txt"
test -f "$prefix/share/doc/voyabon/licenses/libsodium.txt"
test -f "$prefix/share/doc/voyabon/AIHelper.md"
test -f "$prefix/share/doc/voyabon/RELEASE_NOTES.md"
test -f "$prefix/share/doc/voyabon/CONTRIBUTING.md"
test -f "$prefix/share/doc/voyabon/SECURITY.md"
test -f "$prefix/share/doc/voyabon/SUPPORT.md"
test -f "$prefix/share/doc/voyabon/documents/engine-design.md"
test -f "$prefix/share/doc/voyabon/documents/images/v1.0.0-play.png"
test -f "$prefix/share/doc/voyabon/documents/ai-context.md"
test -f "$prefix/share/doc/voyabon/skills/card-design/SKILL.md"
test -f "$prefix/share/doc/voyabon/evals/cardforge-baseline.json"
test ! -d "$prefix/include"
test ! -d "$prefix/lib"

echo ">>> Running installed binaries"
"$prefix/bin/voyabon" --help >/dev/null
"$prefix/bin/voyabon" check "$project" --no-compile >/dev/null
"$prefix/bin/voyabon" skills validate --root "$prefix/share/doc/voyabon/skills" \
    | grep -q '"valid": true'
(cd /tmp && "$prefix/bin/voyabon" skills validate --project "$project") \
    | grep -q '"total": 5'
"$prefix/bin/voyabon" eval run "$prefix/share/doc/voyabon/evals/cardforge-baseline.json" \
    --transcripts "$prefix/share/doc/voyabon/evals/transcripts" \
    --project "$project" \
    --skills-root "$prefix/share/doc/voyabon/skills" \
    | grep -q '"held_out_ok": true'
"$prefix/bin/voyabon-service" --help >/dev/null
"$prefix/bin/voyabon" code sdk --format js | grep -q 'voyabon.card.list = function'
"$prefix/bin/voyabon" code search "$project" --query card.list --kinds methods \
    | grep -q '"name": "card.list"'
"$prefix/bin/voyabon-gui" --smoke "$project" >/dev/null
"$prefix/bin/voyabon-mcp" </dev/null >/dev/null
player_work="$prefix/player-work"
mkdir -p "$player_work"
(cd "$player_work" && "$prefix/bin/voyabon" build "$project" >/dev/null)
player_package="$player_work/build/cardforge"
test -f "$player_package/build-manifest.json"
grep -q '"format_version": 1' "$player_package/build-manifest.json"
"$player_package/bin/voyabon-player" "$player_package" --smoke | grep -q '"ok": true'

echo ">>> Modern MCP HTTP discover (installed service)"
state_dir="$prefix/state"
service_socket="$prefix/service.sock"
"$prefix/bin/voyabon-service" "$project" \
    --socket "$service_socket" \
    --state-dir "$state_dir" \
    --mcp-http 127.0.0.1:0 \
    --mcp-docs-root "$prefix/share/doc/voyabon" \
    --mcp-examples "$project" \
    >"$prefix/service.json" 2>"$prefix/service.err" &
service_pid=$!
for _ in $(seq 1 100); do
    [ -s "$prefix/service.json" ] && break
    sleep 0.1
done
if [ ! -s "$prefix/service.json" ]; then
    echo "error: installed service did not start" >&2
    cat "$prefix/service.err" >&2
    kill "$service_pid" 2>/dev/null || true
    exit 1
fi
"$prefix/bin/voyabon" token create "$project" --name install-read --scopes read \
    --state-dir "$state_dir" >"$prefix/install-token.json"
python3 - "$prefix/service.json" "$prefix/install-token.json" <<'PY'
import json
import sys
import urllib.request

info = json.load(open(sys.argv[1]))
endpoint = info.get("mcp_http_endpoint", "")
if not endpoint:
    raise SystemExit("error: service did not report an MCP HTTP endpoint")
meta = {
    "io.modelcontextprotocol/protocolVersion": "2026-07-28",
    "io.modelcontextprotocol/clientCapabilities": {},
}
def post(method, params, name=None, token=None):
    body = {"jsonrpc": "2.0", "id": 1, "method": method, "params": {**params, "_meta": meta}}
    headers = {
        "Content-Type": "application/json",
        "Accept": "application/json",
        "MCP-Protocol-Version": "2026-07-28",
        "Mcp-Method": method,
    }
    if name:
        headers["Mcp-Name"] = name
    if token:
        headers["Authorization"] = f"Bearer {token}"
    request = urllib.request.Request(
        endpoint, data=json.dumps(body).encode(), headers=headers, method="POST"
    )
    with urllib.request.urlopen(request, timeout=10) as response:
        return json.loads(response.read())

payload = post("server/discover", {})
result = payload.get("result", {})
if result.get("resultType") != "complete":
    raise SystemExit(f"error: unexpected discover result: {payload}")
if "2026-07-28" not in result.get("supportedVersions", []):
    raise SystemExit(f"error: modern version missing from discover: {payload}")
print("modern MCP discover OK:", result.get("supportedVersions"))

token = json.load(open(sys.argv[2]))["token"]["secret"]
docs = post("resources/read", {"uri": "voyabon://docs/architecture"},
            "voyabon://docs/architecture", token)
contents = docs.get("result", {}).get("contents", [])
if not contents or not contents[0].get("text"):
    raise SystemExit(f"error: installed docs resource read failed: {docs}")
print("installed docs resource OK:", len(contents[0]["text"]), "bytes")

skill = post("resources/read", {"uri": "voyabon://skills/card-design"},
             "voyabon://skills/card-design", token)
contents = skill.get("result", {}).get("contents", [])
if not contents or "Card design" not in contents[0].get("text", ""):
    raise SystemExit(f"error: installed skill resource read failed: {skill}")
print("installed skill resource OK:", len(contents[0]["text"]), "bytes")

skills = post("tools/call", {"name": "list_skills", "arguments": {}},
              "list_skills", token)
structured = skills.get("result", {}).get("structuredContent", {})
if structured.get("total") != 5:
    raise SystemExit(f"error: installed list_skills failed: {skills}")
print("installed list_skills OK:", structured.get("total"))
PY
kill "$service_pid" 2>/dev/null || true
wait "$service_pid" 2>/dev/null || true

echo ">>> Packaging with CPack"
package_dir="$prefix/packages"
rm -rf "$package_dir"
"$cpack" --config "$build/CPackConfig.cmake" -G TGZ -B "$package_dir" >/dev/null
archive="$(find "$package_dir" -maxdepth 1 -name '*.tar.gz' -print -quit)"
test -n "$archive"
test -f "$archive.sha256"
(cd "$package_dir" && sha256sum -c ./*.sha256 >/dev/null)

listing="$(tar -tzf "$archive")"
grep -q '/bin/voyabon$' <<<"$listing"
grep -q '/bin/voyabon-mcp$' <<<"$listing"
grep -q '/bin/voyabon-service$' <<<"$listing"
grep -q '/bin/voyabon-gui$' <<<"$listing"
grep -q '/bin/voyabon-player$' <<<"$listing"
grep -q '/THIRD_PARTY_NOTICES.md$' <<<"$listing"
grep -q '/licenses/dear-imgui.txt$' <<<"$listing"
grep -q '/licenses/quickjs-ng.txt$' <<<"$listing"
grep -q '/licenses/libsodium.txt$' <<<"$listing"
grep -q '/AIHelper.md$' <<<"$listing"
grep -q '/RELEASE_NOTES.md$' <<<"$listing"
grep -q '/CONTRIBUTING.md$' <<<"$listing"
grep -q '/SECURITY.md$' <<<"$listing"
grep -q '/SUPPORT.md$' <<<"$listing"
grep -q '/documents/engine-design.md$' <<<"$listing"
grep -q '/documents/images/v1.0.0-play.png$' <<<"$listing"
grep -q '/documents/ai-context.md$' <<<"$listing"
grep -q '/skills/card-design/SKILL.md$' <<<"$listing"
grep -q '/evals/cardforge-baseline.json$' <<<"$listing"
if grep -qE 'gtest|gmock' <<<"$listing"; then
    echo "error: test-only dependency leaked into the package" >&2
    exit 1
fi

echo ">>> VERIFIED: install + package green ($archive)"
