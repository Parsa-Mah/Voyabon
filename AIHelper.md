# AIHelper.md - Voyabon

Compact, factual knowledge base for AI assistants working on this project. Describes the project, not the
tasks. Read this before exploring the repository; it is the index, not the source of truth.

**Status:** Milestones 6a (viewport) and 6b (minimal damage-only DSL) IMPLEMENTED and RATIFIED 2026-12-05 (EV-31/EV-32); Milestone 6c (in-process build-play-read-fix loop) IMPLEMENTED and RATIFIED 2026-12-05 (EV-33/EV-34). Milestones 1-5 complete (core, CardForge duel layer + `voyabon run`, determinism & verification suite, replay & simulation backend, MCP server - all numbers RATIFIED by the user 2026-12-04). Git repo initialized on `main` with `origin` remote configured, CMake workspace built, Apache-2.0 license in place, 102 GoogleTest cases passing (28 core + 16 duel + 8 replay + 21 MCP + 19 DSL + 10 agent), 11 ctest tests green (core, duel, replay, DSL suite, DSL determinism gate, agent suite, check determinism gate, CLI determinism gate, MCP suite, MCP stdio gate, GUI smoke gate), all five original CLI subcommands byte-identical across runs (gate-enforced, EV-26/EV-28); `compile` is covered by the DSL determinism gate (EV-32) and `check` by the check determinism gate (EV-33). Duel-game numbers (20 HP, 4 starting hand, 1 draw/turn, 6-damage Fireball) are ratified (EV-25). Replay specifics (JSONL log, checkpoint cadence 8 actions, std::thread mass-sim) are ratified (EV-28). MCP server built natively in WSL (EV-29/EV-30): MCP server + tools + security harness built, 21-case GoogleTest suite + stdio determinism gate green, full end-to-end verified natively (see docs/migration-to-native-linux.md).

**Execution environment:** this project runs from WSL (Ubuntu, Linux-native) permanently. OpenCode runs natively in WSL; the Windows-side OpenCode install is retired (PowerShell command instability and formatting issues). The workspace itself stays on the Windows `D:\Projects\MyOwnGameEngine` drive (visible as `/mnt/d/Projects/MyOwnGameEngine`) as a file repository ONLY (EV-29/EV-30): all project commands, builds, tests, git and toolchain run natively in WSL Linux - cmake, ctest, ninja, g++, git are all native WSL binaries. LM Studio runs on the Windows host and is reached from WSL over localhost.

## Project summary

Voyabon - an AI-native game development IDE for card games. It evolves from a Godot plugin into a
standalone IDE designed so AI agents are first-class citizens of the workflow: building, simulating, and
verifying projects programmatically. The vision is defined by the blueprint document in the project root;
this file is the map, not the source of truth.

**Showcase game:** CardForge - the card game built with Voyabon to demonstrate it (`projects/cardforge/`, implemented and ratified - see EV-24/EV-25).

The deterministic engine core is **Voyabon Game Engine**; the duel layer (`src/duel/`) is the CardForge showcase game built on top of it; the IDE shell and future GUI are components of the same project (e.g. "Voyabon IDE", "Voyabon GUI").

## Project goals

1. Deterministic simulation core (fixed-point math, seeded RNG, fixed-step loop)
2. IDE integration via Model Context Protocol (MCP), with a security harness
3. Headless, replay-capable simulation backend
4. Declarative rules for card abilities

## High-level architecture (core + duel + MCP + viewport implemented; IDE shell in progress)

Three pillars, per the blueprint:

```
Engine Core (ECS-style, deterministic)
  |- Plain-text JSON project files (schema-validated)
  |- Rules-engine-first API: getLegalActions() -> applyAction()
        |--> Headless Simulation Backend (replay, mass-sim)
        |--> MCP Server (tool-search discovery, allowlisted security harness) --> IDE shell / external AI agents
```

Determinism is non-negotiable: no floating-point in game state; fixed-point arithmetic; seeded RNG from
immutable session inputs; fixed-step simulation decoupled from rendering.

**AI-first philosophy (EV-17):** every design decision favors what is easier for an AI agent to do over human UX or visualization. Humans get a minimal terminal interface and, at M6, a viewport - but everything before that stays CLI-driven with machine-readable output.

## Folder structure

Actual today (2026-12-05):

