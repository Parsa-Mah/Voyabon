#!/usr/bin/env bash
# CLI gate for local and service-backed three-way merge previews (Phase 7.1).
set -euo pipefail

cli="$1"
service_bin="$2"
source_project="$3"

root="$(mktemp -d "${TMPDIR:-/tmp}/voyabon-merge-cli-XXXXXX")"
pid=""
cleanup() {
    if [ -n "$pid" ]; then
        kill "$pid" 2>/dev/null || true
        wait "$pid" 2>/dev/null || true
    fi
    rm -rf "$root"
}
trap cleanup EXIT

cp -r "$source_project" "$root/project"
mkdir -p "$root/state"
socket="$root/service.sock"

cat >"$root/base.json" <<'JSON'
{"name":"Spark","cost":1}
JSON
cat >"$root/local.json" <<'JSON'
{"name":"Sparkle","cost":1}
JSON
cat >"$root/local-conflict.json" <<'JSON'
{"name":"Local","cost":1}
JSON
cat >"$root/remote-conflict.json" <<'JSON'
{"name":"Remote","cost":1}
JSON

"$cli" merge "$root/project" --base "$root/base.json" --local "$root/local.json" \
    --remote "$root/base.json" >"$root/local-merge.json"
grep -q '"clean": true' "$root/local-merge.json"
grep -q '"valid": true' "$root/local-merge.json"

if "$cli" merge "$root/project" --base "$root/base.json" \
    --local "$root/local-conflict.json" --remote "$root/remote-conflict.json" \
    >"$root/local-conflict-out.json"; then
    echo "local merge with a conflict should exit non-zero" >&2
    exit 1
fi
grep -q '"clean": false' "$root/local-conflict-out.json"
grep -q '"path": "/name"' "$root/local-conflict-out.json"

"$cli" token create "$root/project" --name admin --role admin --state-dir "$root/state" \
    >"$root/token.json"
token="$(grep -o '"secret": "[^"]*"' "$root/token.json" | head -1 | cut -d'"' -f4)"
if [ -z "$token" ]; then
    echo "failed to create a token" >&2
    exit 1
fi

"$service_bin" "$root/project" --socket "$socket" --state-dir "$root/state" \
    >"$root/service.log" 2>&1 &
pid=$!
for _ in $(seq 1 100); do
    [ -S "$socket" ] && break
    sleep 0.05
done
if [ ! -S "$socket" ]; then
    echo "service socket did not appear" >&2
    cat "$root/service.log" >&2
    exit 1
fi

"$cli" merge "$root/project" --base "$root/base.json" --local "$root/local.json" \
    --path cards/spark.json --token "$token" --socket "$socket" >"$root/service-merge.json"
grep -q '"mode": "service"' "$root/service-merge.json"
grep -q '"clean": true' "$root/service-merge.json"
grep -q '"valid": true' "$root/service-merge.json"
grep -q '"etag":' "$root/service-merge.json"

echo "merge CLI gate PASS: local clean/conflict and service preview"
