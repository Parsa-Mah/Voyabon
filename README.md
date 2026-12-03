# Voyabon

An AI-native IDE for card game development - evolving from a Godot plugin into a standalone
environment where AI agents are first-class citizens of the build-play-read-fix loop.

**Showcase game:** CardForge - the card game built with Voyabon to demonstrate it (planned path `projects/cardforge/`).

## Vision

Deterministic simulation core (fixed-point math, seeded RNG, fixed-step loop) / MCP-driven IDE
(with a security harness) / headless, replay-capable simulation backend / declarative card rules.

The deterministic engine core is **Voyabon Game Engine**; the IDE shell and future GUI are components of the same project (e.g. "Voyabon IDE", "Voyabon GUI"). CardForge is the showcase game built on top of it.

**Status: Milestone 1 complete (Deterministic engine core, game-agnostic).** The core implements
fixed-point Q16.16 arithmetic, FNV-1a + SplitMix64 deterministic RNG, the data-oriented state model
(cards, players, hands, board), the fixed-step `advance()` loop, the rules-engine-first API
(`getLegalActions()` -> `applyAction()`), JSON project loading with schema validation, and a
machine-readable `voyabon validate <project>` CLI. See `roadmap.md` for the planned milestones and
`AIHelper.md` for the project knowledge base. Runs from WSL (Ubuntu, Linux-native) - see **Execution environment** above.

## Documents

- `Blueprint for an AI-Native IDE_ ...md` - the research vision (source of truth)
- `roadmap.md` - planned milestones M0-M6
- `AIHelper.md` - project knowledge base
- `AIWorkflow.md` - decisions & event log
- `docs/engine-design.md` - full engine design in C++23 (fixed-point, RNG, state model, rules API, CLI shape, viewport)

## Workspace (M0 scaffolding, M1 implemented)

```
src/
  core/   # voyabon-core static lib: deterministic engine core
    include/voyabon/  # fixed_point, hash, rng, error_record, types, rules, project, loader
    src/
  cli/    # voyabon-cli executable "voyabon": headless runner (`validate` subcommand)
  gui/    # voyabon-gui executable: viewport (Dear ImGui + SDL3) - M6, stub for now
tests/    # GoogleTest suite (exit criteria: byte-identical state, tick alignment, validation)
```

`projects/cardforge/` - planned JSON card project for the CardForge showcase game (Fireball, match config, decks) - not yet created (Milestone 2).
`AIHelper.md` is the durable index.

## Execution environment

**This project runs from WSL (Ubuntu, Linux-native) permanently.** OpenCode runs natively in WSL - the Windows-side OpenCode install is retired (PowerShell command instability and formatting issues). All project commands, commits, and OpenCode sessions run from WSL, not from PowerShell or cmd. The workspace itself stays on the Windows `D:\Projects\MyOwnGameEngine` drive (visible as `/mnt/d/Projects/MyOwnGameEngine`), so the Windows-hosted build toolchain (Visual Studio 2026, MSVC) works unchanged from the same files. LM Studio runs on the Windows host and is reached from WSL over localhost. Details: `AIHelper.md` (Execution environment) and `AIWorkflow.md` (EV-20).

## Language & build system

- **Language:** C++23 (latest standard)
- **Build system:** CMake + Visual Studio 2026 generator (multi-config; toolchain: MSVC 14.52 + Windows SDK)
- **Dependencies:** nlohmann/json (MIT, JSON parsing/serialization); GoogleTest (BSD-2-Clause, tests); Dear ImGui + SDL3 at M6 (viewport)
- **Naming conventions:** international C++ style (Google/LLVM) - PascalCase types, camelCase functions, snake_case files, lowercase namespaces. No Unreal Engine style anywhere.

## License

Apache-2.0. See `LICENSE`. Copyright 2026 Voyabon contributors.
