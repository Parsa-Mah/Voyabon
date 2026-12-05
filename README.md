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
split have landed. Phase 3 is complete: JSON Schema export (`voyabon schema`, MCP
`get_project_schema`), MCP compile/check tools, a TypeScript-SDK conformance/trust-boundary pass,
and a deterministic mutation fuzz gate. Phase 4a added draw-list `CardView` hand cards. Phase 4 is
implemented: a project sidebar, structured card editor with new-card flow, deck membership editing,
atomic JSON save/reload, bounded undo/redo, and post-save diagnostics. The manual windowed
click-through passed (create card -> add to deck -> play). Phase 5 is in progress: dependencies are
pinned with SHA256 `URL_HASH` (D-09), formatter/linter/editor configs and a one-time format are in
place (Q-04), and install/CPack/license aggregation works (Q-05). Performance budgets and the final
documentation pass remain. See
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
| [`documents/mcp-conformance.md`](documents/mcp-conformance.md) | MCP supported subset, tool surface, trust boundary, recorded SDK conformance run |
| [`documents/fuzzing.md`](documents/fuzzing.md) | Q-02 deterministic mutation fuzz gate: targets, budget, reproduction, limits |
| [`documents/migration-to-native-linux.md`](documents/migration-to-native-linux.md) | The Windows -> native WSL Linux migration record and MCP server state |

[`AIHelper.md`](AIHelper.md) (project root) is the compact, durable knowledge base and index for AI
assistants.

---

## Workspace

```
documents/   # project docs: blueprint, roadmap, known issues, engine design, decisions, migration
src/
  core/      # voyabon-core: fixed-point, RNG, state model, rules API, project loader, JSON Schema
  duel/      # voyabon-duel: CardForge duel layer (config, state, rules, run loop, duel schema)
  replay/    # voyabon-replay: JSONL archive, checkpoint seeking, mass simulation
  mcp/       # voyabon-mcp: MCP server + six tools + security harness (stdio executable)
  dsl/       # voyabon-dsl: minimal card DSL compiler (cards/*.dsl -> cards/*.json)
  agent/     # voyabon-agent: in-process build-play-read-fix loop
  cli/       # voyabon-cli: "voyabon" (validate/schema/compile/check/run/archive/replay/simulate)
  gui/       # voyabon-gui: viewport + editor + diagnostics (project_io/viewport/render/card_view/editor_model/smoke/window)
tests/       # GoogleTest suites + determinism/transport/fuzz gates (including cross-build)
projects/    # game projects; cardforge/ is the showcase
verify.sh    # one-command local gate: configure, build, ctest
verify-sanitizers.sh   # ASan+UBSan and TSan builds + tests
verify-determinism.sh  # cross-build determinism: -O0 vs -O2 (+ optional clang/external binary)
verify-install.sh      # install + CPack package smoke test
LICENSES/    # verbatim third-party license texts
.clang-format / .clang-tidy / .editorconfig  # style and analysis defaults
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
- **Schema export:** `./build/src/cli/voyabon schema [--kind ...]` prints JSON Schema 2020-12; the
  MCP `get_project_schema` tool returns the same bundle.
- **MCP conformance (optional):** `tests/mcp_conformance.mjs` runs the server against the official
  TypeScript SDK; it needs an installed SDK, so it is not part of `ctest`. See
  [`documents/mcp-conformance.md`](documents/mcp-conformance.md).
- **Fuzzing:** `./build/tests/voyabon-fuzz-tests` (ctest `voyabon-fuzz`) runs the deterministic
  mutation gate over the JSON loaders, DSL parser, MCP framing, and project loader. Longer runs use
  `VOYABON_FUZZ_SEED` / `VOYABON_FUZZ_ITERATIONS`; see [`documents/fuzzing.md`](documents/fuzzing.md).
- **Formatting:** `cmake --build build --target format` applies `.clang-format`;
  `format-check` verifies without writing. The targets exist when `clang-format` is installed.
  `.clang-tidy` is opt-in and uses `compile_commands.json`.
- **Install/package:** `./verify-install.sh` builds, installs to a temporary prefix, runs the
  installed binaries, and checks the CPack TGZ + SHA256. See *Install & package* below.
- **Single gate:** `ctest` must be green before any feature work. The suite is 15 ctest tests
  (192 GoogleTest cases plus determinism/CLI/MCP/transport/fuzz/editor/GUI gates).

There is no hosted CI by design; the gate runs locally.

**Language & build system:** C++23, CMake + Ninja (single-config). Dependencies: nlohmann/json (MIT),
GoogleTest (BSD-2-Clause), Dear ImGui (MIT), SDL3 (zlib), all fetched by pinned tag with a SHA256
`URL_HASH`.

**Naming conventions:** international C++ style (Google/LLVM) - PascalCase types, camelCase
functions, snake_case files, lowercase namespaces. No Unreal Engine style anywhere.

## Install & package

The `Runtime` install component contains the three executables, the CardForge showcase, and the
README/LICENSE/third-party notice bundle:

```sh
cmake --install build --prefix /tmp/voyabon
/tmp/voyabon/bin/voyabon check /tmp/voyabon/share/voyabon/projects/cardforge --no-compile
/tmp/voyabon/bin/voyabon-gui --smoke /tmp/voyabon/share/voyabon/projects/cardforge
```

Build a relocatable TGZ package with a SHA256 checksum:

```sh
cpack --config build/CPackConfig.cmake -G TGZ -B dist
```

`./verify-install.sh` is the local release check for this path; it also rejects test-only
dependencies leaking into the package. Build release packages from a clean checkout: the install
rule packages `projects/cardforge` exactly as it exists in the source tree. Static library/header
installation is intentionally not provided yet because there is no supported embedding API.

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
