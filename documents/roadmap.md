# Voyabon Roadmap

Release record and completion bar. This file records what v1.0 required, how each phase was
verified, and which items remain open - it is not a changelog. History lives in
[`AIWorkflow.md`](AIWorkflow.md); the verified current state and defects live in
[`known-issues.md`](known-issues.md).

- **Vision source of truth:** [`blueprint.md`](blueprint.md)
- **Last updated:** 2026-12-06
- **Current phase:** Phase 5 - Release readiness, **complete (v1.0.0, 2026-12-06)**. D-09 (EV-50), Q-04 (EV-52), Q-05 (EV-53), the performance budgets (EV-54), and the final docs pass are done. The Phase 4 manual windowed click-through passed 2026-12-06 (create card -> add to deck -> play). Q-08 remains the only open technical proof item; Q-06/Q-09 are accepted gaps.

---

## Scope

The scope is defined in [`../README.md`](../README.md#scope): a deterministic headless core, a
replay/mass-simulation backend, and an MCP-driven IDE loop with a human viewport. v1.0 is the first
release where all three pillars are usable end-to-end **and** the quality bar below is met.

Non-goals for v1.0: artist scene/object editor, networking, hosted CI, database-backed event log.
These stay deferred and tracked, not silently dropped.

---

## Definition of done (v1.0 completion bar)

v1.0 ships only when **all** of the following are true. All nine are met as of 2026-12-06
(v1.0.0 release-ready):

1. **Determinism proven, not assumed.** Byte-identical output across repeated runs, across `-O0`
   and `-O2`, and under the sanitizer builds. A dedicated test proves it (`verify-determinism.sh`,
   EV-41). Cross-architecture remains tracked as Q-08. **Done**; x86-64 proof recorded.
2. **Correct under sanitizers.** ASan, UBSan, and TSan are clean across the full suite. **Done**
   (`verify-sanitizers.sh`, EV-37; 16/16 each).
3. **No known P0/P1 defects.** Every item marked P0/P1 in [`known-issues.md`](known-issues.md) is
   closed with a regression test. **Done** (EV-37); Q-08/Q-06/Q-09 are tracked, non-P0/P1 items.
4. **The game is a game.** CardForge has a real resource economy, several effect types, and
   targeting - not a single damage card. **Done** (EV-38/EV-40).
5. **The agent loop is trustworthy.** Fuzzed loaders/parsers; MCP has resource limits and passes a
   conformance run against a real MCP client. **Done** (EV-45/EV-46/EV-47).
6. **The IDE loop is usable.** An agent can author -> check -> read diagnostics -> fix with no
   manual file editing; a human can see state and diagnostics in the viewport. **Done**
   (EV-49/EV-51; manual card -> deck -> play pass 2026-12-06).
7. **Formats are versioned.** Project files and replay logs carry a version; an incompatible change
   has a migration path. **Done** (EV-36/EV-37/EV-38).
8. **It builds and installs reproducibly.** Pinned dependency hashes, `install()` targets,
   third-party licenses aggregated. **Done** (EV-50/EV-52/EV-53; clean-tree install verified).
9. **The gate is green.** `./verify.sh` passes locally; the project's stated quality bar is
   enforced, not aspirational. **Done**: 16/16 ctest tests, 194 GoogleTest cases.

---

## Current position

Milestones M0-M6 are complete as *implementation* milestones (see the history table below). What
they delivered is a working vertical slice: deterministic core, CardForge duel, replay/mass-sim,
MCP server, DSL, agent check loop, and a viewport.

They did **not** deliver an IDE shell or a hardened product. Phase 1 closed the correctness and
quality gap first; Phase 2 added the resource economy, the effect system, and settled the core/duel
boundary; Phase 3 added the MCP/schema depth and closed Q-02 with a deterministic fuzz gate;
Phase 4a replaced the text/button hand view with draw-list cards; Phase 4 added the IDE shell
(project sidebar, card editor, deck editor, save/reload, undo/redo, post-save diagnostics); Phase 5
closed release readiness (supply-chain hashes, formatter configs, install/CPack/licenses,
performance budgets, final docs). The result is v1.0.0 release-ready; the artist scene editor,
networking, hosted CI, and cross-architecture proof remain explicit non-goals/open items.

---

## Phase 1 - Hardening & correctness (complete, EV-37)

**Goal:** make the existing slice trustworthy before adding surface area.

**Status:** complete 2026-12-05 (EV-36/EV-37). Normal + sanitizer gates green; regression tests added.

Work items (from [`known-issues.md`](known-issues.md)):

- Q-01: add ASan/UBSan/TSan build option and run the suite under each. **Done.**
- D-01: remove the mass-simulation data race (per-worker partials reduced after join). **Done.**
- D-02 / D-03: checked `int64` damage accumulation; bound `hp` and effect amounts at validation.
  **Done.**
- D-04: cap MCP `matches`, `jobs`, effects, and deck size. **Done.**
- D-05: add `format_version` to project files and replay logs. **Done.**
- D-06 / D-07: fix the interleaving comment; extract a shared `ProjectSession` helper. **Done.**

**Exit criteria:** sanitizer-clean suite; the four P0/P1 defects closed with regression tests;
`./verify.sh` green; `known-issues.md` updated. **Met.**

**Depends on:** nothing (starts immediately).

---

## Phase 2 - Engine depth & generalization (complete, EV-38/EV-40/EV-43)

**Goal:** turn the duel from a damage race into a real card game, and settle the core/duel boundary.

**Status:** complete 2026-12-05.

Work items:

- **Architecture decision:** is `core` the real rules engine, or officially a deterministic library
  with the duel layer as the engine? **Done (EV-43):** `voyabon-duel` is the current game engine;
  `voyabon-core` is the deterministic library it builds on. Code comments and docs now match; the
  core's only action remains `advance`.
- **Resource economy:** mana/energy per turn; `getLegalActions()` must only return affordable plays.
  Make `cost` real. **Done (EV-38):** per-turn ramp (`starting_mana` + `mana_per_turn`, capped by
  `mana_cap`), cost-gated legal actions, mana spent on play, `insufficient-mana` on direct
  unaffordable plays, and a Spark/Fireball curve in CardForge.
- **Effect system:** at least `damage`, `heal`, `draw`, and a targeting model (self / enemy / card).
  Generalize effect resolution out of the hard-coded duel branch. **Done (EV-40):** all three
  effect types, self/enemy targeting (per-type defaults), a shared `effects` parser/resolver, and a
  policy that scores damage/heal/draw. `card` targeting is deferred until a card-entity/board model
  exists rather than faked on hand piles.
- **Card variety:** enough cards to exercise the effect system; a second deck archetype.
  **Done (EV-40):** Mend, Insight, and Siphon; deck 2 is a tempo/control archetype.
- **Determinism:** extend the invariant tests to the new effects and targeting. **Done (EV-40):**
  14 duel effect cases plus DSL/MCP coverage; all determinism gates green.

**Exit criteria:** a match with at least three distinct effect types and a working mana curve; the
greedy policy respects cost; determinism gates still green; the core/duel boundary decided and
documented. **Met (EV-40/EV-43):** the canonical CardForge match applies damage, draw, and heal and
ends by elimination at tick 13; the ownership decision is recorded.

**Depends on:** Phase 1.

---

## Phase 3 - Agent & MCP depth (complete, EV-44/EV-45/EV-46/EV-47)

**Goal:** make programmatic control safe and dependable.

**Status:** complete 2026-12-05. Schema export, the MCP compile/check/schema tools, the conformance
run, and the documented trust boundary landed in EV-44/EV-45/EV-46; Q-02 landed in EV-47.

Work items:

- Fuzz the JSON loaders, the DSL parser, and JSON-RPC framing (Q-02). **Done (EV-47):**
  `voyabon-fuzz` is a deterministic mutation gate with a fixed seed/budget; it runs in `ctest` and
  under the sanitizer builds. Scope and limits are recorded in [`fuzzing.md`](fuzzing.md).
- Add resource/rate limits and a documented trust boundary for `seedHashOverride` and writes.
  **Done (EV-46):** per-call caps plus a 1 MiB transport line cap; `documents/mcp-conformance.md`
  documents the trust boundary and the accepted no-wall-clock-rate-limiter limitation.
- Export a machine-readable schema for project files and tool inputs. **Done (EV-44):**
  `voyabon schema` and MCP `get_project_schema` export JSON Schema 2020-12; `tools/list` remains the
  tool-input schema channel.
- Conformance run against a real MCP client; document the supported subset of 2025-06-18.
  **Done (EV-46):** TypeScript SDK 1.32.2 run recorded; subset documented.
- Add tools that mirror the check loop (compile/check) so agents do not shell out. **Done (EV-45):**
  `compile_project` (write), `check_project` (read), and `get_project_schema` (read).

**Exit criteria:** fuzzers run in the gate; limits enforced and tested; conformance run recorded;
no tool can be used for unbounded work. **Met (EV-44/EV-45/EV-46/EV-47):** the fuzz gate runs in
`ctest`, per-call caps and the transport line cap are tested, the TypeScript-SDK conformance run is
recorded, and every tool is bounded.

**Depends on:** Phase 1 and Phase 2 (both complete).

---

## Phase 4 - IDE shell (complete, EV-49/EV-51)

**Goal:** the part M6 was named after but did not deliver.

**Status:** complete 2026-12-06. The project sidebar, structured card editor, new-card flow,
atomic save/reload, bounded undo/redo, post-save `CheckReport` diagnostics, and deck membership
editing are in place. The headless editor model has 12 GoogleTest cases (8 card + 4 deck). The
manual windowed click-through passed on 2026-12-06 (create card -> add to deck -> play); the visual
UI remains unautomated (Q-09). The first pass found the deck-membership gap, fixed in EV-51.

Work items:

- Project tree + card list; open a card and edit it through the rules API. **Done (EV-49):**
  sidebar with cards/decks and a structured editor; id is immutable for existing cards, new cards
  get an id at creation.
- Save/load through the project format; undo/redo for edits. **Done (EV-49):** JSON is canonical;
  save writes one `cards/<id>.json` atomically, reloads/validates the project, and diagnostics use
  `checkProject(compile=false)`; undo/redo is snapshot-based and bounded.
- Wire the viewport to the check loop for live diagnostics after an edit. **Done (EV-49):** a
  successful save reloads and runs the no-compile check; draft validation errors are shown inline.
- Make authored cards playable. **Done (EV-51):** a deck editor adds/removes cards and edits
  quantities, writes `decks/*.json` atomically, then reloads and restarts the duel.
- (Deferred, separate decision) scene/object model for the artist editor.

**Exit criteria:** a human can author a card in the GUI, run check, see diagnostics, fix, and save
without touching the CLI. **Verified (EV-49/EV-51):** the flow exists, including adding a newly
authored card to a deck; the manual click-through passed 2026-12-06.

**Depends on:** Phase 2 (real effects), Phase 3 (tooling).

---

## Phase 4a - Visual cards (addendum, EV-39/EV-42/EV-48)

**Goal:** replace the text/button hand view with cards that actually render, without painting them
twice. This is a scoped addendum: it does not renumber Phase 5 and it is **not** the artist
scene/object editor.

**Status:** complete 2026-12-05. The GUI split landed in EV-42; the `CardView` draw-list widget and
effect/target rendering landed in EV-48.

**Context:** M6a shipped a text viewport (`ImGui::Button` card labels, HP/mana progress bars,
text diagnostics) in one `main.cpp`. No phase owned a real card renderer, and the only true 2D
drawing item (position/size/color/luminosity, sprites/tiles) stays deferred for lack of a
scene-node model. The card *data model* was the volatile part: Phase 2 has now added `heal`,
`draw`, and targeting, so the CardView was built against the final shape rather than repainting a
`{name, cost, damage}` placeholder.

**Work items:**

- **Now (cheap structure):** split `src/gui/src/main.cpp` per D-08 (known-issues) - **done (EV-42)**;
  then add a `CardView` draw-list widget (rounded rect, name, cost, effect text) using ImGui draw
  lists and no external assets. It reads cards through the existing loader/duel types and still
  mutates state only via `duel::applyAction()`. **Done (EV-48):**
  `src/gui/src/card_view.{hpp,cpp}`.
- **After Phase 2 effects (now unblocked, EV-40):** render real effect and target information on
  cards, plus target selection. **Done (EV-48):** each effect line shows its type, amount, and
  `self`/`enemy` target. Interactive target selection is not applicable while the target is stored
  in the card data; card-entity targeting still waits for a board model.
- **Phase 4:** project tree, in-GUI card editor, live diagnostics. **Done (EV-49/EV-51):** sidebar,
  card editor, deck editor, atomic save/reload, undo/redo, and post-save diagnostics.
- **Deferred (separate EV + new data model):** sprite/art atlas, scene-node model, artist editor,
  animations.

**Exit criteria:** a hand card renders as a visual card (not a bare button) in the viewport
(**met, EV-48**); the GUI is split out of the 600-line `main.cpp` (**done, EV-42**); the
deterministic gate is unchanged.

**Rationale:** rendering is already quarantined - separate executable, never in the deterministic
gate, all mutation through `applyAction()` - so deferring the expensive part creates no determinism
debt. D-08 is cheap now and would rot first if left (`known-issues.md`).

**Depends on:** D-08 (GUI split, done in EV-42) for the structural half; Phase 2 effect system
(complete) for the effect/target half.

---

## Phase 5 - Release readiness

**Goal:** v1.0 as a shippable artifact.

**Status:** complete 2026-12-06 (v1.0.0 release-ready). D-09, Q-04, Q-05, the performance budgets,
and the final docs pass are closed.

Work items:

- `install()` targets, packaging, third-party license aggregation (Q-05). **Done (EV-53):** runtime
  executables + CardForge showcase + docs/license bundle installed via `GNUInstallDirs`; CPack TGZ
  with a SHA256 checksum; `verify-install.sh` green.
- `URL_HASH` for all `FetchContent` dependencies (D-09). **Done (EV-50):** SHA256 hashes on all
  four archives; a fresh configure verifies them and fails closed on mismatch.
- Formatter/linter/editor configs and a reproducible style (Q-04). **Done (EV-52):**
  `.clang-format`, `.clang-tidy`, `.editorconfig`, optional `format`/`format-check` targets, and a
  one-time whole-tree format.
- Performance budgets with regression tests (mass-sim throughput, load time). **Done (EV-54):**
  ctest `voyabon-performance` covers 200 project loads (1000 ms budget) and 64 mass-simulation
  matches (2000 ms budget); measured results are recorded, and both pass under sanitizers.
- Final documentation pass; README/AIHelper/roadmap consistent. **Done (EV-54):** v1.0.0 metadata,
  release commands, counts, decisions, and remaining gaps reconciled.

**Exit criteria:** every item in *Definition of done* is checked; a clean clone builds, tests, and
installs with the documented commands. **Met 2026-12-06:** the clean-tree install/package gate and
full ctest pass; `./verify-install.sh` is green.

**Depends on:** Phases 1-4.

---

## Completed milestones (history)

Compact record only - details are in [`AIWorkflow.md`](AIWorkflow.md) (EV entries).

| Milestone | Delivered | Status |
|---|---|---|
| M0 | Repository, CMake workspace, toolchain | Done |
| M1 | Deterministic core (fixed-point, RNG, state, rules API, loader, `validate`) | Done |
| M2 | CardForge duel layer + `run` | Done |
| M3 | Determinism & verification suite, CLI gate | Done |
| M4 | Replay archive/seek + parallel mass-simulation | Done |
| M5 | MCP server + tools + security harness | Done |
| M6a | Viewport (render + play) | Done |
| M6b | Minimal damage-only card DSL | Done |
| M6c | In-process build-play-read-fix loop + diagnostics pane | Done |
| Phase 1 | Sanitizer gate; race/overflow fixes; MCP resource caps; project/replay format versions; shared project session | Done (EV-37) |
| Phase 2a | Mana economy: per-turn ramp + cap, cost-gated legal actions, replay format v2, Spark/Fireball curve | Done (EV-38) |
| Phase 2b | Effect system: damage/heal/draw with self/enemy targets, shared resolver, effect-aware policy, Mend/Insight/Siphon + control deck | Done (EV-40) |
| Phase 2c | Ownership: duel layer is the current engine; core is a deterministic library | Done (EV-43) |
| Phase 1 follow-up | Cross-build determinism: -O0 vs -O2 gate, optional clang/external binary | Done (EV-41); cross-arch open (Q-08) |
| Phase 4a (structural) | D-08 GUI split: project_io/viewport/render/smoke/window | Done (EV-42) |
| Phase 3a | Schema export: JSON Schema 2020-12 bundle, `voyabon schema`, MCP `get_project_schema` | Done (EV-44) |
| Phase 3b | MCP compile/check tools: write-gated `compile_project`, read-only `check_project` | Done (EV-45) |
| Phase 3c | MCP conformance (TypeScript SDK 1.32.2) + trust boundary + 1 MiB transport cap | Done (EV-46) |
| Phase 3d | Deterministic mutation fuzz gate: JSON loaders, DSL parser, MCP framing, project loader | Done (EV-47); found and fixed the DSL invalid-UTF-8 error path |
| Phase 4a | Visual cards: `CardView` draw-list widget with cost badge, effect/target lines, hover tooltip | Done (EV-48); sprites/artist editor remain deferred |
| Phase 4 | IDE shell: project sidebar, structured card editor, new-card flow, deck membership editing, atomic save/reload, undo/redo, live diagnostics | Done (EV-49/EV-51); manual click-through passed 2026-12-06 |
| Phase 5a | Supply chain: SHA256 `URL_HASH` on every `FetchContent` archive | Done (EV-50) |
| Phase 5b | Formatter/linter/editor configs; optional `format`/`format-check`; one-time whole-tree format; DSL gates tolerate JSON-only IDE cards | Done (EV-52) |
| Phase 5c | Runtime `install()`, CPack TGZ + checksum, license aggregation, `verify-install.sh` | Done (EV-53) |
| Phase 5d | Performance budgets (load + mass-sim), v1.0.0 metadata, final docs pass | Done (EV-54); v1.0.0 release-ready |

---

## Risks & open decisions

| Risk / decision | Why it matters | Status |
|---|---|---|
| core vs duel ownership of rules | Determines whether a second game duplicates the engine or reuses it. | Resolved - duel layer is the engine; core is a deterministic library (EV-43) |
| Card/board targeting unmodelled | Effects target players (self/enemy); a `card` target needs a card-entity/board model first. | Deferred - after a board model |
| Cost has no resource behind it | Card design is not meaningful until mana exists. | Resolved - mana economy (EV-38) |
| Cross-platform determinism unproven | The project's central claim is unverified outside one toolchain. | Partially resolved - -O0/-O2 + second compiler gate (EV-41); cross-arch open (Q-08) |
| MCP trust boundary | Resource limits are enforced (Phase 1); conformance, the documented boundary, and the Q-02 fuzz gate landed (EV-46/EV-47). | Limits + conformance + fuzz gate done |
| Card renderer scope | A real 2D card renderer needs a GUI split (D-08) and a card visual model; sprites/artist tools need a scene-node model. | Split done (EV-42); CardView done (EV-48); sprites/artist tools remain deferred |
| No CI | Discipline is the only guard. | Accepted for v1.0 (Q-06); local gate only |

Decisions are recorded in [`AIWorkflow.md`](AIWorkflow.md) with a new EV ID **before** they are made.
Planned items stay labeled planned until implemented and verified.
