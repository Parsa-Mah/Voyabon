# AIHelper.md - Voyabon

Compact, factual knowledge base for AI assistants working on this project. It describes the project,
not the tasks. Read it before exploring the repository; it is the index, not the source of truth.

**Status (2026-12-06): v1.0.0 release-ready.** Implementation milestones M0-M6 are complete and
verified: deterministic core, CardForge duel layer + `voyabon run`,
determinism/verification suite, replay & mass-simulation backend, MCP server, card DSL, in-process
agent loop, and a viewport. Phase 1 hardening (EV-37) is complete: ASan+UBSan/TSan builds are green,
the mass-simulation race and damage/HP overflows are fixed, MCP has resource limits, and
project/replay formats are versioned. Phase 2 is complete: mana (EV-38), the effect system (EV-40:
`damage`/`heal`/`draw` with self/enemy targets, shared resolver, effect-aware policy), and the
core-vs-duel ownership decision (EV-43: the duel layer is the current game engine; `core` is a
deterministic library). Cross-build determinism (EV-41: `-O0` vs `-O2`) and the D-08 GUI split
(EV-42) landed. Phase 3 is complete: JSON Schema export (EV-44), MCP compile/check/schema tools
(EV-45), MCP conformance + trust boundary (EV-46), and the deterministic Q-02 fuzz gate (EV-47).
Phase 4a added the `CardView` draw-list widget (EV-48). Phase 4 is complete: project sidebar,
structured card editor, new-card flow, deck membership editing (EV-51), atomic save/reload, bounded
undo/redo, and post-save diagnostics (EV-49); the manual windowed click-through passed 2026-12-06
(create card -> add to deck -> play), though the visual UI remains unautomated (Q-09). Phase 5 is
complete (v1.0.0): all `FetchContent` dependencies carry SHA256 `URL_HASH` pins (EV-50, D-09), the
C++ tree is clang-formatted with `.clang-format`/`.clang-tidy`/`.editorconfig` (EV-52, Q-04),
runtime install + CPack + license aggregation work (EV-53, Q-05), and performance budgets plus the
v1.0.0 metadata/docs pass landed (EV-54). `ctest` = 16/16 green (194 GoogleTest cases + gates),
`./verify.sh` green, `./verify-determinism.sh` green (including `schema`); ASan+UBSan and TSan are
16/16 each after EV-44 through EV-54; `format-check` and `./verify-install.sh` green.

**What is NOT done (do not claim otherwise):** no artist scene/object editor, sprites, or
animations (the viewport has draw-list cards and a structured card editor but no asset pipeline);
no automated GUI interaction test (the editor model/save path is headless-tested, and the manual
click-through passed 2026-12-06); no `card`/board targeting (there is no board or card-entity
model yet; self/enemy targets only); no cross-architecture determinism proof (Q-08;
cross-optimization is gated by EV-41). v1.0.0 is release-ready, with Q-06 (no hosted CI) and Q-09
(manual GUI pass only) accepted for this release. Fuzzing is a deterministic mutation gate, not a
coverage-guided campaign; its scope and limits are in
[`documents/fuzzing.md`](documents/fuzzing.md). See
[`documents/known-issues.md`](documents/known-issues.md) and
[`documents/roadmap.md`](documents/roadmap.md).

**Execution environment:** native WSL Linux (Ubuntu) permanently. OpenCode runs natively in WSL; the
Windows-side OpenCode install is retired. The workspace stays on `D:\Projects\MyOwnGameEngine`
(visible as `/mnt/d/Projects/MyOwnGameEngine`) as a file repository ONLY. All commands, builds,
tests, git, and toolchain run natively in WSL: cmake, ctest, ninja, g++, git. LM Studio runs on the
Windows host and is reached from WSL over localhost.

## Project summary

Voyabon is an AI-native game development environment for card games, designed so AI agents are
first-class citizens of the build-play-read-fix loop. The vision is defined by
[`documents/blueprint.md`](documents/blueprint.md); this file is the map.

**Showcase game:** CardForge (`projects/cardforge/`), built to demonstrate Voyabon.

The deterministic engine core is **Voyabon Game Engine**; the duel layer (`src/duel/`) is the
CardForge showcase game built on top of it; the IDE shell and viewport are components of the same
project.

## Project goals

1. Deterministic simulation core (fixed-point math, seeded RNG, fixed-step loop).
2. IDE integration via Model Context Protocol (MCP), with a security harness.
3. Headless, replay-capable simulation backend.
4. Declarative rules for card abilities.

## High-level architecture

Three pillars, per the blueprint:

```
Engine Core (deterministic)
  |- Plain-text JSON project files (schema-validated)
  |- Rules-engine-first API: getLegalActions() -> applyAction()
        |--> Headless Simulation Backend (replay, mass-sim)
        |--> MCP Server (allowlisted tools + audit log) --> IDE shell / external agents
```

