# Voyabon Roadmap - Now to Completion

**Last updated:** 2026-11-29 (Milestone 0 started, pending Rust toolchain)
**Vision source of truth:** `Blueprint for an AI-Native IDE_ Architectures for Deterministic Simulation, Tool Integration, and Declarative Rules.md` (in the project root)

> Note: this file lives in the project root. It was originally drafted in the plan directory during the plan phase.

---

## Current state (as of 2026-11-29)

- Git repository initialized on `main` (no remote; local-only).
- Workspace skeleton created: root `Cargo.toml` (workspace, `resolver = "2"`), `crates/voyabon-core` (lib stub), `crates/voyabon-cli` (bin stub).
- No code has been implemented yet. Every milestone below is planned, not implemented.
- Rust toolchain is NOT installed ? Milestone 1 cannot begin until it is.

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
- Headless-first: no UI in the first milestone

---

## Milestones

### M0 - Foundation & tooling (active)

**Goal:** working repository and toolchain so code can start.

- Install Rust via rustup (not present on PATH today - needs user approval, see AIWorkflow.md EV-06)
- `git init`, `.gitignore` (Rust/Cargo artifacts), README - DONE
- Cargo workspace: `crates/voyabon-core` (engine core) + `crates/voyabon-cli` (headless runner) - DONE

**Exit criteria:** workspace builds; `cargo test` runs (possibly empty); git repo initialized.
**Depends on:** user approval for toolchain install.

### M1 - Deterministic engine core (Milestone 1)

**Goal:** a deterministic simulation engine with no UI and no external dependencies beyond JSON.

In scope:
- Fixed-point (Q16.16) arithmetic, integer-backed - no floats in game state
- Deterministic PRNG seeded from a hash of deck contents (no std `Hash`)
- Data-oriented state: cards, players, hands, boards - JSON-serializable
- Fixed-step `advance(ticks)` - every observable moment corresponds to a tick count
- Rules-engine-first API: `getLegalActions(state)` -> `applyAction(state, action)` -> deterministic result
- Project JSON loader with schema validation

Out of scope: UI, MCP server, replay persistence.

**Exit criteria:** same seed + same action list -> byte-identical serialized state; `advance(N)` in one call == N single-tick advances; malformed projects rejected by validation.
**Depends on:** M0.

### M2 - CardForge showcase game + headless runner

**Goal:** one fully playable card game end-to-end, headless.

In scope:
- `projects/cardforge/` JSON project (the CardForge showcase game): card definitions (e.g. Fireball), match config, decks
- 2-player duel (proposed: 20 HP each), turn order, legal actions (play a card / end turn)
- Structured JSON effect records (e.g. `damage`) applied by the engine
- `voyabon run` CLI: load project + match, apply the seeded action sequence, print replay log + result

Proposed specifics (not yet confirmed): 2-player, 20 HP, Fireball deals damage.
**Exit criteria:** repeated invocations produce identical output; game is fully playable via CLI.
**Depends on:** M1.

### M3 - Determinism & verification suite

**Goal:** prove the core before it is trusted.

- Determinism tests (byte-identical serialized state)
- Tick-alignment tests (advance(N) == N single-tick advances)
- JSON round-trip and validation tests
- `cargo test` as the single gate before any feature work

**Depends on:** M1/M2.

### M4 - Replay & simulation backend

**Goal:** headless mass-simulation and deterministic replay.

- Action logging (initial state + action log) for long-term archival
- Periodic checkpointing (state snapshot every N events) for seeking
- Headless runner: thousands of matches in parallel, no renderer
- Local append-only event log (decide later: JSONL vs. SQLite vs. PostgreSQL)
- (Optional, later) delta serialization for instant/reverse replay

**Exit criteria:** seeking = checkpoint + tail replay; measurable speedup over full replay; mass-simulation throughput benchmarked.
**Depends on:** M3.

### M5 - MCP server (IDE integration layer)

**Goal:** external AI agents can programmatically control Voyabon via MCP.

- MCP-compliant server with tool-search discovery (describe tools on demand)
- Tools: `create_card`, `add_effect`, `run_simulation` (minimum set)
- Security harness: allowlisted dispatch, permission checks, validation, audit logging

**Exit criteria:** a client can discover and call tools; unauthorized/invalid calls are rejected and logged.
**Depends on:** M2/M3 (recommended after M4).

### M6 - IDE shell & declarative rules (close-out)

**Goal:** a working IDE where AI agents author and simulate cards.

- Minimal editor shell (UI deferred from M1)
- DSL for card abilities (compiled down to structured JSON effect records)
- In-process 'build-play-read-fix' agent loop

**Exit criteria:** user can author a card via DSL -> agent runs it headlessly -> agent reads diagnostics -> user sees a validated result.
**Depends on:** M5.

---

## Completion bar

Voyabon is "complete" for the blueprint's purposes when:

1. Determinism is proven (M3)
2. The headless backend supports mass-simulation and replay (M4)
3. The IDE is MCP-controlled with a security harness (M5)
4. An agent can author content and run simulations autonomously (M6)

## Deferred / out of scope (tracked, not scheduled)

- Full ECS framework adoption (e.g. Bevy) - revisit after M1 proves the data model
- Full GUI IDE - after M6; UI tech TBD (not decided)
- PostgreSQL event log - after M4 (local file first)
- Delta serialization for reverse replay - optional, post-M4

## Open decisions (tracked in AIWorkflow.md)

- Toolchain install method (EV-06)
- Fixed-point backend: hand-rolled vs. pinned crate (EV-07)
- Git remote (EV-09) - none exists; do not create without user instruction
- Duel game specifics: turn model, HP, effect shapes (EV-08)
- UI tech - deferred (no UI in Milestone 1)
