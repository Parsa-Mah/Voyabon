# AIHelper.md - Voyabon

Compact, factual knowledge base for AI assistants working on this project. Describes the project, not the
tasks. Read this before exploring the repository; it is the index, not the source of truth.

**Status:** milestone 1 complete (Deterministic engine core, game-agnostic). Git repo initialized on `main` with `origin` remote configured, CMake workspace built, Apache-2.0 license in place, 28 GoogleTest cases passing and `voyabon validate` CLI byte-identical across runs. CardForge content (game logic) is still planned (Milestone 2) - do not present planned behavior as implemented.

**Execution environment:** this project runs from WSL (Ubuntu, Linux-native) permanently. OpenCode runs natively in WSL; the Windows-side OpenCode install is being retired (PowerShell command instability and formatting issues). Work in this repo is done from WSL against the Windows-hosted workspace at `D:\Projects\MyOwnGameEngine` (visible as `/mnt/d/Projects/MyOwnGameEngine`). Do not assume a Windows-native shell or PowerShell for project commands.

## Project summary

Voyabon - an AI-native game development IDE for card games. It evolves from a Godot plugin into a
standalone IDE designed so AI agents are first-class citizens of the workflow: building, simulating, and
verifying projects programmatically. The vision is defined by the blueprint document in the project root;
this file is the map, not the source of truth.

**Showcase game:** CardForge - the card game built with Voyabon to demonstrate it (planned path `projects/cardforge/`).

The deterministic engine core is **Voyabon Game Engine**; the IDE shell and future GUI are components of the same project (e.g. "Voyabon IDE", "Voyabon GUI").

## Project goals

1. Deterministic simulation core (fixed-point math, seeded RNG, fixed-step loop)
2. IDE integration via Model Context Protocol (MCP), with a security harness
3. Headless, replay-capable simulation backend
4. Declarative rules for card abilities

## High-level architecture (planned, not built)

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

Actual today (2026-12-03):

| Path | Status | Purpose |
|---|---|---|
| `Blueprint for an AI-Native IDE_ ...md` | exists | vision source of truth |
| `roadmap.md` | exists | detailed plan M0-M6 to completion |
| `AIWorkflow.md` | exists | decisions & event log (EV-01-EV-23) |
| `AIHelper.md` | this file | project knowledge base |
| `README.md` | exists | project vision + documents index |
| `docs/engine-design.md` | exists | full engine design in C++23 (fixed-point, RNG, state model, rules API, CLI shape, viewport) |
| `.gitignore` | exists | ignores CMake/Ninja artifacts + generated index |
| `LICENSE` | exists | Apache-2.0 license for the whole repo |
| `.git/` | exists | initialized on `main`, `origin` remote configured |
| `CMakeLists.txt` | exists | workspace root (C++23, three targets) |
| `src/core/` | exists | voyabon-core static lib: fixed_point, hash, rng, error_record, types, rules, project, loader |
| `src/cli/` | exists | voyabon-cli executable "voyabon": `validate` subcommand (headless runner, M1) |
| `src/gui/` | exists | voyabon-gui executable skeleton (stub - M6 viewport, not yet implemented) |
| `tests/` | exists | voyabon-core GoogleTest suite (28 tests): Fixed, hash/PRNG, state, loader |

Planned (not created - do not reference as existing):

| Path | Status | Purpose |
|---|---|---|
| `projects/cardforge/` | planned | JSON card project for the CardForge showcase game (Fireball, match config, decks) |

## Critical files & documents

- `Blueprint for an AI-Native IDE_ ...md` - the vision. Read at the start of any session.
- `roadmap.md` - M0 Foundation & tooling (active) -> M1 deterministic engine core -> M2 CardForge showcase game + headless runner -> M3 determinism suite -> M4 replay & simulation backend -> M5 MCP server -> M6 IDE shell + viewport.
- `AIWorkflow.md` - every decision made so far (EV-01-EV-23), plus how decisions are made.
- `docs/engine-design.md` - full engine design in C++23.
- `AIHelper.md` - this file.

## Core components (planned)

