# Voyabon Engine Design - C++23

**Status:** M1 complete (game-agnostic core: fixed-point, RNG, state model, rules API, JSON loader + validation, `voyabon validate` CLI); M2 implemented and ratified (CardForge duel layer in `src/duel/`, `projects/cardforge/`, `voyabon run` CLI - EV-24/EV-25); M3 complete (determinism & verification suite - EV-26); M4 complete (replay & simulation backend in `src/replay/` - EV-28). This document describes the full engine architecture in C++23. It is the authoritative reference for how the engine is built; `roadmap.md` tracks milestones and `AIHelper.md` provides project knowledge.

---

## 1. Vision & scope guardrails

Voyabon is an AI-native game development IDE for card games, built on three pillars:

1. **Deterministic engine core** - fixed-point math, seeded RNG, fixed-step loop (headless)
2. **Headless simulation backend** - replay-capable mass-simulation
3. **MCP server + IDE shell** - AI agents control the engine programmatically; humans get a viewport for testing and editing

Non-negotiable guardrails (from the blueprint, unchanged):

- No floating-point math in game state - deterministic fixed-point or integer arithmetic only
- Seeded RNG derived from immutable session inputs (hash of deck contents)
- Fixed-step simulation loop decoupled from frame rate and rendering
- Plain-text JSON project files, schema-validated
- Rules-engine-first core: `getLegalActions()` -> `applyAction()` - a black box
- Headless-first: no UI in the first milestone; viewport arrives at M6

**AI-first philosophy (new):** every design decision favors what is easier for an AI agent to do over human UX or visualization. Humans get a minimal terminal interface and, at M6, a viewport - but everything before that stays CLI-driven with machine-readable output.

---

## 2. Language & build system

| Item | Choice | Rationale |
|---|---|---|
| Language | C++23 (latest standard) | User decision; supersedes Rust (EV-17) |
| Build system | CMake + MSVC (Visual Studio 2026 generator) | VS Community 2026 + MSVC 14.52 + Windows SDK verified working (EV-18/EV-19) |
| Generator | Visual Studio 18 2026 (multi-config) | Auto-detected by CMake via vswhere; multi-config means `ctest` and `cmake --build` require an explicit `-C <Debug|Release>` |
| Execution environment | WSL (Ubuntu, Linux-native) - permanent | OpenCode runs natively in WSL; Windows-side OpenCode retired (EV-20). Workspace stays on the Windows D: drive; LM Studio reached from WSL over localhost |
| Targets | `voyabon-core` (static lib), `voyabon-cli` (executable "voyabon"), `voyabon-gui` (executable, M6 stub) | Three-layer module stack mirroring the blueprint's architecture |
| Dependencies | nlohmann/json (MIT) for JSON; GoogleTest (BSD-2-Clause) for tests; Dear ImGui + SDL3 at M6 | Trusted sources only; pinned versions via FetchContent |

### Naming conventions (international C++ style, no Unreal style)

Standard international C++ styling used across millions of famous codebases (Google C++ Style Guide / LLVM style):

| Element | Convention | Example |
|---|---|---|
| Types (classes, structs) | PascalCase | `Fixed`, `EngineState`, `CardDefinition` |
| Functions | camelCase | `getLegalActions()`, `applyAction()` |
| Variables / parameters | snake_case or camelCase per style guide | `tickCount`, `deckHash` |
| Constants | SCREAMING_SNAKE_CASE | `MAX_TICKS_PER_ADVANCE` |
| Namespaces | lowercase | `voyabon::core` |
| Files | snake_case.hpp / .cpp | `fixed_point.hpp`, `engine_state.hpp` |

No Unreal Engine style anywhere: no `F`/`U`/`A` prefixes, no `.uproject`-style manifests, no UE branded identifiers or macros. Voyabon invents its own names throughout.

---

## 3. Determinism contract

The engine is deterministic by construction: same seed + same action list -> byte-identical serialized state, on every machine, across compilers and platforms.

### 3.1 Fixed-point arithmetic (Q16.16)

- **Format:** Q16.16 - signed 32-bit integer backing; 16 integer bits + 16 fractional bits
- **Type:** `voyabon::core::Fixed` - a thin wrapper around `int32_t` with explicit arithmetic operators
- **No floats anywhere in game state** - all math is integer-backed fixed-point or plain integers
- **Overflow behavior:** checked at compile time where possible; runtime overflow returns an error (never silently wraps)
- **Backend:** hand-rolled in-core (EV-07 resolved) - no external dependency needed for this, fully deterministic by construction

### 3.2 Seeded RNG + deterministic hash

- **Hash function:** FNV-1a (hand-rolled, 64-bit) - simple, fast, deterministic across platforms; never `std::hash` (non-deterministic across compilers/platforms)
- **Seed derivation:** hash of deck contents (immutable session input) -> seed for the PRNG
- **PRNG:** SplitMix64 or PCG32 - simple, fast, deterministic; seeded from the deck hash
- **No `std::random_device`, no time-based seeds** - all randomness flows from immutable inputs

