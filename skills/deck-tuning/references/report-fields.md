# Balance and matchup report fields

Reports are deterministic JSON. Read the current report from `voyabon balance` or
`voyabon matchup`; do not rely on a remembered shape.

## Balance report

| Field | Meaning |
|---|---|
| `format_version` | Report format version. |
| `project`, `version` | Project identity. |
| `matches` | Requested sample size (`jobs` is host-dependent scheduling metadata and is omitted from deterministic reports; legacy reports may contain it and readers accept it). |
| `failed_matches` | Matches that did not complete. Any non-zero value invalidates the aggregate. |
| `all_ok` | Convenience flag for a clean run. |
| `winners` | Winner -> match count. `timeout` is not a deck win. |
| `reasons` | End reason -> match count, for example `max_ticks`. |
| `players` | Per-seat deck, matches, wins, damage, heal, draw, `entity_damage`, `entity_heal`, `destroy`, `exile`, `discard` (format v4; older reports omit new fields, defaulting to zero). Effect totals are declared summaries: condition-nested effects count as potential output even when false; keyword records add no totals. |
| `cards` | Per-card plays, damage, heal, draw, `entity_damage`, `entity_heal`, `destroy`, `exile`, `discard` (declared summaries, including condition-nested potential). |
| `total_actions`, `total_ticks` | Work done by the sample. |
| `average_ticks_milli` | Average match length in ticks, scaled by 1000. |
| `summary` | Human-readable one-line summary. |

## Matchup report

| Field | Meaning |
|---|---|
| `decks`, `deck_matches`, `deck_wins` | Deck list and aggregate records. |
| `matches_per_orientation` | Matches per row/column orientation. |
| `total_matches` | Denominator for every rate. |
| `cells` | Row/column deck, wins, timeouts, average ticks. |
| `failed_matches`, `all_ok` | Validity of the sample. |
| `summary` | One-line deck win rates. |

## How to compare a candidate

1. Use the same match count, jobs, seed policy, and orientation for baseline and candidate.
2. Compare `all_ok`, then `winners`, `reasons`, and `players[].wins` before looking at card stats.
   The current balance report format is v4; deck analysis is v2 and includes `entity_cards`,
   `entity_health`, `entity_damage`, `entity_heal`, `destroy`, `exile`, and `discard`.
3. Compare `average_ticks_milli`; a large change can turn wins into timeouts.
4. Compare the per-card `plays`/`damage`/`heal`/`draw` to see whether the intended card was used.
5. Report the delta and the sample size. Do not report a rate without the denominator.
6. If the sample is small, say so and run a larger one before recommending a permanent change.

## Sample-size discipline

A match count is not a significance test. Use enough matches that the result is stable across a
second run with the same policy, and prefer a baseline/candidate pair over a comparison to memory.
The current report does not claim statistical confidence; treat close rates as unresolved.