| Path | Status | Purpose |
|---|---|---|
| `Blueprint for an AI-Native IDE_ ...md` | exists | vision source of truth |
| `roadmap.md` | exists | detailed plan M0-M6 to completion |
| `AIWorkflow.md` | exists | decisions & event log (EV-01-EV-33) |
| `AIHelper.md` | this file | project knowledge base |
| `README.md` | exists | project vision + documents index |
| `docs/engine-design.md` | exists | full engine design in C++23 (fixed-point, RNG, state model, rules API, CLI shape, DSL, agent loop, viewport) |
| `docs/migration-to-native-linux.md` | exists | full state + migration checklist for the Windows->native-Linux migration (EV-29) and the MCP server |
| `.gitignore` | exists | ignores CMake/Ninja artifacts + generated index |
| `LICENSE` | exists | Apache-2.0 license for the whole repo |
| `.git/` | exists | initialized on `main`, `origin` remote configured |
| `CMakeLists.txt` | exists | workspace root (C++23, eight targets) |
| `src/core/` | exists | voyabon-core static lib: fixed_point, hash, rng, error_record, types, rules, project, loader |
| `src/duel/` | exists | voyabon-duel static lib: CardForge duel layer (config loader + validation, full-state JSON round-trip, state + rules API, deterministic policy, run loop with optional event hook) |
| `src/cli/` | exists | voyabon-cli executable "voyabon": `validate`, `compile`, `check`, `run`, `archive`, `replay`, `simulate` subcommands (headless runner, M1-M6c) |
| `src/gui/` | exists (M6a + M6c COMPLETE) | voyabon-gui executable: Dear ImGui + SDL3 viewport (render + play mode through the duel rules API; diagnostics pane; `--smoke` headless mode) |
| `src/replay/` | exists | voyabon-replay static lib: JSONL archive log writer/reader, checkpoint + tail seeking, mass-simulation runner (M4) |
| `src/mcp/` | exists (M5 COMPLETE) | voyabon-mcp static lib + voyabon-mcp stdio executable: MCP server (JSON-RPC 2025-06-18, native tools/list + tools/call, minimum tool set create_card/add_effect/run_simulation, allowlist + security harness + audit log) - see docs/migration-to-native-linux.md |
| `src/dsl/` | exists (M6b COMPLETE) | voyabon-dsl static lib: minimal damage-only card DSL compiler (`cards/*.dsl` -> canonical `cards/*.json`, structured errors, all-or-nothing, deterministic re-compile) |
| `src/agent/` | exists (M6c COMPLETE) | voyabon-agent static lib: in-process build-play-read-fix loop (`checkProject` -> compile -> load/validate -> run headless match -> per-stage statuses + structured diagnostics + full summary) |
| `tests/` | exists | voyabon-core + voyabon-duel + voyabon-replay + voyabon-mcp + voyabon-dsl + voyabon-agent GoogleTest suites (102 cases) + `cli_determinism.cmake` + `mcp_determinism.cmake` + `dsl_determinism.cmake` + `check_determinism.cmake` gates (11 ctest tests) |
| `verify.sh` | exists | one-command local gate: build + ctest (EV-27) |
| `projects/cardforge/` | exists | CardForge showcase game JSON project: Fireball card (`cards/fireball.dsl` authoring source + generated `cards/fireball.json`), 2-player duel config, match config (2 players, 32 max ticks), 2x 8-card Fireball decks |

Deferred (no code exists; do not reference as existing):

| Item | Status | Purpose |
|---|---|---|
| Artist scene/object editor | deferred post-M6 | position/size/color/luminosity editing - the core has no scene-node model yet; reopening needs a new data model + EV entry |

## Critical files & documents

- `Blueprint for an AI-Native IDE_ ...md` - the vision. Read at the start of any session.
- `roadmap.md` - M0 Foundation & tooling -> M1 deterministic engine core (complete) -> M2 CardForge showcase game + headless runner (complete, ratified) -> M3 determinism & verification suite (complete) -> M4 replay & simulation backend (complete) -> M5 MCP server (complete) -> M6 IDE shell + viewport (M6a viewport + M6b DSL ratified; M6c agent loop implemented).
- `AIWorkflow.md` - every decision made so far (EV-01-EV-33), plus how decisions are made.
- `docs/engine-design.md` - full engine design in C++23.
- `AIHelper.md` - this file.

## Core components (implemented in voyabon-core / voyabon-duel)

