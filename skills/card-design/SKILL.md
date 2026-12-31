---
name: card-design
description: Design or revise CardForge cards with role identity, cost/effect budgets, board entities, targeting/zones, timing, triggered/continuous effects, conditions, alternative costs, keywords, priority/stack rules, DSL syntax, and schema-checked verification.
license: MIT
compatibility: Voyabon >= 1.0
allowed-tools: get_project_schema create_card add_effect compile_project check_project run_simulation
---

# Card design

Use this skill when creating a card, changing its cost or effects, or explaining why a card is
over- or under-powered.

## Read first

- `voyabon://schema/card` for the canonical card shape.
- `voyabon://docs/ai-context` for the design vocabulary and feedback loop.
- `references/cardforge-baseline.md` for the current showcase cards and their budgets.

## Hard constraints

- Card ids are stable, lowercase, and unique across `cards/`.
- `cost` is an integer >= 0; MCP `create_card` caps it at 1,000,000. The showcase CardForge
  `duel.json` has `mana_cap` 10, so costs above 10 are unplayable in the default showcase match.
- CardForge effects are the closed set `damage`, `heal`, `draw`, `destroy`, `exile`, `discard`,
  `trigger`, `continuous`, `condition`, and `keyword`. Do not invent an effect kind without an
  engine change, a schema update, tests, and a decision-log entry.
- Optional card `kind` is `spell` (default) or `entity`. `entity` cards require integer `health`
  in [1, 1000000]; they resolve their immediate effects and then enter their controller's board
  as card entities with that health. Spells resolve into the played pile. Entity cards stay on
  the board until destroyed/exiled; lethal damage moves them to their controller's graveyard.
- `damage` and `heal` take an integer `amount` and an optional `target`: `self`, `enemy`,
  `self_entity`, or `enemy_entity` (defaults: damage `enemy`, heal `self`). Entity targets select
  a card entity on the chosen board and require an explicit target when the card is played; if
  the entity is gone when the effect resolves, that effect fizzles.
- `draw` takes an integer `amount` and targets `self` or `enemy` (default `self`).
- `discard` takes an integer `amount` and targets `self` or `enemy` (default `enemy`); it
  discards that many cards from the target's hand, newest cards first, into their discard zone.
- `destroy` and `exile` take no amount and target `self_entity` or `enemy_entity` (default
  `enemy_entity`); they move a chosen board entity to its controller's graveyard or exile zone.
- A card's top-level immediate effects may not mix `self_entity` and `enemy_entity` targets. A
  card whose entity-targeting effect has no valid target entity is not a legal play.
- Optional card `timing` is `sorcery` (default) or `instant`. Instant cards can be played while
  the stack is non-empty by the player who holds priority.
- Optional card `alternative_cost` (`{type: "life"|"discard", amount: N}`; DSL `alt_cost life N`
  or `alt_cost discard N`) lets a card be paid with something other than mana. `life` requires HP
  strictly greater than `N` and pays `N` HP at play time (no `damage_taken` trigger); `discard`
  requires `N` other cards in hand and discards the newest `N` remaining cards. Legal actions
  expose mana then alternative modes; mana is preferred on ties.
- `trigger` records are static abilities active while the card is in its controller's played
  pile or on their board. Events are `card_played`, `turn_start`, and `damage_taken`; optional
  `subject` is `self` (default), `enemy`, or `any`; nested effects are immediate player-targeted
  `damage`/`heal`/`draw`.
- `continuous` records are static additive modifiers active from the played pile or board: `stat`
  is `damage`/`heal`/`draw`, `amount` is a non-zero signed integer, and optional target scope is
  `self`/`enemy`/`any` (default `any`). They modify player-targeted effects only.
- `condition` records wrap one or more immediate effects and evaluate a closed check when they
  resolve: `self_hp_at_most`/`enemy_hp_at_most` (value 0..1000000),
  `self_controls_entity`/`enemy_controls_entity` (no value), and
  `self_hand_at_least`/`enemy_hand_at_least` (value 0..1000000). A false check skips its nested
  effects; nested effects count toward per-card bounds and the card's single entity target scope.
- `keyword` records are static abilities: `ward N` (entity only; reduces incoming entity damage
  by N, floored at 0; destroy/exile ignore it), `hexproof` (entity only; opponent `enemy_entity`
  targeting skips/rejects it, your own `self_entity` effects can still target it), and
  `lifesteal` (any card; damage to the opponent player heals the controller by HP actually lost,
  capped at max HP). Duplicate keywords and ward/hexproof on spells are rejected.
- Immediate effects resolve in source order. Put setup effects before payoffs when order matters.
  A card's own trigger/continuous records do not apply to its own resolution (the card enters the
  played pile or board after its immediate batch). Triggered effects caused by a batch go on the
  stack after that batch; same-event triggers resolve active player first, then in-play order
  (played pile, then board) and effect order. Continuous modifiers stack additively and clamp
  each final player-targeted amount to [0, 1000000].
