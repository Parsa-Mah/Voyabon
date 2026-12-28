---
name: project-conventions
description: Follow Voyabon repository conventions for layout, C++ style, canonical JSON, DSL authoring, build/test gates, and the single typed-API mutation path.
license: MIT
compatibility: Voyabon >= 1.0
allowed-tools: get_project_schema check_project compile_project
---

# Project conventions

Use this skill when changing the Voyabon repository itself (engine, CLI, GUI, service, MCP, docs),
not when designing a card for a project.

## Read first

- `AGENTS.md` for the current build/test commands and boundaries.
- `AIHelper.md` for the compact architecture and data flow.
- `documents/engine-design.md` for module ownership.
- `documents/AIWorkflow.md` for the decision log and append-only EV entries.
- `documents/known-issues.md` for verified current state and gaps.

Do not assert planned work as implemented. Planned items are labeled in the roadmap and known
issues.

**Hard rule - do not edit the bundled game/demo content inside the engine:** Voyabon is an
AI-first, human-second game engine. `projects/` (especially `projects/cardforge/`) is
human-owned game/demo content; never edit, add, delete, rename, regenerate, or reformat files there
unless the user explicitly requests that exact game-content change. Use temporary fixture projects
for tests of engine behavior. See `AGENTS.md` and EV-157/EV-158.

## Platform and toolchain

- WSL/Linux is the primary development environment; do not use Windows-side OpenCode, PowerShell, or
  `cmd`. Release builds also target Windows/macOS/SteamRT4/Linux packages (see
  `documents/platforms.md`).
- C++23. CMake plus Ninja.
- PascalCase types, camelCase functions, snake_case files, lowercase namespaces.
- Four-space indent, 100-column limit, left-aligned pointers/references (`.clang-format`).
- No floating point in game state: fixed-point/integer, seeded RNG.
- New dependencies require a pinned URL plus SHA256 `URL_HASH`, a license/notice update, and a
  recorded decision.

## Repository layout

- `src/core` deterministic library; `src/duel` the current CardForge engine.
- `src/replay`, `src/balance`, `src/dsl`, `src/lsp`, `src/agent`, `src/api`, `src/editor`.
- `src/service` policy/audit boundary; `src/mcp` curated compatibility adapter.
- `src/cli` and `src/gui` are clients of the typed API.
- `tests/` holds the GoogleTest suites and CTest gates.
- `documents/` is the detailed source of truth; link, do not duplicate.

## Boundaries

- One mutation path: the typed `voyabon-api`. CLI, GUI, MCP, and the LSP are adapters. Do not add a
  second writer.
- `voyabon-service` is a policy/audit boundary, not an OS sandbox. Scopes and approvals are enforced
  there.
- The renderer is presentation-only and must never mutate core/duel state.
- Optional `campaign.json` (format 1) is validated by `ProjectSession`; player profiles/saves are
  player-local versioned JSON outside project documents (`PlayerStore`, `voyabon-player --data-dir`).
- JSON stays plain text and Git-friendly by default; sealed projects are opt-in, service-only, and
  delivered (Phase 6, EV-86/EV-88).
- Schema-first: update the exported schema with the data shape, and keep error records structured.

## Authoring rules

- `cards/*.dsl` compiles to canonical `cards/*.json`; run `compile_project` after DSL edits.
- Preserve ids when editing existing content; migrations need an explicit plan and tests.
- Keep JSON in the canonical two-space, deterministic-key form written by the API. Do not hand-sort
  or hand-format files in a way the writer would change.
- Deck references must resolve in the same project.
- Add or update tests for behavior changes. Prefer the smallest relevant test while iterating, then
  run the full gate.

## Gates

```sh
./verify.sh                                  # configure + build + ctest + docs/CI links
cmake -P cmake/verify-lfs.cmake              # Git LFS rules/pointer check
cmake -B build -G Ninja                      # configure
cmake --build build                          # build
ctest --test-dir build --output-on-failure   # tests
./verify-sanitizers.sh                       # ASan+UBSan / TSan
./verify-determinism.sh                      # -O0 vs -O2 byte identity
./verify-install.sh                          # install/package smoke
./verify-steamrt4.sh                         # SteamRT4 SDK container gate (optional)
./verify-manylinux.sh                        # manylinux packages + distro matrix (optional)
```

Binary media assets (images/audio/fonts matched by `.gitattributes`) use Git LFS: install Git LFS
2.12+ and run `git lfs install` once per machine (or `git lfs install --local` per clone), then
`git lfs pull`; compiled `src/render2d/shaders/compiled/**` artifacts stay in plain Git.

Run `git diff --check` before finishing. Do not commit or push unless the user asks.

## Documentation

- Record decisions and verification in `documents/AIWorkflow.md`.
- Update `AIHelper.md` when project knowledge changes.
- Remove a completed roadmap phase/slice from `documents/roadmap.md`; do not mark planned work as
  done before its gates pass.
- Keep `README.md`, `llms.txt`, and `documents/ai-context.md` consistent with the shipped surface.

## Common mistakes

- Adding a CLI/GUI/MCP code path that writes files directly.
- Putting an absolute build path in a shipped default.
- Introducing `float`/`double` into game state or using an unseeded RNG.
- Changing a tool/skill/resource without a test or eval task.
- Marking a roadmap item complete without the full gate.
- Updating the code but not the decision log or the teaching surface.
