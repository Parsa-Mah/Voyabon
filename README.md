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
verification suite, EV-26); Milestone 4 complete (replay & simulation backend, EV-28).** The core implements
fixed-point Q16.16 arithmetic, FNV-1a + SplitMix64 deterministic RNG, the data-oriented state model
(cards, players, hands, board), the fixed-step `advance()` loop, the rules-engine-first API
(`getLegalActions()` -> `applyAction()`), JSON project loading with schema validation, and a
machine-readable `voyabon validate <project>` CLI. The duel layer (`src/duel/`) adds the CardForge
showcase game: a 2-player duel (strict alternation, 20 HP, 4-card starting hand, 1 draw per turn),
the `damage` effect type, and `voyabon run <project>` - a machine-readable replay log + result. See
`roadmap.md` for the milestone plan and `AIHelper.md` for the project knowledge base. Runs from WSL
(Ubuntu, Linux-native) - see **Execution environment** below.

## Documents

- `Blueprint for an AI-Native IDE_ ...md` - the research vision (source of truth)
- `roadmap.md` - planned milestones M0-M6
- `AIHelper.md` - project knowledge base
- `AIWorkflow.md` - decisions & event log
- `docs/engine-design.md` - full engine design in C++23 (fixed-point, RNG, state model, rules API, CLI shape, viewport)

## Workspace

```
src/
  core/   # voyabon-core static lib: deterministic engine core
    include/voyabon/  # fixed_point, hash, rng, error_record, types, rules, project, loader
    src/
  duel/   # voyabon-duel static lib: CardForge duel game layer (config + validation, state + rules, run loop)
    include/voyabon/  # duel_config.hpp, duel_state.hpp
    src/
  cli/    # voyabon-cli executable "voyabon": validate, run, archive, replay, simulate
  replay/ # voyabon-replay static lib: archive log writer/reader, checkpoint + tail seeking, mass-simulation
  gui/    # voyabon-gui executable: viewport (Dear ImGui + SDL3) - M6, stub for now
tests/    # GoogleTest suite (core determinism + validation; duel rules + config loader; replay backend) + CLI determinism gate
verify.sh # one-command local gate: build + ctest
projects/cardforge/  # CardForge showcase game: Fireball card, 2-player duel, 8-card decks
```

`AIHelper.md` is the durable index.

## Execution environment

**This project runs from WSL (Ubuntu, Linux-native) permanently.** OpenCode runs natively in WSL - the Windows-side OpenCode install is retired (PowerShell command instability and formatting issues). All project commands, commits, and OpenCode sessions run from WSL, not from PowerShell or cmd. The workspace itself stays on the Windows `D:\Projects\MyOwnGameEngine` drive (visible as `/mnt/d/Projects/MyOwnGameEngine`), so the Windows-hosted build toolchain (Visual Studio 2026, MSVC) works unchanged from the same files. LM Studio runs on the Windows host and is reached from WSL over localhost. Details: `AIHelper.md` (Execution environment) and `AIWorkflow.md` (EV-20).

## Language & build system

- **Language:** C++23 (latest standard)
- **Build system:** CMake + Visual Studio 2026 generator (multi-config; toolchain: MSVC 14.52 + Windows SDK)
- **Dependencies:** nlohmann/json (MIT, JSON parsing/serialization); GoogleTest (BSD-2-Clause, tests); Dear ImGui + SDL3 at M6 (viewport)
- **Commands (multi-config):** `cmake --build build --config Release` / `ctest --test-dir build -C Release --output-on-failure` (plain `ctest` fails - multi-config requires `-C`)
- **One-command gate:** `./verify.sh [config]` (default Release) - builds (`--config <config>`) then runs `ctest --test-dir build -C <config> --output-on-failure` in one step. The CLI gate (`voyabon-cli-determinism`) runs as part of ctest, so `./verify.sh` is the full local check. This project has no hosted CI by design (no service may run out of free minutes) - the gate runs locally, and no feature work proceeds on a red ctest.
- **The single gate:** `ctest` must be green before any feature work - no exceptions. The suite (4 tests): `voyabon-core` (28 cases), `voyabon-duel` (16 cases), `voyabon-replay` (8 cases), `voyabon-cli-determinism` (CLI gate - `validate`, `run`, `archive`, `simulate` and `replay` each run twice and must produce byte-identical output, exit 0, `"valid": true`).
- **Naming conventions:** international C++ style (Google/LLVM) - PascalCase types, camelCase functions, snake_case files, lowercase namespaces. No Unreal Engine style anywhere.

## License

Apache-2.0. See `LICENSE`. Copyright 2026 Voyabon contributors.
