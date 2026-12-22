# CardForge showcase baseline

These are the shipped cards in `projects/cardforge`, not a universal balance law. Read the current
files before citing this table.

| Id | Name | Cost | Effects |
|---|---|---:|---|
| `spark` | Spark | 1 | 2 damage to enemy |
| `fireball` | Fireball | 4 | 6 damage to enemy |
| `mend` | Mend | 2 | 5 heal to self |
| `siphon` | Siphon | 3 | 2 damage to enemy, 2 heal to self, 1 draw |
| `insight` | Insight | 1 | 1 draw |
| `sword_attack` | Sword Attack | 2 | 1 damage to enemy |
| `sacrifice` | Sacrifice | 0 | 5 damage to self, 1 draw |

## What the table teaches

- Cheap cards set the tempo: Spark is the efficient damage rate; Fireball trades rate for a
  larger single hit.
- Mend shows that healing is priced below damage per point in this pool.
- Siphon packs three small effects; its value comes from flexibility, not raw numbers.
- Sacrifice shows a drawback-powered zero-cost card; the self-damage is the cost.
- Insight and Sacrifice provide card flow; a deck with no draw can run out of options.

## Questions before changing a rate

1. Does the change make one card strictly better than another card at the same cost?
2. Does it create an unstoppable early curve or a mandatory auto-include?
3. Does it improve a deck that is already winning, or the archetype that needs help?
4. Is the counterplay still available at the same cost?
5. Did `check_project` and a balance/matchup run confirm the intent?

## DSL equivalent

```text
card ember_lance
name Ember Lance
cost 3
effect damage 4 to enemy
```

Compile after editing the source; the JSON is the canonical runtime artifact.

## Interaction model (P12.2, EV-144)

The baseline cards are all sorcery-timed immediate effects. The engine now also supports
interaction cards. Each `.dsl` file contains exactly one `card` definition:

```text
card swift_bolt
name Swift Bolt
timing instant
cost 1
effect damage 2 to enemy
```

```text
card thorn_aura
name Thorn Aura
cost 2
trigger damage_taken for self damage 1 to enemy
continuous damage +1 to enemy
```

- `timing instant` cards may be played while the stack is non-empty by the player holding
  priority; `sorcery` (default) cards are main-phase only.
- Triggered abilities (`card_played`, `turn_start`, `damage_taken`) are active only while their
  card is in its controller's `played` pile. Same-event triggers resolve active player first, then
  played-pile order and effect order; triggered effects caused by a batch wait until the batch
  finishes.
- Continuous modifiers are additive from the `played` pile, apply only to the controller's
  matching effects/target scope, clamp each final amount to `[0, 1000000]`, and do not modify
  the resolving card's own immediate effects.
- Value interactions by role and cost, not by adding unverified mechanics; run `check_project`
  and a balance/matchup comparison before claiming a power change.
- The deterministic greedy policy scores declared immediate effects only; pure trigger/continuous
  cards score 0 and are skipped by automatic simulation (they remain legal via explicit actions
  and replays). Give a card an immediate effect if it should be exercised automatically.