Determinism is non-negotiable: no floating-point in game state; fixed-point arithmetic; seeded RNG
from immutable session inputs; fixed-step simulation decoupled from rendering.

**Important nuance (be accurate):** `core::getLegalActions()` exposes only `advance`. The duel layer
implements its own `getLegalActions`/`applyAction`/`runDuel`. This is the **decided** boundary
(EV-43), not a temporary gap: the **duel layer is the current game engine**, and `core` is a
deterministic library (fixed-point, RNG, JSON, tick clock). A second game reuses `core` and either
reuses or replaces the duel layer.

**AI-first philosophy (EV-17):** design decisions favor what is easier for an AI agent over human UX
or visualization. Humans get a CLI, the viewport, and the Phase 4 IDE shell; the engine and tooling
stay machine-readable.

## Folder structure

Actual today (2026-12-06):

| Path | Status | Purpose |
|---|---|---|
| `documents/` | exists | all project docs (see table below) |
| `README.md` | exists | scope-first entry point + build/test |
| `AIHelper.md` | this file | compact project knowledge base |
| `LICENSE` | exists | Apache-2.0 |
| `.gitignore` | exists | ignores CMake/Ninja and package artifacts, logs, index |
| `.gitattributes` | exists | preserves upstream license whitespace under `LICENSES/*.txt` |
| `.git/` | exists | initialized on `main`, `origin` configured |
| `CMakeLists.txt` | exists | workspace root (C++23, eight modules / nine CMake targets, install/CPack rules, optional format targets) |
| `.clang-format` / `.clang-tidy` / `.editorconfig` | exists | formatting authority, opt-in static-analysis baseline, editor defaults (Q-04/EV-52) |
| `LICENSES/` + `THIRD_PARTY_NOTICES.md` | exists | verbatim third-party license texts + component/version/use map (Q-05/EV-53) |
| `src/core/` | exists | voyabon-core: fixed_point, hash, rng, error_record, types, rules, project, loader, JSON Schema export |
| `src/duel/` | exists | voyabon-duel: CardForge duel layer (config, state, rules, effect parser/resolver, run loop, shared `loadProjectSession`, `duel.json`/effect schemas) |
| `src/cli/` | exists | voyabon-cli executable "voyabon": `validate`, `schema`, `compile`, `check`, `run`, `archive`, `replay`, `simulate` |
| `src/gui/` | exists | voyabon-gui: Dear ImGui + SDL3 viewport + diagnostics; split into project_io / viewport / render / card_view / editor_model / smoke / window (D-08/EV-42, EV-48/EV-49/EV-51); draw-list `CardView`, project sidebar, card and deck editors/save; `--smoke` headless mode |
| `src/replay/` | exists | voyabon-replay: JSONL archive, checkpoint + tail seek, mass-simulation |
| `src/mcp/` | exists | voyabon-mcp static lib + stdio executable: JSON-RPC 2025-06-18, tools/list + tools/call, allowlist, audit log, six tools, 1 MiB line cap |
| `src/dsl/` | exists | voyabon-dsl: card DSL compiler, damage/heal/draw (`cards/*.dsl` -> canonical `cards/*.json`) |
| `src/agent/` | exists | voyabon-agent: in-process build-play-read-fix loop |
| `tests/` | exists | GoogleTest suites (`core`, `schema`, `editor`, `duel`, `replay`, `dsl`, `agent`, `mcp`, `fuzz`, `performance`) + `cli_determinism.cmake`, `mcp_determinism.cmake`, `mcp_transport.cmake`, `dsl_determinism.cmake`, `check_determinism.cmake`, `cross_build_determinism.cmake` gates; optional `mcp_conformance.mjs` SDK harness |
| `verify.sh` | exists | one-command local gate: build + ctest |
| `verify-sanitizers.sh` | exists | ASan+UBSan (`build-asan`) and TSan (`build-tsan`) builds + tests |
| `verify-determinism.sh` | exists | cross-build determinism gate: `-O0` vs `-O2`, optional clang++, optional `VOYABON_SECOND_CLI_BIN` |
| `verify-install.sh` | exists | install + CPack smoke: installs to a temp prefix, runs installed CLI/GUI/MCP, verifies TGZ/checksum/licenses and rejects gtest leakage |
| `projects/cardforge/` | exists | CardForge: Fireball/Spark (aggro) plus Mend/Insight/Siphon (support/tempo); 2-player duel with a mana curve and two decks |

Deferred (no code exists; do not reference as existing):

| Item | Status | Purpose |
|---|---|---|
| Artist scene/object editor | deferred post-M6 | position/size/color/luminosity editing - needs a scene-node model first |

## Documents

