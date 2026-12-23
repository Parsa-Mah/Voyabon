# CardForge showcase baseline

These are the shipped cards in `projects/cardforge`, not a universal balance law. Read the current
files before citing this table.

| Id | Name | Cost | Kind | Effects |
|---|---|---:|---|---|
| `spark` | Spark | 1 | spell | 2 damage to enemy |
| `fireball` | Fireball | 4 | spell | 6 damage to enemy |
| `mend` | Mend | 2 | spell | 5 heal to self |
| `siphon` | Siphon | 3 | spell | 2 damage to enemy, 2 heal to self, 1 draw |
| `insight` | Insight | 1 | spell | 1 draw |
| `sword_attack` | Sword Attack | 2 | spell | 1 damage to enemy |
| `sacrifice` | Sacrifice | 0 | spell | 5 damage to self, 1 draw |
| `sentinel` | Sentinel | 2 | entity (health 3) | trigger `turn_start` self: 1 damage to enemy |
| `flame_lash` | Flame Lash | 1 | spell | 2 damage to enemy entity |
| `sunder` | Sunder | 2 | spell | destroy enemy entity |
| `banish` | Banish | 2 | spell | exile enemy entity |
| `forbid` | Forbid | 1 | spell | discard 1 from enemy |
| `reinforce` | Reinforce | 1 | spell | heal 2 to own entity |
| `ironclad` | Ironclad | 3 | entity (health 4) | keyword `ward 1` |
| `dusk_stalker` | Dusk Stalker | 2 | entity (health 2) | keyword `hexproof`, 1 damage to enemy |
| `crimson_drain` | Crimson Drain | 2 | spell | 3 damage to enemy, keyword `lifesteal` |
| `execute` | Execute | 2 | spell | condition `enemy_hp_at_most 8`: 5 damage to enemy |
| `rally` | Rally | 2 | spell | `alt_cost discard 1`; condition `self_controls_entity`: draw 2 |
| `reckless_blast` | Reckless Blast | 4 | spell | `alt_cost life 3`; 6 damage to enemy |

## What the table teaches

- Cheap cards set the tempo: Spark is the efficient damage rate; Fireball trades rate for a
  larger single hit.
- Mend shows that healing is priced below damage per point in this pool.
- Siphon packs three small effects; its value comes from flexibility, not raw numbers.
- Sacrifice shows a drawback-powered zero-cost card; the self-damage is the cost.
- Insight and Sacrifice provide card flow; a deck with no draw can run out of options.
- Sentinel shows board presence: an entity with health and a turn-start trigger active while it
  stays on the board.
- Flame Lash/Reinforce apply modest effects only when a valid board entity target exists;
  Sunder/Banish remove an enemy entity into graveyard/exile for more mana.
- Forbid attacks the hand and fills the discard zone; the showcase decks carry sideboards that
  load into each player's sideboard zone without being dealt.
- Ironclad and Dusk Stalker show defensive keywords (`ward` scales against repeated small hits;
  `hexproof` blanks opponent entity targeting). Crimson Drain shows `lifesteal` turning damage
  into a life swing.
- Execute and Rally make their payoff conditional (`enemy_hp_at_most`, `self_controls_entity`),
  so they are dead or weak when the condition is false; Reckless Blast trades 3 life for a
  cheaper 6-damage burst when mana is short.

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

The engine supports timing, triggered, and continuous abilities. Each `.dsl` file contains exactly
one `card` definition:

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
- Triggered abilities (`card_played`, `turn_start`, `damage_taken`) are active while their card
  is in its controller's played pile or on their board. Same-event triggers resolve active player
  first, then in-play (played then board) order and effect order; triggered effects caused by a
  batch wait until the batch finishes.
- Continuous modifiers are additive from the played pile or board, apply only to the
  controller's player-targeted effects/target scope, clamp each final amount to [0, 1000000],
  and do not modify the resolving card's own immediate effects.
