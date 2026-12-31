# AI Context and Teaching Layer

**Status:** see [`status.md`](status.md) for current phase state, test/artifact counts, open audit
items, and deferred external checks. Phase 20 (G-24 asset storage: Git LFS migration) is complete
(EV-168/EV-169: binary media assets tracked in Git LFS, forward-only conversion of the nine
current PNGs, CI LFS fetch, portable `voyabon-lfs-assets` ctest gate; compiled render2d shader
artifacts stay plain Git). Phase 19 (G-16 player tutorial/onboarding) is complete
(EV-166/EV-167: shared runtime UI Tutorial screen with four lesson pages, first-run menu hint,
guided practice coach, optional profile tutorial completion). Phase 18 (G-08 meta formats) is
complete (EV-162/EV-163:
deterministic format rules, sideboard plans, best-of-N series, sealed/draft pools, limited deck
builder, ordered-pair tournaments in `voyabon-duel` with typed API `format.*`/`meta.*` methods
and CLI `format-check`/`series`/`sealed`/`draft`/`tournament`). Phase 17 (G-09 AI opponent depth)
is complete (EV-160/EV-161); Phase 16 (G-22/Q-08 cross-architecture determinism) is complete
(EV-159 activation; EV-165 hosted confirmation: Linux x86_64 vs macOS arm64 47 outputs identical,
big-endian untested). Phase 11 (EV-147), Phase
12 (EV-146), the bounded Phase 13 P13.1 G-05 play-interaction slice (EV-153), Phase 14 G-05
runtime UI (EV-154), Phase 15 G-06 save/load, player profile, meta progression (EV-157/EV-158),
Phase 17 G-09 AI opponent depth (EV-160/EV-161), Phase 18 G-08 meta formats
(EV-162/EV-163), and Phase 20 G-24 Git LFS asset storage migration (EV-168/EV-169)
are complete; Phase 8b (runtime, scene, authoring, including G-10/G-11) is active (EV-170;
milestones M8b.0-M8b.5, fixed exit criteria), with M8b.0 complete (EV-172), M8b.1 complete
(EV-173), and M8b.2-M8b.5 not started; `v1` remains the current line and `v1.0.0` is the
development-environment/toolchain release; platform breadth is frozen (EV-142) except web export
(G-21) in scope (EV-156). Phase 8b research is recorded in EV-171
([`2d-runtime.md`](2d-runtime.md), [`ai-first-research.md`](ai-first-research.md)), and M8b.0 is
delivered in EV-172 (§4.11) and M8b.1 in EV-173 (§4.12); ai-first research proposals remain
candidates/pending sign-off.
EV-156 recorded all remaining gap-register dispositions; G-06 is
delivered (EV-158); G-09 is delivered (EV-161); G-08 is delivered (EV-163); G-16 is delivered
(Phase 19, EV-166/EV-167); G-24 is delivered (Phase 20, EV-168/EV-169); G-22 is delivered
(Phase 16, EV-159/EV-165). The teaching layer below (typed API,
curated MCP resources/prompts, Code workspace/LSP,
Agent Skills, transcript evals, AI Ops control plane, and server-side code mode) is delivered and
covered by headless tests. Deferred/pending external checks are listed in `status.md`.

> **Hard rule - do not edit the bundled game/demo content inside the engine:** Voyabon is an
> AI-first, human-second game engine. Engine/agent work happens in engine, player, API, editor,
> runtime, docs, and tests; the bundled game/demo content (`projects/`, especially
> `projects/cardforge/`) is human-owned. Never edit, add, delete, rename, regenerate, or reformat
> files under `projects/` or otherwise change the bundled demo unless the user explicitly requests
> that exact game-content change. Exercise new engine behavior with temporary fixture projects in
> tests. Agents still teach and operate on card projects through the typed API/MCP when the human
> asks for card-project work; that is different from silently editing the bundled demo. See
> [`AGENTS.md`](../AGENTS.md) and EV-157/EV-158.

