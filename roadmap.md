# Voyabon Roadmap - Now to Completion

**Last updated:** 2026-12-05 (Milestones 6a + 6b + 6c ratified - EV-31/EV-32/EV-33/EV-34)
**Vision source of truth:** `Blueprint for an AI-Native IDE_ Architectures for Deterministic Simulation, Tool Integration, and Declarative Rules.md` (in the project root)

> Note: this file lives in the project root. It was originally drafted in the plan directory during the plan phase.

---

## Current state (as of 2026-12-05)

- Git repository initialized on `main` with `origin` remote configured (`git@github.com:Parsa-Mah/Voyabon.git`).
- CMake workspace created: root `CMakeLists.txt`, `src/core/` (voyabon-core static lib), `src/duel/` (voyabon-duel static lib, CardForge duel layer), `src/dsl/` (voyabon-dsl static lib, minimal card DSL - M6b), `src/agent/` (voyabon-agent static lib, build-play-read-fix loop - M6c), `src/cli/` (voyabon-cli executable "voyabon"), `src/gui/` (voyabon-gui executable - M6a/M6c).
- Milestone 1 COMPLETE: deterministic engine core implemented - fixed-point Q16.16, FNV-1a + SplitMix64, data-oriented state model, fixed-step `advance()`, rules-engine-first API, JSON project loader + validation, `voyabon validate` CLI. 28 GoogleTest cases green; CLI output hash-identical across runs.
- Milestone 2 IMPLEMENTED and RATIFIED: CardForge showcase game - `src/duel/` (duel config loader + validation, 2-player duel state, rules API, deterministic policy, `voyabon run` CLI) with `projects/cardforge/` (Fireball x2 decks, 2-player duel, 32 max ticks). 16 duel GoogleTest cases green (44 total across both suites); `voyabon validate`/`voyabon run` byte-identical across runs; CLI output hash-identical. Exit criteria verified; the duel-game specifics (20 HP, 4-card starting hand, 1 card-per-turn draw, deterministic play policy) are ratified by the user 2026-12-04 (EV-25, superseding EV-24's "proposed" label).
- Milestone 3 IMPLEMENTED: determinism & verification suite - 3 ctest tests green (`voyabon-core` 28 cases, `voyabon-duel` 16 cases, `voyabon-cli-determinism` CLI gate). The CLI gate runs `voyabon validate` and `voyabon run` twice each and asserts exit code 0, byte-identical stdout, and `"valid": true` both times. `ctest` is the single gate: no feature work proceeds on a red ctest.
- Native WSL Linux toolchain VERIFIED (2026-12-04, EV-29/EV-30): GNU g++ 13.3.0 + CMake 3.28.3 + Ninja 1.11.1 - workspace builds and `ctest` runs with all eleven suites green (28 core + 16 duel + 8 replay + 21 MCP + 19 DSL + 10 agent GoogleTest cases, plus the CLI, DSL, check, MCP and GUI gates).
- Milestone 4 IMPLEMENTED: replay & simulation backend - `src/replay/` (voyabon-replay), JSONL archive log (`voyabon archive`), checkpoint + tail seeking (`voyabon replay`), parallel mass-simulation (`voyabon simulate`). User-ratified 2026-12-04: JSONL log, checkpoint cadence 8 actions, std::thread cap = hardware_concurrency, full M4 scope. 8 new replay tests (4 ctest tests green total); CLI gate extended (validate + run + archive + simulate + replay byte-identical). Benchmark: ~146k matches/sec (hardware default, 1000 matches), ~35k matches/sec sequential.
- Milestone 5 COMPLETE: MCP server - `src/mcp/` static lib `voyabon-mcp` + `voyabon-mcp` stdio executable (hand-rolled JSON-RPC, native `tools/list` + `tools/call`, spec 2025-06-18, minimum tool set `create_card` / `add_effect` / `run_simulation`, allowlist + audit-log security harness, write tools gated by `--allow-write`). 21 GoogleTest cases green; `voyabon-mcp-determinism` stdio gate green; full end-to-end verified natively (details: docs/migration-to-native-linux.md).
- Milestone 6a IMPLEMENTED and RATIFIED 2026-12-05 (EV-31): `voyabon-gui` viewport (Dear ImGui v1.93.1 + SDL3 release-3.4.22) renders the CardForge duel and plays it through the rules API (play card / end turn / restart); `--smoke` headless mode is the ctest `voyabon-gui-smoke`. Windowed mode verified under WSLg (X11 + Wayland video drivers; SDL3 needs the documented Linux X11/Wayland dev packages).
- Milestone 6b IMPLEMENTED and RATIFIED 2026-12-05 (EV-32): `src/dsl/` static lib `voyabon-dsl` + `voyabon compile <project>` compile `cards/*.dsl` authoring sources (`card <id>`, optional `name <text>`, `cost <n>`, `effect damage <n> to enemy`) into canonical `cards/*.json`. JSON stays the canonical project format; errors are structured records with file/line; compiles are all-or-nothing and byte-identical on re-run. `projects/cardforge/cards/fireball.dsl` regenerates the showcase `fireball.json`. 19 GoogleTest cases + `voyabon-dsl-determinism` gate.
- Milestone 6c IMPLEMENTED and RATIFIED 2026-12-05 (EV-33/EV-34): `src/agent/` static lib `voyabon-agent` + `voyabon check <project>` run the in-process build-play-read-fix loop (compile DSL -> load/validate core -> validate duel config -> run one deterministic match -> structured diagnostics + full summary). Per-stage `{ran, ok, detail}` statuses; diagnostics are `{severity, stage, code, message, context}`; errors stop the loop, undecided matches are warnings. `voyabon-gui` gained a diagnostics pane ("Run check" / "Compile + check") and reloads the project after a successful compile. 10 GoogleTest cases + `voyabon-check-determinism` gate; 11/11 ctest green (102 GoogleTest cases total). M6 feature-complete and ratified; artist scene editor remains deferred.
- Execution environment: this project runs from native WSL Linux permanently (EV-20/EV-29/EV-30). OpenCode runs natively in WSL; the Windows-side OpenCode install is retired (PowerShell command instability and formatting issues). All project commands run from WSL - not PowerShell. **2026-12-04 (EV-29/EV-30): the Windows->native-Linux migration is COMPLETE** - Windows is a file repository only; everything except saving files happens in native Linux (native cmake/ninja/g++/ctest/git; Ninja single-config build; details: docs/migration-to-native-linux.md).

## Vision (from the blueprint)

Voyabon evolves from a Godot plugin into a standalone **AI-native IDE** for card game development, built on three pillars. The deterministic engine core is **Voyabon Game Engine**; the IDE shell and future GUI are components of the same project (e.g. "Voyabon IDE", "Voyabon GUI"). CardForge - the showcase game being made to demonstrate it - lives in `projects/cardforge/`.

1. **AI-Native Engine Core** - deterministic ECS-style simulation (fixed-point math, seeded RNG, fixed-step loop)
2. **IDE via MCP** - Model Context Protocol server so any AI assistant can programmatically control the IDE (with a security harness)
3. **High-Performance Simulation Backend** - headless, replay-capable mass-simulation

## Scope guardrails (non-negotiable, from the blueprint)

- No floating-point math in game state - deterministic fixed-point or integer arithmetic
- Seeded RNG derived from immutable session inputs (e.g., hash of deck contents)
- Fixed-step simulation loop decoupled from frame rate
- Plain-text JSON project files (GUI-independent, schema-validated)
- Rules-engine-first core: `getLegalActions()` -> `applyAction()` - a black box
- Headless-first: no UI in the first milestone; viewport arrives at M6

**AI-first philosophy (new, EV-17):** every design decision favors what is easier for an AI agent to do over human UX or visualization. Humans get a minimal terminal interface and, at M6, a viewport - but everything before that stays CLI-driven with machine-readable output.

---

## Milestones

### M0 - Foundation & tooling (complete)

**Goal:** working repository and toolchain so code can start.

- `git init`, `.gitignore` (CMake/Ninja artifacts), README - DONE
- CMake workspace: root `CMakeLists.txt` + `src/core/` (voyabon-core static lib) + `src/cli/` (voyabon-cli executable "voyabon") + `src/gui/` (voyabon-gui stub - M6) - DONE
- MSVC toolchain verified working (VS Community 2026 + MSVC 14.52 + Windows SDK 10.0.26100) - DONE (build verified 2026-12-03). SUPERSEDED 2026-12-04: the project now builds on the native WSL Linux toolchain (g++ 13.3.0 + CMake 3.28.3 + Ninja) - see EV-29/EV-30.

**Exit criteria:** workspace builds; `ctest` runs (possibly empty); git repo initialized. - MET 2026-12-03 (build verified; the voyabon-core GoogleTest suite passes - 28 cases; the VS multi-config generator then required an explicit `-C <config>` for `ctest`). Note: M0 is historical - the project now builds with Ninja (single-config) and plain `ctest` - see EV-29/EV-30.
**Depends on:** none remaining for M0.

### M1 - Deterministic engine core (Milestone 1) - COMPLETE 2026-12-03

**Goal:** a deterministic simulation engine with no UI and no external dependencies beyond JSON.

Scope decisions (ratified during planning): game-agnostic core only (no CardForge/duel logic - M2), EV-08 deferred to M2, ticks are an abstract clock (advance increments tickCount only), full skeleton schema (manifest + cards + match config + decks) validated on load.

In scope:
- Fixed-point (Q16.16) arithmetic, integer-backed - no floats in game state
- Deterministic PRNG seeded from a hash of deck contents (no std `Hash`)
- Data-oriented state: cards, players, hands, boards - JSON-serializable
- Fixed-step `advance(ticks)` - every observable moment corresponds to a tick count
- Rules-engine-first API: `getLegalActions(state)` -> `applyAction(state, action)` -> deterministic result
- Project JSON loader with schema validation

Out of scope: UI, MCP server, replay persistence.

**Exit criteria:** same seed + same action list -> byte-identical serialized state; `advance(N)` in one call == N single-tick advances; malformed projects rejected by validation. - MET 2026-12-03 (28 GoogleTest cases green: FixedPoint arithmetic + range rejection, FNV-1a/SplitMix64 known vectors, state serialization byte-identity + JSON round-trip, tick-alignment invariant, rules API determinism, loader validation of valid + malformed projects; `voyabon validate` CLI byte-identical across runs).
**Depends on:** M0.

### M2 - CardForge showcase game + headless runner

**Goal:** one fully playable card game end-to-end, headless.

In scope:
- `projects/cardforge/` JSON project (the CardForge showcase game): card definitions (e.g. Fireball), match config, decks
- 2-player duel (20 HP each), turn order, legal actions (play a card / end turn)
- Structured JSON effect records (e.g. `damage`) applied by the engine
- `voyabon run` CLI: load project + match, apply the seeded action sequence, print replay log + result

Implemented 2026-12-04 (EV-24, ratified 2026-12-04 by EV-25): 2-player, strict turn alternation (one tick per action), 20 HP, 4-card starting hand, 1 card draw per turn, Fireball deals 6 damage (cost 4), only the `damage` effect type supported in the duel layer (unknown effect types rejected). CardForge: 2x 8-card Fireball decks, 32 max ticks. Specific numbers are RATIFIED by the user (EV-25).
**Exit criteria - MET:** repeated invocations produce byte-identical output; game is fully playable via CLI (`voyabon run`).
**Depends on:** M1.

### M3 - Determinism & verification suite

**Goal:** prove the core before it is trusted.

- Determinism tests (byte-identical serialized state)
- Tick-alignment tests (advance(N) == N single-tick advances)
- JSON round-trip and validation tests
- `ctest` as the single gate before any feature work

Implemented 2026-12-04 (EV-26): the three suites above were already green at M1/M2 (28 core + 16 duel cases). M3 added the CLI-level gate - `voyabon-cli-determinism` (`tests/cli_determinism.cmake`) runs the built `voyabon` binary twice per subcommand (`validate`, `run`) and asserts exit code 0, byte-identical stdout, and `"valid": true` in the output. The canonical test command is now documented as the single gate before any feature work: `ctest --test-dir build -C <config> --output-on-failure` (plain `ctest` fails - multi-config requires `-C`).
**Exit criteria - MET 2026-12-04:** determinism, tick-alignment, JSON round-trip and validation all green; `ctest` is the single gate, now also exercised end-to-end through the CLI.
**Depends on:** M1/M2.

### M4 - Replay & simulation backend

**Goal:** headless mass-simulation and deterministic replay.

- Action logging (initial state + action log) for long-term archival
- Periodic checkpointing (state snapshot every N events) for seeking
- Headless runner: thousands of matches in parallel, no renderer
- Local append-only event log (decide later: JSONL vs. SQLite vs. PostgreSQL)
- (Optional, later) delta serialization for instant/reverse replay

Implemented 2026-12-04 (EV-28): `src/replay/` - `voyabon archive` (appends an initial-state + action + checkpoint + match_end event stream to an append-only JSONL log), `voyabon replay` (checkpoint + tail seeking, byte-identical to full replay across all ticks), `voyabon simulate` (parallel mass-sim via std::thread, cap = hardware_concurrency; per-match deterministic seeds; scheduling-independent aggregate JSON; timing on stderr; optional `--log`). User-ratified 2026-12-04: JSONL log format (overriding the earlier SQLite pick), checkpoint cadence 8 actions, std::thread parallelism, full M4 scope.
**Exit criteria - MET 2026-12-04:** seeking = checkpoint + tail replay (tested for every tick of an archived match); measurable speedup (action-count avoided; full match is 7 actions, seek at tick 5+ avoids the pre-checkpoint prefix; benchmark ~146k matches/sec default, ~35k sequential); mass-simulation throughput benchmarked.
**Depends on:** M3.

### M5 - MCP server (IDE integration layer) - COMPLETE (EV-29/EV-30)

**Goal:** external AI agents can programmatically control Voyabon via MCP.

- MCP-compliant server with native `tools/list` + `tools/call` discovery (NOT tool-search meta-tools - 3 tools are too few to warrant them)
- Tools: `create_card`, `add_effect`, `run_simulation` (minimum set)
- Security harness: allowlisted dispatch, permission checks (write tools refused unless `--allow-write`), validation, append-only audit log

Implemented 2026-12-04 (EV-29/EV-30): stdio + hand-rolled JSON-RPC in `src/mcp/` (no MCP SDK dependency) - `voyabon-mcp` static lib + stdio executable (binary name `voyabon-mcp`). Protocol 2025-06-18. `create_card`/`add_effect` write project files, gated by allowlist + audit log; `run_simulation` is read-only (wraps `voyabon::replay::runSimulation`, requires a valid `duel.json`). Write tools hidden from `tools/list` when unavailable. Built natively in WSL (Ninja single-config).
**Exit criteria:** a client can discover and call tools; unauthorized/invalid calls are rejected and logged. - MET 2026-12-04: 21 GoogleTest cases green (`tests/mcp_test.cpp`); `voyabon-mcp-determinism` stdio gate green (byte-identical stdout + audit log across runs); full end-to-end verified natively (all three tools + audit log, write-refusal without `--allow-write`).
**Depends on:** M2/M3 (recommended after M4).

### M6 - IDE shell & declarative rules + viewport (close-out, phased M6a-M6c)

**Goal:** a working IDE where AI agents author and simulate cards, with a human-facing viewport for testing and editing.

Phased plan (one umbrella milestone, ratified 2026-12-05):

- **M6a - Viewport: render + play mode** - DONE and RATIFIED 2026-12-05 (EV-31). Dear ImGui v1.93.1 + SDL3 release-3.4.22 (FetchContent-pinned); `voyabon-gui` renders `DuelState` (HP/hands/decks/tick/winner) and plays the duel via the rules API (play card / end turn / restart); `--smoke` headless mode + ctest `voyabon-gui-smoke`.
- **M6b - DSL (minimal, damage-only)** - DONE and RATIFIED 2026-12-05 (EV-32). `src/dsl/` (`voyabon-dsl`) + `voyabon compile <project>` compile `card <id>` / optional `name <text>` / `cost <n>` / `effect damage <n> to enemy` from `cards/*.dsl` into canonical `cards/*.json`; canonical project files stay JSON; structured validation errors (file/line); all-or-nothing writes; deterministic re-compile (`voyabon-dsl-determinism`).
- **M6c - In-process build-play-read-fix loop** - DONE and RATIFIED 2026-12-05 (EV-33/EV-34). `src/agent/` (`voyabon-agent`) + `voyabon check <project>`: compile DSL -> load/validate -> run headless duel -> structured diagnostics + full summary; per-stage statuses; `--no-compile`/`--no-simulate`; viewport diagnostics pane with reload after a successful compile (`voyabon-gui`); `voyabon-check-determinism` gate.
- **Deferred (post-M6): artist scene/object editor** (position/size/color/luminosity) - the core has no scene-node model; reopening it needs a new data model + EV entry.

**Exit criteria:** user can author a card via DSL -> agent runs it headlessly -> agent reads diagnostics -> user sees a validated result; viewport renders current game state and allows property edits through the rules API. - M6a portion MET 2026-12-05 (viewport renders and plays through the rules API). M6b portion MET 2026-12-05 (DSL source compiles to canonical JSON, the compiled project loads/validates through the core, and re-compile is byte-identical). M6c portion MET 2026-12-05 (`voyabon check` compiles a `.dsl` source, validates, runs a headless match, and returns structured diagnostics + a full summary; the viewport shows the same report; `voyabon-check-determinism` proves the loop is byte-identical across runs).
**Depends on:** M5.

---

## Completion bar

Voyabon is "complete" for the blueprint's purposes when:

1. Determinism is proven (M3)
2. The headless backend supports mass-simulation and replay (M4)
3. The IDE is MCP-controlled with a security harness (M5)
4. An agent can author content and run simulations autonomously, with a human viewport for testing and editing (M6)

## Deferred / out of scope (tracked, not scheduled)

- Full ECS framework adoption - revisit after M1 proves the data model
- PostgreSQL event log - after M4 (local file first)
- Delta serialization for reverse replay - optional, post-M4

## Open decisions (tracked in AIWorkflow.md)

- Toolchain install method (EV-06) - RESOLVED 2026-12-03 (VS Community 2026 + MSVC 14.52 + Windows SDK 10.0.26100 verified working; see EV-18/EV-19); SUPERSEDED 2026-12-04 (EV-29/EV-30: native WSL Linux toolchain - g++ 13.3.0 + CMake 3.28.3 + Ninja; see docs/migration-to-native-linux.md). Execution environment (EV-20): project runs from native WSL Linux permanently - see AIHelper.md / AIWorkflow.md.
- Fixed-point backend: RESOLVED as hand-rolled in-core Q16.16 (EV-07, EV-17)
- Git remote (EV-09) - `origin` exists (`git@github.com:Parsa-Mah/Voyabon.git`); push is enabled - the user gave the go-ahead 2026-12-03
- Toolchain migration (EV-29/EV-30) - COMPLETE 2026-12-04: cut Windows out of the equation except as a file repository; everything else happens in native WSL Linux. Native toolchain installed and verified; stale Windows build/ removed; Ninja single-config build + 11/11 ctest tests green; see docs/migration-to-native-linux.md.
- M6c agent-loop defaults (EV-33) - `voyabon check` defaults (compile+simulate), the `CheckReport` shape and the warning semantics are implemented 2026-12-05 and **RATIFIED by the user 2026-12-05** (EV-34).
