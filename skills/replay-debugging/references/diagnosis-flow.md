# Replay diagnosis flow

## Commands

```sh
# Archive one match.
voyabon archive <project> --log <log.jsonl>

# Verify per-tick checksums.
voyabon replay-verify <log.jsonl> --project <project> [--match <id>]

# Seek to a tick.
voyabon replay <log.jsonl> --project <project> --match <id> --to-tick <tick>

# Compare two logs and find the first divergent tick.
voyabon replay-diff <log-a.jsonl> <log-b.jsonl> --project <project> \
  [--match-a <id>] [--match-b <id>]
```

The MCP `diagnose_replay` tool wraps the same service operations for an agent session.

## Report fields to look for

- `ok` / `valid`: whether verification passed.
- `format_version`: replay format (current `7`; versions 6/5/4/3 carry per-tick checksums; version 2 remains readable without checksum verification; v5 adds `pass` actions and stack/priority state; v6 adds board/zone state fields and `target_id`; v7 adds the `alternative_cost` play-action marker).
- `match_id`: the match under test.
- `first_divergent_tick` / `tick`: the smallest reproducible boundary.
- `expected_checksum` / `actual_checksum`: the state mismatch.
- `checkpoints`: verified or divergent checkpoint positions.
- `message`: a structured diagnosis when available.

## Triage order

1. Project validity (`check_project`).
2. Log format version and match id resolution.
3. Checksum failure at the first divergent tick.
4. State at the tick before, and the action at the tick.
5. Code/data change that can alter ordering, RNG consumption, or legal actions.
6. Minimal regression test.

## Do not

- Edit the log to make verification pass.
- Disable checksum verification.
- Compare logs from different project revisions without recording the difference.
- Call a failure "flaky" without a tick and a reproduction.
