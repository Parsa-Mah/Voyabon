# Voyabon

An AI-native IDE for card game development - evolving from a Godot plugin into a standalone
environment where AI agents are first-class citizens of the build-play-read-fix loop.

**Showcase game:** CardForge - the card game built with Voyabon to demonstrate it (`projects/cardforge/`).

## Vision

Deterministic simulation core (fixed-point math, seeded RNG, fixed-step loop) / MCP-driven IDE
(with a security harness) / headless, replay-capable simulation backend / declarative card rules.

The deterministic engine core is **Voyabon Game Engine**; the IDE shell and future GUI are components of the same project (e.g. "Voyabon IDE", "Voyabon GUI"). CardForge is the showcase game built on top of it.

**Status: Milestone 1 complete (Deterministic engine core, game-agnostic); Milestone 2 implemented and
ratified by the user (CardForge duel + headless runner, EV-25); Milestone 3 complete (determinism &
verification suite, EV-26); Milestone 4 complete (replay & simulation backend, EV-28); Milestone 5
complete (MCP server, EV-29/30); Milestones 6a, 6b and 6c implemented and ratified 2026-12-05 (viewport,
EV-31; minimal card DSL, EV-32; in-process build-play-read-fix loop, EV-33/EV-34).** The core implements
fixed-point Q16.16 arithmetic, FNV-1a + SplitMix64 deterministic RNG, the data-oriented state model
(cards, players, hands, board), the fixed-step `advance()` loop, the rules-engine-first API
(`getLegalActions()` -> `applyAction()`), JSON project loading with schema validation, and a
machine-readable `voyabon validate <project>` CLI. The duel layer (`src/duel/`) adds the CardForge
showcase game: a 2-player duel (strict alternation, 20 HP, 4-card starting hand, 1 draw per turn),
the `damage` effect type, and `voyabon run <project>` - a machine-readable replay log + result. The
M6b DSL (`src/dsl/`) adds `voyabon compile <project>`, which compiles `cards/*.dsl` authoring sources
(`card <id>` / `name <text>` / `cost <n>` / `effect damage <n> to enemy`) into canonical
`cards/*.json`. The M6c agent loop (`src/agent/`) adds `voyabon check <project>`, which compiles,
validates, runs one headless match and returns structured per-stage diagnostics plus the full
summary - the build-play-read-fix loop an AI agent uses to self-correct. See `roadmap.md` for the
milestone plan and `AIHelper.md` for the project knowledge base. Runs from WSL (Ubuntu, Linux-native)
- see **Execution environment** below.

## Documents

- `Blueprint for an AI-Native IDE_ ...md` - the research vision (source of truth)
- `roadmap.md` - planned milestones M0-M6
- `AIHelper.md` - project knowledge base
- `AIWorkflow.md` - decisions & event log
- `docs/engine-design.md` - full engine design in C++23 (fixed-point, RNG, state model, rules API, CLI shape, viewport)
- `docs/migration-to-native-linux.md` - final state + checklist: native WSL Linux toolchain migration (EV-29/EV-30) and the MCP server (M5)

## Workspace

```
src/
  core/   # voyabon-core static lib: deterministic engine core
    include/voyabon/  # fixed_point, hash, rng, error_record, types, rules, project, loader
    src/
  duel/   # voyabon-duel static lib: CardForge duel game layer (config + validation, state + rules, run loop)
    include/voyabon/  # duel_config.hpp, duel_state.hpp
    src/
  cli/    # voyabon-cli executable "voyabon": validate, compile, check, run, archive, replay, simulate
  replay/ # voyabon-replay static lib: archive log writer/reader, checkpoint + tail seeking, mass-simulation
  mcp/    # voyabon-mcp static lib + "voyabon-mcp" stdio executable: MCP server (design + tools in docs/migration-to-native-linux.md)
  dsl/    # voyabon-dsl static lib: minimal damage-only card DSL compiler (M6b)
  agent/  # voyabon-agent static lib: build-play-read-fix loop - compile, validate, run, diagnose (M6c)
  gui/    # voyabon-gui executable: viewport + diagnostics pane (Dear ImGui + SDL3) - M6a/M6c
tests/    # GoogleTest suite (core, duel, replay, MCP, DSL, agent) + CLI/DSL/check/MCP determinism gates
verify.sh # one-command local gate: build + ctest
projects/cardforge/  # CardForge showcase game: Fireball (fireball.dsl + generated fireball.json), 2-player duel, 8-card decks
```

`AIHelper.md` is the durable index.

## Execution environment

**This project runs from native WSL Linux permanently.** All project commands, commits, and OpenCode sessions run from WSL - not from PowerShell or cmd. The workspace stays on the Windows `D:\Projects\MyOwnGameEngine` drive (visible as `/mnt/d/Projects/MyOwnGameEngine`) as a file repository - Windows is no longer involved in the toolchain: builds, tests, compilers and ctest all run natively in WSL (EV-29/EV-30). LM Studio runs on the Windows host and is reached from WSL over localhost. Details: `AIHelper.md` (Execution environment) and `AIWorkflow.md` (EV-20/EV-29/EV-30).

## Language & build system

- **Language:** C++23 (latest standard)
- **Build system:** CMake + Ninja (single-config; native WSL toolchain: GNU 13.x + CMake 3.28)
- **Dependencies:** nlohmann/json (MIT, JSON parsing/serialization); GoogleTest (BSD-2-Clause, tests); Dear ImGui + SDL3 at M6 (viewport)
- **Commands (single-config):** `cmake -B build -G Ninja` / `cmake --build build` / `ctest --test-dir build --output-on-failure` (no `--config` needed - Ninja is single-config)
- **One-command gate:** `./verify.sh` - configures (Ninja), builds, and runs `ctest --test-dir build --output-on-failure` in one step. The CLI gate (`voyabon-cli-determinism`) runs as part of ctest, so `./verify.sh` is the full local check. This project has no hosted CI by design (no service may run out of free minutes) - the gate runs locally, and no feature work proceeds on a red ctest.
- **The single gate:** `ctest` must be green before any feature work - no exceptions. The suite (11 tests): `voyabon-core` (28 cases), `voyabon-duel` (16 cases), `voyabon-replay` (8 cases), `voyabon-mcp` (21 cases), `voyabon-dsl` (19 cases), `voyabon-agent` (10 cases), `voyabon-cli-determinism` (CLI gate - `validate`, `run`, `archive`, `simulate` and `replay` each run twice and must produce byte-identical output, exit 0, `"valid": true`), `voyabon-dsl-determinism` (DSL gate - a copied project compiled twice, byte-identical stdout + generated `cards/*.json`, then validated), `voyabon-check-determinism` (agent gate - a copied project with its JSON removed is checked twice: compile -> validate -> run -> diagnostics, byte-identical report + generated cards, `"ok": true`), `voyabon-mcp-determinism` (MCP gate - the stdio server run twice over a fixed stdin script, byte-identical stdout and audit log, exit 0), `voyabon-gui-smoke` (headless viewport smoke).
- **Naming conventions:** international C++ style (Google/LLVM) - PascalCase types, camelCase functions, snake_case files, lowercase namespaces. No Unreal Engine style anywhere.

## License

Apache-2.0. See `LICENSE`. Copyright 2026 Voyabon contributors.
