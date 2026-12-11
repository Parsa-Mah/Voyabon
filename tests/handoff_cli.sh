#!/usr/bin/env bash
# voyabon-handoff-cli - Phase 7.4 role handoff CLI gate.
#
# Creates two role tokens, starts a service, and drives the handoff lifecycle
# through the CLI: create -> mine/list -> accept -> complete, plus history
# linkage, terminal-state errors, and argument validation.
set -euo pipefail

cli="$1"
service_bin="$2"
source_project="$3"

root="$(mktemp -d "${TMPDIR:-/tmp}/voyabon-handoff-cli-XXXXXX")"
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

create_token() {
    local name="$1"
    local role="$2"
    "$cli" token create "$root/project" --name "$name" --role "$role" \
        --state-dir "$root/state" >"$root/token-$name.json"
    grep -o '"secret": "[^"]*"' "$root/token-$name.json" | head -1 | cut -d'"' -f4
}

artist_token="$(create_token artist artist)"
designer_token="$(create_token designer designer)"
admin_token="$(create_token admin admin)"
if [ -z "$artist_token" ] || [ -z "$designer_token" ] || [ -z "$admin_token" ]; then
    echo "failed to create tokens" >&2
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

handoff() {
    local token="$1"
    shift
    "$cli" handoff "$@" --token "$token" --socket "$socket"
}

created="$(handoff "$artist_token" create "$root/project" --kind card --id spark \
    --to-role designer --note 'review the art')"
printf '%s\n' "$created" | grep -q '"state": "pending"'
printf '%s\n' "$created" | grep -q '"to_role": "designer"'
printf '%s\n' "$created" | grep -q '"document": "cards/spark.json"'
printf '%s\n' "$created" | grep -q '"valid": true'
id="$(printf '%s\n' "$created" | grep -o '"id": "hnd_[0-9]*"' | head -1 | cut -d'"' -f4)"
if [ -z "$id" ]; then
    echo "failed to read the handoff id" >&2
    exit 1
fi

list_first="$(handoff "$designer_token" list "$root/project" --mine --state pending)"
list_second="$(handoff "$designer_token" list "$root/project" --mine --state pending)"
if [ "$list_first" != "$list_second" ]; then
    echo "error: handoff list output differs across runs" >&2
    exit 1
fi
printf '%s\n' "$list_first" | grep -q '"count": 1'
printf '%s\n' "$list_first" | grep -q "\"id\": \"$id\""
printf '%s\n' "$list_first" | grep -q '"mine": true'

not_mine="$(handoff "$artist_token" list "$root/project" --mine)"
printf '%s\n' "$not_mine" | grep -q '"count": 0'

accepted="$(handoff "$designer_token" accept "$root/project" "$id" --note 'taking it')"
printf '%s\n' "$accepted" | grep -q '"state": "accepted"'
printf '%s\n' "$accepted" | grep -q '"accept_note": "taking it"'

completed="$(handoff "$designer_token" complete "$root/project" "$id" --note 'done')"
printf '%s\n' "$completed" | grep -q '"state": "completed"'
printf '%s\n' "$completed" | grep -q '"close_note": "done"'

history="$("$cli" service call "$root/project" --method project.history --token "$admin_token" \
    --socket "$socket" --params '{"path":"cards/spark.json"}')"
printf '%s\n' "$history" | grep -q '"change": "handoff"'
printf '%s\n' "$history" | grep -q "\"handoff_id\": \"$id\""
printf '%s\n' "$history" | grep -q '"method": "handoff.complete"'

set +e
handoff "$designer_token" accept "$root/project" "$id" >"$root/repeat.json" 2>&1
repeat_status=$?
set -e
if [ "$repeat_status" -ne 1 ]; then
    echo "error: accepting a completed handoff returned status $repeat_status" >&2
    exit 1
fi
grep -q '"service_code": "handoff-state"' "$root/repeat.json"

set +e
"$cli" handoff create "$root/project" --kind card --id spark >"$root/invalid.out" 2>&1
invalid_status=$?
set -e
if [ "$invalid_status" -ne 2 ]; then
    echo "error: handoff create without --to-role returned status $invalid_status" >&2
    exit 1
fi

echo ">>> VERIFIED: handoff CLI gate green"