- Zones are per player: hand, deck, played (resolved spells), board (entity cards), graveyard
  (destroyed entities), exile, discard, and sideboard (loaded from a deck's optional
  `sideboard` array; never dealt into the opening hand). Strip presentation fields from
  `cards/*.dsl`; art/template bindings belong in the JSON `visual` object.

## DSL form

```text
card sentinel
name Sentinel
kind entity
health 3
cost 2
trigger turn_start for self damage 1 to enemy
```

```text
card ember_lance
name Ember Lance
timing instant
cost 3
effect damage 4 to enemy_entity
```

```text
card banish
name Banish
cost 2
effect exile enemy_entity
```

Other directives: `effect heal <n> to self_entity`; `effect discard <n> [to self|enemy]`;
`effect destroy self_entity|enemy_entity`; `continuous damage +1 to enemy`;
`condition enemy_hp_at_most 8 damage 2 to enemy`; `keyword ward 1`; `alt_cost life 2`.

Compile with `compile_project`, then run `check_project`. Editing the `.dsl` without compiling
leaves the canonical `.json` stale. If you edit JSON directly, keep the canonical two-space,
alphabetically sorted form and validate the whole project.

## Budget heuristic

CardForge's showcase economy is the baseline, not a universal law:

| Card | Cost | Effects | Rough rate |
|---|---:|---|---|
| Spark | 1 | 2 damage to enemy | 2.0 damage/mana |
| Fireball | 4 | 6 damage to enemy | 1.5 damage/mana |
| Mend | 2 | 5 heal to self | 2.5 heal/mana |
| Siphon | 3 | 2 damage + 2 heal + 1 draw | three small effects |
| Sentinel | 2 | entity health 3 + turn_start ping 1 | sticky board presence |
| Flame Lash | 1 | 2 damage to enemy entity | efficient entity removal |
| Sunder | 2 | destroy enemy entity | unconditional board removal |
| Banish | 2 | exile enemy entity | board removal into exile |
| Forbid | 1 | discard 1 from enemy | hand disruption |
| Reinforce | 1 | heal 2 to own entity | keeps a board entity alive |
| Ironclad | 3 | entity health 4 + `ward 1` | sticky board presence vs chip damage |
| Dusk Stalker | 2 | entity health 2 + `hexproof` + 1 damage | evasive board presence |
| Crimson Drain | 2 | 3 damage to enemy + `lifesteal` | damage that races |
| Execute | 2 | condition enemy HP <= 8: 5 damage | finisher with a setup condition |
| Rally | 2 (or discard 1) | condition own entity: draw 2 | board-dependent card flow |
| Reckless Blast | 4 (or pay 3 life) | 6 damage to enemy | alternative-cost burst |

Use these questions instead of a single power number:

1. What role does the card fill (aggro, support, control, finisher)?
2. What does it do when drawn late or when the player is behind?
3. Is the effect unconditional, or does it require a target/board state?
4. Does it replace itself (draw) or trade card advantage for tempo?
5. What is the expected counterplay, and is that counterplay available in the current card pool?

## Workflow

1. State the role, cost, effect budget, and intended counterplay before writing.
2. Read the card schema and the baseline reference.
3. Create the card with `create_card`; add effects one at a time with `add_effect`.
4. Run `check_project` with simulation enabled.
5. If the card is meant to affect balance, run `run_simulation` before and after and report the
   sample size, winners/reasons, and the delta. Do not claim a win-rate change from a handful of
   matches.
6. Record the intent in the change summary.

## Common mistakes

- Copying a cost/effect ratio from another game without checking CardForge's mana curve.
- Adding an effect kind, timing, kind, or trigger event that the duel layer cannot interpret.
- Forgetting `health` on an entity card, or adding `health` to a spell.
- Mixing `self_entity` and `enemy_entity` targets on one card, or expecting an entity-targeting
  card to be legal when no matching entity is on the board.
- Expecting a card's own `continuous` modifier to boost its own immediate damage/heal/draw.
- Putting a `sorcery` card into a response window where only `instant` timing is legal.
- Expecting automatic simulation to play a pure trigger/continuous spell: it scores 0 and is
  skipped. Entity cards score their board health, and entity-targeting effects score their
  effective target impact, so those are exercised automatically (play pure static spells via
  explicit actions/replays or give them an immediate effect). Conditional effects score only
  when their condition currently holds.
- Putting `ward` or `hexproof` on a spell, duplicating a keyword, or forgetting that `alt_cost
  life` cannot drop the player to 0 HP (requires HP > amount) or that `alt_cost discard` needs
  that many other cards in hand.
- Counting a conditional effect as guaranteed output: conditions are evaluated at resolution.
- Using zero-cost cards with no drawback.
- Forgetting to recompile after editing a `.dsl` source.
- Reporting a balance conclusion from a sample too small to distinguish signal from variance.
- Adding art/template ids to the DSL instead of the JSON `visual` object.

## Verify

- `check_project` passes.
- The card id is unique and the deck references still resolve.
- The effect payload matches the schema and the duel effect schema.
- If the card changes an existing one, the old id and deck references remain valid unless the
  change is explicitly a migration.
