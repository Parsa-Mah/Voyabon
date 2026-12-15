#!/usr/bin/env bash
# CLI gate for malformed-input handling: replay/eval/balance parsers must
# return structured JSON errors with a nonzero exit instead of aborting.
set -euo pipefail

cli="$1"
project="$2"

tmp="$(mktemp -d "${TMPDIR:-/tmp}/voyabon-cli-errors-XXXXXX")"
trap 'rm -rf "$tmp"' EXIT

run_expect_error() {
    local name="$1"
    shift
    set +e
    "$@" >"$tmp/$name.out" 2>&1
    local status=$?
    set -e
    if [ "$status" -eq 0 ] || [ "$status" -ge 128 ]; then
        echo "error: $name exited with unexpected status $status" >&2
        cat "$tmp/$name.out" >&2
        exit 1
    fi
    if [ "$status" -ne 1 ]; then
        echo "error: $name returned status $status instead of structured error status 1" >&2
        cat "$tmp/$name.out" >&2
        exit 1
    fi
}

cat >"$tmp/bad-replay.jsonl" <<'EOF'
{"type":"match_start","format_version":3,"match_id":"bad","match_index":"oops","seed_hash":1}
EOF
run_expect_error replay "$cli" replay-verify "$tmp/bad-replay.jsonl" --project "$project"
grep -q '"valid": false' "$tmp/replay.out"
grep -q '"field": "match_index"' "$tmp/replay.out"
grep -q '"code": "invalid-type"' "$tmp/replay.out"

cat >"$tmp/bad-suite.json" <<'EOF'
{"format_version":"1","name":"bad","tasks":[]}
EOF
run_expect_error eval "$cli" eval list "$tmp/bad-suite.json"
grep -q '"valid": false' "$tmp/eval.out"
grep -q '"code": "eval-suite-invalid"' "$tmp/eval.out"
grep -q 'format_version' "$tmp/eval.out"

cat >"$tmp/bad-baseline.json" <<'EOF'
{"format_version":"two"}
EOF
run_expect_error balance "$cli" balance "$project" --matches 1 --baseline "$tmp/bad-baseline.json"
grep -q '"valid": false' "$tmp/balance.out"
grep -q '"code": "invalid-report"' "$tmp/balance.out"
grep -q '"field": "format_version"' "$tmp/balance.out"

echo "CLI malformed-input gate PASS: structured errors, no aborts"