- Value interactions by role and cost, not by adding unverified mechanics; run `check_project`
  and a balance/matchup comparison before claiming a power change.
- The deterministic greedy policy scores declared immediate effects plus entity board health and
  effective entity-target impacts. Pure trigger/continuous spells still score 0 and are skipped
  by automatic simulation (use explicit actions/replays); entity cards have positive board value.

## Board entities, targeting, and zones (P12.3, EV-145)

```text
card sentinel
name Sentinel
kind entity
health 3
cost 2
trigger turn_start for self damage 1 to enemy
```

```text
card flame_lash
name Flame Lash
cost 1
effect damage 2 to enemy_entity
```

```text
card banish
name Banish
cost 2
effect exile enemy_entity
```

- `kind entity` requires `health` in [1, 1000000]. An entity card resolves its immediate effects
  and enters its controller's `board` instead of `played`; its trigger/continuous records are
  active while it is in play.
- Entity-targeting effects (`damage`/`heal` with `self_entity`/`enemy_entity`, `destroy`,
  `exile`) need an explicit board-entity target chosen when the card is played. Legal actions
  enumerate one play action per valid target entity in board order; a card with no valid target
  is not legal. If the target is gone when the effect resolves, the effect fizzles. One card's
  top-level immediate effects may not mix `self_entity` and `enemy_entity` targets.
- Damage reduces entity health (0 -> graveyard); heal caps at the card's `health`; destroy moves
  the entity to its controller's graveyard; exile moves it to exile. `discard <n> [to self|enemy]`
  moves the newest cards of the target hand to its discard zone (default enemy).
- Zones are per player: `hand`, `deck`, `played` (resolved spells), `board` (entities),
  `graveyard`, `exile`, `discard`, and `sideboard` (from an optional deck `sideboard` array,
  loaded at match creation). Legacy states omit empty board/zone fields and replay logs bump to
  format version 6 for board/zone/target-id vocabulary (format 7 adds `alternative_cost`).
- The greedy policy plays entities (positive health value) and entity-targeting cards when a
  valid target exists; the deterministic tie-break includes the target instance id.


## Card expressiveness (P12.4, EV-146)

```text
card ironclad
name Ironclad
kind entity
health 4
cost 3
keyword ward 1
```

```text
card crimson_drain
name Crimson Drain
cost 2
effect damage 3 to enemy
keyword lifesteal
```

```text
card rally
name Rally
cost 2
alt_cost discard 1
condition self_controls_entity draw 2 to self
```

- `condition <check> [value] <effect...>` wraps an immediate effect and evaluates a closed check
  at resolution for the controller: `self_hp_at_most`, `enemy_hp_at_most` (value 0..1000000),
  `self_controls_entity`, `enemy_controls_entity` (no value), `self_hand_at_least`,
  `enemy_hand_at_least` (value 0..1000000). Nested effects count toward card bounds and the
  single entity target scope; declared summaries count them as potential output, and the greedy
  policy scores them only when the condition currently holds.
- `alt_cost life <n>|discard <n>` emits the card `alternative_cost` object. `life` needs HP > n
  and pays n HP at play (not damage); `discard` needs n other hand cards and moves the newest n
  to discard. Legal actions expose mana and alternative modes; mana is preferred on ties.
- `keyword ward <n>` (entity only) reduces incoming entity damage by n, floored at 0; destroy and
  exile ignore ward. `keyword hexproof` (entity only) removes the entity from opponent
  `enemy_entity` targets and rejects them with `invalid-target` (`reason: hexproof`); your own
  `self_entity` effects may still target it. `keyword lifesteal` (any card) heals the controller
  by HP actually lost when that card damages the opponent player (capped at max HP, including
  triggered effects); self-damage never heals. Duplicate keywords and ward/hexproof on spells
  are rejected.
- Replay logs bump to format version 7; alternative-cost play actions carry
  `"alternative_cost": true` (omitted for mana plays). Legacy card/state JSON and checksums are
  unchanged, and v2-v6 logs remain readable.
