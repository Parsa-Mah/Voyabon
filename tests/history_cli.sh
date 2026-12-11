#!/usr/bin/env bash
# voyabon-history-cli - Phase 7.3 audit-backed document history CLI gate.
#
# Exercises local mode against a fixture audit log: deterministic JSON, path and
# asset filtering, the etag chain, text output, an empty/missing log, and
# mutually exclusive targets. Service mode is covered by
# voyabon-document-history.
set -euo pipefail

cli="$1"
project="$2"

tmp="$(mktemp -d "${TMPDIR:-/tmp}/voyabon-history-XXXXXX")"
trap 'rm -rf "$tmp"' EXIT

audit="$tmp/audit.jsonl"
cat >"$audit" <<'EOF'
{"seq":1,"client":"cli","client_version":"1.0.0","token_id":"tok_a","token_name":"artist","token_role":"artist","method":"card.update","required_scopes":["write"],"decision":"allowed","outcome":"ok","error":"","params_hash":"0x1","approval_id":"","change":"update","document":"cards/spark.json","etag":"0xa"}
{"seq":2,"client":"cli","client_version":"1.0.0","token_id":"tok_b","token_name":"designer","token_role":"designer","method":"card.update","required_scopes":["write"],"decision":"pending","outcome":"pending","error":"","params_hash":"0x2","approval_id":"apr_2","change":"update","document":"cards/spark.json"}
{"seq":3,"client":"cli","client_version":"1.0.0","token_id":"tok_a","token_name":"artist","token_role":"artist","method":"asset.import","required_scopes":["write"],"decision":"allowed","outcome":"ok","error":"","params_hash":"0x3","approval_id":"","change":"import","asset":"tiny","document":"assets/images/tiny.png","etag":"0xb"}
{"seq":4,"client":"cli","client_version":"1.0.0","token_id":"tok_a","token_name":"artist","token_role":"artist","method":"card.list","required_scopes":["read"],"decision":"allowed","outcome":"ok","error":"","params_hash":"0x4","approval_id":""}
EOF

json_first="$("$cli" history "$project" --audit-log "$audit" --path cards/spark.json)"
json_second="$("$cli" history "$project" --audit-log "$audit" --path cards/spark.json)"
if [ "$json_first" != "$json_second" ]; then
    echo "error: history JSON output differs across runs" >&2
    exit 1
fi
printf '%s\n' "$json_first" | grep -q '"count": 2'
printf '%s\n' "$json_first" | grep -q '"change": "update"'
printf '%s\n' "$json_first" | grep -q '"previous_etag": "0xa"'
printf '%s\n' "$json_first" | grep -q '"approval_id": "apr_2"'
printf '%s\n' "$json_first" | grep -q '"mode": "local"'
printf '%s\n' "$json_first" | grep -q '"valid": true'

text_output="$("$cli" history "$project" --audit-log "$audit" --path cards/spark.json \
    --format text)"
printf '%s\n' "$text_output" | grep -q 'history target=cards/spark.json count=2'
printf '%s\n' "$text_output" | grep -q 'seq=2 change=update document=cards/spark.json'
printf '%s\n' "$text_output" | grep -q 'token=designer role=designer'

asset_output="$("$cli" history "$project" --audit-log "$audit" --asset tiny)"
printf '%s\n' "$asset_output" | grep -q '"count": 1'
printf '%s\n' "$asset_output" | grep -q '"asset": "tiny"'

missing_output="$("$cli" history "$project" --audit-log "$tmp/missing.jsonl" \
    --path cards/spark.json)"
printf '%s\n' "$missing_output" | grep -q '"count": 0'
printf '%s\n' "$missing_output" | grep -q '"present": false'

set +e
"$cli" history "$project" --audit-log "$audit" --path cards/spark.json --asset tiny \
    >"$tmp/conflict.out" 2>&1
conflict_status=$?
set -e
if [ "$conflict_status" -ne 2 ]; then
    echo "error: history accepted both --path and --asset (status $conflict_status)" >&2
    exit 1
fi

echo ">>> VERIFIED: document history CLI gate green"