### 3.3 Fixed-step loop

- **API:** `advance(ticks)` - advances simulation by N ticks in one call
- **Tick alignment:** every observable moment corresponds to a tick count; no wall-clock dependency
- **Invariant:** `advance(N)` == N single-tick advances (verified by tests at M3)

### 3.4 State serialization

- JSON output must be byte-identical across runs - stable key order, no timestamps, no random ordering
- nlohmann/json uses `std::map` for object keys (sorted alphabetically) by default - this gives us deterministic key order for free; do not use unordered containers in serialized state

---

## 4. Data model (flat, data-oriented)

No ECS framework yet - the duel game uses a flat data-oriented state until the core is proven (revisit after M1). No entity-identity smuggling; cards, players, hands, boards are plain structs with JSON serialization.

### Core types (planned, not implemented)

```cpp
struct CardDefinition {
    std::string id;           // unique card identifier
    std::string name;         // display name
    int32_t cost;             // mana/energy cost
    Fixed damage;             // fixed-point damage value (Q16.16)
    std::vector<EffectRecord> effects;  // structured effect records
};

struct Player {
    std::string id;           // unique player identifier
    int32_t hp;               // hit points (integer, not fixed-point - HP is always whole)
    std::vector<CardInstance> hand;  // cards in hand
};

struct EngineState {
    uint64_t tickCount;       // current tick (fixed-step loop)
    std::string seedHash;     // hash of deck contents (immutable session input)
    std::vector<Player> players;  // all players in the match
    std::vector<CardInstance> board;  // cards on the board
};
```

### Rules-engine-first API

The core exposes a black box - no UI, no rendering coupled in:

```cpp
// Get all legal actions available to the current player.
std::vector<Action> getLegalActions(const EngineState& state);

// Apply an action and return the new state (or an error).
std::expected<EngineState, ErrorRecord> applyAction(const EngineState& state, const Action& action);
```

- `getLegalActions()` returns all legal actions - pure function, no side effects
- `applyAction()` applies an action and returns the new state (or an error record) - deterministic, testable
- Both are black-box: callers never touch internal state directly

---

## 5. Project loader & schema validation

### 5.1 Project files

Plain-text JSON under `projects/cardforge/` (the CardForge showcase game):

```
projects/cardforge/
  project.json        // manifest: name, version, dependencies
  cards/              // card definitions (e.g. fireball.json)
  match_config.json   // match configuration (HP counts, turn model)
  decks/              // deck lists
```

### 5.2 Schema validation

- Every project file is validated on load - malformed projects are rejected with clear error records
- Validation checks: required fields present, types correct, values in range (e.g. HP > 0), references resolve (card IDs exist)
- Error format: structured JSON record `{ "code": "...", "message": "...", "context": { ... } }` - machine-readable for AI agents
- No external schema library - validation is hand-rolled in our own code (keeps dependencies minimal)

### 5.3 JSON serialization

- nlohmann/json for parsing and writing
- Stable key order (std::map default) for byte-identical output
- No timestamps, no random ordering - deterministic by construction

---

## 6. CLI shape (AI-first)

The CLI is the primary interface for AI agents and humans alike. Machine-readable JSON output by default; human formatting is an optional flag, never the default.

### Subcommands

**Implemented (M1/M2):**

```
voyabon validate <project>
  - Validate project files against the core schema; when the project carries a
    duel.json, validate it too (deck assignment, effect interpretability)
  - Print validation errors as machine-readable JSON records

voyabon run <project>
  - Load project + duel config, play the 2-player CardForge duel headlessly
    (deterministic policy, one tick per action), print the replay log + result
    as machine-readable JSON (winner, reason, turn_count, final_hp, replay)
```

**Implemented (M4, EV-28):**

```
voyabon archive <project> [--log PATH]
  - Run one match, stream its events to an append-only JSONL log (default
    replays.jsonl): match_start (initial state), one action line per applied
    action, a checkpoint line every 8 actions, match_end (winner/reason/tick).
  - Duplicate match ids are refused loudly - the log is append-only and ids
    are seed-derived.

voyabon replay <log> --project <path> --match <id> --to-tick N
  - Seek: load the nearest checkpoint at or below N (or the initial state) and
    apply only the tail actions; print the state at tick N as machine-readable
    JSON. Byte-identical to full replay (tested for every tick).

voyabon simulate <project> --matches N [--jobs J] [--log PATH]
  - Headless mass-simulation: N matches in parallel (std::thread, cap =
    hardware_concurrency; --jobs 1 for sequential). Each match derives its
    seed deterministically from (project seed hash, match index). Aggregate
    JSON (winner/reason distributions, total actions, per-match checksums) is
    scheduling-independent and byte-identical across parallel and sequential
    runs. Timing (matches/sec) goes to stderr, never stdout.
```

