---
name: card-design
description: Design or revise CardForge cards with role identity, cost/effect budgets, timing, triggered/continuous effects, priority/stack rules, DSL syntax, and schema-checked verification.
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
- `cost` is a whole number from 0 to 10 in the CardForge duel configuration.
- CardForge effects are the closed set `damage`, `heal`, `draw`, `trigger`, and `continuous`. Do
  not invent an effect kind without an engine change, a schema update, tests, and a decision-log
  entry.
- `damage` and `heal` take an integer `amount` and a `target` of `self` or `enemy`.
- `draw` takes an integer `amount`; it targets `self` or `enemy` (default `self`).
- Optional card `timing` is `sorcery` (default) or `instant`. Instant cards can be played while
  the stack is non-empty by the player who holds priority.
- `trigger` records are static abilities active while the card is in its controller's played pile.
  Events are `card_played`, `turn_start`, and `damage_taken`; optional `subject` is `self`
  (default), `enemy`, or `any`; nested effects are immediate `damage`/`heal`/`draw`.
- `continuous` records are static additive modifiers active from the played pile: `stat` is
  `damage`/`heal`/`draw`, `amount` is a non-zero signed integer, and optional target scope is
  `self`/`enemy`/`any` (default `any`).
- Immediate effects resolve in source order. Put setup effects before payoffs when order matters.
  A card's own trigger/continuous records do not apply to its own resolution (the card enters the
  played pile after its immediate batch). Triggered effects caused by a batch go on the stack
  after that batch; same-event triggers resolve active player first, then played-pile order and
  effect order. Continuous modifiers stack additively and clamp each final amount to [0, 1000000].
- Do not put presentation fields in `cards/*.dsl`. Art and template bindings belong in the optional
  `visual` object of the JSON card.

## DSL form

```text
card ember_lance
name Ember Lance
timing instant
cost 3
effect damage 4 to enemy
trigger damage_taken for self damage 1 to enemy
continuous damage +1 to enemy
```

Compile with `compile_project`, then run `check_project`. Editing the `.dsl` without compiling
leaves the canonical `.json` stale. If you edit JSON directly, keep the canonical two-space,
alphabetically sorted form and validate the whole project.

## Budget heuristic

CardForge's showcase economy is the baseline, not a universal law:

| Card | Cost | Effects | Rough rate |
|---|---:|---|---|
| Spark | 1 | 2 damage | 2.0 damage/mana |
| Fireball | 4 | 6 damage | 1.5 damage/mana |
| Mend | 2 | 5 heal | 2.5 heal/mana |
| Siphon | 3 | 2 damage + 2 heal + 1 draw | three small effects |
| Sacrifice | 0 | 5 self-damage + 1 draw | drawback-powered |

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
- Adding an effect kind, timing, or trigger event that the duel layer cannot interpret.
- Expecting a card's own `continuous` modifier to boost its own immediate damage/heal/draw.
- Putting a `sorcery` card into a response window where only `instant` timing is legal.
- Expecting automatic simulation to play a trigger/continuous-only card: the greedy policy scores
  declared immediate effects only, so pure static cards score 0 and are skipped (play them via
  explicit actions/replays or give them an immediate effect).
- Using zero-cost cards with no drawback.
- Forgetting to recompile after editing a `.dsl` source.
- Reporting a balance conclusion from a sample too small to distinguish signal from variance.
- Adding art/template ids to the DSL instead of the JSON `visual` object.

## Verify

- `check_project` passes.
- The card id is unique and the deck references still resolve.
- The effect payload matches the schema and the duel effect schema.
- If the card changes an existing one, the old id and deck references remain valid unless the change
  is explicitly a migration.
