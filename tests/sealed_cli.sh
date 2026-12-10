#!/usr/bin/env bash
# CLI gate for sealed-project diff/export and project-KEK rotation.
set -euo pipefail

cli="$1"
service_bin="$2"
source_project="$3"

root="$(mktemp -d "${TMPDIR:-/tmp}/voyabon-sealed-cli-XXXXXX")"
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

call() {
    "$cli" service call "$root/project" --method "$1" --token "$token" --socket "$socket" \
        --params "$2"
}

call vault.create '{"passphrase":"correct horse battery staple"}' >"$root/vault.json"
call object.write '{"path":"cards/cli.json","content":"{\"id\":\"cli\",\"name\":\"CLI\",\"cost\":1}"}' \
    >"$root/write1.json"
call object.write '{"path":"cards/cli.json","content":"{\"id\":\"cli\",\"name\":\"CLI 2\",\"cost\":2}"}' \
    >"$root/write2.json"
call object.view '{"path":"cards/cli.json"}' >"$root/view.json"
grep -q '"schema_kind": "card"' "$root/view.json"
grep -q '"diagnostics": \[\]' "$root/view.json"

"$cli" diff "$root/project" --token "$token" --socket "$socket" --path cards/cli.json \
    --format text >"$root/diff-object.txt"
grep -q '^+ .*"cost":2' "$root/diff-object.txt"
grep -q '^~ replace /cost' "$root/diff-object.txt"

call project.seal '{}' >"$root/seal.json"
grep -q '"sealed": true' "$root/seal.json"

"$cli" diff "$root/project" --token "$token" --socket "$socket" \
    --left cards/spark.json --right cards/mend.json --format text >"$root/diff-project.txt"
grep -q '^changed: true' "$root/diff-project.txt"

"$cli" export --plaintext "$root/project" --out "$root/exported" --token "$token" \
    --socket "$socket" >"$root/export-project.json"
grep -q '"exported":' "$root/export-project.json"
test -f "$root/exported/cards/spark.json"
if [ -e "$root/exported/assets/.cache" ]; then
    echo "export included assets/.cache" >&2
    exit 1
fi

"$cli" export --plaintext "$root/project" --out "$root/exported-objects" --token "$token" \
    --socket "$socket" --kind objects >"$root/export-objects.json"
grep -q '"exported":' "$root/export-objects.json"
test -f "$root/exported-objects/cards/cli.json"

call vault.rotateProject '{"passphrase":"correct horse battery staple"}' >"$root/rotate.json"
grep -q '"project_key_rotated": true' "$root/rotate.json"
grep -q '"recovery_created": true' "$root/rotate.json"

"$cli" export --plaintext "$root/project" --out "$root/exported-after" --token "$token" \
    --socket "$socket" >"$root/export-after.json"
grep -q '"exported":' "$root/export-after.json"
test -f "$root/exported-after/cards/spark.json"

echo "sealed CLI gate PASS: diff, export, rotation"