**Planned (not yet implemented):**

```
voyabon state <project> [--tick N]
  - Print serialized engine state at tick N (JSON)

voyabon run --seed <hash> / --actions <file> / --format text
  - Seeded action scripts + human-readable output (later milestones)
```

### Output format

- **Default:** machine-readable JSON with stable key order
- **Optional `--format text`:** human-friendly formatting for humans who want it
- **Exit codes:** 0 = success, non-zero = error (with structured error record in output)

### Error handling

All errors are structured JSON records - never raw exceptions or unstructured strings. AI agents can parse and act on them programmatically.

---

## 7. Viewport design (M6, voyabon-gui)

The viewport is a human-facing viewer/editor over the same deterministic core - never a separate system. It reads state from `voyabon-core` and writes changes through the same rules API (`applyAction()`), so AI agents driving via CLI and humans editing in the viewport see identical state at every tick.

### 7.1 Technology

- **Dear ImGui** - immediate-mode GUI library for editor/viewport tools
- **SDL3** - windowing and input handling
- Both are lightweight, widely used, and well-trusted (MIT / zlib license)

### 7.2 What it supports

1. **Game view / play mode** - render current game state (cards, players, boards) so humans can test and play; step through ticks like a debugger
2. **Object editor** - select objects in the scene, change position/properties live (position, size, color, luminosity for artists)
3. **Artist tools** - draw sprites/tiles, adjust colors and luminosity, preview changes against the actual game state

### 7.3 What it deliberately is NOT

- No GPU-heavy rendering with realtime lighting or complex post-processing (2D only)
- No separate simulation system - viewport reads from `voyabon-core` and writes via `applyAction()`
- No raw state mutation behind the engine's back - every change is logged and replayable

### 7.4 Architecture

```
voyabon-gui (executable)
  |-- reads EngineState from voyabon-core
  |-- writes changes via applyAction() rules API
  |-- renders via Dear ImGui + SDL3
  |-- never touches internal state directly
```

---

## 8. Testing strategy (GoogleTest)

### Determinism tests (M3)

Implemented 2026-12-04 (EV-26):

- Same seed + same action list -> byte-identical serialized state (28 core cases)
- `advance(N)` == N single-tick advances
- JSON round-trip: serialize -> deserialize -> re-serialize = identical bytes
- Malformed projects rejected by validation (clear error records)
- CLI end-to-end gate: `voyabon validate`, `run`, `archive`, `simulate` and `replay` each invoked twice against `projects/cardforge` - exit code 0, byte-identical stdout, `"valid": true` both times (`voyabon-cli-determinism`, `tests/cli_determinism.cmake`). `ctest` is the single gate before any feature work.
- Replay backend (M4, `voyabon-replay`, 8 cases): JSONL archive shape + cadence, duplicate-match refusal, checkpoint+tail seeking for every tick (incl. 0), seek error paths, scheduling-independent aggregates (jobs 1 vs 3), seed-override determinism, per-match log events.

### Test framework

GoogleTest via FetchContent (pinned tag v1.15.2, BSD-2-Clause license) - standard C++ test framework, widely used and trusted.

---

## 9. Milestones (restated for C++23)

| Milestone | Goal | Key deliverables |
|---|---|---|
| M0 | Foundation & tooling | CMake workspace, three targets, docs rewritten for C++23 - **done 2026-12-03** |
| M1 | Deterministic engine core | Fixed-point Q16.16, seeded RNG + hash, data-oriented state model, rules API (`getLegalActions()` -> `applyAction()`), JSON loader + validation, fixed-step loop - **done 2026-12-03** |
| M2 | CardForge showcase game + headless runner | `projects/cardforge/` JSON project, 2-player duel, `voyabon run` CLI - **implemented and ratified 2026-12-04** (EV-24/EV-25) |
| M3 | Determinism & verification suite | GoogleTest determinism tests, tick-alignment tests, JSON round-trip and validation tests, CLI determinism gate - **done 2026-12-04** (EV-26) |
| M4 | Replay & simulation backend | Action logging (JSONL archival), checkpointing (every 8 actions), headless mass-sim runner (std::thread) - **done 2026-12-04** (EV-28) |
| M5 | MCP server (IDE integration layer) | MCP-compliant server with tool-search discovery, security harness |
| M6 | IDE shell & declarative rules + viewport | Minimal editor shell (Dear ImGui + SDL3), DSL for card abilities, in-process agent loop, voyabon-gui target |

---

## 10. What stays unchanged from the blueprint

- Three pillars: deterministic core -> headless backend -> MCP server + IDE shell
- Determinism everywhere; bitwise-identical results across machines
- Headless-first: no UI until the core is proven (viewport at M6)
- Rules-engine-first: legal actions then apply move
- Plain-text JSON project files, schema-validated
- Apache-2.0 license for everything