- **Fixed-point arithmetic** - Q16.16, integer-backed; no floats anywhere in game state. Backend: hand-rolled in-core (EV-07 resolved, EV-17). Implemented in `voyabon::core::Fixed` (checked arithmetic, overflow rejected, never wraps).
- **Seeded RNG** - FNV-1a 64-bit hash (hand-rolled, never std::hash) + SplitMix64; seeded from a canonical hash of deck contents. Implemented in `voyabon::core::hash` / `voyabon::core::SplitMix64`.
- **Data-oriented state** - `EngineState` (tickCount, seedHash hex string, players, board) with `CardDefinition`, `EffectRecord` (game-agnostic structured records, type + payload), `CardInstance` (deterministic integer-backed identity), minimal `Player` (no HP/game-specific fields - those live in the duel layer, EV-24/EV-25); JSON-serializable with stable key order; no entity-identity smuggling. Implemented in `voyabon::core::types`.
- **Fixed-step loop** - `advance(ticks)` increments the abstract tick clock; tick-aligned states. Implemented in `voyabon::core::advance`.
- **Rules-engine-first API** - `getLegalActions(state)` -> `applyAction(state, action)` (returns `std::expected<EngineState, ErrorRecord>`); black-box, testable. Core defines one legal action: `advance`. Implemented in `voyabon::core::rules`.
- **Project loader** - JSON files, schema-validated; malformed projects are rejected. `voyabon::core::loadProject(path)` validates: project.json (name, version), cards/*.json (id/name/cost/effects), match_config.json (players >= 1, max_ticks > 0), decks/*.json (id + card->quantity refs resolved against cards/). All errors collected as structured records. Implemented in `voyabon::core::loader`.
- **Headless CLI** - `voyabon validate <project>` prints `{ valid, errors: [...] }` JSON, exit 0/1 (also validates `duel.json` when the project carries one). `voyabon compile <project>` compiles `cards/*.dsl` to canonical `cards/*.json` (M6b). `voyabon check <project> [--no-compile] [--no-simulate]` runs the full build-play-read-fix loop (compile -> load/validate -> run one headless match -> structured diagnostics + full summary), exit 0/1 (M6c). `voyabon run <project>` plays the CardForge duel and prints the replay log + result as JSON, exit 0/1. `voyabon archive <project> [--log PATH]` streams one match into an append-only JSONL log (default `replays.jsonl`); `voyabon replay <log> --project <path> --match <id> --to-tick N` seeks a past tick by checkpoint + tail replay; `voyabon simulate <project> --matches N [--jobs J] [--log PATH]` mass-simulates in parallel (std::thread, cap = hardware_concurrency) with scheduling-independent aggregate JSON (timing on stderr). All machine-readable. Implemented in `src/cli` on top of `voyabon-duel`, `voyabon-replay`, `voyabon-dsl` and `voyabon-agent`. The `voyabon-cli-determinism` gate test runs the five original subcommands twice against `projects/cardforge` and asserts exit code 0, byte-identical stdout, and `"valid": true`; `voyabon-dsl-determinism` covers `compile` and `voyabon-check-determinism` covers `check` - ctest is the single gate before any feature work (EV-26/EV-28/EV-32/EV-33).
- **Duel layer (src/duel/, EV-24/EV-25)** - `DuelConfig` (`hp`, `starting_hand`, `draw_per_turn`, `deck_ids`) validated against the project (exactly one deck per player, known deck ids, every card effect interpretable by the duel layer - only `damage` with integer `amount` >= 1). `DuelState` (2 players, sequential instance ids, seed = hash of canonical deck contents). Rules: strict alternation, one tick per action (play 1 tick / end turn 1 tick); damage targets the enemy, floors at 0; played cards move to the played-pile; the acting player draws `draw_per_turn` cards (skipped when the deck is empty); match ends on first 0-HP enemy (winner = opponent), a tick-cap hit, or both players running dry (recorded as `max_ticks` / `stalemate`). Deterministic action selection: lowest-cost playable card, tie-broken by highest total damage, then by a seeded SplitMix64 hash of (seed, tick, currentPlayer, cardId); falls back to end turn. Implemented in `src/duel`.
- **MCP server (src/mcp/, EV-29/EV-30 - M5 COMPLETE)** - `voyabon-mcp` static lib + `voyabon-mcp` stdio executable (hand-rolled JSON-RPC, no MCP SDK). Protocol 2025-06-18; `initialize` handshake; `ping`; `notifications/initialized`; request-before-initialize rejected (-32600). Native `tools/list` + `tools/call` (write tools hidden unless `--allow-write`). Minimum tool set: `create_card` (write, validates project+id+name+cost+effects, writes `cards/<id>.json`, refuses to overwrite, re-validates project), `add_effect` (write, appends effect to the card file, re-validates project), `run_simulation` (read, wraps `voyabon::replay::runSimulation`, requires valid `duel.json`). Security harness on every call: allowlisted dispatch (unknown tools refused + logged), permission check (write tools refused without `--allow-write`), per-tool input validation, append-only audit log (`mcp-audit.jsonl` in cwd by default, truncate per launch, no timestamps). `duel::duelLayerAcceptsEffect()` exposed publicly (backward-compatible). 21 GoogleTest cases (`tests/mcp_test.cpp`) + `voyabon-mcp-determinism` stdio gate (byte-identical stdout/audit log across runs) - all green.
- **Viewport (M6a, EV-31 - RATIFIED 2026-12-05)** - `voyabon-gui` (Dear ImGui v1.93.1 + SDL3 release-3.4.22, SDL_Renderer software backend). Renders `DuelState` (HP bars, hands, deck/played counts, current player, tick, winner/outcome); play mode: per-card Play / End turn / Restart, every change via `duel::applyAction()` (no raw state mutation); UI-only action log. Match-end detection mirrors the run loop (`eliminated` / `max_ticks` / `stalemate`). M6c adds a diagnostics pane ("Run check" / "Compile + check", stage statuses, match outcome, every diagnostic with severity colors; runs once at startup with compile off). `--smoke` headless mode + ctest `voyabon-gui-smoke`. Windowed mode needs a display (WSLg/X11).
- **Card DSL (M6b, EV-32 - RATIFIED 2026-12-05)** - `voyabon-dsl` static lib (`src/dsl/`) + `voyabon compile <project>` subcommand. Grammar: `card <id>` (required), optional `name <text>` (defaults to id), `cost <n>` (required), `effect damage <n> to enemy` (zero or more); blank lines and `#` comments ignored; CRLF accepted. Reads `cards/*.dsl` in lexicographic order, validates every source before writing (all-or-nothing), and emits canonical `cards/<id>.json` via `CardDefinition::toJSON().dump(2)` - recompiling is byte-identical. Errors are structured `ErrorRecord`s with file/line/directive context. JSON stays the canonical project format; the loader ignores `.dsl`. `projects/cardforge/cards/fireball.dsl` regenerates the showcase Fireball JSON.
- **Agent loop (M6c, EV-33/EV-34 - RATIFIED 2026-12-05)** - `voyabon-agent` static lib (`src/agent/`) + `voyabon check <project>`: `checkProject()` runs compile (optional) -> core load/validate -> duel config validate -> one deterministic `runDuel`, stopping at the first fatal stage. Returns a `CheckReport` with per-stage `{ran, ok, detail}`, structured diagnostics `{severity, stage, code, message, context}` (error/warning/info; missing duel config is an error when simulating; `max_ticks`/`stalemate` are warnings), and the full `DuelSummary`. Deterministic JSON, byte-identical across runs (`voyabon-check-determinism`). The viewport renders the same report in its diagnostics pane and reloads the project from disk after a successful compile.

## Data flow

DSL card source (`cards/*.dsl`, optional authoring layer) -> `voyabon compile` -> canonical JSON project (`cards/*.json`).
`voyabon check` (agent loop) = compile -> loader/validation -> duel-config validation -> one headless match -> `CheckReport` (stage statuses + diagnostics + summary).
JSON project (+ duel.json) -> loader/validation -> duel state -> fixed-step simulation (one action per tick)
-> replay log / result JSON -> JSONL archive log (initial state + actions + checkpoints + match_end) -> seek by checkpoint + tail -> aggregates (winner/reason distribution, checksums).

## Dependency graph

`voyabon-core` (no external deps beyond JSON) <- `voyabon-duel` (CardForge duel layer) <- `voyabon-replay` (archive/seek/mass-sim) <- `voyabon-cli` (`validate`, `compile`, `check`, `run`, `archive`, `replay`, `simulate`); `voyabon-mcp` (MCP server, M5) <- `voyabon-cli`-independent, built on core+duel+replay. `voyabon-core` <- `voyabon-dsl` (M6b DSL compiler) <- `voyabon-agent` (M6c build-play-read-fix loop) <- `voyabon-cli`/`voyabon-gui`; `voyabon-agent` also links core+duel. `voyabon-gui` is the human viewport/diagnostics shell.
`voyabon-core` is the single source of truth for game-agnostic state; the duel layer owns all CardForge-specific state on top of it.

## External libraries

| Library | License | Purpose | Status |
|---|---|---|---|
| nlohmann/json (v3.11.3) | MIT | JSON parsing/serialization | active via FetchContent (pinned tag, voyabon-core PUBLIC link) |
| GoogleTest (v1.15.2) | BSD-2-Clause | Test framework for determinism and validation tests | active via FetchContent (pinned tag, first smoke test) |
| Dear ImGui v1.93.1 | MIT | Viewport/editor GUI (M6) | active via FetchContent (pinned tag; core + SDL3 backends compiled into voyabon-gui) |
| SDL3 release-3.4.22 | zlib | Windowing/input for the viewport (M6) | active via FetchContent (pinned tag, static build; needs Linux X11/Wayland dev packages) |

## Configuration

Execution: native WSL Linux (Ubuntu 24.04) - see **Execution environment** above (EV-29/EV-30: Linux-native toolchain; Windows is a file repository only). Builds / test commands (Ninja, single-config):

- One command: `./verify.sh` - configures (Ninja), builds, and runs the gate in one step (EV-27/EV-30)
- Configure: `cmake -B build -G Ninja`
- Build: `cmake --build build`
- Test: `ctest --test-dir build --output-on-failure`. No hosted CI by design (user decision 2026-12-04, see EV-27) - the gate runs locally.
- Viewport (M6a): `./build/src/gui/voyabon-gui <project-path>` opens the window (WSLg/X11); `./build/src/gui/voyabon-gui <project-path> --smoke` is the headless check (also ctest `voyabon-gui-smoke`). SDL3 requires the Linux X11/Wayland development packages (installed 2026-12-05: `libx11-dev`, `libxext-dev`, `libxrandr-dev`, `libxcursor-dev`, `libxfixes-dev`, `libxi-dev`, `libxss-dev`, `libxtst-dev`, `libxrender-dev`, `libxkbcommon-dev`, `libwayland-dev`, `wayland-protocols`, `libdecor-0-dev`, `libegl1-mesa-dev`, `libgl1-mesa-dev`, `libdrm-dev`, `libgbm-dev`, `libudev-dev`, `libdbus-1-dev`, `pkg-config`) - a new system dependency beyond FetchContent.
- Card DSL (M6b): `./build/src/cli/voyabon compile <project-path>` compiles `cards/*.dsl` to canonical `cards/*.json` and prints `{ valid, cards, files, errors }`; `voyabon-dsl-determinism` recompiles a copied CardForge project twice and compares bytes.
- Agent loop (M6c): `./build/src/cli/voyabon check <project-path>` runs compile -> validate -> one headless match and prints `{ ok, valid, stages, diagnostics, summary }`; `--no-compile` / `--no-simulate` skip stages. The GUI diagnostics pane runs the same report (`Run check` = read-only, `Compile + check` = full loop); `voyabon-check-determinism` copies CardForge, removes the generated JSON, and asserts the loop report + generated cards are byte-identical across runs.

Project JSON files live under `projects/` (created for the CardForge showcase at M2).

## Coding standards (planned, not enforced yet)

- C++23: standard international naming conventions (Google/LLVM style) - PascalCase types, camelCase functions, snake_case files, lowercase namespaces. No Unreal Engine style anywhere.
- Determinism: no floats in game state; seeded RNG only (planned)
- Plain-text JSON for all project-facing data (planned)
- No rendering/UI logic in `core` - headless only (planned)
- AI-first philosophy: machine-readable output by default, human formatting optional flag

## Design rules (durable, from the blueprint + user decisions)

- Determinism everywhere; bitwise-identical results across machines
- Headless-first: no UI until the core is proven (user decision); viewport at M6
- Rules-engine-first: legal actions then apply move
- C++23 for the deterministic core and all components (user decision, EV-17 - supersedes Rust D-01/EV-02)
- AI-first philosophy: every design decision favors what is easier for an AI agent to do over human UX or visualization (user decision, EV-17)
- JSON project files, schema-validated (blueprint + user ratification)
- Decisions recorded in AIWorkflow.md with rationale; planned items stay labeled "planned"
- Hard rule: if web search fails, do not fabricate findings from memory or continue by assumption; say so and stop (user decision, EV-17)
- Unreal Engine study constraint: workflow/layout/component connections/rendering approach only - never copy code, branded identifiers (UObject, AActor, etc.), or style conventions into Voyabon (user decision, EV-17)

## Decision log

| ID | Decision | Source | Status |
|---|---|---|---|
| D-01 | Rust for the deterministic core | user (EV-02) | superseded by C++23 (EV-17, 2026-12-02) |
| D-02 | Milestone 1: deterministic core + duel game | user (EV-02) | decided |
| D-03 | Headless-first: no UI in Milestone 1 | user (EV-02) | decided |
| D-04 | Plain-text JSON project files | blueprint (EV-01) | decided |
| D-05 | In-process / headless agents; MCP-driven IDE | blueprint (EV-01) | implemented: MCP server (M5) + in-process build-play-read-fix loop (M6c, EV-33) |
| D-06 | Fixed-point backend: hand-rolled in-core Q16.16 | user (EV-07/EV-17) | decided (2026-12-02) |
| D-07 | Git init timing | user (EV-10) | decided (initialized 2026-11-29) |
| D-08 | Duel game specifics (HP, effects) | user (EV-08/EV-25) | decided (2026-12-04, EV-25) |
| D-09 | Markdown docs as plain ASCII | user (EV-11) | superseded by EV-22 (2026-12-03) |
| D-10 | Apache-2.0 for everything | user (EV-14) | decided |
| D-11 | Engine name: Voyabon Game Engine | user (EV-15) | decided (2026-11-30) |
| D-12 | Everything becomes Voyabon; CardForge is the showcase game (repo/binary/crates renamed to voyabon*) | user (EV-16) | decided (2026-11-30) |
| D-13 | C++23 for all components + AI-first philosophy + viewport at M6 (Dear ImGui + SDL3, voyabon-gui target) | user (EV-17) | decided (2026-12-02) |
| D-14 | M1 scope: game-agnostic core only (no CardForge/duel logic); EV-08 deferred to M2; ticks are an abstract clock; full skeleton schema (manifest + cards + match config + decks) | user (EV-21, 2026-12-03) | decided (2026-12-03) |
| D-15 | Duel game specifics + duel.json schema + deterministic action policy (EV-24) | user (EV-25, 2026-12-04) | decided (2026-12-04) |
| D-16 | Replay & simulation backend specifics (JSONL log, checkpoint cadence, std::thread mass-sim, full M4 scope) | user (EV-28, 2026-12-04) | decided (2026-12-04) |
| D-17 | MCP server scope (stdio + hand-rolled JSON-RPC, native tools/list + tools/call, minimum tool set create_card/add_effect/run_simulation, file writes gated by allowlist + audit log) | user (EV-29, 2026-12-04) | decided (2026-12-04) - implementation + tests + E2E done |
| D-18 | Windows->native-Linux migration: cut Windows out of the equation except as a file repository; everything else in native WSL Linux | user (EV-29/EV-30, 2026-12-04) | decided (2026-12-04) - IMPLEMENTED (native toolchain, Ninja single-config build) |
| D-19 | M6a viewport + M6b DSL ratified; M6c in-process build-play-read-fix loop scope approved | user (EV-31/EV-32/EV-33/EV-34, 2026-12-05) | M6a/M6b decided (2026-12-05); M6c ratified (2026-12-05, EV-34) |

## Current project status

- **Milestone 1 (Deterministic engine core)** - COMPLETE 2026-12-03. All M1 exit criteria MET: same seed + same action list -> byte-identical serialized state; `advance(N)` == N single-tick advances; malformed projects rejected by validation. 28 GoogleTest cases green (`voyabon-core`); CLI `validate` output hash-identical across runs.
- **Milestone 2 (CardForge showcase game + headless runner)** - IMPLEMENTED and RATIFIED 2026-12-04 (EV-24/EV-25). All exit criteria MET: repeated invocations produce byte-identical output; game fully playable via CLI (`voyabon validate` / `voyabon run`, both hash-identical across runs). 16 duel GoogleTest cases green (44 total). Specifically: strict alternation, tick = 1 action, 20 HP, 4-card starting hand, 1 draw per turn, 6-damage Fireball x8-card decks, only `damage` effects, deterministic policy (lowest-cost play, tie-broken by highest damage, seeded hash). CardForge: `projects/cardforge/` (Fireball, 2 decks, 2 players, 32 max ticks).
- **Milestone 3 (Determinism & verification suite)** - COMPLETE 2026-12-04 (EV-26). All exit criteria MET: determinism (byte-identical state), tick-alignment (advance(N) == N single-tick advances), JSON round-trip and validation all green in 44 GoogleTest cases; `ctest` is the single gate before any feature work. New: CLI determinism gate test - `voyabon validate` and `voyabon run` each invoked twice, asserting exit code 0, byte-identical stdout and `"valid": true` (`voyabon-cli-determinism`). Suite: 3 ctest tests green (`voyabon-core`, `voyabon-duel`, `voyabon-cli-determinism`).
- **Milestone 4 (Replay & simulation backend)** - COMPLETE 2026-12-04 (EV-28). All exit criteria MET: seeking = checkpoint + tail replay (tested for every tick of an archived match, byte-identical to full replay); measurable speedup (full match is 7 actions; seek at tick 5+ avoids the pre-checkpoint prefix; benchmark ~146k matches/sec hardware default, ~35k matches/sec sequential for 1000 matches); mass-simulation throughput benchmarked. New: JSONL archive log (`voyabon archive`, append-only, streaming, duplicate-id refusal), checkpoint seeks (`voyabon replay`, nearest checkpoint + tail), parallel mass-sim (`voyabon simulate`, std::thread cap = hardware_concurrency, per-match deterministic seeds, scheduling-independent aggregate JSON; timing on stderr). Suite: 4 ctest tests green (`voyabon-core`, `voyabon-duel`, `voyabon-replay`, `voyabon-cli-determinism`); CLI gate extended to all five subcommands.
- **Milestone 5 (MCP server)** - COMPLETE 2026-12-04 (EV-29/EV-30). All server code implemented and verified: `voyabon-mcp` static lib (JSON-RPC 2025-06-18, tools/list + tools/call, allowlisted dispatch, permission check, append-only audit log) + `voyabon-mcp` stdio executable with minimum tool set (create_card/add_effect/run_simulation). 21 GoogleTest cases green (`tests/mcp_test.cpp`); `voyabon-mcp-determinism` stdio gate green (byte-identical stdout + audit log across runs); full end-to-end verified natively (all three tools + audit log). Built on the native WSL Linux toolchain (no Windows binaries).
- **Milestone 6a (Viewport: render + play mode)** - IMPLEMENTED and RATIFIED 2026-12-05 (EV-31). `voyabon-gui` replaced its stub: Dear ImGui v1.93.1 + SDL3 release-3.4.22 (FetchContent-pinned; SDL_Renderer software backend, no OpenGL). Renders the CardForge duel and plays it through the rules API (play card / end turn / restart); `--smoke` headless mode is ctest `voyabon-gui-smoke`. Windowed mode verified under WSLg. Artist scene editor deferred.
- **Milestone 6b (Minimal damage-only card DSL)** - IMPLEMENTED and RATIFIED 2026-12-05 (EV-32). `src/dsl/` (`voyabon-dsl`) + `voyabon compile <project>` compile `cards/*.dsl` (`card <id>`, optional `name <text>`, `cost <n>`, `effect damage <n> to enemy`) to canonical `cards/*.json`. JSON stays canonical; all-or-nothing writes; structured errors with file/line; deterministic re-compile (`voyabon-dsl-determinism`). 19 GoogleTest cases.
- **Milestone 6c (In-process build-play-read-fix loop)** - IMPLEMENTED and RATIFIED 2026-12-05 (EV-33/EV-34). `src/agent/` (`voyabon-agent`) + `voyabon check <project>` run compile -> load/validate -> duel validate -> one deterministic match, returning per-stage statuses, structured diagnostics and the full summary. `--no-compile`/`--no-simulate` skip stages. `voyabon-gui` has a diagnostics pane running the same report and reloads the project after a successful compile. 10 GoogleTest cases; `voyabon-check-determinism` gate; 11/11 ctest green (102 GoogleTest cases total). M6 feature-complete and ratified; artist scene editor deferred.
- **Targets (eight):** voyabon-core (static lib) + voyabon-duel (static lib) + voyabon-replay (static lib) + voyabon-mcp (static lib + executable "voyabon-mcp", M5 complete) + voyabon-dsl (static lib, M6b) + voyabon-agent (static lib, M6c) + voyabon-cli (executable "voyabon", `validate` + `compile` + `check` + `run` + `archive` + `replay` + `simulate` subcommands) + voyabon-gui (executable, Dear ImGui + SDL3 viewport - M6a/M6c).
- Apache-2.0 license in place (LICENSE, README).
- **Execution environment (permanent):** work happens in WSL (Ubuntu, Linux-native). OpenCode Windows is retired - PowerShell command instability and formatting issues; project commands run from WSL, not PowerShell. See EV-20.
- Build VERIFIED: native WSL Linux - GNU g++ 13.3.0 + CMake 3.28.3 + Ninja 1.11.1 (single-config). Native build, test and gate: `cmake -B build -G Ninja && cmake --build build && ctest --test-dir build --output-on-failure` (or the one-command `./verify.sh`). The Windows-hosted VS generator is gone (EV-29/EV-30).

## Known limitations & open risks

- No ECS framework chosen; the duel game uses a flat data-oriented state (not a full ECS), per EV-24. Revisit if the game grows beyond 2-player duels.
- Duel game specifics are ratified (EV-25): 20 HP, 4-card starting hand, 1 draw/turn, 6-damage Fireball, deterministic lowest-cost-play policy. Numbers can still be re-decided by the user at any time; re-ratification would need a new EV entry.
- `voyabon run` supports only 2-player duels (EV-24). Replay/simulation backend (M4) handles one game type for now (the duel layer) - a second game would need the same replay machinery wired through it.
- File-change events across the WSL <-> Windows boundary (`/mnt/d`) can be flaky - file-watchers and live-reload on the Windows side may miss changes; do not rely on Windows-side watchers alone for project state.
- Audit-log path is cwd-relative by default (`mcp-audit.jsonl`, truncated per launch, no timestamps, no wall clock): behavior is deterministic but the default is pending ratification. Same for write semantics and spec 2025-06-18 - defaults recorded in docs/migration-to-native-linux.md.
- The M6b DSL is intentionally damage-only and has no MCP tool yet; `voyabon compile` is the only entry point. `.dsl` files are authoring sources - JSON remains canonical, so hand-editing the generated `cards/<id>.json` is lost on the next compile. Optional `name`, `.dsl` location/extension, all-or-nothing writes and the `compile` CLI shape are RATIFIED (EV-32).
- M6c `check` defaults (compile+simulate), the `CheckReport` shape, and the warning semantics (missing duel config = error when simulating; undecided match = warning) are RATIFIED 2026-12-05 (EV-33/EV-34). The GUI diagnostics pane reloads the project from disk after a successful compile, so newly generated cards are playable without a restart.

## Glossary

- **AI-native IDE** - an IDE designed for programmatic AI control as a first-class citizen
- **MCP** - Model Context Protocol; open standard for AI <-> tool integration
- **ECS** - Entity-Component-System; data-oriented architecture
- **Fixed-step loop** - simulation advances in discrete ticks, not wall-clock frames
- **Rules-engine-first** - core exposes legal actions + apply-move, no UI/rendering coupled in
- **Headless** - core run without a graphical client
- **Build-play-read-fix loop** - the in-process agent cycle: author/compile -> validate -> run headlessly -> read structured diagnostics -> fix (`voyabon check`, M6c/EV-33)
- **Q16.16** - fixed-point format: 16 integer bits + 16 fractional bits, integer-backed
- **AI-first philosophy** - every design decision favors what is easier for an AI agent to do over human UX or visualization (EV-17)
- **DSL** - domain-specific language; here the minimal damage-only card authoring syntax (`card` / `name` / `cost` / `effect damage ... to enemy`) compiled to canonical JSON (EV-32)

## AI instructions for future sessions

1. Read the blueprint first (the vision), then `roadmap.md` (the plan), then `AIWorkflow.md` (decisions),
   then this file.
2. Do not assert unimplemented behavior as done. Planned artifacts in this file are labeled "planned".
3. When a milestone lands, update: Folder structure (add new modules/projects), Core components,
   Current status, Decision log (record new D-## once the user ratifies them). Milestone 2 (duel layer,
   projects/cardforge/, `voyabon run`), Milestone 3 (determinism gate, `tests/cli_determinism.cmake`), Milestone 4 (replay backend, `src/replay/`, `voyabon archive`/`replay`/`simulate`) and Milestone 5 (MCP server, `src/mcp/`, `voyabon-mcp`) were all added 2026-12-04; Milestone 6a (viewport, `src/gui/`, Dear ImGui + SDL3), Milestone 6b (DSL, `src/dsl/`, `voyabon compile`) and Milestone 6c (agent loop, `src/agent/`, `voyabon check`) were added 2026-12-05 - keep this file in sync.
4. Add new decisions to AIWorkflow.md with a new EV ID before making them.
5. Keep this file compact - move detail into roadmap, decisions into workflow, not here.
6. Hard rule: if web search fails, do not fabricate findings from memory or continue by assumption; say so and stop.
7. Unreal Engine study constraint: workflow/layout/component connections/rendering approach only - never copy code, branded identifiers (UObject, AActor, etc.), or style conventions into Voyabon.
8. Execution environment: this project runs from native WSL Linux permanently. Do not use Windows-side OpenCode, PowerShell, or cmd for project commands (EV-20/EV-29/EV-30). OpenCode runs natively in WSL; LM Studio is reached from WSL via the Windows host (mirrored networking / localhost). Git is native, invoked with `-C /mnt/d/Projects/MyOwnGameEngine`.

## Metadata

| Field | Value |
|---|---|
| Last Updated | 2026-12-05 (M6a-M6c ratified; viewport reload fix - EV-31/EV-32/EV-33/EV-34) |
| Last Incremental Update | 2026-12-05 (M6c ratification - EV-34) |
| Git Commit | M6 implementation + ratification commits (see `git log -2..-1`) - clean working tree |
| Architecture Version | 2 - C++23 switch + AI-first philosophy + viewport design (EV-17) |
| Last Full Scan | not performed (incremental update only) |
| Files Analyzed | AIHelper.md, AIWorkflow.md (EV-31/EV-32/EV-33/EV-34), CMakeLists.txt, .gitignore, src/agent/**, src/cli/src/main.cpp, src/gui/src/main.cpp, tests/agent_test.cpp, tests/check_determinism.cmake (M6c + ratification source-verification pass) |
| Project Phase | M1 complete; M2 complete (EV-25); M3 complete (EV-26); M4 complete (EV-28); M5 complete (EV-29/EV-30); M6a ratified (EV-31); M6b ratified (EV-32); M6c ratified (EV-34) |
| Roadmap | roadmap.md |
| Decisions | AIWorkflow.md (EV-01-EV-34) |
| Knowledge base version | 3.2 |
