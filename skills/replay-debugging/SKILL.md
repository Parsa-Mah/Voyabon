---
name: replay-debugging
description: Diagnose CardForge replay failures, checksum divergence, and suspicious matches by verifying logs, seeking ticks, comparing runs, and naming the first bad tick.
license: MIT
compatibility: Voyabon >= 1.0
allowed-tools: check_project run_simulation diagnose_replay get_project_schema
---

# Replay debugging

Use this skill when a match is non-deterministic, a checksum fails, a replay diverges from a
previous run, or a reported outcome cannot be reproduced.

## Read first

- `voyabon://docs/known-issues` for the current replay limitations.
- `voyabon://docs/architecture` for the replay/duel boundary.
- `references/diagnosis-flow.md` for the command sequence and report fields.

## What a replay contains

The current replay format is version 7 (`format_version: 7`). It records match setup, actions
(including explicit `pass` priority actions, play-action `target_id`, and the `alternative_cost`
marker for alternative-cost plays), checkpoints (including stack/priority state while the stack
is non-empty and per-player board/zone state), and per-tick state checksums, and serializes
64-bit `seed_hash` values as hex strings in `match_start` and state snapshots. Version 6, version
5, version 4, version 3, and version 2 logs remain readable (v6/v5/v4/v3 checksums verify; v2 has
no checksums, so it is readable without checksum verification); version 1 predates the mana
economy and is rejected. Newer vocabulary in an older declared version is rejected rather than
reinterpreted. Never reinterpret an old log as a newer format.

A replay log is evidence. Do not edit it, hand-craft a "fixed" log, or compare logs produced from
different project trees unless that is the experiment.

## Workflow

1. Reproduce from a clean checkout of the same project tree. Record the commit or file hashes.
2. Run `check_project` first. A project validation error is not a replay divergence.
3. Archive a fresh match with `voyabon archive <project> --log <log>`.
4. Verify the log:
   `voyabon replay-verify <log> --project <project> [--match <id>]`.
   The report names the first failing tick and the expected/actual checksum.
5. Seek to the tick before the failure:
   `voyabon replay <log> --project <project> --match <id> --to-tick <n>`.
   Inspect state, hands, mana, and the action at the boundary.
6. If two logs disagree, run
   `voyabon replay-diff <log-a> <log-b> --project <project> [--match-a <id>] [--match-b <id>]`.
   The first divergent tick is the smallest reproducible unit.
7. Compare the code path that can change state at that tick: effect order, target selection,
   draw/shuffle RNG, iteration order, or a recent data change.
8. Write a minimal regression test that fails at the same tick, then fix the cause.
9. Re-run the full determinism gate, not only the single match.

## What divergence usually means

- A code change altered action or effect ordering.
- A container was iterated in an order that depends on addresses or hash seeds.
- An RNG stream was consumed in a different order.
- A float or wall-clock value leaked into game state.
- Card/deck data changed, so the same seed produces a different legal action set.
- A checkpoint/tail seek read the wrong offset or accepted a stale checksum.

## Reporting

State:

- the exact log path and match id;
- the first divergent tick;
- the expected and actual checksum or state delta;
- the smallest code/data change that reproduces it;
- the regression test added;
- the gates re-run.

Do not report "flaky" without a tick and a reproduction. Do not "fix" a replay by disabling
checksum verification.

## Verify

- `replay-verify` is green on a fresh log.
- `replay-diff` shows no divergence between two runs of the same tree.
- The regression test fails before the fix and passes after it.
- The project still passes `check_project` and the determinism gate.
