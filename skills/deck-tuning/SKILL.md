---
name: deck-tuning
description: Tune CardForge decks using curve, redundancy, archetype, balance/matchup reports, sample size, and baseline comparison.
license: MIT
compatibility: Voyabon >= 1.0
allowed-tools: get_project_schema run_simulation check_project list_skills get_skill
---

# Deck tuning

Use this skill when a deck underperforms, when adding a card to a deck, or when interpreting a
balance or matchup report.

## Read first

- `voyabon://schema/deck` for the deck shape.
- `voyabon://docs/ai-context` for balance vocabulary and the feedback loop.
- `references/report-fields.md` for the fields emitted by `balance` and `matchup`.
- The current `decks/*.json`, `match_config.json`, and the card pool.

## Constraints

- A deck lists `card` ids with positive integer `quantity` values; every id must resolve in the
  same project.
- `decks/*.json` is the canonical deck format. Do not add fields the schema does not define.
- `match_config.json` chooses the two deck ids used by the default duel. Changing it changes the
  baseline for every later report.
- Balance conclusions are empirical. State the match count, orientation, seed policy, and whether
  the report is a baseline or a candidate.

## Workflow

1. Inspect the deck, the card pool, the mana curve, and the current matchup spread.
2. Write one hypothesis, for example: "the deck loses to fast damage because it has one cheap
   interaction card."
3. Make the smallest change that tests the hypothesis. Prefer one card/quantity change over a
   full rebuild.
4. Run `check_project` to catch reference and validation errors before simulating.
5. Run `run_simulation` or the balance/matchup commands with a sample large enough to be useful.
   Keep the seed policy and match count fixed across baseline and candidate.
6. Compare winners, reasons, deck win rates, average ticks, and per-card play/damage/heal/draw
   (plus entity/zone totals in report format v4; deck sideboards are optional `sideboard` entries
   loaded into each player's sideboard zone and are not part of the main-deck curve). Balance and
   replay effect totals are declared summaries: `condition`-nested effects count as potential
   damage/heal/draw even when the check is false, and `keyword` records add no declared totals.
   A change in `average_ticks_milli` often explains a change in timeout share.
7. If the result is ambiguous, run a larger sample or a matchup-only run before changing more
   cards.
8. Keep the candidate only if the improvement is consistent and the deck still has counterplay.

## Reading reports

- `all_ok`/`failed_matches`: a failed match invalidates the aggregate; fix the project first.
- `winners` and `reasons`: timeout-heavy results mean the decks are not closing games; look at
  damage output, curve, and max ticks before declaring one deck better.
- `players[].wins` and `players[].matches`: raw win counts; divide by matches and include the
  sample size.
- `cards[].plays`, `damage`, `heal`, `draw`, `entity_damage`, `entity_heal`, `destroy`, `exile`,
  `discard`: usage and output. A card with zero plays is either uncastable, redundant, or not being
  drawn.
- `cells[]` in a matchup report: row/column orientation, wins, timeouts, and average ticks. Check
  both orientations; seat order can matter.
- `matches_per_orientation` and `total_matches`: the denominator. Never report a rate without it.
- `baseline`/delta output: compare the same fields; do not mix a baseline from one seed policy with
  a candidate from another.

## Common mistakes

- Changing several cards at once and attributing the result to one of them.
- Treating a timeout as a win for the deck with more damage.
- Ignoring deck size or quantity limits.
- Reporting percentages from a sample too small to separate the candidate from variance.
- Tuning only the mirror match and calling the deck healthy.
- Editing a report by hand instead of regenerating it.

## Verify

- `check_project` passes.
- Every deck reference resolves.
- Baseline and candidate use the same match count, jobs, seed policy, and orientation.
- The summary includes the sample size and the concrete delta, not only a verdict.