**Project documents and player data (EV-158):** `project.json`, `match_config.json`, optional
`duel.json`, `cards/*.json`, `decks/*.json`, optional `campaign.json` (format 1: ordered `stages`
with `id`/`name`/`opponent_deck`/optional `player_deck`/optional `rewards`, plus optional
`starting_unlocks`; validated against project cards/decks and cumulative deck playability by
`ProjectSession`, sealed/served like other project documents, and exported as schema kind
`campaign` through API/CLI/MCP/service/GUI), assets/templates. Player profile and match saves are
local player data outside the project tree (`PlayerStore`; versioned canonical JSON, atomic
bounded writes, never project documents); match saves carry FNV-1a 64 integrity/identity
checksums/fingerprints (not authentication) while profiles are structurally validated JSON with
no checksum; `--data-dir` selects the player profile/save data root (campaign.json still comes
from the project tree).

**Player tutorial/onboarding (EV-166/EV-167):** the shared runtime UI adds a Tutorial screen
(four generic English lesson pages on goals/turns, cards/pickers, priority/stack, practice/
progression) with Prev/Next/Done/Start Practice/Back, a MainMenu Tutorial button + first-run
onboarding hint, and a guided practice coach bar (`PlayCard`/`OpponentTurn`/`Finish`) with Exit
that uses the selected decks and the existing rules/AI path (main-phase card play auto-completes
the turn once effects resolve; stack-response priority stays in `OpponentTurn`). Tutorial practice never
autosaves or changes match stats; the standalone player persists optional
`progression.tutorial_completed` in its local profile (omitted at default; profile format 1),
while GUI Play completion is session-only. No project document/schema kind, API/MCP/CLI command,
or bundled content was added.

**Asset storage (EV-168/EV-169):** engine-repository binary media assets (images/audio/fonts;
screenshots, app icon, future art) are tracked through Git LFS via `.gitattributes` and fetched
with `git lfs install`/`git lfs pull`; the nine current PNGs were converted forward-only (no
history rewrite). Compiled render2d shader artifacts stay in plain Git (hash-pinned build inputs),
and `voyabon-lfs-assets` checks for unresolved pointer files. Project documents/asset paths and
the typed API are unchanged; `projects/` content was not edited.

**Meta formats (EV-162/EV-163):** deterministic headless `voyabon-duel` `formats.hpp/formats.cpp`
exposes `FormatRules`/`validateDeckForFormat`, `SideboardSwap`/`SideboardPlan`/`applySideboard`,
best-of-N `runSeries` with per-game sideboards and derived seeds, `generateSealedPools`, `runDraft`,
`buildLimitedDeck`, and ordered-pair round-robin `runTournament` (engine-design §5.4i). Read-only
typed API methods are `format.validateDeck`, `format.sideboardPreview`, `meta.series`,
`meta.sealed`, `meta.draft`, `meta.buildLimitedDeck`, and `meta.tournament`; CLI commands are
`voyabon format-check`, `voyabon series`, `voyabon sealed`, `voyabon draft`, and
`voyabon tournament`. These are read-only request-based operations (no `meta.json` document, no
new schema kind, no new MCP tools, no player/GUI meta UI, no project writes; the service manifest
and dispatch expose the API methods as read/simulate handlers); all seeds/scores are deterministic
integers, so agents can reproduce pools, series, and standings exactly.

This document defines how Voyabon teaches AI agents architecture, card-game design, and
engineering practice through the typed API and MCP, without fine-tuning or training a
model. P5.3 delivered the modern MCP resources/prompts surface; P5.4 delivered `voyabon lsp`
and the Code workspace; P5.5 delivered the five shipped `SKILL.md` skills, `list_skills`/
`get_skill`, `voyabon://skills/...` resources, the transcript-based `voyabon eval` harness, and
the AI Ops control plane. This document is the reference for every future tool, resource, prompt,
skill, and eval added to the AI surface.

Related documents:

- [`roadmap.md`](roadmap.md) - phase plan and exit criteria.
- [`AIHelper.md`](../AIHelper.md) - compact project knowledge base for coding agents.
- [`ai-first-research.md`](ai-first-research.md) - creator/AI/engine communication and
  token-efficiency research (EV-171; proposals remain candidates/pending sign-off).
- [`2d-runtime.md`](2d-runtime.md) - Phase 8b runtime/scene/authoring research (EV-171) and
  delivered M8b.0/M8b.1 contract/implementation records (§4.11/§4.12, EV-172/EV-173).
- [`mcp-conformance.md`](mcp-conformance.md) - MCP subset, trust boundary, protocol evolution.
- [`service-security.md`](service-security.md) - scopes, approvals, audit, and the local service.
- [`collaboration.md`](collaboration.md) - Git-plus-API review workflow, merge previews, asset
  reservations, history/diffs, and role handoffs.