| Document | Purpose |
|---|---|
| [`documents/blueprint.md`](documents/blueprint.md) | vision source of truth |
| [`documents/roadmap.md`](documents/roadmap.md) | v1.0 completion bar, phase history, open items |
| [`documents/known-issues.md`](documents/known-issues.md) | recorded reality, known defects, quality gaps, remaining open items |
| [`documents/engine-design.md`](documents/engine-design.md) | full engine design in C++23 |
| [`documents/AIWorkflow.md`](documents/AIWorkflow.md) | append-only decision/event log (EV-01 onward) |
| [`documents/mcp-conformance.md`](documents/mcp-conformance.md) | MCP supported subset, tool surface, trust boundary, recorded SDK conformance run |
| [`documents/fuzzing.md`](documents/fuzzing.md) | Q-02 deterministic mutation fuzz gate: targets, budget, reproduction, limits |
| [`documents/migration-to-native-linux.md`](documents/migration-to-native-linux.md) | Windows -> native-Linux migration + MCP server state |

## Core components

- **Fixed-point arithmetic** - Q16.16, integer-backed; no floats in game state. Hand-rolled in-core
  (`voyabon::core::Fixed`), checked arithmetic, overflow rejected, never wraps.
- **Seeded RNG** - FNV-1a 64-bit + SplitMix64 (hand-rolled, never `std::hash`); seeded from a
  canonical hash of deck contents (`voyabon::core::hash` / `voyabon::core::SplitMix64`).
- **Data-oriented state** - `EngineState` (tickCount, seedHash, players, board) with
  `CardDefinition`, `EffectRecord`, `CardInstance`, minimal `Player`; JSON-serializable with stable
  key order. `voyabon::core::types`.
- **Fixed-step loop** - `advance(ticks)` increments the abstract tick clock; tick-aligned states.
  `voyabon::core::advance`.
- **Rules API shape (core)** - `getLegalActions(state)` -> `applyAction(state, action)` returning
  `std::expected<EngineState, ErrorRecord>`; core defines only `advance`. Per EV-43 the duel layer,
  not core, is the current game engine. `voyabon::core::rules`.
