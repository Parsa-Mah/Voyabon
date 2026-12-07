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