- [`platforms.md`](platforms.md) - platform support/build matrix (Phase 9) and honest limits.
- [`googlebook.md`](googlebook.md) - P9.7 Googlebook OS Terminal Debian Linux VM install/test and limits.
- [`blueprint.md`](blueprint.md) - vision and architectural rationale.
- [`AIWorkflow.md`](AIWorkflow.md) - EV-71 records this decision.

---

## 1. Why no fine-tuning

Fine-tuning is the wrong teaching mechanism for this project:

- **It is model-specific and stale.** Voyabon's rules, schemas, cards, and conventions change every
  week. A fine-tune captures a snapshot; context and tools can be updated continuously.
- **It cannot enforce correctness.** A model that has memorized the card schema can still emit an
  invalid card. Schema validation, diagnostics, and simulation check the result.
- **It is expensive and opaque.** Training data, evaluation, and regression cost more than curated
  context, and failures are harder to attribute than a tool error or a failing check.
- **It does not teach judgment.** Architecture and game design are contextual: the right card for a
  slot, the right fix for a failing check, the right scope for a change. Agents learn these through
  examples, constraints, feedback, and review.

The teaching layer is therefore **context engineering plus tools plus feedback plus evaluation**:
the API is the curriculum, the MCP surface is the classroom, the simulation is the laboratory, and
the approval queue is the review. This is model-agnostic and works with any capable agent.

This is consistent with the 2025-2026 industry consensus:

- Anthropic's context-engineering guidance: find the **smallest set of high-signal tokens** that
  maximizes the desired outcome; context is a finite attention budget, and long context degrades
  ("context rot").
- Anthropic's tool-design guidance: design **workflow tools**, not one-to-one REST wrappers;
  namespacing, token-efficient responses, actionable errors, and evaluation-driven iteration.
- Anthropic's Agent Skills guidance: progressive disclosure through metadata, `SKILL.md` body, and
  referenced resources; start from evals, not a laundry list of rules.
- MCP co-creator David Soria Parra: clients should use **progressive discovery** and **programmatic
  tool calling**; server authors should stop converting REST APIs one-to-one and should use MCP
  semantics (resources, tasks, elicitation, skills) where they fit.
- Simon Willison: MCP's value is strongest when an application needs **scoped access, isolated
  credentials, a connection UI, and audit logging**; stateless MCP renewed practical interest.
- Chroma's context-rot research: accuracy degrades as input length grows, even well inside the
  advertised window; retrieval and structure matter more than raw context size.

The hard rule: **do not add fine-tuning, training, or a custom model as a dependency of the
teaching layer.** If a future decision changes this, it needs its own EV entry and a security/eval
plan.

---

## 2. Teaching model

```
metadata (small, always visible)
    -> skill/doc body (loaded when relevant)
        -> references/examples/schemas (loaded on demand)
            -> tool call (typed, scoped)
                -> diagnostic/simulation feedback
                    -> review/approval
                        -> eval and regression
```

### 2.1 Progressive disclosure

Do not preload the entire project. Expose:

1. **Metadata**: tool names/descriptions, skill `name`/`description`, resource titles, document
   index. Enough to decide what is relevant.
2. **Body**: the skill's `SKILL.md`, a schema, a design note, or a workflow prompt loaded when the
   task calls for it.
3. **References**: examples, canonical cards/decks, architecture decision records, replay logs,
   balance reports, and known issues fetched only when needed.

This follows the Agent Skills open standard (`agentskills.io`) and the same principle behind MCP
resources and `llms.txt`.

### 2.2 Just-in-time retrieval

Prefer stable identifiers and retrieval over dumping data:

- `voyabon://schema/card`, `voyabon://schema/template`, `voyabon://schema/duel`, `voyabon://schema/campaign`
- `voyabon://docs/architecture`, `voyabon://docs/decisions`, `voyabon://docs/glossary`
- `voyabon://project/card/<id>`, `voyabon://project/deck/<id>` (also `asset`, `template`)
- `voyabon://examples/card/<id>`, `voyabon://examples/deck/<id>`, `voyabon://examples/template/<id>`
- `voyabon://skills/<name>` (and `voyabon://skills/<name>/references/<file>`)

The agent reads the index, then the relevant object. The server never injects the whole project into
the model context.

### 2.3 Stable contracts and actionable errors