- **Project loader** - JSON files, validated: `project.json` (name, version, optional
  `format_version` - missing = 1, newer rejected), `cards/*.json` (id/name/cost/effects, cost <=
  INT32_MAX), `match_config.json` (players in [1, 1'000'000], max_ticks > 0), `decks/*.json` (id +
  card->quantity refs resolved; quantity <= 100'000, deck <= 1'000'000 cards). All errors collected
  as structured records. `voyabon::core::loader`. The same contract is exported as JSON Schema
  2020-12 by `voyabon::core::schema` (`voyabon schema`, MCP `get_project_schema`); the loaders stay
  authoritative, and cross-file invariants (resolved deck refs, unique ids, duel deck/player counts)
  are loader checks, not schema checks (EV-44).
- **Duel layer (`src/duel/`)** - the current game engine. `DuelConfig` (hp, starting_hand,
  draw_per_turn, starting_mana, mana_per_turn, mana_cap, deck_ids) validated against the project.
  `DuelState` (2 players, sequential instance ids, seed = hash of canonical deck contents). Rules:
  strict alternation, one tick per action; at the start of a player's turn their mana ceiling is
  `min(starting_mana + (turn-1) * mana_per_turn, mana_cap)` and the pool refills; playing a card
  spends its `cost` and unaffordable cards are not legal actions (`getLegalActions(state, project)`);
  played cards move to the played pile; acting player draws `draw_per_turn`; match ends on a player
  at 0 HP, tick cap (`max_ticks`), or both decks empty (`stalemate`). Effects (`src/duel/effects.*`):
  `damage`/`heal`/`draw`, each with an optional `self`/`enemy` target (defaults: damage->enemy,
  heal/draw->self), resolved in source order; damage floors at 0, heal caps at `DuelState.maxHp`,
  draw pulls from the target's deck; a self-destruct that drops both players to 0 loses for the actor.
  Policy: highest effect score (`2*(enemy damage - self damage) + effective self-heal - effective
  enemy-heal + self draw - enemy draw`), then lowest cost, then a seeded SplitMix64 hash; a play
  scoring <= 0 is skipped. **Mana is real - `cost` gates playability.** Hardening bounds: `hp` /
  `starting_hand` / `draw_per_turn` / `starting_mana` / `mana_per_turn` / `mana_cap` <= 1'000'000;
  effect amount and per-card per-type totals <= `kMaxDamage` (1'000'000); HP math runs in `int64`
  and floors at 0. Exports the `duel.json` schema and the stricter CardForge effect shape
  (`voyabon::duel::schema`, EV-44).
- **Project session (`voyabon::duel::loadProjectSession`)** - the one shared loader used by the CLI,
  MCP tools, agent loop, and viewport: core project first, then optional `duel.json`; keeps
  `coreErrors` / `duelErrors` separated so the agent can attribute stages. Replaces the former
  per-caller `loadAndValidate` copies (D-07).
- **Replay (`src/replay/`)** - `archiveMatch` (append-only JSONL: match_start + actions +
  checkpoints + match_end), `seekTo` (nearest checkpoint + tail replay), `runSimulation` (parallel
  `std::thread`, cap = hardware_concurrency, per-match deterministic seeds, scheduling-independent
  aggregate JSON; workers use per-worker partials reduced after `join`). `match_start` carries
  `format_version` (current 2; missing = 1, newer rejected on seek; v1 predates mana and is rejected
  rather than silently reinterpreted). Action lines carry `damage`/`heal`/`draw` totals when non-zero;
  state snapshots carry `max_hp` (missing = pre-effects state, defaulted on read, so v2 logs stay
  readable). Per-match lines interleave across workers by design; readers filter by `match_id`.
- **MCP server (`src/mcp/`)** - hand-rolled JSON-RPC 2025-06-18; `initialize`, `ping`,
  `notifications/initialized`; native `tools/list` + `tools/call`; write tools hidden unless
  `--allow-write`. Tools: `create_card` (write), `add_effect` (write), `compile_project` (write),
  `run_simulation` (read), `check_project` (read), `get_project_schema` (read). `check_project`
  never compiles; compilation is a separate write tool. Allowlisted dispatch, permission check,
  input validation, append-only audit log (`mcp-audit.jsonl`, cwd-relative by default, truncated
  per launch, no timestamps). Resource caps (D-04): `matches <= 1'000'000`, `jobs <= 4 *
  hardware_concurrency`, effects per card <= 64, card cost <= 1'000'000; stdio lines are capped at
  1 MiB (`--max-message-bytes`, EV-46). Over-limit input is a structured `ToolExecutionError`.
  Supported subset, limits, and the trust boundary (including the accepted absence of a wall-clock
  rate limiter) are documented in [`documents/mcp-conformance.md`](documents/mcp-conformance.md).
- **Schema export (`src/core/`, `src/duel/`)** - JSON Schema 2020-12 for `project.json`, cards,
  `match_config.json`, decks, the core effect record, `duel.json`, and the CardForge effect.
  `voyabon schema [--kind ...]` prints one kind or the default `$defs` bundle; MCP
  `get_project_schema` returns the same bundle. Tool input schemas stay in `tools/list` (EV-44).
- **Fuzz gate (`tests/fuzz_test.cpp`)** - deterministic mutation fuzzing (fixed seed + 300
  iterations per target) over `CardDefinition`/`EffectRecord`/`DuelConfig` JSON loaders,
  `dsl::compileCardSource`, `McpServer::handleLine`, and a one-file-mutated `core::loadProject`
  tree. Runs as ctest `voyabon-fuzz` and under both sanitizer builds; it found and fixed the DSL
  invalid-UTF-8 error path. It is not coverage-guided; see
  [`documents/fuzzing.md`](documents/fuzzing.md) (EV-47).
- **Card DSL (`src/dsl/`)** - `voyabon compile <project>` compiles `cards/*.dsl` to canonical
  `cards/*.json`. Grammar: `card <id>` (required), optional `name <text>` (defaults to id),
  `cost <n>` (required), `effect damage|heal <n> to self|enemy`, `effect draw <n> [to self|enemy]`
  (zero or more; default targets are omitted from JSON); blank lines and `#` comments ignored; CRLF
  accepted. All-or-nothing writes; deterministic re-compile; structured errors with file/line. JSON
  stays canonical; the loader ignores `.dsl`.
- **Agent loop (`src/agent/`)** - `voyabon check <project>`: `checkProject()` runs compile (optional)
  -> core load/validate -> duel config validate -> one deterministic `runDuel`, stopping at the
  first fatal stage. Returns `CheckReport` with per-stage `{ran, ok, detail}`, structured
  diagnostics `{severity, stage, code, message, context}`, and the `DuelSummary`. Deterministic JSON.
- **Viewport (`src/gui/`)** - `voyabon-gui` (Dear ImGui v1.93.1 + SDL3 release-3.4.22, SDL3
  renderer with the backend chosen at runtime). Renders `DuelState`; play mode via
  `duel::applyAction()` only.
  Hand cards use the draw-list `CardView` (rounded card, cost badge, colored effect lines with
  self/enemy targets, status footer, hover tooltip; EV-48); the action log shows
  damage/heal/draw totals. The Phase 4 sidebar lists cards/decks and the structured editor edits
  name/cost/effects with add/remove, undo/redo, discard, new-card popup, and atomic save (EV-49).
  Selecting a deck opens a deck editor for add/remove/quantity changes, saved atomically to the
  file whose JSON `id` matches; save reloads and restarts the duel so a new card is playable
  (EV-51).
  Save validates the draft, writes `cards/<id>.json`, reloads the project, and runs
  `checkProject(compile=false)`; "Compile + check" is confirmation-gated because it rewrites JSON
  from DSL. Diagnostics pane runs the same `CheckReport`. Split by responsibility into
  `project_io.*`, `viewport.*`, `render.*`, `card_view.*`, `editor_model.*`, `smoke.*`, `window.*`;
  rendering reads state only, mutation stays in `viewport.*`/`editor_model.*`. `--smoke` headless
  mode + ctest `voyabon-gui-smoke`. Windowed mode needs a display (WSLg/X11).

## Data flow

```
cards/*.dsl  -> voyabon compile -> cards/*.json (canonical)
voyabon check = compile -> loader/validation -> duel-config validation -> one match -> CheckReport
voyabon schema = JSON Schema 2020-12 (one kind or the $defs bundle) <- loaders' contract
JSON project (+ duel.json) -> loader -> duel state -> fixed-step simulation (one action/tick)
  -> replay log / result JSON -> JSONL archive (initial state + actions + checkpoints + match_end)
  -> seek by checkpoint + tail -> aggregates (winner/reason distribution, checksums)
MCP: tools/call -> allowlist + permission + caps -> same compile/check/sim/schema paths
```

## Dependency graph

`voyabon-core` (no external deps beyond JSON) <- `voyabon-duel` <- `voyabon-replay` <- `voyabon-cli`;
`voyabon-mcp` is built on core+duel+replay+dsl+agent and is CLI-independent. `voyabon-core` <-
`voyabon-dsl` <- `voyabon-agent` (also links core+duel) <- `voyabon-cli`/`voyabon-gui`. `voyabon-gui`
is the human viewport/diagnostics shell.

## External libraries

| Library | License | Purpose | Status |
|---|---|---|---|
| nlohmann/json (v3.11.3) | MIT | JSON parsing/serialization | active (FetchContent, tag + SHA256, core PUBLIC link) |
| GoogleTest (v1.15.2) | BSD-2-Clause | test framework | active (FetchContent, tag + SHA256) |
| Dear ImGui v1.93.1 | MIT | viewport/editor GUI | active (FetchContent, tag + SHA256; core + SDL3 backends) |
| SDL3 release-3.4.22 | zlib | windowing/input | active (FetchContent, tag + SHA256, static build) |

**Note:** every dependency archive is pinned by SHA256 `URL_HASH` (EV-50); changing a dependency
requires updating the URL, hash, and `THIRD_PARTY_NOTICES.md`/`LICENSES/` entry in the same commit.
Configure fails closed on a mismatch. The license bundle is installed under
`share/doc/voyabon/licenses/`.

## Configuration

Execution: native WSL Linux (Ubuntu 24.04). Build/test (Ninja, single-config):

- One command: `./verify.sh` - configure, build, run the gate.
- Configure: `cmake -B build -G Ninja`
- Build: `cmake --build build`
- Test: `ctest --test-dir build --output-on-failure` (no `--config`; Ninja is single-config).
- Sanitizers: `./verify-sanitizers.sh` (ASan+UBSan in `build-asan`, TSan in `build-tsan`; option
  `-DVOYABON_SANITIZE=address,undefined|thread`, first-party targets only). The TSan tests run
  under `setarch <arch> -R` because the runtime aborts with `unexpected memory mapping` on kernels
  with high-entropy ASLR; the script handles this automatically.
- Cross-build determinism: `./verify-determinism.sh` builds `build-det-o0` (Debug) and
  `build-det-o2` (RelWithDebInfo) and compares CLI output byte-for-byte; optional clang++ and
  `VOYABON_SECOND_CLI_BIN` (external binary for a second machine/architecture).
- Format: `cmake --build build --target format`; `format-check` verifies without writing. Targets
  are created only when `clang-format` is on PATH. `.clang-tidy` is opt-in (compile_commands.json).
- Install/package: `cmake --install build --prefix <prefix>`; then
  `cpack --config build/CPackConfig.cmake -G TGZ -B dist`; `./verify-install.sh` runs the full
  install/package smoke.
- No hosted CI by design (user decision, EV-27); the gate runs locally.
- Viewport: `./build/src/gui/voyabon-gui <project-path>` (needs WSLg/X11);
  `--smoke` is the headless check (ctest `voyabon-gui-smoke`).
- DSL: `./build/src/cli/voyabon compile <project-path>`.
- Agent loop: `./build/src/cli/voyabon check <project-path> [--no-compile] [--no-simulate]`.
- Schema: `./build/src/cli/voyabon schema [--kind project|card|match_config|deck|effect|duel|duel_effect|all]`.
- MCP: `./build/src/mcp/voyabon-mcp [--allow-write] [--allowed-tools name,...] [--max-message-bytes N] [--no-audit]`
  (stdio, newline-delimited JSON-RPC). Optional SDK conformance harness:
  `tests/mcp_conformance.mjs` with `MCP_BIN` + `MCP_PROJECT` set; see
  [`documents/mcp-conformance.md`](documents/mcp-conformance.md).
- Fuzz gate: `./build/tests/voyabon-fuzz-tests` (also ctest `voyabon-fuzz`); longer deterministic
  runs via `VOYABON_FUZZ_SEED` and `VOYABON_FUZZ_ITERATIONS` (cap 100,000). See
  [`documents/fuzzing.md`](documents/fuzzing.md).
- Performance budgets: ctest `voyabon-performance` (200 loads / 1000 ms; 64 mass-sim matches /
  2000 ms). It copies the showcase to the temp filesystem before measuring loads to avoid WSL 9p
  noise; measured values are GoogleTest properties (EV-54).

Project JSON files live under `projects/`.

## Coding standards

- C++23; international style (Google/LLVM): PascalCase types, camelCase functions, snake_case files,
  lowercase namespaces. No Unreal Engine style anywhere.
- Determinism: no floats in game state; seeded RNG only.
- Plain-text JSON for all project-facing data.
- No rendering/UI logic in `core` - headless only.
- AI-first: machine-readable output by default.

**Enforced:** `.clang-format` (4-space, 100-column, left-aligned pointers/references) is the
formatting authority; `format-check` is green. `.clang-tidy` is an opt-in baseline, and
`.editorconfig` supplies editor defaults. See known-issues Q-04/EV-52.

## Design rules (durable)

- Determinism everywhere; design target is bitwise-identical results across machines. x86-64 and
  `-O0` vs `-O2` are proven; cross-architecture is open (Q-08).
- Headless-first; viewport at M6.
- Rules-engine-first: legal actions then apply move.
- C++23 for all components (EV-17; supersedes Rust D-01/EV-02).
- AI-first philosophy (EV-17).
- JSON project files, schema-validated.
- Decisions recorded in `documents/AIWorkflow.md` with rationale; planned items stay labeled
  "planned".
- Hard rule: if web search fails, do not fabricate findings from memory or continue by assumption;
  say so and stop (EV-17).
- Unreal Engine study constraint: workflow/layout/component connections/rendering approach only -
  never copy code, branded identifiers (UObject, AActor, etc.), or style conventions (EV-17).

## Decision log

| ID | Decision | Source | Status |
|---|---|---|---|
| D-01 | Rust for the deterministic core | EV-02 | superseded by C++23 (EV-17) |
| D-02 | Milestone 1: deterministic core + duel game | EV-02 | decided |
| D-03 | Headless-first: no UI in Milestone 1 | EV-02 | decided |
| D-04 | Plain-text JSON project files | blueprint (EV-01) | decided |
| D-05 | In-process / headless agents; MCP-driven IDE | blueprint (EV-01) | implemented (M5 + M6c) |
| D-06 | Fixed-point backend: hand-rolled Q16.16 | EV-07/EV-17 | decided |
| D-07 | Git init timing | EV-10 | decided |
| D-08 | Duel game specifics (HP, effects) | EV-08/EV-25 | decided (EV-25) |
| D-09 | Markdown docs as plain ASCII | EV-11 | superseded by EV-22 |
| D-10 | Apache-2.0 for everything | EV-14 | decided |
| D-11 | Engine name: Voyabon Game Engine | EV-15 | decided |
| D-12 | Everything becomes Voyabon; CardForge is the showcase game | EV-16 | decided |
| D-13 | C++23 + AI-first + viewport at M6 (Dear ImGui + SDL3) | EV-17 | decided |
| D-14 | M1 scope: game-agnostic core only; abstract ticks; full skeleton schema | EV-21 | decided |
| D-15 | Duel game specifics + duel.json schema + deterministic policy | EV-25 | decided |
| D-16 | Replay & simulation backend specifics | EV-28 | decided |
| D-17 | MCP server scope | EV-29 | decided |
| D-18 | Windows -> native-Linux migration | EV-29/EV-30 | implemented |
| D-19 | M6a/M6b/M6c scope | EV-31/EV-32/EV-33/EV-34 | decided |
| D-20 | Documentation restructure: single `documents/` home, scope reinstated, roadmap made forward-looking, known-issues recorded | EV-35 (2026-12-05) | decided |
| D-21 | Phase 1 hardening: sanitizer option/gate, per-worker simulation aggregates, checked damage + bounded stats, MCP resource caps, format versions, shared project session | EV-36/EV-37 (2026-12-05) | implemented |
| D-22 | Phase 2 resource economy: mana ramp per turn (`starting_mana`/`mana_per_turn`/`mana_cap`), `cost` gates playability, policy = highest-damage affordable play | EV-38 (2026-12-05) | implemented |
| D-23 | Phase 4a addendum: visual cards - split GUI (D-08) + `CardView` draw-list now, effect/target rendering after Phase 2, sprites/artist editor deferred | EV-39 (2026-12-05) | implemented (split EV-42; CardView EV-48; sprites/artist editor deferred) |
| D-24 | Phase 2 effects: `damage`/`heal`/`draw` with self/enemy targets, shared resolver, effect-aware policy; `card` targeting deferred until a card-entity/board model | EV-40 (2026-12-05) | implemented |
| D-25 | Cross-build determinism gate: `-O0` vs `-O2` byte identity, optional clang++ and external binary | EV-41 (2026-12-05) | implemented |
| D-26 | GUI split by responsibility: project_io / viewport / render / smoke / window | EV-42 (2026-12-05) | implemented |
| D-27 | Ownership: duel layer is the current game engine; `core` is a deterministic library | EV-43 (2026-12-05) | decided |
| D-28 | Phase 3 schema export: JSON Schema 2020-12 in core+duel, `voyabon schema`, MCP `get_project_schema`; loaders authoritative | EV-44 (2026-12-05) | implemented |
| D-29 | Phase 3 MCP tools: write-gated `compile_project`, read-only `check_project`, read-only `get_project_schema` | EV-45 (2026-12-05) | implemented |
| D-30 | Phase 3 MCP conformance/trust boundary: 1 MiB line cap, documented subset + trust boundary, SDK conformance run; no wall-clock rate limiter | EV-46 (2026-12-05) | implemented |
| D-31 | Q-02 fuzzing: deterministic mutation gate (fixed seed/budget) over loaders, DSL, MCP framing, project loader; not coverage-guided | EV-47 (2026-12-05) | implemented |
| D-32 | Phase 4a CardView: draw-list cards with cost badge, effect/target lines, status footer; target selection deferred until card/board targeting | EV-48 (2026-12-05) | implemented |
| D-33 | Phase 4 IDE shell: JSON canonical for GUI edits, structured card editor, atomic save/reload, bounded undo/redo, confirmation-gated DSL compile | EV-49 (2026-12-06) | implemented and manually verified |
| D-34 | Supply-chain pinning: SHA256 `URL_HASH` on every `FetchContent` archive; URL/tag/hash change together | EV-50 (2026-12-06) | implemented |
| D-35 | Deck membership editing in the GUI: JSON canonical, atomic save, source file resolved by deck id, reload/restart so authored cards are playable; no deck creation/rename | EV-51 (2026-12-06) | implemented and manually verified |
| D-36 | Formatting: `.clang-format` is authoritative (LLVM base, 4-space, 100 col), one-time whole-tree format, optional `format`/`format-check`; `.clang-tidy` opt-in | EV-52 (2026-12-06) | implemented |
| D-37 | Distribution: `Runtime` install component (CLI/MCP/GUI + showcase + docs/licenses), CPack TGZ + SHA256, verbatim third-party licenses; no SDK install yet | EV-53 (2026-12-06) | implemented |
| D-38 | Performance budgets: ctest `voyabon-performance` (200 loads/1000 ms after local copy, 64 mass-sim matches/2000 ms) + v1.0.0 metadata | EV-54 (2026-12-06) | implemented; Phase 5 complete |

## Current project status

- **M0-M6 implementation:** complete and verified (see `documents/roadmap.md` history table and
  `documents/AIWorkflow.md`). `ctest` 16/16 green (194 GoogleTest cases); `./verify.sh` green.
- **Phase 1 hardening:** complete (EV-37). ASan+UBSan and TSan suites green; D-01..D-07 and Q-01
  closed with regression tests; project + replay formats versioned.
- **Phase 2 engine depth:** complete (EV-38/EV-40/EV-43). Mana, the effect system
  (`damage`/`heal`/`draw`, self/enemy targets, shared parser/resolver, effect-aware policy,
  `max_hp`, Mend/Insight/Siphon + control deck), and the ownership decision are done. Card/board
  targeting remains deferred until a card-entity/board model exists.
- **Phase 3 agent & MCP depth:** complete (EV-44/EV-45/EV-46/EV-47). Schema export, MCP
  compile/check/schema tools, the SDK conformance/trust-boundary pass, and the deterministic Q-02
  fuzz gate are done. Fuzzing is mutation-based with a fixed seed/budget, not coverage-guided.
- **Phase 4a visual cards:** complete (EV-48). Hand cards render as draw-list cards with a cost
  badge, colored effect/target lines, a status footer, and a hover tooltip. Sprites, animations,
  and the artist editor remain deferred.
- **Phase 4 IDE shell:** complete (EV-49/EV-51). Project sidebar, structured card editor, new-card
  flow, deck membership editing, atomic JSON save/reload, bounded undo/redo, and post-save
  diagnostics. The editor model is headless-tested (12 cases); the manual windowed click-through
  passed 2026-12-06 (create card -> add to deck -> play), with no automated GUI interaction test.
- **Phase 5 release readiness:** complete (v1.0.0). D-09 (EV-50), Q-04 (EV-52), Q-05 (EV-53), the
  performance budgets and v1.0.0 docs pass (EV-54) are closed; `verify-install.sh` and the
  clean-tree install were verified.
- **Product state:** v1.0.0 release-ready; the artist scene editor, networking, hosted CI, database
  event log, and cross-architecture proof remain explicit non-goals/open items.
- **Known defects:** Q-08 (cross-architecture determinism) remains open; Q-06 (no hosted CI) and
  Q-09 (manual GUI pass) are accepted for v1.0. Q-02/Q-03 are closed - see
  `documents/known-issues.md`.
- **Targets (eight modules / nine CMake targets):** voyabon-core, voyabon-duel, voyabon-replay,
  voyabon-mcp (+ `voyabon-mcp` executable), voyabon-dsl, voyabon-agent, voyabon-cli, voyabon-gui.

## Glossary

- **AI-native IDE** - an IDE designed for programmatic AI control as a first-class citizen.
- **MCP** - Model Context Protocol; open standard for AI <-> tool integration.
- **ECS** - Entity-Component-System; data-oriented architecture (not yet used - flat structs).
- **Fixed-step loop** - simulation advances in discrete ticks, not wall-clock frames.
- **Rules-engine-first** - a game layer exposes legal actions + apply-move, with no UI/rendering
  coupled in. The duel layer is the current engine; `core` is the deterministic library (EV-43).
- **Headless** - core run without a graphical client.
- **Build-play-read-fix loop** - author/compile -> validate -> run -> read diagnostics -> fix
  (`voyabon check`).
- **Q16.16** - fixed-point: 16 integer bits + 16 fractional bits, integer-backed.
- **DSL** - the card authoring syntax (damage/heal/draw, self/enemy targets) compiled to canonical JSON.
- **Mana curve** - per-turn mana ramp (`starting_mana + (turn-1) * mana_per_turn`, capped by
  `mana_cap`) that gates which cards are playable each turn.
- **CardView** - draw-list viewport widget for one hand card (cost badge, effect/target lines,
  status footer); it reports clicks back to the viewport boundary and never mutates state (EV-48).

## AI instructions for future sessions

1. Read [`documents/blueprint.md`](documents/blueprint.md) (vision), then
   [`documents/roadmap.md`](documents/roadmap.md) (completion bar, history, open items), then
   [`documents/known-issues.md`](documents/known-issues.md) (reality), then this file.
2. Do not assert unimplemented behavior as done. Planned/deferred items are labeled as such.
3. When a phase lands, update: Folder structure, Core components, Current status, and the roadmap
   history table. Record new decisions in `documents/AIWorkflow.md` with a new EV ID.
4. Keep this file compact - detail goes into the roadmap, decisions into the workflow log, defects
   into known-issues.
5. Hard rule: if web search fails, do not fabricate findings from memory; say so and stop.
6. Unreal Engine study constraint: workflow/layout/connections only - never copy code or branded
   identifiers.
7. Execution environment: native WSL Linux permanently. Do not use Windows-side OpenCode,
   PowerShell, or cmd for project commands (EV-20/EV-29/EV-30). Git is native:
   `git -C /mnt/d/Projects/MyOwnGameEngine`.

## Metadata

| Field | Value |
|---|---|
| Last Updated | 2026-12-06 (full accuracy audit after v1.0.0) |
| Last Full Scan | 2026-12-06 |
| Last Incremental Update | 2026-12-06 (AIHelper accuracy pass + roadmap/fuzzing/known-issues/engine-design/mcp/migration consistency) |
| Git Commit | `9782bf7` (v1.0.0 release commit; see `git log -1`) |
| Project Version | 1.0.0 |
| Architecture Version | 2 - C++23 + AI-first + viewport (EV-17) |
| AIHelper Version | 6.1 |
| Files Analyzed | AIHelper.md, README.md, CMakeLists.txt, tests/CMakeLists.txt, tests/performance_test.cpp, documents/roadmap.md, documents/known-issues.md, documents/AIWorkflow.md, documents/engine-design.md, src/gui/src/window.cpp, src/mcp/src/mcp.cpp, src/mcp/src/tools.cpp, src/mcp/include/voyabon/mcp.hpp, src/duel/src/duel_state.cpp, src/duel/src/duel_config.cpp, src/core/src/loader.cpp, src/core/src/types.cpp, src/cli/src/main.cpp, .clang-format, .gitattributes |
| Project Phase | M0-M6 + Phases 1-5 complete; v1.0.0 release-ready (Q-08 open; Q-06/Q-09 accepted) |
| Roadmap | documents/roadmap.md |
| Decisions | documents/AIWorkflow.md (EV-01-EV-54) |
| Known issues | documents/known-issues.md |
