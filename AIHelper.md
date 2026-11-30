# AIHelper.md - Voyabon

Compact, factual knowledge base for AI assistants working on this project. Describes the project, not the
tasks. Read this before exploring the repository; it is the index, not the source of truth.

**Status:** early milestone 0 (Foundation). Git repo initialized on `main` (no remote), workspace skeleton
created, Apache-2.0 license in place. No implemented code yet. Everything labeled "planned" or "proposed" here is not yet built - do not
present planned behavior as implemented.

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

## Folder structure

Actual today (2026-11-30):

| Path | Status | Purpose |
|---|---|---|
| `Blueprint for an AI-Native IDE_ ...md` | exists | vision source of truth |
| `roadmap.md` | exists | detailed plan M0-M6 to completion |
| `AIWorkflow.md` | exists | decisions & event log (EV-01-EV-16) |
| `AIHelper.md` | this file | project knowledge base |
| `README.md` | exists | project vision + documents index |
| `.gitignore` | exists | ignores Rust/Cargo artifacts + generated index |
| `LICENSE` | exists | Apache-2.0 license for the whole repo |
| `.git/` | exists | initialized on `main`, no remote |
| `Cargo.toml` | exists | workspace root (resolver 2, crates/*) |
| `crates/voyabon-core/` | exists | lib skeleton (stub, no real components yet) |
| `crates/voyabon-cli/` | exists | bin skeleton (stub, not yet implemented; binary name `voyabon`) |

Planned (not created - do not reference as existing):

| Path | Status | Purpose |
|---|---|---|
| `projects/cardforge/` | planned | JSON card project for the CardForge showcase game (Fireball, match config, decks) |

## Critical files & documents

- `Blueprint for an AI-Native IDE_ ...md` - the vision. Read at the start of any session.
- `roadmap.md` - M0 Foundation & tooling (active) -> M1 deterministic engine core -> M2 CardForge showcase game + headless runner -> M3 determinism suite -> M4 replay & simulation backend -> M5 MCP server -> M6 IDE shell.
- `AIWorkflow.md` - every decision made so far (EV-01-EV-16), plus how decisions are made.
- `AIHelper.md` - this file.

## Core components (planned)

- **Fixed-point arithmetic** - Q16.16, integer-backed; no floats anywhere in game state. Backend pending
  (hand-rolled vs. crate - EV-07).
- **Seeded RNG** - PRNG seeded from a hash of deck contents (no std `Hash`).
- **Data-oriented state** - cards, players, hands, boards; JSON-serializable; no entity-identity smuggling.
- **Fixed-step loop** - `advance(ticks)`; tick-aligned states.
- **Rules-engine-first API** - `getLegalActions(state)` -> `applyAction(state, action)`; black-box, testable.
- **Project loader** - JSON files, schema-validated; malformed projects are rejected.
- **Headless CLI** - `voyabon run` for a CardForge match (M1+).

## Data flow (planned)

JSON project -> loader/validation -> engine state -> fixed-step simulation -> match log / replay output
-> (later) checkpointing, event log, MCP tools.

## Dependency graph (planned)

`voyabon-core` (no external deps beyond JSON) <- `voyabon-cli` (headless runner) <- future MCP server <- future IDE shell.
`voyabon-core` is the single source of truth for game state.

## External libraries

None yet. Planned: Rust toolchain (install pending - EV-06); JSON serialization (e.g. `serde`);
possibly a fixed-point crate (pending - EV-07). Exact third-party deps decided at M1 build time.

## Configuration

None yet. Planned project-level JSON project files under `projects/`.

## Coding standards (planned, not enforced yet)

- Rust: cargo workspace, `crates/` layout (actual, in place)
- Determinism: no floats in game state; seeded RNG only (planned)
- Plain-text JSON for all project-facing data (planned)
- No rendering/UI logic in `core` - headless only (planned)
- Plain ASCII content for markdown docs (actual, in place)

## Design rules (durable, from the blueprint + user decisions)

- Determinism everywhere; bitwise-identical results across machines
- Headless-first: no UI until the core is proven (user decision)
- Rules-engine-first: legal actions then apply move
- Rust for the deterministic core (user decision)
- JSON project files, schema-validated (blueprint + user ratification)
- Decisions recorded in AIWorkflow.md with rationale; planned items stay labeled "planned"
- Markdown docs are plain ASCII; never introduce non-ASCII into project docs (user decision)

## Decision log

| ID | Decision | Source | Status |
|---|---|---|---|
| D-01 | Rust for the deterministic core | user (EV-02) | decided |
| D-02 | Milestone 1: deterministic core + duel game | user (EV-02) | decided |
| D-03 | Headless-first: no UI in Milestone 1 | user (EV-02) | decided |
| D-04 | Plain-text JSON project files | blueprint (EV-01) | decided |
| D-05 | In-process / headless agents; MCP-driven IDE | blueprint (EV-01), not yet built | planned |
| D-06 | Fixed-point backend (hand-rolled vs. crate) | user (EV-07) | open |
| D-07 | Git init timing | user (EV-10) | decided (initialized 2026-11-29) |
| D-08 | Duel game specifics (HP, effects) | user (EV-08) | open |
| D-09 | Markdown docs as plain ASCII | user (EV-11) | decided |
| D-10 | Apache-2.0 for everything | user (EV-14) | decided |
| D-11 | Engine name: Voyabon Game Engine | user (EV-15) | decided (2026-11-30) |
| D-12 | Everything becomes Voyabon; CardForge is the showcase game (repo/binary/crates renamed to voyabon*) | user (EV-16) | decided (2026-11-30) |

## Current project status

- **Milestone 0 (Foundation)** - in progress. Git repo initialized on `main`, `.gitignore`, README, and
  workspace skeleton are in place. NOT complete: Rust is missing, so `cargo test` cannot run and the
  skeleton cannot be verified.
- Crates renamed to `voyabon-core` / `voyabon-cli` (binary `voyabon`); CardForge is the showcase game (EV-16).
- No implemented code, no tests, no project files.
- Apache-2.0 license in place (LICENSE, README).

## Known limitations & open risks

- Rust toolchain missing - Milestone 1 cannot begin until Rust is installed (EV-06).
- No ECS framework chosen; the duel game will use a flat data-oriented state, not a full ECS crate, until
  the core is proven (revisit later).
- Duel game specifics are undecided (EV-08).

## Glossary

- **AI-native IDE** - an IDE designed for programmatic AI control as a first-class citizen
- **MCP** - Model Context Protocol; open standard for AI <-> tool integration
- **ECS** - Entity-Component-System; data-oriented architecture
- **Fixed-step loop** - simulation advances in discrete ticks, not wall-clock frames
- **Rules-engine-first** - core exposes legal actions + apply-move, no UI/rendering coupled in
- **Headless** - core run without a graphical client
- **Q16.16** - fixed-point format: 16 integer bits + 16 fractional bits, integer-backed

## AI instructions for future sessions

1. Read the blueprint first (the vision), then `roadmap.md` (the plan), then `AIWorkflow.md` (decisions),
   then this file.
2. Do not assert unimplemented behavior as done. Planned artifacts in this file are labeled "planned".
3. When the build starts, update: Folder structure (add `projects/` once created), Core components,
   Current status, Decision log (EV-06 toolchain and EV-07 fixed-point: record D-## once decided).
4. Add new decisions to AIWorkflow.md with a new EV ID before making them.
5. Keep this file compact - move detail into roadmap, decisions into workflow, not here.
6. Markdown documents are plain ASCII. Do not introduce non-ASCII characters into them.

## Metadata

| Field | Value |
|---|---|
| Last Updated | 2026-11-30 |
| Last Incremental Update | 2026-11-30 |
| Git Commit | none - no commits made yet (untracked files) |
| Architecture Version | 1 - no architectural changes (skeleton only) |
| Last Full Scan | not performed (incremental update only) |
| Files Analyzed | AIHelper.md, AIWorkflow.md, README.md, roadmap.md, LICENSE (targeted pass) |
| Project Phase | M0 Foundation (in progress) |
| Roadmap | roadmap.md |
| Decisions | AIWorkflow.md (EV-01-EV-16) |
| Knowledge base version | 1.2 |
