# Voyabon

An AI-native game development environment for card games. It is built so that AI agents are
first-class citizens of the build-play-read-fix loop: author content, run it headlessly, read
structured diagnostics, and fix it - all programmatically.

**Showcase game:** CardForge - the card game built with Voyabon to demonstrate it
(`projects/cardforge/`).

**Status:** a working vertical slice, not a finished IDE. Phase 1 (hardening: sanitizers, race and
overflow fixes, MCP resource limits, format versioning) is complete. Phase 2 is complete: the mana
economy (cost gates playability), the effect system (damage/heal/draw with self/enemy targets), and
the core-vs-duel ownership decision (the duel layer is the engine; `core` is a deterministic
library). A cross-build determinism gate (`-O0` vs `-O2`, optional second compiler) and the D-08 GUI
split have landed. See
[`documents/known-issues.md`](documents/known-issues.md) for the verified state, known defects, and
quality gaps. See [`documents/roadmap.md`](documents/roadmap.md) for the forward-looking plan.

---

## Scope

Voyabon has three pillars, taken from [`documents/blueprint.md`](documents/blueprint.md):

1. **Deterministic engine core** - fixed-point math, seeded RNG, fixed-step loop, a rules-engine-first
   game layer (the duel layer today; `core` is the deterministic library), JSON project files.
2. **Headless simulation backend** - replay (action log + checkpoints) and parallel mass-simulation.
3. **MCP-driven IDE** - an MCP server with an allowlisted security harness, plus an in-process
   agent loop and a human viewport.

### In scope for v1.0

- A deterministic, headless, replayable simulation core.
- A playable CardForge duel with real rules (resource economy, several effect types, targeting).
- An agent-facing loop: compile -> validate -> run -> structured diagnostics -> fix.
- An MCP server that can safely create content and run simulations.
- A viewport that renders match state, plays matches, and surfaces diagnostics.
- Reproducible builds, deterministic output, and a single green local gate.

### Explicitly out of scope (deferred, tracked)

- A full artist scene/object editor and asset pipeline (needs a scene-node model first).
- Networking / multiplayer.
- A hosted CI service (a deliberate project decision: the gate is local).
- PostgreSQL or any database-backed event log (local JSONL first).

---

## Documents

All project documents live in [`documents/`](documents/).

| Document | Purpose |
|---|---|
| [`documents/blueprint.md`](documents/blueprint.md) | The research vision - the source of truth for *why* |
| [`documents/roadmap.md`](documents/roadmap.md) | Forward-looking plan: v1.0 completion bar, remaining workstreams, exit criteria |
| [`documents/known-issues.md`](documents/known-issues.md) | Recorded reality: what is implemented, known defects, quality gaps, fix order |
| [`documents/engine-design.md`](documents/engine-design.md) | How the engine is built in C++23 |
| [`documents/AIWorkflow.md`](documents/AIWorkflow.md) | Append-only decision and event log (EV-01 onward) |
| [`documents/migration-to-native-linux.md`](documents/migration-to-native-linux.md) | The Windows -> native WSL Linux migration record and MCP server state |

[`AIHelper.md`](AIHelper.md) (project root) is the compact, durable knowledge base and index for AI
assistants.

---

## Workspace

```
documents/   # project docs: blueprint, roadmap, known issues, engine design, decisions, migration
src/
  core/      # voyabon-core: fixed-point, RNG, state model, rules API, project loader
  duel/      # voyabon-duel: CardForge duel layer (config, state, rules, run loop)
  replay/    # voyabon-replay: JSONL archive, checkpoint seeking, mass simulation
  mcp/       # voyabon-mcp: MCP server + tools + security harness (stdio executable)
  dsl/       # voyabon-dsl: minimal card DSL compiler (cards/*.dsl -> cards/*.json)
  agent/     # voyabon-agent: in-process build-play-read-fix loop
  cli/       # voyabon-cli: executable "voyabon" (validate/compile/check/run/archive/replay/simulate)
  gui/       # voyabon-gui: viewport + diagnostics (project_io/viewport/render/smoke/window)
tests/       # GoogleTest suites + determinism gates (including cross-build)
projects/    # game projects; cardforge/ is the showcase
verify.sh    # one-command local gate: configure, build, ctest
verify-sanitizers.sh   # ASan+UBSan and TSan builds + tests
verify-determinism.sh  # cross-build determinism: -O0 vs -O2 (+ optional clang/external binary)
```

---

## Build & test

This project runs from **native WSL Linux** (see *Execution environment* below).

- **One command:** `./verify.sh` - configures (Ninja), builds, and runs the full `ctest` gate.
- **Manual:** `cmake -B build -G Ninja && cmake --build build && ctest --test-dir build --output-on-failure`
- **Sanitizers:** `./verify-sanitizers.sh` - ASan+UBSan (`build-asan`) and TSan (`build-tsan`) builds
  + tests. The option is `-DVOYABON_SANITIZE=address,undefined|thread` (project targets only).
- **Cross-build determinism:** `./verify-determinism.sh` - builds the CLI at `-O0` and `-O2` and
  compares output byte-for-byte; also compares g++ vs clang++ when clang is installed, and an
  external binary via `VOYABON_SECOND_CLI_BIN` (for a second machine/architecture).
- **Single gate:** `ctest` must be green before any feature work. The suite is 11 ctest tests
  (153 GoogleTest cases plus determinism/CLI/MCP/GUI gates).

There is no hosted CI by design; the gate runs locally.

**Language & build system:** C++23, CMake + Ninja (single-config). Dependencies: nlohmann/json (MIT),
GoogleTest (BSD-2-Clause), Dear ImGui (MIT), SDL3 (zlib), all pinned via `FetchContent`.

**Naming conventions:** international C++ style (Google/LLVM) - PascalCase types, camelCase
functions, snake_case files, lowercase namespaces. No Unreal Engine style anywhere.

---

## Execution environment

**This project runs from native WSL Linux permanently.** All project commands, commits, and OpenCode
sessions run from WSL - not from PowerShell or cmd. The workspace stays on the Windows
`D:\Projects\MyOwnGameEngine` drive (visible as `/mnt/d/Projects/MyOwnGameEngine`) as a file
repository only; builds, tests, compilers, and ctest all run natively in WSL (EV-29/EV-30). LM Studio
runs on the Windows host and is reached from WSL over localhost. Details:
[`AIHelper.md`](AIHelper.md) and [`documents/AIWorkflow.md`](documents/AIWorkflow.md)
(EV-20/EV-29/EV-30).

---

## License

Apache-2.0. See [`LICENSE`](LICENSE). Copyright 2026 Voyabon contributors.