- **Fixed-point arithmetic** - Q16.16, integer-backed; no floats anywhere in game state. Backend: hand-rolled in-core (EV-07 resolved, EV-17). Implemented in `voyabon::core::Fixed` (checked arithmetic, overflow rejected, never wraps).
- **Seeded RNG** - FNV-1a 64-bit hash (hand-rolled, never std::hash) + SplitMix64; seeded from a canonical hash of deck contents. Implemented in `voyabon::core::hash` / `voyabon::core::SplitMix64`.
- **Data-oriented state** - `EngineState` (tickCount, seedHash hex string, players, board) with `CardDefinition`, `EffectRecord` (game-agnostic structured records, type + payload), `CardInstance` (deterministic integer-backed identity), minimal `Player` (no HP - deferred to EV-08/M2); JSON-serializable with stable key order; no entity-identity smuggling. Implemented in `voyabon::core::types`.
- **Fixed-step loop** - `advance(ticks)` increments the abstract tick clock; tick-aligned states. Implemented in `voyabon::core::advance`.
- **Rules-engine-first API** - `getLegalActions(state)` -> `applyAction(state, action)` (returns `std::expected<EngineState, ErrorRecord>`); black-box, testable. Core defines one legal action: `advance`. Implemented in `voyabon::core::rules`.
- **Project loader** - JSON files, schema-validated; malformed projects are rejected. `voyabon::core::loadProject(path)` validates: project.json (name, version), cards/*.json (id/name/cost/effects), match_config.json (players >= 1, max_ticks > 0), decks/*.json (id + card->quantity refs resolved against cards/). All errors collected as structured records. Implemented in `voyabon::core::loader`.
- **Headless CLI** - `voyabon validate <project>` prints `{ valid, errors: [...] }` JSON, exit 0/1. Machine-readable by default. Implemented in `src/cli`. (`voyabon run` arrives at M2.)
- **Viewport (M6)** - Dear ImGui + SDL3, voyabon-gui target; property changes go through the same `applyAction()` rules API as everything else.

## Data flow (planned)

JSON project -> loader/validation -> engine state -> fixed-step simulation -> match log / replay output
-> (later) checkpointing, event log, MCP tools.

## Dependency graph (planned)

`voyabon-core` (no external deps beyond JSON) <- `voyabon-cli` (headless runner) <- future MCP server <- future IDE shell / voyabon-gui viewport.
`voyabon-core` is the single source of truth for game state.

## External libraries

| Library | License | Purpose | Status |
|---|---|---|---|
| nlohmann/json (v3.11.3) | MIT | JSON parsing/serialization | active via FetchContent (pinned tag, voyabon-core PUBLIC link) |
| GoogleTest (v1.15.2) | BSD-2-Clause | Test framework for determinism and validation tests | active via FetchContent (pinned tag, first smoke test) |
| Dear ImGui + SDL3 | MIT / zlib | Viewport rendering (M6) | planned (not yet added to CMakeLists) |

## Configuration

Execution: WSL (Ubuntu, Linux-native) - see **Execution environment** above. Builds / test commands (Visual Studio generator - multi-config; pass the configuration explicitly):

- Configure: `cmake -B build -G "Visual Studio 18 2026"`
- Build: `cmake --build build --config Release`
- Test: `ctest --test-dir build -C Release --output-on-failure` (plain `ctest` fails - multi-config requires `-C`)

No project-level config files yet. Planned project-level JSON project files under `projects/`.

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
| D-05 | In-process / headless agents; MCP-driven IDE | blueprint (EV-01), not yet built | planned |
| D-06 | Fixed-point backend: hand-rolled in-core Q16.16 | user (EV-07/EV-17) | decided (2026-12-02) |
| D-07 | Git init timing | user (EV-10) | decided (initialized 2026-11-29) |
| D-08 | Duel game specifics (HP, effects) | user (EV-08) | open |
| D-09 | Markdown docs as plain ASCII | user (EV-11) | superseded by EV-22 (2026-12-03) |
| D-10 | Apache-2.0 for everything | user (EV-14) | decided |
| D-11 | Engine name: Voyabon Game Engine | user (EV-15) | decided (2026-11-30) |
| D-12 | Everything becomes Voyabon; CardForge is the showcase game (repo/binary/crates renamed to voyabon*) | user (EV-16) | decided (2026-11-30) |
| D-13 | C++23 for all components + AI-first philosophy + viewport at M6 (Dear ImGui + SDL3, voyabon-gui target) | user (EV-17) | decided (2026-12-02) |
| D-14 | M1 scope: game-agnostic core only (no CardForge/duel logic); EV-08 deferred to M2; ticks are an abstract clock; full skeleton schema (manifest + cards + match config + decks) | user (EV-21, 2026-12-03) | decided (2026-12-03) |

## Current project status

- **Milestone 1 (Deterministic engine core)** - COMPLETE 2026-12-03. All M1 exit criteria MET: same seed + same action list -> byte-identical serialized state; `advance(N)` == N single-tick advances; malformed projects rejected by validation. 28 GoogleTest cases green (`voyabon-core`); CLI `validate` output hash-identical across runs. Build VERIFIED: MSVC 14.52 + Windows SDK 10.0.26100 (VS Community 2026). Note: the Visual Studio generator is multi-config - build and test with an explicit configuration, e.g. `cmake --build build --config Release` then `ctest --test-dir build -C Release --output-on-failure` (plain `ctest` fails with "Test not available without configuration").
- Three targets mirroring the module stack: voyabon-core (static lib) + voyabon-cli (executable "voyabon", `validate` subcommand) + voyabon-gui (stub - M6 viewport). CardForge is the showcase game (EV-16), not yet started.
- No CardForge game logic yet (M2): no actual cards, HP counts, turn model or effects from the design doc (EV-08 deferred). `voyabon run` not yet implemented.
- Apache-2.0 license in place (LICENSE, README).
- **Execution environment (permanent):** work happens in WSL (Ubuntu, Linux-native). OpenCode Windows is retired - PowerShell command instability and formatting issues; project commands run from WSL, not PowerShell. See EV-20.

## Known limitations & open risks

- No ECS framework chosen; the duel game will use a flat data-oriented state, not a full ECS crate, until the core is proven (revisit later).
- Duel game specifics are undecided (EV-08): no HP counts, turn model or effect shapes yet. The core schema is game-agnostic by design - HP/turn model arrives at M2.
- `voyabon run` not implemented (M2): the CLI currently ships only `validate`.
- File-change events across the WSL <-> Windows boundary (`/mnt/d`) can be flaky - file-watchers and live-reload on the Windows side may miss changes; do not rely on Windows-side watchers alone for project state.

## Glossary

- **AI-native IDE** - an IDE designed for programmatic AI control as a first-class citizen
- **MCP** - Model Context Protocol; open standard for AI <-> tool integration
- **ECS** - Entity-Component-System; data-oriented architecture
- **Fixed-step loop** - simulation advances in discrete ticks, not wall-clock frames
- **Rules-engine-first** - core exposes legal actions + apply-move, no UI/rendering coupled in
- **Headless** - core run without a graphical client
- **Q16.16** - fixed-point format: 16 integer bits + 16 fractional bits, integer-backed
- **AI-first philosophy** - every design decision favors what is easier for an AI agent to do over human UX or visualization (EV-17)

## AI instructions for future sessions

1. Read the blueprint first (the vision), then `roadmap.md` (the plan), then `AIWorkflow.md` (decisions),
   then this file.
2. Do not assert unimplemented behavior as done. Planned artifacts in this file are labeled "planned".
3. When M1 begins, update: Folder structure (add `projects/` once created), Core components,
   Current status, Decision log (EV-06 toolchain and EV-07 fixed-point are resolved - record D-## if the user ratifies them).
4. Add new decisions to AIWorkflow.md with a new EV ID before making them.
5. Keep this file compact - move detail into roadmap, decisions into workflow, not here.
6. Hard rule: if web search fails, do not fabricate findings from memory or continue by assumption; say so and stop.
7. Unreal Engine study constraint: workflow/layout/component connections/rendering approach only - never copy code, branded identifiers (UObject, AActor, etc.), or style conventions into Voyabon.
8. Execution environment: this project runs from WSL (Ubuntu, Linux-native) permanently. Do not use Windows-side OpenCode, PowerShell, or cmd for project commands. OpenCode runs natively in WSL; LM Studio is reached from WSL via the Windows host (mirrored networking / localhost).

## Metadata

| Field | Value |
|---|---|
| Last Updated | 2026-12-03 (EV-22 docs freedom; EV-23 push approved) |
| Last Incremental Update | 2026-12-03 (EV-22 docs freedom; EV-23 push approved) |
| Git Commit | dec6cf2 (docs: record permanent WSL execution environment - EV-20) |
| Architecture Version | 2 - C++23 switch + AI-first philosophy + viewport design (EV-17) |
| Last Full Scan | not performed (incremental update only) |
| Files Analyzed | AIHelper.md, AIWorkflow.md, CMakeLists.txt, roadmap.md, README.md, docs/engine-design.md, .gitignore, src/core/**, src/cli/**, tests/** (live build + ctest) |
| Project Phase | M1 Deterministic engine core (complete) |
| Roadmap | roadmap.md |
| Decisions | AIWorkflow.md (EV-01-EV-23) |
| Knowledge base version | 2.3 |