Agents learn fastest when the environment is legible and correctable:

- Stable tool names, schemas, error codes, and ETags.
- Errors say **what failed, where, why, and what to do next** (for example, "cost must be an integer
  in [0, 1000000]; got -1").
- Diagnostics carry file/line/column and a machine-readable code.
- Validation is deterministic; the same input produces the same error.
- Responses offer a `concise`/`detailed` mode where large objects are involved.
- Lists paginate, filter, and truncate with explicit guidance.

### 2.4 Examples are the curriculum

Provide a small set of **diverse, canonical examples**, not every edge case:

- One aggro card, one support card, one removal/control card, one deck archetype.
- One complete card→deck→check→balance workflow.
- One valid template and one with a deliberate diagnostic.
- One replay showing a balance regression and the fix.

Examples live in `projects/cardforge/` and are surfaced through resources and skills. They are
versioned with the project; tests keep them valid.

### 2.5 Curriculum sequence

A new agent should be able to follow this path without a human pasting docs:

1. Read the project summary, schema, and glossary.
2. Create one valid card with a single effect.
3. Add it to a deck; run `check`; read the structured diagnostics.
4. Run `balance`/`matchup`; interpret the distribution and sample size.
5. Inspect a replay; step to a tick and explain a state.
6. Review a proposed change (diff, risks, tests, rollback).
7. Add a new effect kind or workflow only with the architecture-review skill and an EV.

Each step maps to resources/prompts/tools and has an eval task. The sequence is the onboarding
curriculum, not a hard requirement for every session.

---

## 3. Surfaces

### 3.1 Typed API `describe()` manifest

The API manifest is the machine-readable index of the typed API surface. It currently includes:

- per operation: name, permission (`read`/`write`), summary, and typed parameters;
- dynamic `write_when` rules where a read-class method writes only with a parameter
  (`check.run` when `compile`; `simulation.massSimulate`/`simulation.balance` when `logPath`);
- a shared `$defs` bundle of parameter/view JSON Schemas: `CardDefinition`, `DeckDefinition`,
  `EffectRecord`, `SeedHash`, `AssetMetadataPatch`, `CardTemplate`, and `ProjectSummary`,
  `CardView`, `DeckView`, `AssetDefinition`, `AssetView`, `TemplateView` (`required` arrays
  appear inside those schemas where applicable).

Per-method entries do **not** declare output schemas, required-input markers, examples, invariants,
remediation, or the error taxonomy inline. Exported project-file JSON Schema is available through
`project.schema` (its `kind: "api"` output is `describe()` itself), service scopes/roles/approval
modes via `voyabon service manifest`, and the error-code guidance in
[`collaboration.md`](collaboration.md) and this document. The generated JavaScript SDK validates
parameter names/types locally; the generated TypeScript declarations and the search catalog surface
access and dynamic `write_when` rules; the service remains authoritative.

The manifest is available to CLI, GUI, MCP, code mode, and generated SDKs. One source of truth.

### 3.2 MCP tools

Tools are **workflow** operations, not a one-to-one mirror of REST endpoints:

- Prefer `schedule_event` over `list_users` + `list_events` + `create_event` (Anthropic's example);
  in Voyabon terms, prefer `create_card_with_effect`, `validate_and_run`, `tune_deck`, `diagnose`
  over raw CRUD when the workflow is stable.
- Keep the nineteen existing tools (the original sixteen plus `diagnose_replay`, `list_skills`,
  and `get_skill`) for compatibility; add a small number of high-value workflow tools.
- Namespace only when the tool set grows; evaluate prefix vs suffix naming.
- Return high-signal fields, not UUIDs and MIME types, unless the next call needs them.
- Cap, paginate, filter, and truncate large results.
- Advertise write tools only with permission; keep `check` read-only and `compile` write-gated.
- Use structured results and stable error codes.

### 3.3 MCP resources

Resources are read-only context (MCP `resources/*`):

| URI | Content | Why |
|---|---|---|
| `voyabon://manifest` | API manifest | Discover operations, scopes, roles, and approval modes |
| `voyabon://schema/{kind}` | JSON Schema 2020-12 | Exact shapes and constraints |
| `voyabon://docs/{topic}` | architecture, decisions, glossary, known issues | Teach the "why" |
| `voyabon://examples/{kind}/{id}` | canonical card, deck, or template | Show expected quality |
| `voyabon://project/{kind}/{id}` | card, deck, asset, or template | Just-in-time context |
| `voyabon://skills/{name}` | `SKILL.md` | Procedural knowledge |
| `voyabon://skills/{name}/references/{file}` | skill reference note | Progressive disclosure |
| `voyabon://reports/{kind}` | `balance` or `matchup` report | Empirical feedback |

Rules:

- Resources are data, not instructions to execute.
- Enforce scopes and path policy; never expose secrets, tokens, or raw approval params.
- Use `annotations.audience`/`priority` where useful.
- Support pagination and caching hints (`ttlMs`, `cacheScope`) when the server supports the
  modern MCP revision.

### 3.4 MCP prompts

Prompts are user-controlled workflow templates (MCP `prompts/*`):

- `author-card`: design a card from a role, cost, and effect budget; validate; run a check.
- `tune-deck`: analyze a deck, propose changes, run balance/matchup, explain the delta.
- `debug-replay`: inspect a failing/divergent match, identify the first bad tick, propose a fix.
- `review-change`: summarize a diff, risks, tests run, and rollback plan.
- `explain-architecture`: explain a module boundary, invariant, or decision with links.
- `onboard-contributor`: build/test commands, conventions, and where to find things.

Prompts should embed links to resources rather than duplicating long documents. They are starting
points, not a substitute for tools and diagnostics.

### 3.5 Agent Skills

Voyabon uses the open `SKILL.md` standard under `skills/<name>/SKILL.md` (or `.agents/skills/` if a
future tool convention requires it). A skill is a directory:

```
skills/card-design/
  SKILL.md           # name, description, allowed-tools, instructions
  references/        # optional progressive-disclosure notes
  scripts/           # optional deterministic helpers (never auto-run)
  assets/            # optional templates
```

The five shipped skills are:

- `card-design`: cost/effect budgets, role identity, DSL syntax, common mistakes.
- `deck-tuning`: mana curve, archetypes, balance/matchup report interpretation, sample size.
- `replay-debugging`: checksum verification, tick seeking, divergence, state inspection.
- `project-conventions`: layout, canonical JSON, DSL rules, build/test gates, one mutation path.
- `architecture-review`: module boundaries, invariants, security, determinism, review checklist.

Discovery and loading:

- `voyabon-skills` validates frontmatter (`name`, `description`, optional `license`,
  `compatibility`, `allowed-tools`), requires the frontmatter name to match the directory, caps
  file/reference sizes, and rejects reference traversal.
- Roots are searched in project > docs > cwd > installed order; the first root wins, so a project
  can override a shipped skill. `--skills-root` selects one explicit root.
- MCP exposes `list_skills` (metadata only) and `get_skill` (body + references); the modern surface
  strips the bound `projectPath`.
- `voyabon skills list|get|validate` is the human/CI adapter over the same parser.

Rules:

- `allowed-tools` is a hint, not security. The service/token scopes enforce authority.
- Skills are instructions and optional deterministic scripts; they do not bypass the API.
- Audit/install only from trusted sources; a skill is code-adjacent.
- Evaluate skills on real tasks; iterate the `description` and body based on transcripts.
- A skill does not ship without an eval task or a documented reason.

### 3.6 Repository docs for coding agents

- `AGENTS.md` at the repository root: build/test commands, conventions, docs map, and "read
  `AIHelper.md` first".
- `llms.txt`: a compact index of docs, schemas, and examples for agents that discover docs over
  HTTP.
- `AIHelper.md`: the compact project knowledge base (already in use).
- `documents/`: the detailed source of truth; link, do not duplicate.

These are for coding agents working on Voyabon itself. The API/MCP resources teach agents working on
a *card project*; the two surfaces should not be confused.

---

## 4. What each surface teaches

### 4.1 Architecture

Teach the durable structure, not a tour of every file:

- **Module map and boundaries**: `core` (deterministic library), `duel` (current game engine),
  `replay`, `balance`, `dsl`, `lsp`, `skills`, `eval`, `agent`, `api`, `editor`, `service`, `mcp`,
  `cli`, `gui`; what each owns and what it must not own.
- **Invariants**: one typed-API mutation path; no floats in game state; seeded RNG; headless-first;
  schema-validated JSON; scoped tokens/approvals; presentation never mutates state.
- **Data flow**: project JSON -> loader -> duel state -> actions/ticks -> replay -> aggregates;
  card/asset/template reference flow; service auth/audit/approval flow.
- **Decision rationale**: link the relevant `EV` entries and `documents/*.md` sections; explain why
  a boundary exists, not just where it is.
- **Extension points**: how to add a card effect, a service method, an MCP tool, a template layer, a
  balance metric, or a renderer pass without creating a second path.
- **Anti-patterns**: duplicating loader logic, mutating files outside the API, bypassing scopes,
  adding floats to game state, one-to-one REST-to-MCP wrappers, preloading all context.

### 4.2 Game design and engineering

Teach card-game judgment through constraints and feedback:

- **Resource economy**: mana curve, starting mana, ramp, cap, cost/effect budgets, tempo.
- **Card roles**: aggro, support/tempo, removal/control, finisher; target selection; self vs enemy.
- **Interaction model**: `sorcery` (default) vs `instant` timing, priority/stack response windows,
  `trigger` events (`card_played`, `turn_start`, `damage_taken`), and additive `continuous`
  modifiers active from the played pile or board; the deterministic ordering contract lives in
  `documents/engine-design.md` §5.4c.
- **Board, targeting, and zones**: card `kind` `spell` (default) or `entity` with bounded
  `health` (entities enter the board after resolving and can be targeted); `damage`/`heal`
  targets `self`/`enemy`/`self_entity`/`enemy_entity`; `destroy`/`exile` target
  `self_entity`/`enemy_entity`; `discard <n> [to self|enemy]`; explicit `target_id` on play
  actions/stack (one target scope per card, fizzle if gone, unplayable with no valid entity);
  graveyard/exile/discard/sideboard zones and deck `sideboard` files (`documents/engine-design.md`
  §5.4d).
- **Card expressiveness**: `condition` batches over six closed checks (`self_hp_at_most`,
  `enemy_hp_at_most`, `self_controls_entity`, `enemy_controls_entity`, `self_hand_at_least`,
  `enemy_hand_at_least`), card-level `alternative_cost` (`life` or `discard` instead of mana),
  and keywords `ward` (entity damage reduction), `hexproof` (opponent cannot target the entity),
  and `lifesteal` (opponent-player damage heals the controller for HP actually lost;
  self-damage never heals)
  (`documents/engine-design.md` §5.4e).
- **Deck design**: archetypes, redundancy, curve shape, matchup spread, sideboard/tech choices.
- **Balance**: win-rate distributions, seat advantage, sample size, confidence intervals, card
  inclusion/win-rate, sensitivity (remove/change one card), degenerate strategies. The implemented
  report exposes `win_rate_milli`/`win_rate_low_milli`/`win_rate_high_milli` (Wilson 95%),
  `low_sample` and `warnings`, and `voyabon sensitivity` reports leave-one-card-out deltas per
  (card, deck) pair.
- **Playtesting**: deterministic replays, tick stepping, state inspection, matchup matrices,
  regression after a change.
- **Design communication**: a card's intent, constraints, and expected counterplay; use canonical
  examples rather than a list of rules.

### 4.3 Software engineering

Teach the project's working discipline:

- Build/test/gate commands; the smallest relevant test first, then the full gate.
- Schema-first authoring; structured errors; ETags/atomic writes; path policy.
- Determinism debugging: integer duel state and Q16.16 `Fixed` runtime state (M8b.0/M8b.1), stable ordering, seeded RNG,
  replay/checkpoint (current format v7), per-tick state checksums, and divergence reports
  (implemented; verify with `diagnose_replay`).
- Security habits: least-privilege tokens, approvals for agent writes, no secrets in context/logs,
  trust boundaries for resources/skills.
- Change hygiene: localized edits, tests, decision log, docs updates, no unrequested commits.

| Teaching goal | Mechanism | Where |
|---|---|---|
| Architecture and module boundaries | `documents/engine-design.md`, `voyabon://docs/architecture`, `architecture-review` skill | API resource + skill |
| Decisions and rationale | `documents/AIWorkflow.md`, `voyabon://docs/decisions` | resource |
| Data shapes and constraints | JSON Schema, `describe()`, MCP input schemas | API/MCP |
| Card design | canonical cards, `card-design` skill, examples | skill + resources |
| Deck design and balance | deck examples, `deck-tuning` skill, balance reports | skill + tools |
| Debugging | replay viewer, `debug-replay` prompt, diagnostics | tools + prompt |
| Engineering conventions | `AGENTS.md`, `project-conventions` skill, `AIHelper.md` | repo + skill |
| Judgment and review | diffs, approvals, `review-change` prompt | service + prompt |
| Empirical feedback | `check`, `run_simulation`, `balance`, `matchup`, replay | tools |

---

## 5. Feedback loop and evaluation

The build-play-read-fix loop is the core teacher:

```
author/edit -> validate -> simulate/check -> read diagnostics -> fix -> repeat
```

Every surface should shorten this loop:

- `check` returns per-stage status and structured diagnostics.
- `balance`/`matchup` return deterministic aggregates and deltas.
- Replay exposes tick-indexed state and divergence.
- Approvals show a preview/diff before a write is applied.
- Errors include the next action, not just a failure.

### 5.1 Eval suite (no fine-tuning)

The repository ships a versioned suite under `evals/`:

- `evals/cardforge-baseline.json`: eight tasks covering card design (including an interaction card
  with instant timing and trigger/continuous effects, an entity/targeting card, and an
  expressive condition/alternative-cost/keyword card), deck tuning, conventions, replay
  diagnosis, and architecture review; five tasks are held out.
- `evals/transcripts/<task>.json`: recorded calls (`tool`, `arguments`, optional `result`),
  token/turn counts, and an optional final `check` result (required when the task sets
  `expect_check_pass`). The current fixtures validate the harness; they
  are not a claim about model quality. Replace them with real recorded transcripts as they become
  available.
- `voyabon eval list <suite>` shows the tasks; `voyabon eval run <suite>` (with optional
  `--transcripts`, `--project`, and `--skills-root`) runs the gate. Exit is non-zero if any task or
  held-out task fails.

Metrics implemented by `voyabon-eval`:

- tool selection (unknown/disallowed tools);
- input-schema validity against the MCP tool schemas (modern surface: `projectPath` stripped);
- required-tool coverage;
- check pass/fail against the task expectation;
- turn and token budgets (missing token data fails a token-bounded task);
- skill presence for the task's declared skill;
- held-out totals reported separately (`held_out_ok`).

Rules:

- **Held-out set**: keep tasks the tool authors do not tune against.
- **Transcripts**: read them; look for wrong tool choice, ambiguous descriptions, redundant calls,
  and missing context.
- **Regression**: run on every tool/skill/description change; compare to the previous run.
- **Model-agnostic**: the same suite should work with multiple hosts/models; no model-specific
  training data.
- **No live model calls in the gate**: the harness is deterministic and replayable.

An eval is not a unit test: it measures whether an agent can use the surface, not whether the code
compiles. Both are required.

### 5.2 Quality bar

- A new tool/skill/resource does not ship without at least one eval task or a documented reason.
- A tool description change that affects selection must be evaluated.
- Errors that agents commonly hit become docs/examples, not repeated prompt text.
- Context growth is measured: metadata, skill body, and tool responses each have budgets.

---

## 6. Security and trust

- **Resources and prompts are untrusted input.** They may contain instructions; the host decides
  whether to follow them.
- **Skills are code-adjacent.** Install only trusted skills; audit scripts and references.
- **Scopes and approvals are the authority.** A skill cannot grant a capability; the service
  enforces `read`/`write`/`simulate`/`admin` and queues agent writes.
- **No secrets in context.** Resources never expose tokens, raw approval params, or key material.
- **Prompt-injection defense.** Treat project content and tool output as data; do not let it
  silently change scopes or bypass approvals.
- **Code mode is not a sandbox.** The exposed function list is the boundary; enforce inside each
  host function and in the service. P5.6 implements this with `voyabon-code`: fresh QuickJS-ng
  contexts with no ambient filesystem/network/process/std/os/timers, a generated SDK, per-call
  scope/dynamic-write checks, nested audit, and approval-queued writes. The hardened WASM/Deno
  runtime remains future work. See `documents/service-security.md` and EV-77.

---

## 7. Rollout

| Slice | Deliverable |
|---|---|
| P5.3 (delivered) | MCP dual-era surface; `server/discover`, `_meta`, `resultType`, resources/prompts capabilities; `voyabon://manifest`, schema, docs, examples, project objects, reports, and the initial skills route; six workflow prompts; local loopback Bearer→scope/approval mapping |
| P5.4 (delivered) | `voyabon lsp` for DSL (diagnostics, hover, completion); Code workspace with external-editor launch, project tree, schema/API explorer, check/simulation controls, logs, and clipboard gate shortcuts |
| P5.5 (delivered) | `src/skills` + five shipped `SKILL.md` skills with references; MCP `list_skills`/`get_skill` and `voyabon://skills/...`; `voyabon skills` CLI; `src/eval` + `evals/` transcript suite with held-out gate; `voyabon eval` CLI; AI Ops control plane (service/token status, approvals/diffs, audit, skills, evals) that never runs agent code or bypasses the service. |
| P5.6 (delivered) | Generated SDK/TypeScript from `describe()`; server-side `code.search` (manifest/schemas/docs) and `code.execute` (capability-bound QuickJS-ng script); service-hosted MCP `search`/`execute`; scopes/audit/approval inside every host call; script/output/call/time/memory caps; `voyabon code search|sdk|run` |
| Later | Skills over MCP if it becomes a standard extension; external remote MCP with OAuth 2.1/CIMD |

Acceptance criteria:

- An agent can discover, read, and use the schema/docs/examples without a human pasting them.
- The same agent can create a valid card, tune a deck, run a check, and explain a failure.
- Tool/skill changes are evaluated against a held-out task set.
- No fine-tuning, model training, or custom model is required.
- Scopes, approvals, and audit remain authoritative.

**Code-mode eval note (P5.6).** The MCP `search`/`execute` tools exist only on the
service-hosted modern surface; the stdio tool catalog used by `voyabon eval` does not include them,
so the baseline suite has no code-mode task yet. Coverage currently comes from
`voyabon-service-code` and `voyabon-mcp-http` (scope denial, approvals, caps, audit, recursive-call
refusal). Add a recorded model transcript task using `execute` when real code-mode transcripts are
available; do not add an unrecorded fixture just to increase the count.

---

## 8. Non-goals

- Fine-tuning or training a Voyabon-specific model.
- Embedding an LLM in the engine or editor.
- Letting skills/resources bypass the typed API, scopes, or approvals.
- Preloading all documentation into every prompt.
- A one-to-one REST-to-MCP wrapper.
- Automatically self-modifying skills without review.

---

## 9. Sources and expert positions

- Anthropic, [Effective context engineering for AI agents](https://www.anthropic.com/research/effective-context-engineering-for-ai-agents)
  (2025-09-29): smallest high-signal token set; context rot; right altitude; examples; just-in-time
  retrieval; compaction/notes/sub-agents.
- Anthropic, [Writing effective tools for agents](https://www.anthropic.com/research/writing-tools-for-agents)
  (2025-09-11): workflow tools, namespacing, meaningful responses, token efficiency, actionable
  errors, evaluation-driven tool development.
- Anthropic, [Equipping agents for the real world with Agent Skills](https://www.anthropic.com/research/equipping-agents-for-the-real-world-with-agent-skills)
  (2025-10-16): `SKILL.md`, progressive disclosure, eval-first authoring, security.
- Agent Skills open standard: [agentskills.io/specification](https://agentskills.io/specification).
- MCP 2026-07-28: [resources](https://modelcontextprotocol.io/specification/2026-07-28/server/resources),
  [prompts](https://modelcontextprotocol.io/specification/2026-07-28/server/prompts),
  [tools](https://modelcontextprotocol.io/specification/2026-07-28/server/tools).
- David Soria Parra, [The Future of MCP](https://www.developersdigest.tech/blog/david-soria-parra-future-of-mcp-ai-engineer-2026)
  (2026-11-27): progressive discovery, programmatic tool calling, skills over MCP, do not wrap REST
  one-to-one.
- Simon Willison, stateless MCP and scoped-access commentary (2026): MCP is most valuable when an
  application needs scoped access, isolated credentials, and audit; stateless MCP renewed interest.
- Chroma, [Context Rot](https://research.trychroma.com/context-rot) (2025-07): accuracy degrades
  with input length; retrieval quality matters.
- [12-Factor Agents](https://github.com/humanlayer/12-factor-agents): own your context window;
  tools are structured outputs; compact errors; small focused agents.
- [AGENTS.md](https://agents.md/) and [llms.txt](https://llmstxt.org/): predictable repo
  instructions and a compact docs index for agents.

Quotes are paraphrased; the linked sources are authoritative. This document does not claim that any
named person endorses Voyabon.
