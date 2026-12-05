# Voyabon

An AI-native game development environment for card games. It is built so that AI agents are
first-class citizens of the build-play-read-fix loop: author content, run it headlessly, read
structured diagnostics, and fix it - all programmatically.

**Showcase game:** CardForge - the card game built with Voyabon to demonstrate it
(`projects/cardforge/`).

**Status:** **v1.0.0 release-ready.** Phase 1 (hardening: sanitizers, race and overflow fixes, MCP
resource limits, format versioning), Phase 2 (mana economy, the damage/heal/draw effect system with
self/enemy targets, and the core-vs-duel ownership decision), and Phase 3 (JSON Schema export, MCP
compile/check tools, TypeScript-SDK conformance/trust boundary, deterministic fuzz gate) are
complete. Phase 4 added draw-list `CardView` hand cards and the IDE shell: project sidebar,
structured card editor with new-card flow, deck membership editing, atomic JSON save/reload, bounded
undo/redo, and post-save diagnostics. The manual windowed pass (create card -> add to deck -> play)
is complete. Phase 5 is complete: dependencies are pinned with SHA256 `URL_HASH`, formatter/linter/
editor configs are enforced, install/CPack/license aggregation works, and performance budgets are
in the gate. Open items are explicit: Q-08 (cross-architecture determinism), Q-06 (no hosted CI),
and Q-09 (manual GUI coverage). See
[`documents/known-issues.md`](documents/known-issues.md) for the verified state, known defects, and
quality gaps. See [`documents/roadmap.md`](documents/roadmap.md) for the release history, completion
bar, and open items.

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
| [`documents/roadmap.md`](documents/roadmap.md) | v1.0 completion bar, phase history, exit criteria, remaining open items |
| [`documents/known-issues.md`](documents/known-issues.md) | Recorded reality: what is implemented, known defects, quality gaps, remaining open items |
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
tests/       # GoogleTest suites + determinism/transport/fuzz/performance gates (including cross-build)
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
- **Performance:** ctest `voyabon-performance` enforces two regression budgets: 200 project loads
  under 1000 ms (measured on the local temp filesystem) and 64 mass-simulation matches under
  2000 ms. Measured values are exposed as GoogleTest properties.
- **Formatting:** `cmake --build build --target format` applies `.clang-format`;
  `format-check` verifies without writing. The targets exist when `clang-format` is installed.
  `.clang-tidy` is opt-in and uses `compile_commands.json`.
- **Install/package:** `./verify-install.sh` builds, installs to a temporary prefix, runs the
  installed binaries, and checks the CPack TGZ + SHA256. See *Install & package* below.
- **Single gate:** `ctest` must be green before any feature work. The suite is 16 ctest tests
  (194 GoogleTest cases plus determinism/CLI/MCP/transport/fuzz/editor/performance/GUI gates).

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
