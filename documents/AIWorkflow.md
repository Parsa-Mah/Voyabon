# Decisions & Event Log

Durable record of the decisions made while shaping Voyabon - what was decided, when, why, and what
remains undecided. (CardForge is the showcase game built with Voyabon; see EV-16.) This is the
project's event system: each entry is an event with a date, a context, a decision/proposition, and a
status. Do not rewrite history here; append new events as the build progresses.

> **Location note (EV-35):** this file moved from the project root to `documents/AIWorkflow.md`
> during the 2026-12-05 documentation restructure. Historical entries below may still refer to the
> old root-relative paths; they are preserved as written.
>
> **Current status note (EV-147):** this file is append-only history. Current phase state, test
> counts, open audit items, and deferred checks live in [`status.md`](status.md) (generated from
> `status.json`); counts in historical entries are snapshots at the time they were recorded.

**Status legend**
- **Decided** - ratified by the user (or by the blueprint's stated principle). Do not reopen without a new event.
- **Proposed** - presented, awaiting confirmation. Not yet a decision.
- **Open** - blocked on a missing prerequisite, or awaiting the user's answer.

**Sequencing rule for the build:** each milestone is an event. A later event can be created before an
earlier milestone is complete, but must be labeled "pending" until it is.

---

## EV-01 - Project kickoff (2026-11-29, plan phase)

- **Context:** `D:\Projects\MyOwnGameEngine` contained a single reference document: the research blueprint
  (`Blueprint for an AI-Native IDE_ ...md`, 82 lines / ~49.5 KB, three pillars: deterministic ECS core,
  MCP-driven IDE, headless replay backend). No code, no git repo, no toolchain.
- **Event:** Read the blueprint in full. First pass via the `read` tool truncated long lines at ~2000 chars
  (lines 9, 11, 13, 15, 30, 36, 52, 76, 80); re-read those lines separately via the shell to obtain the
  complete content. Nothing was invented in the summary.
- **Decision:** Treat the blueprint as the sole source of vision. Stage the work as a roadmap of milestones
  (M0-M6) in `roadmap.md` rather than building the whole thing in one pass.
- **Alternatives considered:** (a) build the whole engine at once - rejected, untestable and unverifiable;
  (b) start with the MCP server - rejected, every pillar depends on the deterministic core.
- **Status:** Decided (plan phase)

## EV-02 - Stack, milestone scope, and UI expectation (2026-11-29, plan phase)

- **Context:** Open questions from EV-01 - the blueprint proposes Rust/ECS for the core but leaves
  concrete stack choices open (Rust vs TypeScript vs C# vs C++).
- **Event:** Asked the user three questions (stack / milestone scope / UI) with the blueprint's guidance
  as the recommendation. User chose:
  - **Stack:** Rust - aligns with the blueprint's zero-cost abstractions, borrow checker (data-race
    prevention), and strong tooling for an ECS-style core.
  - **Milestone 1:** Deterministic core + duel game - JSON project files, seeded RNG, fixed-point math,
    fixed-step loop, legal-actions/apply-move API, one playable card duel, determinism tests.
  - **UI:** None - headless first.
- **Decision:** Milestone 1 is the deterministic core + duel game, headless. This outranks the blueprint's
  other pillars (MCP server, IDE shell) until the core is proven.
- **Status:** Decided (user)

## EV-03 - Toolchain check (2026-11-29, plan phase)

- **Context:** Rust was picked in EV-02. Checked the machine before writing any code.
- **Event:** `cargo --version` and `rustc --version` both returned "not recognized". `git --version` returned
  `2.56.0.windows.4`.
- **Decision:** Flag honestly rather than assume Rust is installed. Install Rust via rustup pending user
  go-ahead, or the user installs it themselves.
- **Alternatives considered:** (a) Start building without Rust - rejected, the core must be written in the
  chosen language; (b) switch to another stack - rejected, user ratified Rust in EV-02.
- **Status:** Open (blocked on toolchain install)

## EV-04 - Three project documents requested (2026-11-29, plan phase)

- **Context:** The user wanted the project to have a durable memory before building: a roadmap, a decisions
  log, and a knowledge base.
- **Event:** `roadmap.md` (detailed plan M0-M6) and `AIWorkflow.md` (this file) were drafted and written -
  initially inside `C:\Users\Parsa\.opencode\plan` (plan-mode sandbox). `AIHelper.md` was queued for the
  maintain-aihelper skill.
- **Decision:** Keep all three in the project root once the build phase begins, per the user's instruction.
- **Status:** Decided (user)

## EV-05 - File placement (2026-11-29, build phase)

- **Context:** Plan mode restricted file writes to the plan directory, so `roadmap.md` originally landed in
  `C:\Users\Parsa\.opencode\plan\`. The user said they forgot to switch to build mode and want the files in
  the project directory.
- **Event:** Moved `roadmap.md` from the plan directory to the project root and updated its internal note.
- **Decision:** All three project documents live in `D:\Projects\MyOwnGameEngine\` - the project root -
  not in the OpenCode plan directory.
- **Status:** Decided (user)

## EV-10 - Milestone 0 begun: Foundation (2026-11-29, build phase)

- **Context:** User said "lets do milestone 0" - the Foundation & tooling milestone from roadmap.md.
- **Event:** Executed everything in Milestone 0 that does not require the Rust toolchain:
  - `git init` - repository created on branch `main` (no remotes; local only)
  - `.gitignore` - Rust/Cargo artifacts + environment + OS/editor noise + generated `.opencode/` index
  - `README.md` - project vision, documents index, planned structure pointer
  - Workspace skeleton - root `Cargo.toml` (workspace, `resolver = "2"`) + `crates/cardforge-core` (lib.rs stub) + `crates/cardforge-cli` (bin stub)
- **Decision:** none new - no open items decided yet (EV-06 toolchain, EV-07 fixed-point, EV-08 duel specifics, EV-09 git remote). Milestone 0 is NOT complete: Rust is not installed, so `cargo test` cannot run and Milestone 0 does not close.
- **Status:** in progress - blocked on Rust toolchain install (EV-06)

## EV-11 - ASCII-only project docs (2026-11-29, build phase)

- **Context:** The generated docs were written as UTF-8, so the read tool showed em-dashes/arrows while the
  console rendered them as plain hyphens. Edits then failed to match because of the discrepancy.
- **Event:** Rewrote all project docs (roadmap, AIWorkflow, AIHelper, README) and normalized any stray
  non-ASCII characters in the newly written Cargo/lib/main files to plain ASCII. The user's blueprint
  stays untouched. Markdown docs in this repo are plain ASCII from now on.
- **Decision:** Project docs are plain ASCII. Markdown content notes in `roadmap.md`/`AIHelper.md` follow.
- **Status:** Decided (user) - SUPERSEDED by EV-22 (2026-12-03, build phase)

## EV-13 - Git remote plan (2026-11-29, build phase)

- **Context:** EV-09 was open - the repository is local-only with no remote. The user asked what the remote
  should be named.
- **Event:** Recommended `origin` (conventional remote name) pointing at a repo named `cardforge` on GitHub
  (matches README, cardforge-core/cardforge-cli). User chose:
  - **Host:** GitHub
  - **Visibility:** public
  - **Repo name:** `cardforge`
  - **Remote name:** `origin` (recommended convention; not a user-set value)
- **Decision:** The forge and visibility are decided (GitHub, public). The repo does NOT exist yet and no
  remote has been added; creating it and pushing is still pending - no push or remote creation happens
  without explicit user go-ahead.
- **Note:** The `gh` CLI is not installed on this machine. The repo must be created via the GitHub web UI
  or by installing `gh` first; later `git remote add origin <url>` + push can then be performed.
- **Status:** Decided on host/visibility; repo not yet created (pending)

## EV-14 - License decision (2026-11-30, build phase)

- **Context:** Milestone 0 was underway. The user asked about an open-source license that was "free for creative use but not commercial".
- **Event:** Recommended CC BY-NC (creative works) with an honest note that CC licenses are not designed for software code. User answered they no longer care about commercial use and chose Apache-2.0 for everything - code, docs, and project content in this repository.
- **Decision:** Apache-2.0 for the whole repository (code, docs, content). Copyright 2026 CardForge contributors.
- **Status:** Decided (user)

## EV-15 - Engine name decision (2026-11-30, build phase)

- **Context:** The project (CardForge) vs. the engine had been unclear - the engine is a general-purpose
  component, not card-game-specific. After exploring ~8 axes (futuristic, persona, autopilot, frame/
  groundwork) and a search-verified collision check (Argus rejected as crowded: there are existing 2D
  game engines and Rust AI-agent engines named Argus), the engine name was ratified.
- **Event:** User decided the engine name: **Voyabon** ("Voyabon Game Engine"). The project / IDE stays
  CardForge.
- **Decision:** Engine = Voyabon Game Engine. Project = CardForge.
- **Status:** Decided (user). Mechanical rename of crates/directories is pending (see AIHelper known
  limitations) - do not present `cardforge-core` as the final crate name.

## EV-16 - Everything becomes Voyabon; CardForge is the showcase game (2026-11-30, build phase)

- **Context:** After EV-15 decided the engine name (Voyabon Game Engine) with the project staying CardForge, the user clarified the naming scheme: everything in the project becomes Voyabon - every name and component gets the Voyabon prefix (e.g. "Voyabon IDE", "Voyabon GUI"). The game being made to show off the engine is named CardForge.
- **Event:** User confirmed two things:
  - Everything becomes Voyabon: project/repo/binary/crates all become Voyabon (e.g. repo `voyabon`, binary `voyabon`); components get suffixes like "Voyabon IDE" / "Voyabon GUI". CardForge is retired as the project name and becomes the showcase game built with Voyabon.
  - The GitHub repo should be renamed from `cardforge` to `voyabon` (superseding EV-13's repo name).
- **Decision:** Project/repo = `voyabon`; binary = `voyabon`; crates = `voyabon-core` + `voyabon-cli`; showcase game = CardForge (planned path `projects/cardforge/`, replacing the earlier `projects/duel/`). Copyright line updated to "2026 Voyabon contributors". Mechanical rename applied: crate directories renamed, package names + workspace members + binary name + all doc references updated.
- **Status:** Decided (user). The GitHub repo does NOT exist yet and `gh` is not installed - creating it and pushing remains pending explicit user go-ahead (see EV-13/EV-09); the rename here only fixes the intended name, nothing has been pushed or created.

## EV-17 - Switch to C++23 + AI-first philosophy (2026-12-02, build phase)

- **Context:** The user decided they do not like Rust and wants the engine built in C++23 instead. They also clarified that the engine is AI-first, human-second - every design decision favors what is easier for an AI agent to do over human UX or visualization. Humans get a minimal terminal interface and, at M6, a viewport (Dear ImGui + SDL3) for testing and editing - but everything before that stays CLI-driven with machine-readable output.
- **Event:** User confirmed the following decisions:
  - Language: C++23 (latest standard) - supersedes D-01/Rust (EV-02).
  - Build system: CMake + Ninja (both already installed on this machine).
  - Naming conventions: international C++ style (Google/LLVM style) - PascalCase types, camelCase functions, snake_case files, lowercase namespaces. No Unreal Engine style anywhere: no F/U/A prefixes, no .uproject-style manifests, no UE branded identifiers or macros.
  - AI-first philosophy: every design decision favors what is easier for an AI agent to do over human UX or visualization. Humans get a minimal terminal interface and, at M6, a viewport (Dear ImGui + SDL3) for testing and editing - but everything before that stays CLI-driven with machine-readable output.
  - Viewport design: voyabon-gui as a third target depending on voyabon-core; property changes go through the same applyAction() rules API as everything else (no raw state mutation behind the engine's back); viewport arrives at M6, not earlier.
  - JSON library: nlohmann/json (MIT license, trusted source) - schema validation done in our own code.
  - Test framework: GoogleTest (BSD-2-Clause license, pinned tag v1.15.2).
  - Toolchain: MSVC via winget - user installing themselves; not installed yet.
- **Decision:** C++23 for the deterministic core and all components. AI-first philosophy throughout. Viewport at M6 (Dear ImGui + SDL3, voyabon-gui target). Standard international C++ naming conventions - no Unreal style anywhere.
- **Status:** Decided (user). Rust toolchain install (EV-06) is superseded by MSVC install (user installing themselves). Fixed-point backend (EV-07) resolved as hand-rolled in-core Q16.16 - no external dependency needed for this, fully deterministic by construction.

## EV-18 - Milestone 0 build verification (2026-12-03, build phase)

- **Context:** AIHelper/roadmap recorded MSVC as missing and M0 as unverifiable. On inspection the machine actually has Visual Studio Community 2026 with MSVC 14.52 + Windows SDK 10.0.26100 installed (cl.exe, link.exe, lib.exe present under VC\Tools\MSVC; not on PATH by default - normal).
- **Event:** Configured and built the workspace with CMake's "Visual Studio 18 2026" generator (auto-detects VS via vswhere; no global PATH changes needed). All three targets compile: voyabon-core, voyabon-cli (binary "voyabon"), voyabon-gui. Added minimal test infrastructure that was missing despite GoogleTest being fetched but unused: enable_testing() in root CMakeLists + tests/CMakeLists.txt with one smoke test (tests/engine_state_test.cpp). `ctest` now runs and passes (voyabon-core-smoke, 1/1).
- **Decision:** None new - this is verification of the existing M0 exit criteria, not a design decision. No C++/CLI support was installed (not needed for pure native C++23; .NET interop irrelevant to this project).
- **Status:** Decided (verification outcome). Milestone 0 exit criteria MET: workspace builds, `ctest` runs, git repo initialized. M1 can begin.
## EV-19 - ctest invocation correction (2026-12-03, build phase)

- **Context:** EV-18 claimed `ctest` runs and passes. On inspection that was incomplete: the Visual Studio generator is multi-config ("Visual Studio 18 2026"), so plain `ctest --test-dir build` fails with "Test not available without configuration. (Missing -C <config>?)". Tests only run with an explicit configuration.
- **Event:** Verified manually: `ctest --test-dir build -C Release --output-on-failure` passes 1/1 (voyabon-core-smoke); `ctest --test-dir build -C Debug --output-on-failure` also passes 1/1. Release build confirmed green: voyabon-core, voyabon-cli, voyabon-gui, voyabon-core-tests all compile.
- **Decision:** None new - correction of EV-18's claim. Canonical workflow: configure with CMake (VS generator), `cmake --build build --config <Debug|Release>`, then `ctest --test-dir build -C <Debug|Release> --output-on-failure`. Root CMakeLists now documents this explicitly.
- **Status:** Decided (verification outcome). ctest reports 1/1 passing with an explicit -C flag; plain ctest without -C is not supported by the multi-config generator.
---
## EV-20 - WSL execution environment (2026-12-03, build phase)

- **Context:** OpenCode was migrated from a Windows-native install to native WSL Ubuntu (Linux). While working from WSL the user found that the Windows-side OpenCode produced PowerShell command instability and formatting issues. The workspace itself intentionally stays on the Windows D: drive (`/mnt/d/Projects/MyOwnGameEngine`), so the Windows-side toolchain (VS/MSBuild, VS 2026 generator, Windows SDK) remains usable from the same files.
- **Event:** User decided this project will be run from WSL permanently. OpenCode runs natively in WSL (Linux-side, `~/.config/opencode/opencode.jsonc`, LM Studio reached from WSL via the Windows host - mirrored networking / localhost). The Windows-side OpenCode install is being retired (probably/as a consequence of PowerShell command instability and formatting issues).
- **Decision:** All project work, commands, and OpenCode sessions run from WSL (Ubuntu, Linux-native) - not from Windows-native shells or PowerShell. LM Studio on the Windows host is still used, reached over localhost from WSL. The build toolchain (CMake + Visual Studio 18 2026 generator + MSVC) is unchanged - it builds the same Windows-hosted workspace.
- **Status:** Decided (user). OpenCode Windows is retired/probably retired as a consequence of PowerShell instability; the WSL setup is the permanent execution environment. Note: file-change events across the WSL <-> Windows boundary (`/mnt/d`) can be flaky - rely on WSL-side state, not Windows-side watchers, for project files.

---

## EV-21 - Milestone 1 implemented: deterministic engine core (2026-12-03, build phase)

- **Context:** M0 verified. M1 was started (game-agnostic core only; EV-08 deferred to M2; ticks are an abstract clock; full skeleton schema).
- **Event:** Implemented the deterministic core in C++23:
  - Fixed-point Q16.16 (`Fixed`) - int32-backed, checked arithmetic (add/sub/mul/div), no floats, overflow rejected (never wraps)
  - FNV-1a 64-bit hash (hand-rolled, never std::hash) + SplitMix64 PRNG - seeded from canonical deck-contents hash
  - Data-oriented state model: `EffectRecord` (game-agnostic structured records), `CardDefinition`, `CardInstance`, minimal `Player` (no HP - deferred to EV-08), `EngineState` (tickCount, seedHash hex string, players, board) - JSON-serializable with stable key order
  - Fixed-step `advance(ticks)` (abstract clock) - `advance(N)` == N single-tick advances (tested)
  - Rules-engine-first API: `getLegalActions(state)` (pure) -> `applyAction(state, action)` (returns `std::expected<EngineState, ErrorRecord>`); core defines one legal action ("advance")
  - Project loader with schema validation: project.json (manifest), cards/*.json (id/name/cost/effects), match_config.json (players >= 1, max_ticks > 0), decks/*.json (id + card->quantity refs resolved against cards/) - all errors collected as structured records `{ code, message, context }`; malformed projects rejected
  - CLI: `voyabon validate <project>` - machine-readable JSON output, exit 0/1
  - Tests: 28 GoogleTest cases green (Fixed arithmetic, hash/PRNG vectors, state serialization byte-identity + round-trip, tick alignment, rules API, loader validation); CLI output hash-identical across runs
- **Decision:** none new - milestone completion. Project files, HP counts and turn model remain deferred to M2 (EV-08).
- **Status:** Decided (build outcome). M1 exit criteria MET.

## EV-22 - Drop ASCII-only docs constraint (2026-12-03, build phase)

- **Context:** EV-11 (2026-11-29) made project docs plain ASCII because generated docs were UTF-8, so the read tool showed em-dashes/arrows while the console rendered plain hyphens, and edits failed to match. The project now runs permanently in Linux-native WSL (EV-20), with no PowerShell codec/formatting issues.
- **Event:** User decided the ASCII-only constraint is no longer needed and dropped it: the project is in Linux now, and there are no PowerShell issues with formatting or codecs.
- **Decision:** Project docs may use non-ASCII characters (em-dashes, arrows, etc.) freely; no normalization pass is required. This supersedes EV-11 / D-09.
- **Status:** Decided (user)

## EV-23 - Push to origin approved (2026-12-03, push phase)

- **Context:** The `origin` remote (`git@github.com:Parsa-Mah/Voyabon.git`) exists and is reachable. EV-09 recorded that pushing had been blocked on an explicit user go-ahead.
- **Event:** The user instructed: "update everything and push."
- **Decision:** Push the M1 state (including the docs refresh) to `origin/main` is authorized by the user. EV-09's pending-push state is closed by this go-ahead.
- **Status:** Decided (user)

## EV-24 - Milestone 2 (CardForge duel) implemented: turn model, HP, effect shapes, deterministic policy (2026-12-04, build phase)

- **Context:** M2 (`projects/cardforge/` + `voyabon run` + headless runner) was started in a prior session. The duel layer (`src/duel/`), the `projects/cardforge/` JSON project and the `voyabon run` CLI were written but never built or tested (build dir held no binaries, the working tree did not compile). EV-08 (duel-game specifics) was still "proposed, not ratified" in the roadmap.
- **Event:** Continued the half-finished M2 work. Found and fixed two compile errors (a missing `rules.hpp` include for `canonicalDeckString`, resolving `std::expected` -> `std::optional` in `loadDuelConfig`, a missing `hash.hpp`/`rules.hpp` include in the test), removed a dead helper in `main.cpp`, and repaired one stale test expectation (`DeckExhaustionLeavesMatchContinue` expected the tick cap at 20 ticks, but the fixture's 8-card P2 deck physically exhausts by tick 16, ending the match with the documented "stalemate" condition - the library was correct, the test was wrong). Rebuilt, ran the full suite and the CLI end-to-end.
- **Decision (implemented, awaiting user ratification):** the duel layer is a 2-player game built on `voyabon-core` - core types and `canonicalDeckString`/`fnv1a64`/`SplitMix64` reused, game-specific data confined to `src/duel/`.
  - Turn model: strict alternation, one tick per action; current player may play one card (1 tick) or end their turn (1 tick).
  - Stats: `hp` (default 20), `starting_hand` (default 4), `draw_per_turn` (default 1) - all in `duel.json`, not the core schema (the core stays game-agnostic).
  - Effects: only `damage` (payload `{amount >= 1}`); damage targets the enemy (floors at 0); unknown effect types are rejected, never silently ignored.
  - Match end: first player to reach 0 HP loses (winner = opponent). Tick-cap hit or both players running dry ends the match as "timeout" (recorded as `max_ticks` / `stalemate`).
  - CardForge showcase game (config, not ratified): 2 players, 8 fireballs per deck, Fireball = cost 4 / 6 damage x 1 effect (`projects/cardforge/`).
  - Deterministic action selection (no user turns in headless runs): lowest-cost playable card, tie-broken by highest total damage, then by a seeded SplitMix64 hash of (seed, tick, currentPlayer, cardId); falls back to end turn when nothing is playable.
  - `voyabon run` prints machine-readable JSON: valid, winner, reason, turn_count, final_hp, full replay log (one entry per applied action). `voyabon validate` additionally validates duel.json when present.
- **Status:** Proposed (implementation complete; specific numbers unratified - user confirmation pending). M2 exit criteria re-verified against this implementation: repeated invocations produce byte-identical output; game is fully playable via CLI.

## EV-25 - Milestone 2 specifics ratified by user (2026-12-04, ratification phase)

- **Context:** M2 (CardForge duel layer, `projects/cardforge/`, `voyabon run`) was implemented and documented under EV-24 on 2026-12-04. All duel-game specifics were labeled "proposed, not ratified" (EV-08 / D-15): 20 HP, 4-card starting hand, 1 draw per turn, Fireball = cost 4 / 6 damage x 1 effect, 8-card decks, strict alternation, 1 tick per action, 32 max ticks, deterministic lowest-cost-play policy (tie-broken by highest total damage, then seeded SplitMix64 hash of (seed, tick, currentPlayer, cardId); end-turn fallback).
- **Event:** The user confirmed the specifics: "ratify".
- **Decision:** The M2 duel specifics are ratified and officially approved by the user. No changes to the numbers; the implementation stands as built and documented in EV-24.
- **Status:** Decided (user, 2026-12-04). This closes the "pending ratification" state of EV-08 / D-08 / D-15.

## EV-26 - Milestone 3 implemented: determinism & verification suite (2026-12-04, build phase)

- **Context:** M1 and M2 are complete and ratified (EV-21..EV-25). M3 (determinism & verification suite) remains: prove the core before it is trusted. Existing GoogleTest suites already covered determinism, tick-alignment, JSON round-trip and validation; what was missing was a CLI-level end-to-end determinism guarantee and a formalized "ctest is the gate" convention.
- **Event:** Implemented the M3 verification suite:
  - CLI determinism gate test (`tests/cli_determinism.cmake`, registered as `voyabon-cli-determinism` in `tests/CMakeLists.txt`): runs the built `voyabon` binary twice for both `validate` and `run` against `projects/cardforge`, and asserts exit code 0, byte-identical stdout, and that both outputs report `"valid": true`. This makes "CLI output hash-identical across runs" a tested property rather than a by-eye observation.
  - Suite now runs 3 ctest tests: `voyabon-core`, `voyabon-duel`, `voyabon-cli-determinism`.
  - Gate convention documented: `ctest --test-dir build -C <config> --output-on-failure` is the single gate - no feature work proceeds on a red ctest.
- **Decision:** none new - milestone completion. ctest remains the single verification gate; the three branches (exit code, byte-identity, valid flag) are all enforced by the same gate test.
- **Status:** Decided (build outcome). M3 exit criteria MET: determinism tests (byte-identical serialized state), tick-alignment tests (advance(N) == N single-tick advances), JSON round-trip and validation tests all green; `ctest` is the single gate, now also exercised end-to-end through the CLI.

## EV-27 - Local verification helper (2026-12-04, build phase)

- **Context:** M3 formalized `ctest` as the single gate before any feature work (EV-26), but it remained two manual commands (build, then test) with no one-command local check. The user also declined a hosted CI workflow (GitHub Actions) - no service may run out of free minutes; local checks are preferred.
- **Event:** Added `verify.sh` (repo root): runs `cmake --build build --config <config>` then `ctest --test-dir build -C <config> --output-on-failure` in one step - the full local verification gate. Defaults to Release; the toolchain resolves from PATH first, falling back to the Windows-hosted CMake install at `/mnt/c/Program Files/CMake/bin` (this project runs from WSL, EV-20). Exits non-zero on any build or test failure.
- **Decision:** none new - local verification tooling. No CI workflow is added (per user, 2026-12-04: no service that may run out). The gate remains `ctest`, now reachable as a single command.
- **Status:** Decided (build outcome). M3 gate now backed by a one-command local verifier; nothing else changed.

## EV-28 - Milestone 4 implemented: replay & simulation backend (2026-12-04, build phase)

- **Context:** M0-M3 are complete (EV-21..EV-27). M4 (Replay & simulation backend): headless mass-simulation and deterministic replay - action logging (initial state + action log) for archival, periodic checkpointing for seeking, headless mass-sim runner, local append-only event log. Roadmap openly deferred the event-log format; checkpoint cadence and parallelism were not ratified.
- **Event:** Implemented the replay & simulation backend (new `src/replay/` static lib, `voyabon-replay`):
  - Action logging / archival: `voyabon archive <project> [--log PATH]` runs one canonical match and streams events to an append-only JSONL log (default `replays.jsonl` in cwd, gitignored): `match_start` (initial state JSON), one `action` line per applied action (tick, player, action type, card_id, instance_id, damage), `checkpoint` lines every N actions, `match_end` (winner/reason/tick). Writes are streaming and thread-safe (per-line lock); a crashed match leaves a hole between match_start and match_end, detectable by readers. Duplicate match ids in the same log are refused loudly (seed-derived ids are stable).
  - Checkpointing + seeking: `voyabon replay <log> --project <path> --match <id> --to-tick N` loads the nearest checkpoint at or below N (or the initial state if none) and replays only the tail actions; returns the state at tick N. Byte-identical to full replay (tested across every tick of an archived match).
  - Mass-simulation: `voyabon simulate <project> --matches N [--jobs J] [--log PATH]` runs N headless matches in parallel (std::thread, cap = `hardware_concurrency`; `--jobs 1` for sequential). Each match derives its seed deterministically (`mix(projectSeedHash, matchIndex)`), so matches are independent yet reproducible; an explicit `--seed-override` pins all matches to one seed. Aggregate JSON (winner/reason distributions by match index, total actions, per-match checksums) is scheduling-independent and byte-identical across parallel and sequential runs. Timing (matches/sec) is printed to stderr, never stdout, so the determinism gate can hold byte-identity. Optional `--log` streams every match into a JSONL log (same schema).
  - New tests (`voyabon-replay`, 8 cases): archive event stream shape + cadence, duplicate-match refusal, checkpoint+tail seeking for all ticks (incl. tick 0), seek error paths, scheduling-independent aggregates (jobs 1 vs 3), seed override determinism, per-match log events.
  - CLI determinism gate extended: validate + run + archive (with per-run log paths normalized) + simulate (stdout byte-identical) + replay (seek twice from the archived log, byte-identical) all green.
  - Duel layer gained small, backward-compatible additions: `DuelState::toJSON`/`fromJSON` (full round-trip), `DuelPlayer::fromJSON`, optional `seedHashOverride` on `createDuel`/`runDuel` (defaults preserve existing behavior), `DuelRunHook` (onMatchStart/onAction/onMatchEnd) for event streaming.
- **Decision:** none new at implementation time - milestone completion. All numbers were user-ratified ahead of this entry: JSONL log (user, 2026-12-04 - overriding the earlier SQLite pick), checkpoint cadence every 8 actions (user, 2026-12-04), std::thread parallelism with hardware_concurrency cap (user, 2026-12-04), full M4 scope (user, 2026-12-04). Note: mass-sim per-match seed derivation is an internal mechanism (not user-ratified numbers) - it changes no game rules.
- **Status:** Implementation complete and verified (4/4 ctest tests green; benchmark below). Ratification of the three numbers is recorded by the user's 2026-12-04 decisions above; the rest of the architecture stands as built. M4 exit criteria MET: seeking = checkpoint + tail replay (tested byte-identical); measurable speedup (full match is 7 actions, seek at tick 5+ avoids the pre-checkpoint prefix; action-count and wall-clock reported below); mass-simulation throughput benchmarked.

  Benchmark (WSL, this machine, release build, 2026-12-04): `simulate --matches 1000` (hardware default) ~146k matches/sec (6993 actions, 0.0068s); `simulate --matches 1000 --jobs 1` ~35k matches/sec (7000 actions, 0.028s). Checkpoint path avoids loading+replaying pre-checkpoint ticks; for a long-running match the speedup grows linearly with the seek distance.

## EV-29 - Milestone 5 in progress + Windows->native-Linux migration decision (2026-12-04, build phase)

- **Context:** M0-M4 are complete and ratified (EV-21..EV-28). M5 (MCP server) was started; while finishing its smoke tests the user directed a full migration of this project off the Windows-hosted toolchain to native WSL Linux. This session ended before the migration was performed.
- **Event:**
  - **M5 MCP server implemented** (`src/mcp/`): stdio + hand-rolled JSON-RPC (no MCP SDK dependency) - `voyabon-mcp` static lib (protocol-agnostic, testable) + `voyabon-mcp` stdio executable. Native MCP `tools/list` + `tools/call` discovery (not tool-search meta-tools), `initialize` handshake at spec 2025-06-18 (verified via searxng against modelcontextprotocol.io), `ping`, `notifications/initialized`, request-before-initialize rejected (-32600). Minimum tool set, all read/write-gated:
    - `create_card` (write - refused unless server launched with `--allow-write`): validates project + id + name + cost + effects; writes `cards/<id>.json` (refuses to overwrite); re-validates the project from disk.
    - `add_effect` (write - same gate): appends the effect to the card's effect list and rewrites the file (existing effects are kept, not overwritten); re-validates the project.
    - `run_simulation` (read - always available): wraps `voyabon::replay::runSimulation`; requires a valid `duel.json`; read-only (no log written).
  - Security harness on every call: allowlisted dispatch (unknown tools refused + logged), permission checks (write tools hidden from `tools/list` and refused when called directly without `--allow-write`), per-tool input validation, append-only audit log (`mcp-audit.jsonl` in cwd by default, no timestamps, no wall clock).
  - Duel layer gained `duel::duelLayerAcceptsEffect()` publicly (backward-compatible; `validateDuelConfig` uses it, tests green).
  - Build green: 4/4 existing ctest tests pass (core, duel, replay, CLI determinism). Manual smoke verified (initialize shape, tools/list hides write tools by default, write-refusal without `--allow-write`).
  - **WSL->native-Linux migration DECIDED by the user 2026-12-04**: cut Windows out of the equation except as a file repository - everything except saving files happens in native Linux. Migration NOT performed; recorded in documents/migration-to-native-linux.md for the next session.
  - **Known WSL+Windows-exe interop blocker (not yet diagnosed):** the Windows-built `voyabon-mcp.exe` failed to open the audit log (even with a Windows-style absolute path) and `std::filesystem::exists` failed on WSL `/mnt/d/...` paths. NOT a code bug - Windows-exe path interop; resolves under native Linux. Do not spend time on it in the migration session.
- **Decision:**
  - M5 scope (stdio, hand-rolled JSON-RPC, minimum tool set, native tools/list+tools/call, file writes gated by allowlist + audit log) - RATIFIED by the user 2026-12-04 (recorded at the start of this phase).
  - Migration to native Linux - DECIDED by the user 2026-12-04, not yet implemented.
  - M5 remains IN PROGRESS (tests + end-to-end verification pending). Audit-log default path `mcp-audit.jsonl` and semantics for `create_card`/`add_effect` writes are defaults pending ratification.
- **Status:** Build verified; M5 NOT complete. Migration NOT performed. (SUPERSEDED by EV-30, same date: migration performed, M5 completed, hardening fixes applied. The known WSL+Windows-exe interop blocker noted above never applied to native builds - it is archived, not fixed, by the migration.)

## EV-30 - Native-Linux migration performed + Milestone 5 completed (2026-12-04, build phase)

- **Context:** EV-29 recorded the native-Linux migration DECIDED and M5 in progress. This phase performed the migration and closed out Milestone 5.
- **Event:**
  - **Native WSL Linux toolchain installed and verified** (user-run sudo; verified 2026-12-04): `build-essential` (g++ 13.3.0), `cmake` 3.28.3 (provides `ctest`), `ninja-build` 1.11.1, native `git` (`/usr/bin/git`). All commands resolve natively (`type -a` shows only `/usr/bin/...`); the `/mnt/c/...` Windows entries remain on PATH last and lose. Project requirements verified: C++23 via `std::expected` (g++ 13 is sufficient; no `std::print`/`std::format`/`mdspan` in use) + FetchContent deps (nlohmann/json v3.11.3, googletest v1.15.2 - both reachable, 302 on the archive redirect).
  - **`verify.sh` rewritten** (EV-27 superseded): native-only - `cmake`/`ctest` from PATH, no `/mnt/c/...` fallback; configures with `cmake -B build -G Ninja`; builds single-config (no `--config`); runs `ctest --test-dir build --output-on-failure`.
  - **Stale Windows-built `build/` deleted** (gitignored, untracked, 248 MB of VS artifacts). Native configure (GNU 13.3.0) + build + ctest green: 6/6 tests.
  - **M5 closed out:** 21 GoogleTest cases (`tests/mcp_test.cpp` - initialize handshake, lifecycle, tools/list gating, dispatch security harness, create_card/add_effect/run_simulation happy + refusal paths); new stdio determinism gate (`tests/mcp_determinism.cmake`, registered as `voyabon-mcp-determinism` - runs the built `voyabon-mcp` twice over a fixed stdin script, asserts exit 0 + byte-identical stdout + byte-identical audit log); full end-to-end verification natively (all three tools + audit log; write-refusal without `--allow-write`; read-only session against the CardForge showcase). All tests self-contained (temp synthetic projects; `projects/cardforge/` stays read-only).
  - **Two hardening fixes** made during the work (recorded here, not separate EVs): (1) the audit log open mode `ios::app | ios::trunc` fails on Linux (verified - open returns false) - now `ios::out | ios::trunc | ios::binary` (truncate-then-write, fresh per launch); (2) `tools/call` error results no longer leak `e.what()` into the client-facing result - they return a generic "internal error" (the audit log records the same reason; internal exception details never leave the server).
  - **Defaults recorded pending ratification** (not yet user-ratified - no ratification happened in this phase): audit-log default path `mcp-audit.jsonl` in cwd (truncate per launch, no timestamps); write semantics (`create_card` refuses overwrite, `add_effect` appends + rewrites); spec 2025-06-18; lifecycle strictness (-32600 before initialize). If the user ratifies them later, no code change is needed - the docs cite them as defaults.
- **Decision:** complete the migration and close M5 - no new numbers ratified in this phase; the audit-log/write-semantics defaults remain unratified pending user sign-off.
- **Status:** Migration complete (native toolchain verified; 6/6 ctest tests green). M5 complete (tests + gate + E2E green; no Windows binaries anywhere in the build).

## EV-31 - Milestone 6a implemented: viewport (render + play mode) (2026-12-05, build phase)

- **Context:** M6 was planned with the user and split into phases under one umbrella: M6a viewport (render + play mode), M6b DSL (minimal, damage-only), M6c in-process build-play-read-fix loop (`voyabon check`). The artist scene/object editor (position/size/color/luminosity) is explicitly deferred - the core has no scene-node model. M6a is the first phase.
- **Event:**
  - **`voyabon-gui` implemented** (replaces the stub) with Dear ImGui v1.93.1 + SDL3 release-3.4.22, both FetchContent-pinned like the existing dependencies. SDL3 builds static; Dear ImGui ships no root CMakeLists.txt, so its core (`imgui`, `imgui_draw`, `imgui_tables`, `imgui_widgets`) + SDL3 backends (`imgui_impl_sdl3`, `imgui_impl_sdlrenderer3`, software renderer) are compiled directly into the target. No OpenGL context is required.
  - **Windowed viewport** renders `DuelState`: both players' HP bars, hands (per-card Play buttons), deck/played counts, current player, tick, winner/outcome; controls: play card / End turn / Restart. Every state change goes through `duel::applyAction()` (rules API); no raw state mutation. The action log is UI-only bookkeeping, never part of game state.
  - **Match-end detection** mirrors the duel run loop: winner >= 0 (`eliminated`), `tickCount >= match_config.maxTicks` (`max_ticks`), both players' hands+decks empty (`stalemate`).
  - **`--smoke` headless mode**: load + validate project -> `createDuel` -> one legal action through the rules API -> JSON result; needs no display. Registered as ctest `voyabon-gui-smoke` (new test 7 of 7).
  - **System dependency added:** SDL3 windowing needs X11/Wayland development libraries on Linux. User installed the documented Ubuntu set: `pkg-config libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev libxss-dev libxtst-dev libxrender-dev libxkbcommon-dev libwayland-dev wayland-protocols libdecor-0-dev libegl1-mesa-dev libgl1-mesa-dev libdrm-dev libgbm-dev libudev-dev libdbus-1-dev`. SDL3 now configures with X11 + Wayland video drivers (plus dummy/offscreen).
  - **Windowed startup verified under WSLg** (`DISPLAY=:0`): the process opens the window and stays alive (killed only by the test timeout). Two benign `libEGL warning: DRI3 error` lines appear (software fallback); rendering uses the SDL_Renderer software path.
  - **Gate:** 7/7 ctest green (`voyabon-core`, `voyabon-duel`, `voyabon-replay`, `voyabon-cli-determinism`, `voyabon-mcp`, `voyabon-mcp-determinism`, `voyabon-gui-smoke`). Existing CLI/MCP determinism gates unaffected.
- **Decision:** M6a scope as ratified during planning - viewport render + play mode; GUI stays a separate executable and never enters the deterministic gate; artist scene editor deferred; no authoring UI in M6a.
- **Status:** M6a implemented and verified; **RATIFIED by the user 2026-12-05**. M6b and M6c landed later (EV-32/EV-33).

## EV-32 - Milestone 6b implemented: minimal damage-only card DSL (2026-12-05, build phase)

- **Context:** M6b is the second phase of the ratified M6 plan: author cards in a tiny declarative DSL, compile them to the canonical JSON project files, and keep validation errors machine-readable. M6a (viewport) was already implemented; M6c (in-process build-play-read-fix loop) is not started.
- **Event:**
  - **`voyabon-dsl` static lib added** (`src/dsl/`): `compileCardSource()` parses one source string; `compileProject()` finds `cards/*.dsl` in lexicographic filename order, parses/validates every source first, then writes `cards/<id>.json` only if the whole batch is valid (all-or-nothing). Output is canonical `CardDefinition::toJSON().dump(2)` plus a trailing newline, so recompiling the same source is byte-identical.
  - **Grammar (damage-only):** `card <id>` (required once), optional `name <display name>` (defaults to the id), `cost <n>` (required once, integer >= 0), `effect damage <n> to enemy` (zero or more, integer >= 1). Blank lines and `#` comments are ignored; CRLF is accepted. Card ids use the same safe filename alphabet as the MCP `create_card` tool (lowercase letters, digits, `-`, `_`, `.`; max 64; `.`/`..` rejected).
  - **Structured errors:** every failure is a `core::ErrorRecord` with `code`, `message`, and `context` carrying `file` plus `line` (1-based) and `directive` where applicable. Codes: `invalid-syntax`, `unknown-directive`, `invalid-card-id`, `missing-required-directive`, `duplicate-directive`, `invalid-argument`, `unsupported-effect`, `duplicate-id`, `read-error`, `write-error`, `missing-directory`.
  - **CLI:** new `voyabon compile <project-path>` subcommand prints `{ valid, cards, files, errors }` as JSON and exits 0/1. `validate`/`run`/`archive`/`replay`/`simulate` are unchanged.
  - **Showcase:** `projects/cardforge/cards/fireball.dsl` now authors the Fireball card; `projects/cardforge/cards/fireball.json` was rewritten in the compiler's canonical key order/formatting (same ratified game values: cost 4, damage 6). Running `voyabon compile projects/cardforge` is idempotent.
  - **Tests/gate:** 19 GoogleTest cases (`tests/dsl_test.cpp`) cover happy paths, comments/CRLF, multiple effects, missing/duplicate directives, invalid ids/costs/damage, unsupported effects, error line context, all-or-nothing writes, duplicate ids, canonical bytes, core-loader round-trip, and missing paths. New `voyabon-dsl-determinism` ctest gate copies `projects/cardforge`, compiles it twice, and asserts byte-identical stdout + generated `cards/*.json`, then validates the compiled project. 9/9 ctest green.
- **Decision:** implement the roadmap's minimal damage-only DSL as an authoring layer over canonical JSON; add `voyabon compile` as the human/agent entry point; keep the compiler independent of the duel layer (it validates its own damage-only shape). The optional `name` directive, `.dsl` file location/extension, all-or-nothing write behavior and `voyabon compile` CLI shape are **RATIFIED by the user 2026-12-05**.
- **Status:** M6b implemented and verified; **RATIFIED by the user 2026-12-05**. M6c landed later (EV-33).

## EV-33 - Milestone 6c implemented: in-process build-play-read-fix loop (2026-12-05, build phase)

- **Context:** M6c is the third and final phase of the ratified M6 plan. M6a/M6b were ratified by the user 2026-12-05 at the start of this phase. The loop turns the agent workflow into one call: author via DSL -> compile -> validate -> run headlessly -> read structured diagnostics -> fix. It follows the blueprint's in-process agent pattern (the agent runs inside the engine process, not as an external tool).
- **Event:**
  - **`voyabon-agent` static lib added** (`src/agent/`): `checkProject(path, options)` runs the full loop (compile DSL -> load + validate core -> validate duel config -> run one deterministic match) and returns a `CheckReport` with per-stage `{ran, ok, detail}` statuses, structured diagnostics, and the full `DuelSummary` when a match ran. Stages stop at the first fatal one (compile -> load -> validate -> simulate). Output is deterministic JSON (no clocks, no filesystem-order dependence).
  - **Structured diagnostics:** `{severity, stage, code, message, context}` with severities `error` / `warning` / `info` and stages `compile` / `load` / `validate` / `simulate`. Missing `duel.json` is an error when simulating and an info when `--no-simulate` is used; `max_ticks`/`stalemate` outcomes are warnings (the loop still succeeds); elimination is an info.
  - **CLI:** new `voyabon check <project-path> [--no-compile] [--no-simulate]` prints the report as JSON and exits 0/1. Defaults: compile on (the authoring loop) and simulate on.
  - **Viewport diagnostics pane:** `voyabon-gui` gains a "Diagnostics - build-play-read-fix (M6c)" section with "Run check" (read-only) and "Compile + check" buttons; it shows the stage statuses, the match outcome, and every diagnostic with severity colors. The pane runs once at startup with compile off (no writes on open).
  - **Tests/gate:** 10 GoogleTest cases (`tests/agent_test.cpp`) cover the happy path, DSL compile-before-validate, compile/load/duel-validation failures stopping the loop, missing duel config with and without simulation, undecided-match warnings, deterministic reports, and a missing project path. New `voyabon-check-determinism` ctest gate copies CardForge, removes the generated JSON, runs `check` twice, and asserts byte-identical reports + generated `cards/fireball.json` + `ok`/`valid`. 11/11 ctest green; 102 GoogleTest cases total (28 core + 16 duel + 8 replay + 21 MCP + 19 DSL + 10 agent).
- **Decision:** implement M6c as one deterministic library call shared by the CLI and the viewport; default `check` to the full loop (compile + simulate) and keep `--no-compile` for read-only diagnosis. The report shape, default flags and warning semantics were implementation defaults **RATIFIED by the user 2026-12-05** (see EV-34).
- **Status:** M6c implemented and verified; **RATIFIED by the user 2026-12-05** (see EV-34). M6 (M6a-M6c) is feature-complete and ratified; the artist scene/object editor remains deferred post-M6.

## EV-34 - Milestone 6c ratified + viewport reloads after compile (2026-12-05, ratification phase)

- **Context:** EV-33 shipped the M6c build-play-read-fix loop with implementation defaults awaiting user ratification. The user ratified them on 2026-12-05 and asked for the known viewport limitation to be fixed.
- **Ratified (user, 2026-12-05):** the `CheckReport` shape (per-stage `{ran, ok, detail}` + structured diagnostics + `DuelSummary`), `voyabon check` defaulting to compile + simulate with `--no-compile` / `--no-simulate`, missing `duel.json` = error when simulating, and undecided matches (`max_ticks` / `stalemate`) = warnings. No code change was required for ratification.
- **Event - viewport reload:** `voyabon-gui` now owns its `Project` / `DuelConfig` (inside `ViewportState`) and reloads them from disk after a successful `Compile + check`, restarting the duel on the regenerated `cards/*.json`. The previous "restart to reload the viewport" limitation is removed. A failed reload leaves the current viewport state intact and surfaces a UI error.
- **Event - hygiene:** `.gitignore` now ignores the MCP server's default audit log (`mcp-audit.jsonl`), alongside `replays.jsonl`.
- **Verification:** native build green; 11/11 ctest tests pass (102 GoogleTest cases); `voyabon-gui-smoke` unchanged.
- **Status:** M6c **RATIFIED by the user 2026-12-05**; M6 (M6a-M6c) feature-complete and ratified; the artist scene/object editor remains deferred post-M6.

## EV-35 - Documentation restructure + scope reinstatement (2026-12-05, docs phase)

- **Context:** a review of the project found the documentation had drifted from the code: M6 was named "IDE shell" but delivered only a viewport + DSL + check loop; the core was described as the state source of truth though the duel layer is the current engine; `cost` was described as a cost but has no resource behind it; README/roadmap/AIHelper duplicated status prose; and known defects (a simulation data race, damage/HP overflow, MCP resource limits, no format version) were not recorded anywhere. Docs also lived in two places (`docs/` and the root).
- **Decision (user, 2026-12-05):** restructure and polish the documentation. All project documents move to a single `documents/` folder; the blueprint is renamed `documents/blueprint.md`; `README.md` and `AIHelper.md` stay at the root as entry points (the AIHelper skill locates the latter at the project root). Scope is reinstated explicitly in the README; the actual project state and defects are recorded in `documents/known-issues.md`; the roadmap is rewritten to be forward-looking with a v1.0 completion bar, phases, and exit criteria rather than a status changelog.
- **Alternatives considered:** (a) leave docs in place and only patch wording - rejected, the duplication and the `docs/` vs root split were the root cause; (b) move `AIHelper.md` too - rejected, it would break the `use-aihelper` skill's project-root lookup.
- **Status:** Decided (user) - executed 2026-12-05. See `README.md`, `documents/roadmap.md`, `documents/known-issues.md`, and the updated `AIHelper.md`.

## EV-36 - Phase 1 hardening: decisions and bounds (2026-12-05, hardening phase)

- **Context:** Phase 1 closes the defects recorded in `known-issues.md` (D-01..D-07, Q-01) without regressing determinism or the gate. The Phase 1 hardening handoff was executed as one pass and removed after completion (its decisions are recorded here).
- **Decision (recorded before implementation):**
  - **Q-01 sanitizers.** Add a `VOYABON_SANITIZE` CMake cache string applied to project targets (not third-party dependencies) for compile + link. ASan+UBSan share `build-asan`; TSan uses a separate `build-tsan`. `verify-sanitizers.sh` runs both. Sanitizer build dirs are gitignored via `build-*/`.
  - **D-01 race.** Mass-simulation workers keep per-worker integer/boolean accumulators and reduce them after `join()`; no shared aggregate writes during the run. The aggregate stays scheduling-independent.
  - **D-02 damage bounds.** Explicit bounds: `kMaxDamage = 1'000'000` per effect and per card (sum). Damage is validated at load (`validateDuelConfig` / `duelLayerAcceptsEffect`) and computed in `int64` at resolution, clamping HP to `[0, INT32_MAX]`.
  - **D-03 stat bounds.** `hp`, `starting_hand`, and `draw_per_turn` are bounded (`kMaxHp`, `kMaxStartingHand`, `kMaxDrawPerTurn` = `1'000'000`) at `DuelConfig::fromJSON` and `createDuel`, so no `int64 -> uint32 -> int32` truncation path remains. Deck quantities are capped (`kMaxDeckQuantity = 100'000`, `kMaxDeckSize = 1'000'000` cards per deck) in the core loader.
  - **D-04 MCP limits.** Explicit caps: `matches <= 1'000'000`, `jobs <= 4 * hardware_concurrency`, `effects per card <= 64`, card `cost <= 1'000'000`. Over-limit input is rejected with a structured `ToolExecutionError`; the trust boundary is documented in `documents/migration-to-native-linux.md`.
  - **D-05 format versions.** `project.json` gains an integer `format_version` (missing = 1, supported = 1, newer rejected with `unsupported-format-version`). Replay `match_start` events carry `format_version` (missing = 1, newer rejected on seek). Version 1 is the current format; future versions must ship a migration path or a new reader.
  - **D-06/D-07.** The parallel JSONL comment is corrected to state that per-match lines interleave; `loadAndValidate` is replaced by one `duel::loadProjectSession(path)` used by the CLI, MCP, agent, and viewport.
- **Alternatives considered:** (a) clamp instead of reject at validation - rejected, silent clamping hides authoring mistakes; (b) bound only in MCP - rejected, the loader/duel layer is the trust boundary and must be safe on its own; (c) a separate `voyabon-project` library for the shared loader - deferred, `voyabon-duel` already depends on core and is linked by every caller.
- **Status:** Decided and implemented 2026-12-05; verification recorded in EV-37.

## EV-37 - Phase 1 hardening implemented and verified (2026-12-05, hardening phase)

- **Context:** implementation of EV-36. Goal: close D-01..D-07 and Q-01 without changing deterministic output or starting Phase 2.
- **Event - sanitizer gate (Q-01):** `CMakeLists.txt` gains `VOYABON_SANITIZE` (compile + link flags on first-party targets only; sanitizer dirs `build-asan` / `build-tsan` are gitignored). New `verify-sanitizers.sh` builds and tests ASan+UBSan then TSan. ASan+UBSan: 11/11 ctest green. TSan: 11/11 ctest green **after** the script disables ASLR for the test process (`setarch <arch> -R`), because the TSan runtime aborts with `unexpected memory mapping` under the kernel's high-entropy ASLR (`vm.mmap_rnd_bits=32`); no system-wide sysctl change is required.
- **Event - correctness (D-01..D-03):** mass-simulation workers now keep per-worker `localActions` / `localOk` (a `std::vector<char>`, not `std::vector<bool>`) reduced after `join`, so no shared aggregate is written during the run. Damage is validated in `[1, kMaxDamage]` per effect and `<= kMaxDamage` per card (`validateDuelConfig` + `applyAction` defense in depth), accumulated in `int64`, and HP is clamped in `int64` before narrowing. `hp` / `starting_hand` / `draw_per_turn` are bounded at `DuelConfig::fromJSON`, `validateDuelConfig`, and `createDuel`; deck quantity/size and card cost are bounded in the core loader/types.
- **Event - MCP limits (D-04):** `matches <= 1'000'000`, `jobs <= 4 * hardware_concurrency`, effects per card `<= 64` (create and add), `cost <= 1'000'000`; schemas/descriptions carry the same maxima. Over-limit input fails with a structured `ToolExecutionError` before any work.
- **Event - format versions (D-05):** `project.json` `format_version` (missing = 1, newer rejected as `unsupported-format-version`) and replay `match_start` `format_version` (missing = 1, newer rejected by `seekTo`). `projects/cardforge/project.json` now declares version 1. The migration rule is documented in `documents/engine-design.md`.
- **Event - shared loader (D-07):** `duel::loadProjectSession` (`src/duel/include/voyabon/project_session.hpp`, `src/duel/src/project_session.cpp`) replaces the CLI/MCP/agent/viewport `loadAndValidate` copies; it keeps `coreErrors` and `duelErrors` separate for the agent's per-stage diagnostics.
- **Event - tests:** 21 new GoogleTest cases (loader format version, duel stat/damage bounds and overflow, replay race/format version, MCP limits). Suite is now 123 GoogleTest cases across 11 ctest tests: core 31, duel 23, replay 12, dsl 19, agent 10, mcp 28. `./verify.sh` green.
- **Event - docs:** `known-issues.md` marks D-01..D-07 / Q-01 closed with test references and updates the fix order; `roadmap.md` marks Phase 1 complete and points at Phase 2; `engine-design.md` documents format versioning; `migration-to-native-linux.md` documents the MCP resource limits; `README.md` / `AIHelper.md` reflect the new state. The Phase 1 handoff file was deleted after completion (its decisions live in EV-36/EV-37).
- **Decision:** accept the `setarch -R` ASLR workaround inside `verify-sanitizers.sh` rather than requiring a host `sysctl` change; it is local to the TSan test invocation and inherited by child processes. Sanitizer flags stay limited to first-party targets so third-party code is not instrumented.
- **Status:** Phase 1 hardening implemented and verified 2026-12-05. Normal + sanitizer gates green; D-01..D-07 and Q-01 closed. Phase 2 not started.

## EV-38 - Phase 2 resource economy: mana (2026-12-05, Phase 2)

- **Context:** Phase 2 starts by making `cost` real. Before this change `cost` was parsed and validated but used only as a policy tie-break; `getLegalActions()` marked every hand card legal, so card design had no resource behind it (roadmap risk "Cost has no resource behind it", known-issues section 2).
- **Decision - mana model.** `duel.json` gains three optional fields, defaulting to `starting_mana = 1`, `mana_per_turn = 1`, `mana_cap = 10` (missing = defaults, so pre-Phase-2 projects keep loading): `starting_mana` is the mana available on a player's first turn, `mana_per_turn` is the ceiling growth per subsequent turn (0 = flat mana), and `mana_cap` is the maximum ceiling. At the start of a player's turn the ceiling is `min(starting_mana + (turn-1) * mana_per_turn, mana_cap)` and the pool refills to it. Player 1's first turn begins at `createDuel`; each action's end alternates the player and begins the new current player's turn (draw happens for the acting player, mana refills for the incoming player).
- **Decision - state and rules.** `DuelPlayer` gains `mana`, `maxMana`, `turnsTaken`; `DuelState` gains `startingMana`, `manaPerTurn`, `manaCap` (like `drawPerTurn`, so `applyAction` is pure with respect to its inputs). `getLegalActions` changes signature to `(state, project)` because costs live in card definitions, and returns only hand cards with `cost <= mana` plus the always-legal end turn. `applyAction` spends the cost and rejects unaffordable direct calls with `insufficient-mana` (defense in depth). The policy changes from "lowest cost, then highest damage" to **highest damage among affordable plays, tie-broken by lowest cost, then the seeded SplitMix64 hash**, because with one action per turn the greedy choice should spend the mana it has; every candidate is affordable by construction.
- **Decision - bounds.** New `kMaxMana = 1'000'000` bounds `starting_mana`, `mana_per_turn`, and `mana_cap` at `DuelConfig::fromJSON`, `validateDuelConfig`, and `createDuel`. Ramp arithmetic uses `uint64` and clamps to `mana_cap`, so no overflow path exists.
- **Decision - replay format v2.** State snapshots now carry the mana fields and old actions assume cost does not gate playability, so replay logs are version 2 (`kReplayFormatVersion = 2`). `seekTo` rejects version 1 (and logs missing `format_version`, which mean 1) with `unsupported-format-version` instead of silently reinterpreting them. The missing-version test was renamed `ReplaySeek.MissingFormatVersionRejectedAsPreMana`.
- **Event - showcase.** CardForge gains `cards/spark.dsl` (Spark, cost 1, 2 damage) and both decks now hold 4 Spark + 4 Fireball. With the default mana curve the match is: Sparks on turns 1-3, Fireballs from turn 4, player 1 wins at tick 11 (previously a 7-tick Fireball-only race). The viewport renders a mana bar per player and only enables affordable hand cards.
- **Event - tests.** 11 new GoogleTest cases: 9 in `ManaEconomy` (initial ramp, affordable-only legal actions, `insufficient-mana`, mana spend, turn-start refill/ramp, cap enforcement, highest-damage policy, end-turn fallback, full match) plus explicit mana parsing and range rejection. Duel suite 34 cases; total 134 across 11 ctest tests (core 31, duel 34, replay 12, dsl 19, agent 10, mcp 28). Replay tests pin a mana-neutral config so their historical event-count expectations stay about archive/seek mechanics.
- **Alternatives considered:** (a) require the new `duel.json` fields - rejected, optional-with-defaults keeps existing projects valid; (b) keep "lowest cost" as the primary policy - rejected, it hoards mana and never demonstrates a curve; (c) store costs in `CardInstance` - rejected, costs are definition data and duplicating them invites drift; (d) silently default mana fields in old replay logs - rejected, that is exactly the silent reinterpretation the format version exists to prevent.
- **Verification:** `./verify.sh` green (11/11 ctest, 134 cases); `./verify-sanitizers.sh` green (ASan+UBSan and TSan, 11/11 each); `voyabon run projects/cardforge` reports `player-1` eliminated at tick 11.
- **Status:** Implemented and verified 2026-12-05. Phase 2 continues with the effect system and card variety; the core-vs-duel ownership decision is still open.

## EV-39 - Roadmap addendum: visual card rendering (2026-12-05, planning)

- **Context:** The user asked where the plan delivers a 2D renderer that draws cards instead of the text/button viewport. No phase owned it. M6a shipped a text viewport (`ImGui::Button` card labels, HP/mana progress bars) in one `main.cpp`; `engine-design.md` 7.2 says M6a renders "cards, players, boards" but the implementation is a button list; the only true 2D drawing item (artist scene/object editor: position/size/color/luminosity, sprites/tiles) is deferred for lack of a scene-node model. Phase 2 is about to change the card data model (`heal`, `draw`, targeting), so a full visual built now would be repainted.
- **Decision - staged sequencing.** Adopt a Phase 4a addendum in `roadmap.md` (does not renumber Phase 5):
  1. **Now (cheap structure):** split `src/gui/src/main.cpp` per D-08, then add a `CardView` draw-list widget (rounded rect, name, cost, effect text) with no external assets, reading cards through the existing loader/duel types and mutating only via `duel::applyAction()`.
  2. **After Phase 2 effects:** render real effect/target info and target selection, built against the post-effects card model.
  3. **Phase 4:** project tree, in-GUI card editor, live diagnostics - unchanged.
  4. **Deferred (separate EV + new data model):** sprite/art atlas, scene-node model, artist editor, animations.
- **Rationale:** rendering is already quarantined - separate executable, never in the deterministic gate, all mutation through `applyAction()` - so deferring the expensive part creates no determinism debt. The volatile artifact is the card model (Phase 2), not the GUI; D-08 is cheap now and would rot first if left.
- **Exit criteria:** a hand card renders as a visual card (not a bare button); the GUI is split out of the 600-line `main.cpp`; the deterministic gate is unchanged.
- **Alternatives considered:** (a) build full sprites/scene model now - rejected, it would drive engine architecture from rendering before effects exist and needs its own data model + EV; (b) defer all rendering to Phase 4/5 - rejected, the cheap structural step is low-risk and prevents a big-bang integration; (c) keep text/buttons indefinitely - rejected, the showcase needs a presentable board and the user asked for it.
- **Status:** Planned 2026-12-05; no implementation yet. Implementation requires a build phase.

## EV-40 - Phase 2 effect system: damage/heal/draw, targeting, card variety (2026-12-05, Phase 2)

- **Context:** EV-38 made `cost` real, but the duel still had exactly one effect (`damage` targeting the enemy) and a hard-coded resolution branch. Phase 2's next work item is a real effect system with at least `damage`, `heal`, `draw` and a targeting model, plus enough cards to exercise it.
- **Decision - effect model.** A card effect is `{ "type": "damage"|"heal"|"draw", "payload": { "amount": N, "target": "self"|"enemy"? } }`. `amount` is an integer in `[1, kMaxDamage]`; `target` is optional and defaults per type - `damage` -> `enemy`, `heal` -> `self`, `draw` -> `self` - so pre-Phase-2 damage records (`{ "amount": N }`) keep their exact meaning and canonical bytes. All three types accept both targets (drawing/healing the enemy is a legal downside effect). Per-card cumulative totals are bounded per effect type at `kMaxDamage`, preserving the D-02 hardening guarantee.
- **Decision - card targeting deferred.** The roadmap names self/enemy/card; the engine has no board or card entities yet (only hand/deck/played piles), so a `card` target would have to be faked. It is deliberately not modelled until a card-entity model exists; the effect parser rejects unknown targets with `invalid-target`. Recorded as a known limitation, not a defect.
- **Decision - resolution module.** Effect parsing/validation lives in a new `src/duel/effects.{hpp,cpp}` (`parseEffect`, `parseCardEffects`, `sumEffects`) and is the single source of truth used by `validateDuelConfig`, `applyAction`, the policy, replay summaries, the MCP tools, and the GUI. `applyAction` iterates resolved effects in source order instead of branching per card: damage floors HP at 0, heal caps at the match's `maxHp`, draw pulls from the target player's deck (stopping when empty). `DuelState` gains `maxHp` (serialized as `max_hp`); `fromJSON` treats a missing field as a pre-effects state and defaults it from the players, so existing version-2 replay logs still load and replay identically.
- **Decision - loss conditions.** A player at 0 HP loses. If one action drops both players to 0 (self-damage), the acting player loses (self-destruct backfires). This replaces the old "only the enemy can lose" branch.
- **Decision - policy.** The greedy policy now scores each affordable play: `2 * (enemy damage - self damage) + effective self-heal - effective enemy heal + self draw - enemy draw`, where heals count only for HP actually missing. Highest score wins, tie-broken by lowest cost then the seeded SplitMix64 hash. A play scoring 0 or less is skipped (e.g. a heal at full HP), and the policy ends the turn instead. Mana affordability is unchanged.
- **Event - DSL.** `voyabon compile` now accepts `effect damage <n> to self|enemy`, `effect heal <n> to self|enemy`, and `effect draw <n> [to self|enemy]`. The default target is omitted from the generated payload so existing card JSON stays byte-identical. New structured code: `invalid-target`.
- **Event - showcase.** CardForge gains Mend (cost 2, heal 5), Insight (cost 1, draw 1), and Siphon (cost 3, 2 damage + 2 heal + 1 draw); deck 2 becomes a tempo/control archetype (Insight/Siphon/Mend/Fireball). The canonical `voyabon run` match now applies damage, draw, and heal (Insight, Mend, and Siphon all appear in the replay) and still ends by elimination at tick 13.
- **Event - replay/UI.** Replay action lines and `ReplayEntry` gain optional `heal`/`draw` totals; replay format stays version 2 because the state extension is backward compatible and old damage-only logs replay identically. The viewport shows effect text on card buttons and heal/draw totals in the action log.
- **Event - tests.** 14 new duel cases (`Effects` suite: defaults, heal cap, source order, draw self/enemy, self-destruct loss, enemy-only damage summary, policy draw/wasted-heal, replay totals, `max_hp` round-trip, validation), 4 new DSL cases (heal/draw grammar, explicit targets, invalid targets, required targets/amounts), and 1 MCP case (heal accepted by `add_effect`). Duel 48, DSL 23, MCP 29; 153 GoogleTest cases across 11 ctest tests.
- **Alternatives considered:** (a) fake `card` targeting on hand cards - rejected, it would design card-entity targeting from a UI convenience instead of a board model; (b) keep hard-coded per-effect branches - rejected, the third effect type makes it unmaintainable; (c) heal up to `kMaxHp` instead of the match's starting HP - rejected, it allows overheal and makes HP ceilings meaningless; (d) bump the replay format to 3 - rejected, no log written before this change becomes unreadable, and new logs fail loudly on an old build rather than silently reinterpreting.
- **Verification:** `./verify.sh` green (11/11 ctest, 153 cases); `voyabon run projects/cardforge` reports `player-1` eliminated at tick 13 with damage/heal/draw in the replay. Sanitizer builds re-run separately.
- **Status:** Implemented and verified 2026-12-05. Phase 2's effect system and card variety are done; the core-vs-duel ownership decision is still open, and card/board targeting waits for a card-entity model.

## EV-41 - Q-03 cross-build determinism gate (2026-12-05, verification)

- **Context:** Q-03 recorded that determinism was only exercised by repeated runs of one binary. The v1.0 definition of done requires byte-identical output across `-O0` and `-O2`; without that, a compiler/optimizer-dependent bug could hide behind a green single-build gate.
- **Decision - dedicated gate.** Add `verify-determinism.sh` (separate from `verify.sh`, like the sanitizer gate) plus `tests/cross_build_determinism.cmake`. The script builds `voyabon-cli` at `-O0` (Debug) and `-O2` (RelWithDebInfo) in `build-det-o0` / `build-det-o2`, then the CMake script compares `validate`, `run`, `check --no-compile`, `simulate --matches 8 --jobs 2`, `archive` (stdout with the log path normalized, plus the JSONL log bytes), and `replay --to-tick 4` byte-for-byte. The simulate throughput line is stderr-only and is ignored.
- **Decision - optional breadth.** If `clang++` is on PATH, a third build compares g++ vs clang++ at `-O2`. An external binary can be compared via `VOYABON_SECOND_CLI_BIN` for a second machine/architecture. Cross-architecture/big-endian determinism is not claimed until that external check is actually run; it is tracked as Q-08.
- **Alternatives considered:** (a) fold the cross-build comparison into `verify.sh` - rejected, it roughly doubles the default gate cost and the sanitizer pattern already establishes separate quality gates; (b) compare only `run` - rejected, the CLI surface is cheap to cover and replay/archive exercise serialization; (c) require clang - rejected, clang is optional tooling on this machine.
- **Verification:** `./verify-determinism.sh` green on 2026-12-05: `-O0` vs `-O2` output identical for validate/run/check/simulate/archive/replay, archive logs byte-identical. clang++ is not installed, so the second-compiler leg skipped; no external binary was supplied.
- **Status:** Implemented and verified 2026-12-05. Q-03 is closed for cross-optimization and (when available) second-compiler determinism; Q-08 remains open for cross-architecture.

## EV-42 - D-08 GUI split (2026-12-05, refactor)

- **Context:** D-08 recorded that `src/gui/src/main.cpp` was one ~630-line file mixing project loading, viewport state, rendering, diagnostics, and the SDL/ImGui bootstrap. The Phase 4a addendum makes the split the structural prerequisite for visual cards and the Phase 4 IDE shell; the roadmap calls it "cheap now and would rot first."
- **Decision - split by responsibility, no behavior change.** `main.cpp` now owns only argument parsing and dispatch. New executable-private modules in `src/gui/src/`:
  - `project_io.{hpp,cpp}` - `LoadedProject` + `loadAndValidate` (the shared `duel::loadProjectSession` contract).
  - `viewport.{hpp,cpp}` - `ViewportState`, `LogEntry`, `MatchOutcome`, `restart`, `applyDuelAction`, `reloadProject`, `runCheck`. This is the only module that mutates deterministic state, still exclusively through `duel::applyAction()`.
  - `render.{hpp,cpp}` - `drawViewport` plus the diagnostics/card/player helpers; reads state only.
  - `smoke.{hpp,cpp}` - the headless `--smoke` check.
  - `window.{hpp,cpp}` - the SDL3 + Dear ImGui bootstrap and event loop.
  The code moves into `namespace voyabon::gui`; the CMake target compiles all six sources.
- **Alternatives considered:** (a) leave the single file until the IDE shell - rejected, it is the cheapest moment and Phase 4a depends on it; (b) build a `voyabon-gui` static library - deferred, executable-private translation units are enough for one consumer; (c) move `loadAndValidate` into core/duel - rejected, the shared loader already exists as `duel::loadProjectSession`.
- **Verification:** `voyabon-gui` builds; `voyabon-gui projects/cardforge --smoke` returns `ok: true`; the full `ctest` gate is re-run in EV-43 verification.
- **Status:** Implemented 2026-12-05; D-08 closed. The Phase 4a `CardView` widget remains.

## EV-43 - Core-vs-duel ownership decision (2026-12-05, architecture)

- **Context:** The roadmap and known-issues recorded an open Phase 2 decision: is `core` the real rules engine, or officially a deterministic library with the duel layer as the engine? `core::getLegalActions()` exposes only `advance` while `voyabon-duel` implements the real `getLegalActions`/`applyAction`/`runDuel`, so the "rules-engine-first core" claim was aspirational.
- **Decision - option (a): the duel layer is the current game engine; `core` is a deterministic library.** `core` provides fixed-point math, seeded RNG/hash, JSON serialization, the tick clock, and the flat state model. It keeps the rules-engine *shape* (`getLegalActions` -> `applyAction`) but its only action remains `advance`. The duel layer is the engine boundary used by the CLI, replay, MCP, agent, and viewport. No code was moved. `AIHelper.md`, `roadmap.md`, `known-issues.md`, `engine-design.md`, and the `rules.hpp` / `rules.cpp` comments now state this boundary explicitly.
- **Alternatives considered:** (b) promote `core` to the real rules engine and move the duel rules into it - rejected for now: it is a large refactor, there is no second game to justify a game-agnostic rules engine, and it would push duel-specific concepts (HP, mana, hands) into `core`. It can be revisited with a new EV if a second game needs a shared engine; the current decision does not prevent that.
- **Consequences:** a second game reuses `voyabon-core` and either reuses or replaces the duel layer; `core` is not marketed as the game engine. Phase 2 is complete.
- **Verification:** build + `ctest` + `verify-determinism.sh` re-run after the documentation/code-comment changes; no deterministic behavior changed.
- **Status:** Decided 2026-12-05. Phase 2 complete; Phase 3 (agent & MCP depth) is next.

## EV-44 - Phase 3 schema export (2026-12-05, Phase 3)

- **Context:** Phase 3 calls for a machine-readable schema for project files and tool inputs. The loaders are hand-rolled C++ validators; there was no exported contract an agent or editor could consume without reading the source. Tool input schemas already existed in `tools/list`, but project files had no equivalent.
- **Decision - JSON Schema 2020-12 modules.** Add `voyabon-core`'s `voyabon/schema.hpp` for the game-agnostic files (`project.json`, `cards/*.json`, `match_config.json`, `decks/*.json`, and the core effect record) and `voyabon-duel`'s `voyabon/duel_schema.hpp` for the game-specific `duel.json` and the stricter CardForge effect shape. `projectBundle()` combines every definition under `$defs`. The loaders remain the source of truth; schemas mirror their required fields and bounds.
- **Decision - two export channels.** `voyabon schema [--kind project|card|match_config|deck|effect|duel|duel_effect|all]` prints a schema document (default: the bundle). The MCP `get_project_schema` tool returns the same bundle or one kind. Tool input schemas stay in `tools/list`, so there is one authoritative definition per surface.
- **Decision - document what a per-file schema cannot express.** Cross-file invariants (deck card references resolve, card/deck ids are unique, `duel.json` has exactly two deck ids and `match_config.players == 2`) are loader checks, not JSON Schema checks. The schema descriptions and `documents/mcp-conformance.md` say so instead of pretending the schema is complete.
- **Alternatives considered:** (a) add a JSON Schema library and generate validators - rejected, the loaders already exist and the project deliberately avoids another dependency; (b) generate schemas from the loader code - deferred, it needs a schema IR the current validators do not have; (c) one monolithic schema for every file - rejected, agents need to point a single file at one kind, and the bundle already provides the combined view.
- **Verification:** `voyabon-schema-tests` (7 cases) pins the dialect, required fields, bounds, effect shape, and bundle contents; `voyabon schema` and `schema --kind duel` produce valid JSON; the CLI determinism gate compares `schema` output byte-for-byte. `ctest` 13/13 green (172 GoogleTest cases).
- **Status:** Implemented and verified 2026-12-05.

## EV-45 - Phase 3 MCP compile/check/schema tools (2026-12-05, Phase 3)

- **Context:** The CLI already has `compile` and `check`, but an agent connected over MCP had to shell out or reimplement the loop. Phase 3 asks for tools that mirror the check loop.
- **Decision - `compile_project` is a write tool.** It calls `dsl::compileProject` and returns the existing `ProjectCompileResult` JSON plus `tool`. It is hidden and refused without `--allow-write`, because compilation rewrites `cards/*.json`.
- **Decision - `check_project` is a read tool.** It calls `agent::checkProject` with `compile=false` and optional `simulate` (default true), returning the same `CheckReport` as `voyabon check --no-compile`. It never writes. A project without `duel.json` can still be checked with `simulate=false`.
- **Decision - `get_project_schema` is a read tool.** It exposes the EV-44 schema bundle through MCP, so an agent can discover the project contract without a separate CLI call. `tools/list` remains the tool-input schema channel.
- **Decision - dependency direction.** `voyabon-mcp` links `voyabon-dsl` and `voyabon-agent` (the agent library already links the DSL). The MCP server still owns the transport and security harness; it does not depend on the CLI executable.
- **Alternatives considered:** (a) let `check_project` compile by default - rejected, a read-permission tool must not write; (b) fold compile/check into `run_simulation` - rejected, they are different stages with different permissions; (c) keep shelling out to `voyabon` - rejected, it defeats the in-process agent loop and the trust boundary.
- **Verification:** MCP tests cover compile happy path, write denial, read-only check with and without simulation, schema bundle/single kind, and unknown kind. `tools/list` now advertises 3 read tools and 6 tools with `--allow-write`; the conformance run exercises all of them.
- **Status:** Implemented and verified 2026-12-05.

## EV-46 - Phase 3 MCP conformance & trust boundary (2026-12-05, Phase 3)

- **Context:** Phase 3 requires a conformance run against a real MCP client and a documented trust boundary for `seedHashOverride` and writes. The stdio transport also read unbounded lines, so a single line could allocate arbitrary memory before JSON parsing.
- **Decision - centralize line framing.** Add `McpServer::handleLine()`: trim, reject oversized input, parse JSON, then dispatch through `handleMessage()`. The stdio executable uses a bounded reader that keeps at most `McpConfig::maxMessageBytes` (default 1 MiB, `--max-message-bytes N`) and discards the rest of an oversized line. The server responds with `-32700` and keeps serving.
- **Decision - document the supported subset.** New `documents/mcp-conformance.md` records the lifecycle, methods, error model, tool surface, limits, explicitly unsupported features (`resources`, `prompts`, `sampling`, `roots`, HTTP/SSE, batching), and the trust boundary: write gating, allowlist, path validation, audit log, `seedHashOverride` semantics, and the absence of a wall-clock rate limiter.
- **Decision - real-client conformance is optional, not a ctest gate.** Add `tests/mcp_conformance.mjs` using the official TypeScript SDK. It runs against a temp copy of CardForge and exercises initialize/ping, `tools/list`, `get_project_schema`, `check_project`, `run_simulation`, `compile_project`, unknown-method rejection, and write denial. It is not in `ctest` because it needs an external SDK; the run is recorded in the conformance document.
- **Decision - no wall-clock rate limiter.** The server is single-threaded and every request is bounded by per-call caps, so one request cannot run unbounded. A client can still send many bounded requests; deployment controls that with the allowlist, write gate, audit log, and process supervision. This is documented as an accepted limitation rather than adding a clock to the deterministic core.
- **Alternatives considered:** (a) embed the MCP SDK in the server - rejected, the hand-rolled server is a project goal and the SDK would add a large dependency; (b) add a time-based rate limiter - rejected for now, it needs a clock in a deterministic component and does not replace per-request caps; (c) put the SDK run in `ctest` - rejected, it would make the local gate depend on Node and network-installed packages.
- **Verification:** `voyabon-mcp-transport` passes (oversized line rejected, malformed JSON rejected, initialize/ping still served, stdout is JSON-RPC only). The TypeScript SDK 1.32.2 run passed with `ok: true` (recorded in `documents/mcp-conformance.md`). Full `ctest` 13/13 green (172 GoogleTest cases); `verify-determinism.sh` green with `schema` added.
- **Status:** Implemented and verified 2026-12-05.

## EV-47 - Phase 3 deterministic fuzz gate (2026-12-05, Phase 3)

- **Context:** Q-02 was the last open Phase 3 item: the JSON loaders, DSL parser, and JSON-RPC framing had no fuzz coverage. The native gate uses g++ and must stay dependency-light; clang/libFuzzer is not installed, and adding a second toolchain just for fuzzing would conflict with the local-gate decision.
- **Decision - deterministic mutation fuzz gate.** Add `tests/fuzz_test.cpp` (`voyabon-fuzz-tests`, ctest `voyabon-fuzz`). It runs a fixed seed (`0x564f5941424f4e`) and a fixed 300-iteration budget per target, so a failure reproduces from the seed + iteration printed in `SCOPED_TRACE`. `VOYABON_FUZZ_SEED` and `VOYABON_FUZZ_ITERATIONS` allow longer runs without changing the default gate.
- **Decision - target the real adversarial boundaries.** The gate mutates `CardDefinition::fromJSON`, `EffectRecord::fromJSON`, `DuelConfig::fromJSON`, `dsl::compileCardSource`, `McpServer::handleLine`, and one file at a time in a full `core::loadProject` tree. It asserts no escaping exceptions, serializable successful results, card/effect invariants, valid JSON-RPC response shapes, and loader success/failure consistency.
- **Decision - be explicit about the limit.** This is not coverage-guided fuzzing. It catches crashes, sanitizer findings, escaping exceptions, and broken post-conditions on hostile input, but a green fixed-seed run is repeatable evidence, not proof of exhaustive coverage. `documents/fuzzing.md` records the scope and the option to add a coverage-guided campaign later if clang joins the toolchain.
- **Finding and fix.** The first run found that the DSL accepted invalid UTF-8 in the `name` directive and in error context, so `CardCompileResult::toJSON().dump()` threw `json.exception.type_error.316`. The DSL now validates the whole source as UTF-8 before parsing (`invalid-utf8` error) and sanitizes error context to valid UTF-8; regression tests were added.
- **Alternatives considered:** (a) add libFuzzer targets - deferred, requires clang which is not part of the gate; (b) add AFL/external fuzzing - rejected, external service and non-deterministic campaign, contrary to the local gate; (c) random-only generation without a seed corpus - rejected, it mostly fails at the first parse and misses the validators; mutation from valid seeds reaches semantic validation.
- **Verification:** `voyabon-fuzz` passes (6 GoogleTest cases, ~0.2 s), including under ASan+UBSan and TSan. Full `ctest` is 14/14 green (180 GoogleTest cases); `verify-determinism.sh` remains green. Q-02 is closed; Phase 3 is complete.
- **Status:** Implemented and verified 2026-12-05.

## EV-48 - Phase 4a CardView draw-list widget (2026-12-05, Phase 4a)

- **Context:** The M6a viewport rendered hand cards as `ImGui::Button` labels. D-23/EV-39 called for a real `CardView` draw-list widget once the Phase 2 effect model landed; the GUI split (EV-42) already provided the structural half.
- **Decision - draw-list CardView.** Add `src/gui/src/card_view.{hpp,cpp}`: a font-scaled rounded card with a cost badge, wrapped name, one colored line per effect (damage/heal/draw with the target), a footer status (`click to play` / `waiting for turn` / `not enough mana`), hover border, and a full-effect tooltip. It uses ImGui draw lists and no external assets; it reads `core::CardDefinition`/`CardInstance` and returns a click instead of mutating state.
- **Decision - target display, not target selection.** The effect model stores the target in the card data (`self`/`enemy`), so there is nothing to select at play time. CardView renders that target; interactive target selection remains deferred until a card-entity/board model exists (same boundary as EV-40).
- **Decision - pending action after layout.** A clicked card is returned to `drawViewport` and applied after the player table is laid out. Applying `duel::applyAction` during the hand loop would replace `DuelState` while the panel still holds references into it; the old button path had that latent invalidation risk. The rules-API boundary is unchanged: `render.cpp` only requests the action, `viewport.cpp` applies it.
- **Alternatives considered:** (a) keep buttons and draw a background behind them - rejected, button layout owns padding/wrapping and cannot express the cost badge/footer; (b) one child window per card - rejected, heavier and harder to align; (c) use an image/atlas - rejected, no asset pipeline and sprites are deferred.
- **Verification:** `voyabon-gui --smoke projects/cardforge` is green; full `ctest` 14/14 (180 GoogleTest cases) and the deterministic gates are unchanged. Windowed launch under the current display ran for 5 s without crashing; visual appearance is not asserted by the headless gate.
- **Status:** Implemented and verified 2026-12-05.

## EV-49 - Phase 4 IDE shell plan and JSON source of truth (2026-12-06, Phase 4)

- **Context:** Phase 4 adds the IDE shell: project tree/card list, in-GUI card editing, save/load, undo/redo, and live diagnostics. The project has two card representations (`cards/*.dsl` authoring sources and canonical `cards/*.json`), so the editor needs an explicit source of truth or a GUI save can be silently overwritten by `voyabon check` (which compiles DSL by default).
- **Decision - JSON is canonical for the GUI editor.** The structured editor writes `cards/<id>.json`. The GUI uses `checkProject(compile=false)` for diagnostics and guards its "Compile + check" action behind a confirmation that warns it rewrites JSON from DSL; the CLI compile path remains the DSL authoring workflow. This keeps the GUI from silently discarding its own edits.
- **Decision - phase slices.** (1) headless editor model + atomic card persistence + tests; (2) project tree/card list; (3) structured card editor with undo/redo; (4) save/reload/live diagnostics. Each slice keeps `ctest` green.
- **Decision - card identity and save semantics.** Existing card ids are immutable in Phase 4 (renaming needs a file rename plus deck-reference updates); new cards get an id at creation. Save writes one card file via a temp file + rename after draft validation, then reloads/validates the project. Undo/redo is snapshot-based, bounded, and cleared by save/discard.
- **Decision - persistence ownership.** The Phase 4 writer lives in the GUI support code (`editor_model`) rather than growing `core` with an authoring API. If CLI/MCP need card writes later, a core writer can be extracted with a new decision.
- **Alternatives considered:** (a) make DSL canonical and regenerate it from the structured editor - rejected, regeneration loses comments/formatting and needs a new DSL writer; (b) per-card DSL text vs JSON structured modes - deferred, two editor modes are more UI work than Phase 4 needs; (c) always compile from DSL in the GUI - rejected, it would overwrite GUI edits.
- **Implementation (2026-12-06).** `src/gui/src/editor_model.{hpp,cpp}` is the headless draft/save layer: validation against the core card shape and `duel::parseCardEffects`, bounded snapshot undo/redo, atomic `cards/<id>.json` writes, and new-card id checks. `tests/editor_test.cpp` covers the model (8 GoogleTest cases). The viewport adds a project sidebar (cards, decks, new-card modal, reload), a structured card editor (name/cost/effects, add/remove, undo/redo, discard, save), and post-save `checkProject(compile=false)` diagnostics. The "Compile + check" action now requires confirmation because it rewrites JSON from DSL; the editor never uses that path for normal saves.
- **Verification:** full `ctest` 15/15 green (188 GoogleTest cases); ASan+UBSan and TSan 15/15 each; `voyabon-gui --smoke projects/cardforge` green; windowed launch under the current display ran without crashing. Visual click-through is not automated; the editor model and persistence are covered headlessly, and the roadmap records manual GUI verification as the remaining confidence gap.
- **Status:** Implemented 2026-12-06; editor/model and save path verified, manual windowed click-through pending.

## EV-50 - FetchContent content hashes (D-09) (2026-12-06, Phase 5)

- **Context:** Phase 5 release readiness starts with the supply chain. All four dependencies were pinned by tag URL only (`nlohmann_json`, `googletest`, `imgui`, `sdl3`), so CMake trusted whatever the server returned for that tag. A moved tag, compromised mirror, or intercepted download could silently change the build.
- **Decision - pin every archive by SHA256.** Every `FetchContent_Declare` URL now carries `URL_HASH SHA256=<digest>`, and CMake fails the configure step if the downloaded archive does not match. Bumping a dependency is a single commit that changes the URL, the tag, and the hash together; floating branches and unpinned `HEAD` URLs stay disallowed.
- **Implementation.** nlohmann/json v3.11.3 (`0d8ef5af...a79406`), GoogleTest v1.15.2 (`7b42b4d6...7f02926`), Dear ImGui v1.93.1 (`ab054563...dedfe2af`), SDL3 release-3.4.22 (`57f2e106...3519c349`). The full digests live in `CMakeLists.txt` next to each URL.
- **Alternatives considered:** (a) git submodules - rejected, adds a second dependency workflow without removing the need to pin revisions; (b) vendor the sources - deferred, it grows the repository and license aggregation (Q-05) should settle the distribution shape first; (c) keep tag-only pins - rejected, that is the D-09 gap.
- **Verification (2026-12-06):** a fresh empty out-of-tree configure (`/tmp/opencode/voyabon-hashcheck`, no cached dependencies) downloaded and hash-verified all four archives; the normal `build/` reconfigure and full `ctest` gate stayed green.
- **Status:** Implemented 2026-12-06; D-09 closed.

## EV-51 - Deck membership editing for playable new cards (2026-12-06, Phase 4 follow-up)

- **Context:** The first manual windowed click-through of the Phase 4 editor (Q-09) found a flow gap: a new card could be created, named, given effects, and saved, but it could not be tested because `createDuel` only deals cards referenced by `decks/*.json`, and the GUI exposed decks read-only. The card was effectively orphaned until the user hand-edited a deck file outside the IDE.
- **Decision - edit deck membership in the GUI.** Add a headless `DeckEditor` to the same GUI support layer as `CardEditor` (EV-49): select a deck in the sidebar, add/remove cards, change quantities, and save mechanically. JSON stays canonical and the write is temp-file + rename after validation. Saving reloads the project, restarts the duel, and runs `checkProject(compile=false)`, so a newly added card is immediately playable.
- **Decision - keep deck identity and files explicit.** Editing changes membership/quantities only; creating, renaming, or deleting decks is out of scope. The source file is resolved by the deck's JSON `id`, not by assuming `decks/<id>.json`, because the loader does not require the filename to match. Unknown card ids, empty decks, duplicate entries, and quantity/size bound violations are rejected before any write.
- **Decision - do not auto-add new cards to a deck.** Silently changing deck composition would be surprising and could make a saved card appear in a match the author did not intend. The explicit deck editor keeps the author in control; after saving a new card the GUI message points to the deck step.
- **Implementation (2026-12-06).** `DeckEditor` in `src/gui/src/editor_model.{hpp,cpp}`; viewport state (`deckEditor`, `selectedDeckId`, `deckAddCardId`); sidebar deck list is selectable; a deck panel provides card/quantity editing, add/remove, save/discard, validation diagnostics, and reload synchronization that never discards a dirty draft.
- **Verification:** `voyabon-editor` has 12 cases (8 card + 4 deck), including atomic deck save, invalid-draft no-write, and source-file lookup by deck id. Full `ctest` 15/15 green (192 GoogleTest cases); sanitizer gates green. Manual windowed re-test (2026-12-06) passed: a card was created, added to a deck through the deck editor, saved, and played.
- **Status:** Implemented and manually verified 2026-12-06; the windowed interaction still has no automated test (Q-09).

## EV-52 - Formatter, linter, and editor configs (Q-04) (2026-12-06, Phase 5)

- **Context:** Q-04 recorded that style was consistent by hand but unenforced: no `.clang-format`, `.clang-tidy`, or `.editorconfig`. A release should make the style reproducible and give contributors the same defaults.
- **Decision - clang-format is the formatting authority.** `.clang-format` uses an LLVM base with 4-space indent, 100-column limit, attached braces, left-aligned pointers/references, 2 spaces before trailing comments, preserved include blocks, and no include sorting. `.editorconfig` mirrors LF/UTF-8/4-space defaults (2 for JSON/YAML, tabs for Makefiles), and `.clang-tidy` provides an opt-in bugprone/analyzer/performance/portability baseline. `format` and `format-check` CMake targets exist when clang-format is installed; they are developer tools, not part of the ctest gate.
- **Decision - apply the formatter once.** Adding the config while leaving ~2.7k drifting lines would make `format-check` permanently red. The whole first-party C++ tree was formatted mechanically (whitespace only) with clang-format 15.0.0, so the check is meaningful from the first commit that carries the config.
- **Gate adjustment discovered while formatting:** the DSL determinism and check determinism gates deleted every `cards/*.json` in their isolated copies. That assumed every card had a `.dsl` source; IDE-authored JSON-only cards in decks then became dangling references. Both gates now remove/regenerate only JSON files that have a same-stem `.dsl`, leaving JSON-only cards intact.
- **Alternatives considered:** (a) format only new changes - rejected, `format-check` would never pass; (b) skip the one-time reformat - rejected, the config would be advisory only; (c) run clang-tidy in ctest - deferred, the baseline is opt-in until its signal/noise is tuned.
- **Implementation (2026-12-06).** Added `.clang-format`, `.clang-tidy`, `.editorconfig`; added the optional `format`/`format-check` targets; formatted `src/**` and `tests/**`; updated the two determinism scripts.
- **Verification:** `cmake --build build --target format-check` passes with clang-format 15.0.0; full `ctest` 15/15 green (192 GoogleTest cases); build and sanitizer gates green.
- **Status:** Q-04 closed 2026-12-06.

## EV-53 - Install rules, packaging, and license aggregation (Q-05) (2026-12-06, Phase 5)

- **Context:** Q-05 recorded that there were no `install()` rules, no package, and no third-party license aggregation, so the project was not distributable.
- **Decision - install the runtime, not an SDK.** The install component is `Runtime`: the three executables (`voyabon`, `voyabon-mcp`, `voyabon-gui`), the CardForge showcase project, README/LICENSE/third-party notices, and the license texts, all placed through `GNUInstallDirs` (`bin`, `share/voyabon/projects`, `share/doc/voyabon`). Static library/header installation and a CMake package config are deferred until there is a supported embedding API; installing them today would imply a contract the project does not yet keep.
- **Decision - CPack TGZ baseline.** `cpack` produces a top-level `voyabon-<version>-<system>-<arch>.tar.gz` with `CPACK_PACKAGING_INSTALL_PREFIX=/` and a SHA256 checksum. A source package is configured with build/VCS directories ignored. DEB/RPM packaging is deferred; TGZ is platform-neutral and enough for the local release gate.
- **Decision - licenses travel with the binaries.** `LICENSES/` contains the verbatim MIT (nlohmann/json, Dear ImGui), BSD-2-Clause (GoogleTest), and zlib (SDL3) texts; `THIRD_PARTY_NOTICES.md` maps component/version/license/use and is installed next to `LICENSE`. GoogleTest's own install rules are disabled (`INSTALL_GTEST=OFF`) and CPack is component-filtered so test-only headers/libraries cannot leak into the package.
- **Alternatives considered:** (a) install static libraries and headers - deferred (no stable embedding contract); (b) use `DESTDIR`/manual tar - rejected, CPack already provides checksums and install-tree staging; (c) embed only a license list - rejected, full texts are required for binary redistribution.
- **Implementation (2026-12-06).** `install()` rules and CPack config in `CMakeLists.txt`; `LICENSES/` and `THIRD_PARTY_NOTICES.md`; `verify-install.sh` builds, installs to a temporary prefix, runs the installed CLI check, GUI smoke, and MCP EOF path, then builds and checks the TGZ and checksum.
- **Verification:** `./verify-install.sh` green; installed binaries pass; package contains `bin/`, showcase, docs, and licenses, with no `gtest`/`gmock` files. Full `ctest` 15/15 green; sanitizer gates green.
- **Status:** Q-05 closed 2026-12-06.

## EV-54 - Performance budgets and Phase 5 closure (2026-12-06, Phase 5)

- **Context:** The last Phase 5 work item was performance budgets with regression tests for mass-simulation throughput and load time. A separate release-metadata pass was needed to turn the completed codebase into a coherent v1.0 artifact.
- **Decision - budget tests, not microbenchmarks.** `tests/performance_test.cpp` registers ctest `voyabon-performance` with two deterministic workloads: 200 project loads (budget 1000 ms) and 64 mass-simulation matches over 2 jobs (budget 2000 ms). The load test copies the showcase to the local temp filesystem first so it measures the loader rather than WSL 9p directory latency. Measured results are recorded via GoogleTest properties; failure messages include the measured value and budget. The budgets are deliberately generous (roughly an order of magnitude of headroom) and pass in the sanitizer builds.
- **Decision - v1.0 metadata.** The CMake project version, MCP `serverInfo.version`, and the CardForge showcase version move to `1.0.0`. Cross-architecture determinism (Q-08) remains explicitly tracked and is not claimed; the v1.0 bar is the local x86-64 proof already recorded in EV-41.
- **Alternatives considered:** (a) a microbenchmark framework - rejected, adds a dependency and timing noise for two coarse guards; (b) no performance gate - rejected, the roadmap required one; (c) absolutely deterministic operation-count budgets - not possible for wall-clock throughput, so the tests use generous ceilings plus recorded measurements.
- **Verification (2026-12-06):** `voyabon-performance` passes in the normal build (~77 ms for 200 loads, ~56 ms for 64 matches) and under ASan+UBSan/TSan. Full `ctest` 16/16 green (194 GoogleTest cases); `format-check`, `verify-determinism.sh`, and `verify-install.sh` green.
- **Status:** Phase 5 complete; v1.0.0 release-ready. Q-08 (cross-architecture) remains the only open technical proof item.

## EV-55 - Post-v1.0 direction: card-first typed API (2026-12-06, post-v1.0)

- **Context:** v1.0.0 shipped a deterministic card engine, replay backend, MCP server, DSL, agent loop, and card/deck GUI. The next step had to decide whether the product grows into a general 2D engine immediately or deepens the card-game workflow first, and how AI clients should access the engine. The user chose a card-game-specialized engine with the general 2D plan kept as a later phase.
- **Decision - card-first scope.** The card-game engine and editor are the product. The general 2D engine (entity/component world, sprites, physics, audio, tilemaps, scene editor) is deferred to the final roadmap phase, not cancelled. Future work is judged by card authoring, balance, simulation, replay, and the AI loop.
- **Decision - typed API primary.** Add `voyabon-api` as the typed service layer for project, card, deck, simulation, authoring, and check operations. Typed requests/responses, structured errors, object versions/ETags, atomic writes, and schema export live there. CLI, GUI, MCP, and AI clients use it.
- **Decision - curated MCP compatibility.** MCP remains supported as a compatibility adapter over the typed API. Keep the existing six curated tools and the allowlist/write-gate/audit/caps; do not make MCP the implementation owner. Code Mode is a later option, not the first move.
- **Decision - research rationale.** Verified that naive MCP tool loading scales poorly and that curated tools, tool search/deferred loading, code execution (Code Mode), and Skills reduce context and improve selection accuracy. None is a mature replacement for MCP as a protocol; they are harness/client patterns. MCP remains the interoperability layer.
- **Decision - roadmap format.** `roadmap.md` is future-only. Completed phases are removed and recorded here/known-issues; it is not a changelog.
- **Status:** Decided 2026-12-06; Phase 1 started.

## EV-56 - Multi-role editor workspaces (2026-12-06, post-v1.0)

- **Context:** The v1.0 GUI is a single fixed ImGui window with a project sidebar, card/deck editors, duel view, and diagnostics. Artists, designers, coders, and AI agents cannot work in role-specific workflows; there is no docking, document model, asset pipeline, or card visual template system.
- **Decision - one editor, role workspaces, one typed project.** Build a dockable editor shell with workspaces over shared panels/documents, not separate applications or per-role formats. Initial workspaces: Home, Art, Design, Code, AI Ops, Play.
- **Decision - editor shell.** Switch Dear ImGui to the docking branch at a pinned commit + SHA256. Add document tabs, panel registry, saved layouts, selection context, and bounded undo/redo over the headless document/command layer.
- **Decision - Art first.** The first role workspace is Art: asset import/catalog/thumbnails, asset browser/inspector, card visual templates, per-card art, and live preview. First asset scope is card art, frames, icons, and fonts; sprite sheets/audio wait for the 2D phase.
- **Decision - card visuals.** Reusable card template (canvas, layers, art slot, frame, title, cost badge, effect text, footer, anchors, nine-slice, fonts, colors) plus per-card art and optional overrides. Gameplay card JSON stays separate from visual data.
- **Decision - Design/Code/AI Ops.** Design gets deck building, mana curve, mass-simulation dashboards, charts, and replay. Code gets DSL diagnostics, schema/API explorer, checks, and logs. AI Ops gets client/token status, audit, approvals, diffs, Skills, and later code-mode sessions. AI itself uses the API/MCP, not a human GUI.
- **Decision - collaboration.** Async first: Git, object versions/ETags, audit, binary-asset locks, semantic diffs. Real-time CRDT/OT collaboration is explicitly deferred.
- **Decision - permissions.** Role presets (Artist, Designer, Coder, AI Agent, Admin) are UI presets; the API service enforces scopes. UI gating is not security.
- **Status:** Decided 2026-12-06; editor shell starts in Phase 2, Art in Phase 3.

## EV-57 - Secure object store and AI-visible project objects (2026-12-06, post-v1.0)

- **Context:** The user wants engine object files (future actors, prefabs, node trees, and optionally card project data) to be AI-readable through the MCP/API while not being readable by an unrelated AI that merely has filesystem access. Plaintext files cannot satisfy both requirements simultaneously.
- **Decision - storage vs view.** Separate raw storage from the AI-facing view. Raw sealed storage is ciphertext; the authenticated API returns a generated, deterministic code-like text projection plus canonical JSON. The text view is not the on-disk format.
- **Decision - encrypted vault + isolated service.** Sealed projects use authenticated encryption at rest. A local API service owns the key; clients receive scoped tokens. The service runs as a separate OS user/container where possible, and the agent gets only the API socket/token. Raw files are not plaintext. **Cipher/key hierarchy superseded by EV-72:** use envelope encryption with per-object DEKs, XChaCha20-Poly1305 (or XAES-256-GCM), and Argon2id, not a single long-lived AES-256-GCM project key.
- **Decision - sealed scope.** Future 2D objects default to sealed storage. Card projects remain plaintext JSON by default and can opt into sealed mode. This preserves the current git-friendly, AI-readable card loop.
- **Decision - Git workflow.** Sealed projects commit ciphertext; semantic diff and plaintext export go through authorized API/CLI calls. Card projects keep normal plaintext diffs.
- **Decision - honest threat model.** This protects against another non-privileged AI/coding agent scanning the repo, accidental `cat`/`grep`, and stolen backups without the key. It does not protect against root/sudo, key/memory theft, or an authorized agent exfiltrating data it may read. No plaintext may ever be committed for a sealed project.
- **Decision - implementation phases.** In-process typed API first (Phase 1), authenticated local service + scopes/audit (Phase 5), then encrypted vault + text projection + sealed projects (Phase 6). Code Mode is an optional later surface over the same API.
- **Status:** Decided 2026-12-06; implementation starts after the Phase 5 service layer.

## EV-58 - Roadmap rewritten future-only (2026-12-06, post-v1.0)

- **Context:** The v1.0 roadmap contained completed phase history and a completion bar, which made it a changelog. The user requires the roadmap to contain future plans only.
- **Decision:** Replace `roadmap.md` with a future-only plan (Phases 1-8), detailed exit criteria, dependencies, risks, and the card-first/2D-deferred scope. Completed work lives in this log and `known-issues.md`. When a phase completes, remove it from the roadmap and update the docs.
- **Verification:** This entry lands with the documentation commit that rewrote the roadmap and updated README, AIHelper, engine-design, known-issues, blueprint execution note, MCP conformance forward note, and fuzzing scope.
- **Status:** Implemented 2026-12-06.

## EV-59 - Phase 1 typed API and document foundation implemented (2026-12-06, post-v1.0 Phase 1)

- **Context:** The v1.0 MCP handlers, CLI commands, and GUI editor models each owned parts of loading, validation, writing, and result shaping. The typed API was the agreed foundation for every later editor, AI, security, and collaboration phase.
- **Decision - `voyabon-api` is the service layer.** Added `src/api/` (`voyabon-api` static library) linking core/duel/replay/dsl/agent. `api::Client` exposes typed project/card/deck/simulation/authoring/check operations; `ApiError`/`Result` carry structured errors; `ProjectSummary`, `CardView`, and `DeckView` carry identity and content-hash ETags; writes are atomic and validation stays in the API. `Client::describe()` exports an API manifest (methods, permissions, object schema refs) and `schema("api")` is available through CLI/MCP.
- **Decision - document/command foundation.** Added `src/editor/` (`voyabon-editor` static library): `DocumentSession` for open/activate/dirty/close/etag/title state and a bounded `CommandStack` with apply/undo/redo. It is ImGui-free and headless-tested; Phase 2 will use it for tabs and shell undo/redo.
- **Decision - MCP/CLI are adapters.** MCP keeps the six curated tools, allowlist, write gate, audit log, caps, and JSON shapes; handlers now parse arguments and call the API. CLI commands call the same API. The GUI remains on its local editor models until Phase 2, so the old single-window behavior is unchanged.
- **Decision - no format change.** Card/deck JSON stays byte-compatible and plaintext. ETags are content hashes, not new fields.
- **Verification:** full `ctest` 18/18 green (208 GoogleTest cases); `voyabon-api` 8 cases and `voyabon-editor-core` 6 cases; CLI/MCP determinism, transport, fuzz, performance, and GUI smoke gates green; `format`/`format-check` clean. No card JSON format change.
- **Status:** Implemented and verified 2026-12-06; Phase 2 (editor shell) is next.

## EV-60 - Phase 2 editor shell implemented (2026-12-06, post-v1.0 Phase 2)

- **Context:** The v1.0 GUI was one fixed ImGui window mixing sidebar, editors, duel view, and diagnostics. Phase 2 required a dockable role-oriented shell over the typed API/document layer without losing the existing card/deck workflow.
- **Decision - pinned docking branch.** Dear ImGui moves from the v1.93.1 release tarball to docking-branch commit `5635ee045a44345c42ab906d341018a3123568a6`, archive SHA256 `9864066ec9f07d75e779a6f75ce4237ce27d4f4df195b553b3731bd07d36c1db`. The MIT license text is unchanged; `THIRD_PARTY_NOTICES.md` pins the commit.
- **Decision - shell layout.** The window now uses `DockSpaceOverViewport` + DockBuilder. Panels: Project, Editor document tabs, Preview, Inspector, Diagnostics, Console, Assets placeholder, AI Ops placeholder, Duel. Layouts persist in `~/.config/voyabon/editor.ini`, outside the repository.
- **Decision - role workspaces.** Home, Art, Design, Code, AI Ops, and Play are visibility presets over the same panels/project, not separate apps. Design shows documents + preview; Art shows Assets/Preview; Code shows Editor/Console; Play shows Duel/Preview; AI Ops shows the API/MCP status placeholder.
- **Decision - document tabs.** `editor::DocumentSession` tracks open card/deck documents, active selection, dirty state, and ETags. Tabs can be reordered; dirty tabs have no close button until saved/discarded; clean tabs close and fall back to the adjacent document. Card/deck editor models now call `voyabon-api` for save/validation instead of writing files directly.
- **Decision - explicit placeholders.** The Art and AI Ops panels say what lands in Phase 3/5; they do not fake an asset browser or agent console. Headless `voyabon-gui-shell` tests cover workspace presets; `--smoke` stays the headless gate.
- **Verification:** full `ctest` 19/19 green (213 GoogleTest cases); `voyabon-gui-shell` 5 cases; `voyabon-gui --smoke` green; a 6 s windowed launch under WSLg ran without crashing (visual click-through remains manual, Q-09); format/determinism gates green.
- **Status:** Implemented and verified 2026-12-06; Phase 3 (Art/assets/card visuals) is next.

## EV-61 - Phase 3 asset pipeline foundation (2026-12-06, post-v1.0 Phase 3)

- **Context:** Phase 3 starts with the Art workspace and card visuals. Artists need to import card art and fonts, keep stable references from cards/templates, and get thumbnails and missing-reference diagnostics. Cards had no visual data, and there was no asset catalog, metadata, hashing, or image probing.
- **Decision - storage and identity.** Imported binaries live under `assets/images|fonts/<id>.<ext>` with an authoritative `<file>.meta.json` sidecar. The sidecar stores `format_version`, stable `id`, `kind`, project-relative `file`, `0x`-prefixed FNV-1a content hash, byte size, image format/dimensions/channels, source, license, and sorted/deduplicated tags. Cards and future templates reference `id`, never paths. The sidecar, not the filename, owns metadata.
- **Decision - operations.** `api::Client` gains `listAssets`, `getAsset`, `importAsset`, `updateAsset` (tags/license/source with ETags), `reimportAsset`, `deleteAsset`, `assetReferences`, and `thumbnail`. Import is deterministic and idempotent for byte-identical content; duplicate ids with different content are rejected. Writes reuse the atomic file path. Delete scans `cards/*.json` (`visual.art`) and `templates/*.json` (`art`/`frame`/`icon`/`font`/`background`) and refuses unless forced. Thumbnails are nearest-neighbor PNGs cached under `assets/.cache/thumbnails/` (Git-ignored) and named by asset id + content hash + max size.
- **Decision - card visual model.** `core::CardVisual` adds optional `visual.template`, `visual.art`, and object `visual.overrides` to `CardDefinition`. Empty visuals are omitted, so existing card JSON and ETags are unchanged. The core schema documents the fields; card edits round-trip visual data through the API instead of dropping it.
- **Decision - pinned stb.** `stb_image` (probe + decode) and `stb_image_write` (thumbnail PNG) are pinned at commit `6b5799ba` with SHA256 `87e9ecd2...`; the license text is added under `LICENSES/stb.txt` and the notices table. stb is an interface dependency of `voyabon-api`; fonts are validated by TrueType/OpenType magic for now, with stb_truetype rendering deferred.
- **Decision - CLI and schema.** `voyabon asset list|get|import|update|reimport|delete|references|thumbnail` are thin adapters over the API and emit deterministic JSON. `Client::schema("asset")` and the API manifest expose the sidecar schema and the new methods.
- **Alternatives considered:** (a) store metadata inside card JSON - rejected, duplicates provenance and couples visuals to gameplay; (b) reference assets by file path - rejected, breaks on rename/reimport and bypasses validation; (c) SHA-256 content hashes - deferred; the existing FNV-1a ETag/hash convention is used consistently and asset reads verify size + hash; (d) write thumbnails eagerly at import - rejected, cache is derived and can be regenerated on demand.
- **Verification (2026-12-06):** `voyabon-assets` 8 cases green; full `ctest` 20/20 green (221 GoogleTest cases + gates), including CLI/MCP/DSL/check determinism, fuzz, performance, and GUI smoke. CLI manual smoke: import/list/thumbnail on a temp project. No card JSON format change for cards without `visual`.
- **Status:** Implemented and verified 2026-12-06. Remaining Phase 3 work: asset browser/inspector UI, card visual templates, template editor, live composed preview, missing-art/template diagnostics, and CLI/MCP asset tool coverage. Asset storage in Git (LFS/content-addressed store) is still an open decision.

## EV-62 - Phase 3 Art workspace asset browser implemented (2026-12-06, post-v1.0 Phase 3)

- **Context:** EV-61 added asset import/catalog APIs and CLI commands, but the Art workspace still showed a placeholder. Artists needed a visual catalog with thumbnails, previews, metadata editing, and reference-aware deletion.
- **Decision - headless browser model.** Added `gui::AssetBrowser` (`src/gui/src/asset_browser.*`) with no ImGui/SDL dependency: catalog refresh, case-insensitive filter over id/kind/tags/license/source, selection, metadata draft + dirty tracking, ETag save, import/reimport/delete, references, missing-asset diagnostics, and a thumbnail path cache. It is tested headlessly (`voyabon-asset-browser`, 5 cases).
- **Decision - SDL texture cache.** Added `AssetTextureCache` (`src/gui/src/asset_textures.*`): decodes PNG/JPEG/etc. through stb_image, uploads `SDL_PIXELFORMAT_RGBA32` textures, and invalidates by file mtime. Thumbnail textures are cached separately from full previews; the cache is bounded at 96 textures.
- **Decision - Art panel.** The Assets panel now has a filterable catalog with 52 px thumbnails, an import form (path, optional id, tags, license, provenance), an inspector with a scaled art preview, metadata fields, save/discard, reimport source, reference list, reference-guarded delete with a force confirmation, and missing-asset diagnostics. Fonts import/validate but show a note that template font rendering is next.
- **Decision - state integration.** `ViewportState` owns the browser and an initialized flag; project reload resets initialization so the catalog re-reads disk. `drawViewport` receives the texture cache from `runWindowed`; the model remains display-free.
- **Alternatives considered:** (a) do asset I/O directly in the render loop - rejected, untestable and violates the API mutation path; (b) use SDL_image - rejected, stb is already pinned and sufficient; (c) decode previews every frame - rejected, texture cache keyed by mtime is simpler and faster.
- **Verification (2026-12-06):** `voyabon-asset-browser` 5 cases and `voyabon-asset-textures` 1 case green; full `ctest` 22/22 green (227 GoogleTest cases + gates). `format-check` green. A 6 s windowed launch of the Art workspace under WSLg ran without crashing; click-through remains manual (Q-09). Headless GUI model tests cover the workflow and software-renderer texture upload, not pixel interaction.
- **Status:** Implemented and verified 2026-12-06. Remaining Phase 3: card visual template model, template editor, live composed preview, template/font validation, and missing-template diagnostics.

## EV-63 - Phase 3 card visual templates and live preview (2026-12-06, post-v1.0 Phase 3)

- **Context:** The asset browser made imported art usable, but there was still no reusable card layout, no way to bind art/templates to cards in the editor, and no composed preview. Phase 3 calls for a canvas/layer template model, per-card visuals, an editor, and validation.
- **Decision - typed template document.** Added `templates/<id>.json` with `api::CardTemplate`: format version, id/name, fixed canvas/background, and ordered `TemplateLayer`s. Layer kinds: art, frame, image, title, cost, effects, footer. Layers carry rects, colors/backgrounds, optional font asset/size/alignment/text, image asset, fit, corner radius, line limits/spacing, and nine-slice. At most one art/title/cost/effects/footer layer; unique layer ids; rects must stay inside the canvas. Colors are validated `#RRGGBB`/`#RRGGBBAA`. Validation/JSON live in `src/api/src/card_template.cpp`.
- **Decision - template services.** `api::Client` gains list/get/create/update/delete, ETags, and `templateReferences`. Writes validate asset references (image layers -> image assets; fonts -> font assets) and are atomic. Delete refuses cards that bind the template unless forced. `Client::schema("template")` and the API manifest export the shape; the default bundle includes `card_template`; MCP `get_project_schema` accepts `kind=template`.
- **Decision - card visual bindings.** Card create/update now validates `visual.template` as well as `visual.art`. The card editor gained template/art pickers; visual data round-trips through existing card JSON.
- **Decision - headless editor and composer.** `TemplateEditor` mirrors the card editor (draft/baseline/dirty/validate/API save) with layer add/remove/reorder and field setters. `composeCard(template, card, resolver)` produces an ordered draw plan (image/text primitives), applies `visual.overrides` by layer id or kind (`color`, `background`, `text`, `asset`), replaces footer tokens, and reports missing-art/font/image and text-overflow diagnostics. It is ImGui/SDL-free and tested.
- **Decision - GUI and fonts.** Templates open as document tabs; the Art panel lists/creates templates. The template editor edits canvas/layers and shows a live preview against a real card. The Preview panel selects card/template and renders the same plan. `AssetFontCache` loads imported TTF/OTF assets into ImGui's dynamic font atlas; `AssetTextureCache` draws art/frame images with cover/contain and nine-slice handling.
- **Alternatives considered:** (a) store layout in card JSON - rejected, duplicated and not reusable; (b) render the template directly in the ImGui panel without a plan - rejected, untestable and not reusable by future renderers; (c) use only the default UI font - rejected, imported fonts are a Phase 3 requirement; ImGui's bundled dynamic font atlas avoids a new dependency.
- **Verification (2026-12-06):** `voyabon-templates` 5 cases, `voyabon-template-editor` 5 cases, `voyabon-asset-browser` 5 cases, `voyabon-asset-textures` 1 case, `voyabon-gui-shell` 6 cases; full `ctest` 24/24 green (238 GoogleTest cases + gates). `format-check` green. A 6 s windowed launch with an imported art asset, a template, and a card visual binding under WSLg ran without crashing in Art and Play (composed hand cards); click-through remains manual (Q-09).
- **Status:** Implemented and verified 2026-12-06; the remaining polish items were completed in EV-64.

## EV-64 - Phase 3 completion: overrides, MCP/CLI tools, interaction gate (2026-12-06, post-v1.0 Phase 3)

- **Context:** EV-63 left three Phase 3 gaps: the per-card override model had no editor, MCP/CLI exposed assets only partially, and GUI clicks were still manual (Q-09). The phase exit criteria also require broken visual references to be caught consistently.
- **Decision - complete override surface.** `CardEditor` gains layer-scoped override setters (`hasVisualOverrides`, `visualOverride`, `setVisualOverride`, `clearVisualOverride`, `clearVisualOverrides`, `clearAllVisualOverrides`) with undo/redo and pruning of empty objects. The card editor lists every bound template layer with an override toggle and fields for color/background/text/asset/font/font-size/align/max-lines/corner-radius/fit. `composeCard` applies those fields and clamps unsafe values. Card create/update validates override `asset`/`font` ids and kinds; `assetReferences` and the Art diagnostics include override references, so deleting an asset used only by an override is guarded.
- **Decision - MCP asset/template tools.** Added ten adapters over `voyabon-api`: `list_assets`, `get_asset`, `import_asset`, `update_asset`, `delete_asset`, `list_templates`, `get_template`, `create_template`, `update_template`, `delete_template`. Lists support offset/limit <= 1000; writes use the existing `--allow-write` gate, ETags, reference guards, and audit log. Asset import keeps the 64 MiB / image-dimension caps; templates keep the 64-layer bound. The six v1.0 tool names remain stable.
- **Decision - CLI template adapter.** `voyabon template list|get|create|update|delete|references` mirrors the asset command shape, reads create/update documents from `--file` (8 MiB cap), emits deterministic JSON, and calls only the typed API.
- **Decision - automated GUI interaction.** Added a backend-free ImGui test target (`voyabon-gui-interaction`) that builds the real dockspace/panels, records instrumented widget bounds, injects mouse-position/button events, clicks the per-card override toggle and Save button, and asserts the on-disk card JSON. This closes Q-09's "no automated GUI interaction" gap for the core authoring path without a display or platform window.
- **Alternatives considered:** (a) test only the headless editor models - rejected, it would not exercise panel layout or callbacks; (b) require X11/WSLg and an external click tool - rejected, not deterministic or CI-friendly; (c) one catch-all MCP mutation tool - rejected, per-operation schemas and permissions are clearer and easier to audit; (d) allow override asset ids without reference validation - rejected, it would let delete/reimport silently break cards.
- **Verification (2026-12-06):** full `ctest` 26/26 green (244 GoogleTest cases + gates), including `voyabon-gui-interaction`, `voyabon-cli-template`, MCP asset/template CRUD tests, asset override reference guards, and existing determinism/fuzz/performance/smoke gates. `format-check`, ASan+UBSan, TSan, `verify-determinism.sh`, and `verify-install.sh` are green. A 5 s windowed launch of the CardForge project in Art and Design under WSLg ran without crashing (timeout exit expected); the pointer path is covered headlessly by the interaction gate.
- **Status:** Phase 3 complete. Phase 4 (design/balance workspace) is next; Q-09 and Q-11 are closed.

## EV-65 - Phase 4 balance foundation and Design workspace dashboard (2026-12-06, post-v1.0 Phase 4)

- **Context:** Phase 4 requires deck analysis, deterministic balance reports, run comparison, charts, and a Design workspace where changes can be simulated and compared without leaving the editor.
- **Decision - headless module.** Added `voyabon-balance` (`src/balance/`) depending on core, duel, and replay. It has no ImGui/SDL dependency and no new third-party library. `DeckAnalysis` aggregates quantity-weighted mana curves, average cost (integer milli-units), declared enemy damage/heal/draw using `duel::cardEffectSummary`, and missing-card diagnostics. `BalanceReport` aggregates `replay::SimulationResult`: winner/reason distributions, per-player wins and effect totals, per-card plays/effect totals, average ticks, failure counts, and a compact text summary. `BalanceDelta` compares baseline/current reports with signed deltas.
- **Decision - report files.** Reports are derived artifacts, not project objects. `readBalanceReport`/`writeBalanceReport` use deterministic JSON, stable `std::map` ordering, report format version 1, no timestamps or wall-clock fields, and atomic temp-file replacement. The GUI defaults to `<project>/reports/balance.json`; `reports/` is Git-ignored.
- **Decision - API and CLI.** `api::Client::balance` runs a mass simulation and returns the typed report; the API manifest exposes `simulation.balance`. `voyabon balance <project> --matches N [--jobs J] [--baseline PATH] [--report PATH] [--log PATH]` prints deterministic JSON, writes the optional report, and includes a `comparison` block when a baseline is supplied.
- **Decision - Design workspace.** The deck builder now has case-insensitive search/filter, double-click add, a draw-list mana curve, and live stats. `gui::BalanceDashboard` is a headless, ImGui-free model with a background `std::future` run, poll/wait, explicit or previous-run baseline, delta computation, and report export. The Design workspace shows a dockable Balance panel; Play and other presets remain unaffected. The panel renders draw-list tables/bars only (no chart dependency), warns that runs use the saved project, and disables run controls while a run is active. Interactive runs are capped at 4096 matches; CLI/API retain the 1M cap.
- **Alternatives considered:** (a) a GUI-only analysis model - rejected, CLI/API/AI consumers need the same report; (b) extending `voyabon-replay` - rejected, replay stays archive/seek/mass-simulation while balance analysis is a separate concern; (c) floats in report statistics - rejected, integer/fixed-point values keep output byte-stable; (d) ImPlot - rejected, draw-list tables/bars avoid a new pinned dependency.
- **Verification (2026-12-06):** `voyabon-balance` 11 cases and `voyabon-balance-dashboard` 3 cases green; full `ctest` 28/28 green at this stage. CLI determinism gate includes byte-identical `balance` stdout and report files. Final Phase 4 gate counts and sanitizer/determinism/install results are recorded in EV-66.
- **Status:** Implemented and verified 2026-12-06. Phase 4 closed after EV-66.

## EV-66 - Phase 4 replay viewer, matchup matrix, and completion (2026-12-06, post-v1.0 Phase 4)

- **Context:** Phase 4's remaining items were replay navigation (select/step/inspect/compare) and the matchup matrix. The balance foundation/report/dashboard landed in EV-65.
- **Decision - replay listing and API.** `replay::listMatches` parses `match_start`/`match_end` events into deterministic `ReplayMatchInfo` (match id/index/seed/end tick/winner/reason/ok/format version), sorts by match index then id, and rejects old (`format_version` 1) or newer logs with structured errors instead of reinterpreting them. `api::Client::replayMatches` exposes the list; the API manifest adds `simulation.replayMatches`.
- **Decision - replay viewer.** `gui::ReplayViewer` is headless and read-only: it caches one JSONL log, lists matches, seeks the primary and optional comparison match through `replay::seekTo`, clamps step/seek to each match's end tick, and exposes decoded action lines up to the current tick. The Design and Play workspaces show a dockable Replay panel with match selection, a comparison selector, independent tick sliders/buttons, read-only HP/mana/hand/deck/played state, and per-player comparison deltas. GUI defaults to `<project>/replays.jsonl`; balance runs optionally write `reports/balance.jsonl`.
- **Decision - matchup matrix.** `balance::runMatchupMatrix` runs every unordered deck pair in both seat orientations, derives pair-specific seeds by mixing the project seed hash/row/column/orientation through FNV-1a (never `std::hash`), and aggregates seat-balanced cells. `MatchupOptions` supports a deck subset, opt-in mirrors, per-orientation match counts, jobs, and a hard total-match cap (100,000; GUI defaults to 8 per seat). Mirrors are excluded from per-deck win rates. `api::Client::matchup`, `voyabon matchup <project> --matches N [--decks all|a,b] [--mirrors] [--report PATH]`, and the Balance panel's matrix table/export consume the same typed report. Report files are deterministic and atomic.
- **Decision - closeout scope.** Matrix runs are sequential per pair with deterministic job scheduling inside each pair; there is no cancellation. The GUI dashboard runs balance and matchup work on background futures so the ImGui frame does not block. Replay comparison is side-by-side read-only state at independent ticks; it does not claim to align actions across matches.
- **Alternatives considered:** (a) aggregate the matrix from single-config runs - rejected, it cannot vary deck pairings or cancel seat bias; (b) run only one orientation - rejected, it leaves first-player advantage in the matrix; (c) use the CLI/API replay seek for every UI frame - rejected, the viewer caches the log and uses the same deterministic backend; (d) add MCP tools in Phase 4 - deferred; the typed API/CLI/GUI are the Phase 4 consumers, and MCP remains a curated compatibility adapter.
- **Verification (2026-12-06):** `voyabon-replay` 15 cases, `voyabon-replay-viewer` 3 cases, `voyabon-balance` 16 cases, `voyabon-balance-dashboard` 3 cases, and `voyabon-api` 8 cases green; full `ctest` 29/29 (269 GoogleTest cases + gates) green, including the `voyabon-cli-determinism` balance/matchup/replay checks and `voyabon-gui-interaction`. `verify-determinism.sh`, `verify-sanitizers.sh`, and `verify-install.sh` are green. 5 s windowed launches of the Design and Play workspaces under WSLg ran until timeout without crashing (software EGL fallback). `format-check` could not run because clang-format is not installed in this environment; the changed files were checked for the 100-column and 4-space conventions manually.
- **Status:** Phase 4 complete. Phase 5 (Code workspace, AI Ops, permissions) is next.

## EV-67 - Phase 5 P5.1 authenticated local service (2026-12-06, post-v1.0 Phase 5)

- **Context:** Phase 5 needs a real enforcement boundary before approvals, remote MCP, or the AI Ops UI can trust scopes. The typed API was in-process only, so any process with filesystem access could edit project files directly.
- **Decision - new `voyabon-service` module.** Added `src/service/` with a static library (tokens, audit, dispatch, transport, client) and the `voyabon-service` executable. It depends only on `voyabon-api`; no new third-party dependency.
- **Decision - transport and handshake.** Newline-delimited JSON-RPC 2.0 over a `0600` Unix socket by default (runtime dir, project-hash name), with opt-in loopback TCP (`127.0.0.1`/`::1`; non-loopback rejected). The first request is `service.hello` with a token; unauthenticated connections time out. Request/response, connection, simulation, and job caps are enforced before dispatch.
- **Decision - tokens/scopes.** Per-project tokens are random, stored user-only under the config/state directory keyed by canonical project hash, and shown once. Independent `read`/`write`/`simulate`/`admin` scopes; role presets Artist/Designer/Coder/AI Agent/Admin. The service reloads the token store per handshake/request, so revocation is immediate. Agent tokens default to `approval: queue`; P5.1 rejects queued writes with `approval-required`, which P5.2 will replace with the queue/diff flow.
- **Decision - audit.** One canonical JSONL line per call at `<project>/.voyabon/audit.jsonl` with monotonic sequence, client, token id/name, method, required scopes, decision, outcome, error code, and a params hash. No timestamps, no raw params, no secrets. Sequence continues across service restarts; `service.hello` hashes redacted params.
- **Decision - path policy.** Import sources must resolve under the project or explicit `--import-root`s; replay/report outputs must resolve under the project; `..`, absolute escapes, and symlink escapes are rejected. Output parents are created `0700`.
- **Decision - threat model.** The service is a policy/audit boundary, not an OS sandbox. Same-user processes can read tokens; root/key theft is out of scope; strong isolation needs a separate user/container (Phase 6). Documented in `documents/service-security.md`.
- **Alternatives considered:** (a) HTTP/JSON-RPC - rejected for P5.1, a bounded line protocol is smaller and matches MCP framing; (b) TCP-only - rejected, UDS file permissions are a better default; (c) store only token hashes - deferred, a vetted crypto dependency belongs with the Phase 6 vault rather than a hand-rolled hash; (d) one thread with a blocking accept loop - rejected, UI status queries would stall behind long simulations; the implementation uses bounded thread-per-connection with serialized audit writes.
- **Verification (2026-12-06):** `voyabon-service` 6 cases, `voyabon-service-security` 11 cases, and the `voyabon-service-cli` gate green. Tests cover token lifecycle/redaction/permissions, audit continuation, manifest/API coverage, CRUD/asset/template/simulation dispatch, TCP/loopback rejection, auth failures, scope matrix, queue rejection, mid-session revocation, path escapes, caps, UDS permissions, oversized/malformed frames, secret-free audit, restart sequences, and malformed stores. Full `ctest` 32/32 (286 GoogleTest cases + gates) green; ASan+UBSan and TSan green; `verify-determinism.sh` and `verify-install.sh` green (installed/package includes `voyabon-service`).
- **Status:** P5.1 complete; Phase 5 P5.2 (approvals/diffs) is next.

## EV-68 - Phase 8 2D renderer plan recorded (2026-12-06, post-v1.0 planning)

- **Context:** Phase 8 was a five-line deferred placeholder ("2D renderer: sprites, texture atlas, camera, layers/sorting, text, shapes"). The user asked for a detailed, future-agent-readable plan for a GPU 2D renderer that supports pixel art and Paper2D-style layered sprites as the main game-content renderer, and whether it can run on mobile. This entry records the plan; it does not activate Phase 8.
- **Decision - plan only, not activation.** Phase 8 remains deferred and no `src/render2d/`, `src/runtime/`, `src/physics2d/`, `src/audio/`, or `src/player/` code exists. [`2d-renderer.md`](2d-renderer.md) is the technical plan; [`roadmap.md`](roadmap.md) Phase 8 is the phase contract. Starting implementation requires a separate explicit user decision and EV entry.
- **Decision - presentation boundary.** `voyabon-render2d` is presentation-only. It consumes a read-only render snapshot and a flat `DrawList` (sprites, quads, text, lights), never mutates core/duel state, and keeps draw-list/batcher/camera logic headless-testable. No full ECS is required to start; a scene/actor model feeds the same list later. Presentation floats are allowed; game state stays fixed-point/integer.
- **Decision - backend.** First backend is SDL_GPU (Vulkan/D3D12/Metal) behind a small `GpuDevice` interface, with a `NullDevice` for tests. The pinned ImGui commit `5635ee04` already contains the SDL_GPU3 backend and `ImGui_ImplSDL3_InitForSDLGPU`, so no ImGui bump is required for the backend. ImGui remains the editor UI; game content renders to a texture/ImGui image in the editor and to the swapchain in Play/player.
- **Decision - batching and targets.** MVP uses CPU quad batching with deterministic painter's-order sorting and atlas pages; vertex pulling is the planned high-sprite-count path. Compute-first batching is rejected for the mobile baseline. Pixel art renders into a low-resolution RGBA8 target (for example 480x270 or 640x360) and composites with nearest filtering/integer scaling/letterboxing. Paper2D-ish rendering is a profile of the same renderer: masked/unlit/lit/translucent materials, optional normal maps, forward 2D lights, optional depth/y-sort, and quality tiers. Full light/shadow textures are a quality-tier feature, not the baseline.
- **Decision - mobile.** Mobile is a first-class target with quality tiers. SDL_GPU is Vulkan-only on Android and limited to devices with suitable drivers; iOS uses Metal. Broad low-end Android/web coverage would require a later GLES3 backend or bgfx adapter, recorded as an activation decision. The renderer design itself is mobile-friendly (low-res target, batching, RGBA8, no HDR/MSAA by default), but no on-device performance claim is made before profiling.
- **Alternatives considered:** (a) keep the generic Phase 8 placeholder - rejected, the user asked for a detailed plan; (b) build the full ECS/scene model first - rejected, the renderer can start from a flat draw list and the card product stays primary; (c) use SDL_Renderer - rejected for custom shaders/render passes/materials; (d) jump to bgfx - deferred, SDL_GPU is already in the pinned SDL3 and the ImGui backend is available; (e) compute sprite generation first - rejected for the mobile baseline; CPU batching is simpler and sufficient for typical 2D counts.
- **Research basis:** Unity URP 2D Renderer/SRP Batcher/Pixel Perfect Camera, Unreal RDG/Paper2D, Godot RenderingServer/2D batching/mobile renderer, Bevy sprite batching, Cocos2d-x/Defold batching rules, the Cold Bytes SDL3 pixel-art experiment, SDL3 GPU API/FAQ, Vulkan mobile guidance, and Dear ImGui's SDL_GPU3 backend. Public documentation only; the Unreal study constraint (EV-17) is respected. Sources are listed in [`2d-renderer.md`](2d-renderer.md).
- **Docs updated:** `documents/2d-renderer.md` (new), `documents/roadmap.md` (detailed Phase 8 plan), `AIHelper.md`, `documents/engine-design.md` (section 7 and 10.7), `documents/known-issues.md` (Q-13), `documents/blueprint.md` (execution note), `README.md`, and this log.
- **Verification:** documentation-only change; no source, CMake, dependency, or format changes. `git diff --check` clean; links/paths checked. The existing `ctest` result is unchanged.
- **Status:** Plan recorded 2026-12-06; Phase 8 remains deferred and not activated. Phase 5 P5.2 (approvals/diffs) is still next.

## EV-69 - Phase 5 P5.2 approval queue, structured diffs, exactly-once decisions (2026-12-07, post-v1.0 Phase 5)

- **Context:** P5.1 returned `approval-required` for every queued write but had no way to review or approve it. P5.2 needed a persistent queue that is safe under restarts, shows what will change, and never applies the same decision twice.
- **Decision - preview-first queue.** A queued write is validated and previewed without mutating the project, then persisted in `<project>/.voyabon/approvals.json` (`0600`, directory `0700`, atomic writes, `flock`-guarded) before the caller receives `approval-required` (`-32003`) with `approval_id`, `status: "pending"`, and the structured diff. Unknown write methods without a preview fail closed; preflight failures (missing object, duplicate id, invalid DSL, caller stale ETag, missing/invalid source) do not enter the queue.
- **Decision - structured diffs.** `detail::diffJson` emits deterministic `{path, op: add|replace|remove, before?, after?}` actions with sorted object keys and index-wise arrays (500-action cap). Card/deck/template/asset writes diff canonical JSON; deletes include card/deck/template/asset references; `authoring.compile` diffs each compiled `cards/<id>.json`; asset import/reimport previews include source hash, bytes, kind, and probed image info; simulation log/archive writes describe append targets. The preview helpers reuse the same validators as dispatch (`parseCard`/`parseDeck`/`parseTemplate`/`parseAssetPatch` moved into `internal.*`), `dsl::compileProjectInMemory` (new, no writes), and `api::Client::inspectAssetSource` (new, shared with import/reimport).
- **Decision - authorization and visibility.** `approval.list`/`approve`/`reject` require `admin`; `approval.get` is available to an admin or the submitting token. The diff is redacted for a submitting token that lacks `read`, so a write-only token cannot learn current project content. Raw params are stored only for execution and never appear in `approval.get`/`list` or the audit. The owner token is re-checked at approval time; if it was revoked, the entry becomes `failed` (`owner-revoked`) and nothing executes.
- **Decision - stale re-review.** The preview snapshots the target ETag, compile file-hash tree, or source hash, and the queued execution always uses the snapshot ETag (including a new optional `expectedEtag` on `api::Client::addEffect`). If the project changed, `approval.approve` returns `approval-stale` (`-32006`), refreshes the stored diff/snapshot/execution params, keeps the request `pending`, and requires a second approve. A caller-supplied stale `expectedEtag` is rejected at enqueue.
- **Decision - exactly-once decisions, at-most-once execution.** Only one transition leaves `pending`; repeated approve/reject returns `approval-decided` (`-32007`) with the recorded state. The service persists `executing` before dispatch, then `approved`/`failed`; on restart an interrupted `executing` entry becomes `failed` (`execution-interrupted`) and is never auto-retried. This is not a distributed transaction guarantee and is documented as such.
- **Decision - audit.** `AuditRecord` gains `approval_id` (empty for ordinary calls). Enqueue records `decision: "pending"`, `outcome: "pending"`; approve/reject record admin lines; execution/denial records the original requester and the executed method. Rejections record `denied`/`rejected`. The audit still never contains secrets or raw params.
- **Decision - dynamic writes and API refactors.** `check.run` requires `write` when `compile` is true (default), and `simulation.massSimulate`/`simulation.balance` require `write` when `logPath` is set, so a simulate-only token cannot write through a simulation method. `ServiceOptions` gains `maxPendingApprovals` (100) and `maxApprovalEntries` (200), exposed as CLI flags. `voyabon approval list|get|approve|reject` is the admin/agent-facing CLI; the AI Ops UI remains P5.5. Protocol version is 2 and service version 1.1.0 because queued writes now return an approval id instead of a rejection stub. `serviceManifest` lists approval methods separately from `api_methods` and adds `approval_states`.
- **Alternatives considered:** (a) execute queued writes blindly at approval - rejected, it approves content the reviewer never saw; (b) generic JSON Patch without preconditions - rejected, it cannot detect stale approvals; (c) store only diffs and reconstruct requests - rejected, reconstruction is unreliable; (d) in-memory queue - rejected, it loses pending work on restart; (e) expose `approval.list` to read tokens - rejected, queued writes are admin material; the owning agent can still poll its own `approval.get`.
- **Verification (2026-12-07):** `voyabon-service` 6, `voyabon-service-security` 11, `voyabon-service-approval` 15, and the `voyabon-service-cli` gate green. Full `ctest` 33/33 (301 GoogleTest cases + gates) green. New coverage: deterministic structured diffs, enqueue/preview/approve exactly once, rejection, owner/admin visibility and write-only diff redaction, stale refresh, compile preview/execution, asset import preview/execution, revoked owner, queue cap and malformed store, restart persistence, interrupted-execution recovery, dynamic write scopes, full write-method preview coverage, and the CLI list/approve/get flow. `clang-format` is unavailable in this environment; changed files were checked manually for 4-space/100-column style.
- **Status:** P5.2 complete. Phase 5 P5.3 (MCP over the service; scope re-baselined in EV-70) is next.

## EV-70 - 2026 research review and roadmap re-baseline (2026-12-07, post-v1.0 Phase 5)

- **Context:** Five research passes (MCP/remote MCP, AI code mode/agent tooling, 2D renderer tech, secure storage/crypto, engine/editor architecture) plus deep dives on MCP 2026-07-28, code-mode sandboxes, vault key isolation, Android Vulkan coverage, and the AI teaching/context problem. The goal was to compare the roadmap and implementation against current (late-2026) practice and make the resulting changes official.
- **Finding - MCP moved further than the plan assumed.** The current specification is `2026-07-28`: stateless core, no `initialize` handshake or `Mcp-Session-Id`, mandatory `server/discover`, per-request `_meta`, required `resultType`, `Mcp-Method`/`Mcp-Name` headers on Streamable HTTP, request-scoped SSE, `subscriptions/listen`, MRTR, and OAuth 2.1 authorization for remote HTTP. David Soria Parra (MCP co-creator) describes it as the largest change since launch and warns that hand-rolled servers face "a lot of uplift"; stateless MCP is deployable on ordinary HTTP infrastructure. Simon Willison reports that stateless MCP renewed his practical interest, while arguing MCP's core value is scoped access, isolated credentials, and audit. CIMD is the preferred client registration; DCR is deprecated but still common in the wild (53 of 60 public servers advertised DCR vs 26 CIMD in a November 2026 sample). The updated Tier 1 SDK lines include TypeScript/Python/Go/C# 2.x; C++ remains hand-rolled.
- **Decision - keep the legacy stdio path, add a modern local path.** The existing `2025-06-18` stdio server remains for compatibility. P5.3 adds a **dual-era** modern path: `server/discover`, per-request `_meta`, `resultType`, required headers, JSON/SSE, `Origin` validation, loopback bind, and deterministic `tools/list` with `ttlMs`/`cacheScope`. It is service-backed and maps `Authorization: Bearer` to existing project token scopes. This local token mapping is an implementation-specific auth extension, not a claim of OAuth conformance. A fully conformant external remote MCP with OAuth 2.1, Protected Resource Metadata, audience validation, and CIMD is **P5.7, deferred**, because it is materially larger and client/IdP adoption is mixed.
- **Decision - no one-to-one REST wrappers.** MCP tools stay workflow-oriented and curated. The sixteen existing tools remain stable for compatibility; new workflow tools are added only when an eval shows a clear gain. Resources and prompts are added for docs/schema/examples/skills (see EV-71). Progressive discovery/tool search is preferred over dumping every definition into context.
- **Finding - code mode is useful but is not a sandbox.** Cloudflare's server-side `search()`/`execute()` pattern and Anthropic's code-execution work show large token/accuracy gains; Stainless' eval favors generated, idiomatic SDKs with type checking and good errors. But the security boundary is the list of exposed functions, not the interpreter. LangChain's QuickJS-in-WASM work and Deno/Cloudflare/Firecracker sandboxes show the hardening ladder. P5.6 will use a generated SDK from `describe()`, server-side `search`/`execute`, and a `CodeRuntime` abstraction: first a capability-bound QuickJS prototype, with QuickJS-in-WASM/Wasmtime or a Deno subprocess as the hardening path. No ambient filesystem/network; every call is scoped, capped, and audited; writes still use the approval queue.
- **Finding - the Code workspace should not start with an embedded editor.** LSP is the durable integration point. P5.4 will ship a `voyabon lsp` stdio server for DSL diagnostics/hover/completion, external-editor integration, project tree, schema/API explorer, check/simulation controls, logs, and gate shortcuts. An embedded ImGui editor or webview-based editor is deferred until real demand appears.
- **Finding - renderer plan remains sound, with corrections.** SDL 3.4.22 is the current stable; ImGui's backend is `ImGui_ImplSDLGPU3_*` and `ImTextureID` is `SDL_GPUTexture*` (since 1.92.2); `SDL_shadercross` is Zlib-licensed with an offline CLI and SPIRV-Cross/DXIL dependencies. Godot 4.6 overhauled 2D batching (1.1x-7x GPU-bound), validating the batching-first plan. Android Vulkan coverage is better than the old "limited" wording: >85% of active phones support Vulkan, 81.5% support the 2025 Vulkan profile, >50% of new Unity games use Vulkan, and nearly 100% of Android 14+ devices provide Vulkan 1.1; feature-profile variance and low-end devices still justify a GLES3/bgfx decision at activation. SDL_GPU still has no WebGPU backend. The WSL probe found `/dev/dri/card0` + `renderD128` and Mesa Vulkan ICDs, but no `vulkaninfo`; an SDL_GPU device probe is still required.
- **Finding - vault crypto should be envelope encryption with per-object keys.** Filippo Valsorda's 2026 guidance favors XChaCha20-Poly1305 or XAES-256-GCM with large random nonces for local data, Argon2id for passphrases, and chunked AEAD for large objects. Plain AES-256-GCM with random 96-bit nonces has a message-count ceiling that is wrong for long-lived project keys. Per-object DEKs enable crypto-shredding; the KEK/DEK hierarchy makes rotation and recovery tractable. This WSL image has no TPM and no Secret Service keyring, so passphrase-unlocked service-held keys are the realistic default; TPM/keyring are optional where available. Same-user processes remain outside the guarantee.
- **Finding - architecture refinements, not a redesign.** The headless-model/command-stack/API-backed editor is aligned with industry practice (Godot per-scene undo, Unreal transactions, VS Code extension-host isolation). Add per-tick state checksums/divergence reports, per-document undo/compound commands, agent change sets as reviewable transactions, asset duplicate-ID/move-rename tests, balance confidence intervals/sample-size warnings, and a documented effect queue/ordering contract before triggered/continuous effects. Do not adopt ECS for the card core; the flat draw-list/duel model is appropriate. Do not turn AI Ops into an in-process chat panel; it is a control plane over sessions, tokens, approvals, skills, and audit.
- **Alternatives considered:** (a) jump straight to remote/internet MCP with OAuth - rejected for P5.3; too large and adoption-dependent; (b) rewrite the hand-rolled MCP server to modern-only - rejected; existing stdio clients would break; (c) make code mode the primary interface - rejected; MCP remains the compatibility adapter and code mode is optional; (d) keep AES-256-GCM as planned - rejected as the default; XChaCha20-Poly1305/XAES is safer for long-lived local keys; (e) rely on TPM/Secret Service for vault keys - rejected for WSL; passphrase default with optional platform backends; (f) build an embedded code editor now - rejected; LSP + external editor first.
- **Docs updated:** `documents/roadmap.md` (Phase 5 re-baseline, Phase 6 crypto, Phase 8 corrections, dependencies/risks), `AIHelper.md`, `documents/known-issues.md`, `documents/service-security.md`, `documents/mcp-conformance.md`, `documents/2d-renderer.md`, `documents/engine-design.md`, `README.md`, `documents/blueprint.md`, and this log. New: `documents/ai-context.md`, `AGENTS.md`, `llms.txt`.
- **Verification:** documentation-only change; no source, CMake, dependency, or format changes. `git diff --check` clean; links checked. The existing `ctest` result is unchanged.
- **Status:** accepted 2026-12-07; P5.1/P5.2 remain complete; P5.3 (MCP adapter modernization, local dual-era) is next.

## EV-71 - AI teaching/context layer: no fine-tuning (2026-12-07, post-v1.0 Phase 5)

- **Context:** The user asked how Voyabon can teach AI architecture, game design, and engineering through the API/MCP without fine-tuning or model training. The research converged on context engineering, progressive disclosure, workflow tools, just-in-time retrieval, structured feedback, and evaluation-driven iteration.
- **Decision - teaching layer, not training.** Fine-tuning is rejected as the primary mechanism: it is model-specific, stale, opaque, and cannot enforce correctness. The API is the curriculum, MCP resources/prompts/skills are the classroom, `check`/simulation/replay are the laboratory, and approvals/evals are the review. The hard rule is recorded: no fine-tuning/training/custom model as a dependency of the teaching layer without a separate EV and security/eval plan.
- **Decision - progressive disclosure.** Metadata first, then skill/doc body, then references/examples/schemas. Do not preload the project. This follows Agent Skills and Anthropic's context-engineering guidance; Chroma's context-rot research shows that more tokens can reduce accuracy.
- **Decision - surfaces.** (1) `describe()` manifest enriched with examples, invariants, scopes, and error remediation. (2) MCP resources for `voyabon://manifest`, schema, docs, examples, project objects, skills, and reports. (3) MCP prompts for author-card, tune-deck, debug-replay, review-change, explain-architecture, onboard-contributor. (4) Workflow tools, not one-to-one REST wrappers; concise/detailed responses; pagination/filtering/truncation; actionable errors. (5) Agent Skills via `skills/<name>/SKILL.md` under the open standard; scripts call the CLI/API. (6) Repository docs `AGENTS.md`, `llms.txt`, `AIHelper.md` for coding agents. (7) Eval suite with held-out tasks and metrics.
- **Decision - skills/resources do not grant authority.** `allowed-tools` is a hint; scopes, approvals, path policy, and audit remain authoritative. Skills are code-adjacent and must come from trusted sources. Resources/prompts are untrusted input; prompt injection must not change scopes or bypass approvals.
- **Alternatives considered:** (a) fine-tune a Voyabon model - rejected; (b) stuff all docs/schema/examples into the system prompt - rejected; context rot and maintenance; (c) RAG-only over docs - insufficient without tools/diagnostics; (d) unrestricted shell/CLI as the only interface - rejected; loses scoped access/audit; (e) a proprietary skill format - rejected; adopt the open `SKILL.md` standard; (f) automate self-modifying skills - rejected; changes require review.
- **Docs updated:** new `documents/ai-context.md`; `documents/roadmap.md` (P5.3/P5.5/P5.6 work items and exit criteria); `AIHelper.md`; `documents/known-issues.md` (Q-15); `documents/mcp-conformance.md` (resources/prompts plan); `documents/service-security.md` (resources/prompts are not authority); `README.md`; `documents/blueprint.md`; `AGENTS.md`; `llms.txt`.
- **Verification:** documentation-only change; no source/CMake changes. Links and paths checked; `git diff --check` clean.
- **Status:** accepted 2026-12-07; P5.3 adds the modern MCP/resource/prompt surface, P5.5 adds AI Ops/Skills and the eval harness, P5.6 adds code mode.

## EV-72 - Phase 6 vault cryptography and key isolation (2026-12-07, post-v1.0 planning)

- **Context:** The Phase 6 plan said "AES-256-GCM through a vetted library" without a key hierarchy, nonce discipline, passphrase KDF, recovery, or WSL-specific unlock story. Research (Filippo Valsorda's 2026 cryptographic guidance, libsodium secretstream, age v1, crypto-shredding practice, and a WSL probe) showed that the cipher choice and key hierarchy need to be explicit before implementation.
- **Decision - envelope encryption with per-object DEKs.** Master key (passphrase-derived or random, protected by an optional platform keystore) wraps a per-project KEK; the KEK wraps a random per-object DEK; the DEK encrypts the object. Per-object DEKs enable crypto-shredding by deleting the wrapped key. Key IDs and format versions are stored in the object header; rotation rewraps KEKs or re-encrypts objects as appropriate.
- **Decision - cipher and KDF.** Default to **XChaCha20-Poly1305** via libsodium `crypto_secretstream_xchacha20poly1305` for chunked, authenticated object encryption. Use **XAES-256-GCM** if AES is required; do not use plain AES-256-GCM with random 96-bit nonces for long-lived project keys. Derive passphrase keys with **Argon2id** (`m=64 MiB, t=2, p=1` interactive baseline; tune on target hardware), random 16-byte salt, and derive subkeys with HKDF. Use AAD binding project id, canonical object path, version/ETag, header version, and key id. Use SHA-256/HMAC for content hashes; do not use the existing FNV-1a for security decisions.
- **Decision - large objects and metadata.** Chunk with secretstream (or an age/Cobblestone-style format if seekability/interchange is needed), 64 KiB chunks, detect truncation/reorder/duplication. Cap header/KDF/chunk sizes. Paths, sizes, and timestamps still leak unless an encrypted manifest/opaque-id scheme is added; sealed mode is opt-in and plaintext remains the default.
- **Decision - unlock and isolation on WSL.** The current WSL image has no `/dev/tpm*` and no Secret Service keyring; `systemd-creds` exists but is host/user-scoped, not TPM-backed here. Default to a passphrase-unlocked key held only by the service process (`mlock`, zeroize, no core dumps, idle lock). Optional OS keyring/TPM on platforms that provide them; never rely on a `0600` key file as the only protection. Strong isolation requires a separate OS user/container; same-UID processes remain outside the guarantee.
- **Decision - recovery and deletion.** Print a one-time recovery code at project creation; support Shamir 2-of-3 for teams; document that losing all recovery material is permanent data loss. Deletion is crypto-shredding (destroy the per-object DEK or project KEK); overwriting is unreliable on SSDs/CoW filesystems, and backups may retain old ciphertext.
- **Alternatives considered:** (a) plain AES-256-GCM with one project key - rejected; nonce/message-count risk and no crypto-shredding; (b) OpenSSL/Botan/Tink - libsodium is smaller and provides XChaCha20-Poly1305, secretstream, Argon2id, memzero/mlock, and randombytes with an ISC license; (c) TPM-only - unavailable on WSL and not portable; (d) same-key-for-everything - rejected; no object-level deletion/rotation; (e) overwrite-based deletion - rejected; unreliable on modern storage.
- **Dependency:** libsodium becomes a planned pinned dependency (URL + SHA256 `URL_HASH`, ISC license, `LICENSES/`/`THIRD_PARTY_NOTICES.md`) when Phase 6 starts. No dependency is added by this documentation change.
- **Docs updated:** `documents/roadmap.md` (Phase 6), `documents/engine-design.md` (10.6), `documents/service-security.md` (vault boundary/limits), `AIHelper.md`, `documents/known-issues.md` (Q-12/Q-17), `README.md`, `documents/blueprint.md`.
- **Verification:** documentation-only change; no crypto code was written or benchmarked. Argon2id parameters must be tuned on the target hardware; test vectors/KATs and a header-parser fuzz target are required at implementation.
- **Status:** accepted 2026-12-07; Phase 6 remains planned and not implemented.

## EV-73 - P5.3 local dual-era MCP and Q-14 replay checksums (2026-12-07, post-v1.0 implementation)

- **Context:** P5.3 was re-baselined by EV-70 as a local modern `2026-07-28` surface alongside legacy stdio, not external remote MCP. Q-14 (per-tick checksums/divergence) was selected as the paired quality item because it directly feeds the `debug-replay` teaching prompt.
- **Decision - dual-era, service-hosted modern HTTP.** The existing `2025-06-18` stdio server remains and also answers the modern `server/discover` probe. The modern HTTP surface is opt-in via `voyabon-service --mcp-http HOST:PORT`: `POST /mcp`, loopback only, JSON responses, no sessions, no GET stream, no SSE/subscriptions, no MRTR/tasks. This keeps the legacy path byte-compatible and avoids a second process. External internet-facing MCP/OAuth remains P5.7.
- **Decision - authority through the service.** The HTTP layer uses the service's own public `service::Client` (`hello` + mapped service method) for every authenticated request, so token scopes, revocation, approval queue, path policy, and audit are not reimplemented. `Authorization: Bearer` is an implementation-specific local extension, not OAuth conformance. Queued writes return `approval_required` and do not mutate. `voyabon-service` privately links `voyabon-mcp` for the protocol core.
- **Decision - protocol details.** Modern requests require `_meta` (`protocolVersion`, `clientCapabilities`); results carry `resultType` and `serverInfo`. HTTP validates `MCP-Protocol-Version`, `Mcp-Method`, `Mcp-Name` (base64 sentinel supported), `Origin`, and `Host`; header/version errors use `-32020`/`-32022`; unknown methods 404; notifications 202; bodies are capped (1 MiB default, 16 KiB headers); no chunked bodies. Tools are scope-filtered (`read`/`write`/`simulate`); the modern schema omits the redundant `projectPath` (the HTTP server is project-bound), while legacy stdio keeps it. Lists are deterministic with `ttlMs`/`cacheScope` and offset cursors.
- **Decision - teaching surface.** Resources: `voyabon://manifest`, schema, docs, project summary/objects, examples, reports, and skills plumbing; project/docs reads require `read`. Prompts: `author-card`, `tune-deck`, `debug-replay`, `review-change`, `explain-architecture`, `onboard-contributor`; static, read-only, and never authority. Skills content/eval harness remain P5.5. Docs are installed under `share/doc/voyabon` for the `voyabon://docs` resources; `--mcp-docs-root`/`--mcp-examples` override.
- **Decision - Q-14 replay format v3.** `DuelState` gains a canonical FNV-1a checksum. Replay logs record `initial_checksum`, per-action `state_checksum`, checkpoint `state_checksum`, and `final_checksum`; v2 logs remain readable without checksums; v1 is still rejected. `seekTo` verifies v3 checksums. `verifyReplayChecksums` and `compareReplays` report the first stale/tampered/divergent tick with both states/actions. Surfaces: API `diagnoseReplay`, service `simulation.diagnoseReplay` (read/path-confined), CLI `replay-verify`/`replay-diff`, MCP `diagnose_replay`.
- **Alternatives considered:** (a) a separate `voyabon-mcp-http` gateway process - rejected; extra lifecycle and duplicated auth; (b) a full `handleRequest` refactor inside the service - rejected; the public service client preserves behavior with less risk; (c) SSE/subscriptions in P5.3 - deferred; JSON is a permitted transport choice and the teaching surface does not need live updates; (d) keeping `projectPath` in modern tools - rejected for the project-bound HTTP server; legacy compatibility is preserved; (e) version 3 checksums only in the aggregate - rejected; logs are the archival artifact and the divergence workflow needs per-tick data.
- **Dependency/docs:** `voyabon-service` → `voyabon-mcp` (private); no new third-party dependency; docs installed with the Runtime component. Updated `mcp-conformance.md`, `service-security.md`, `ai-context.md`, `fuzzing.md`, `known-issues.md`, `roadmap.md`, `AIHelper.md`, `README.md`, `llms.txt`, `verify-install.sh`.
- **Verification:** `voyabon-replay` (v2/v3/tamper/divergence), `voyabon-api`, `voyabon-mcp` (modern core/legacy), `voyabon-mcp-http` (raw HTTP, scopes, approvals, resources/prompts, Origin/headers), `voyabon-service` (`simulation.diagnoseReplay`), fuzz HTTP parser, MCP stdio determinism. Full `./verify.sh` is 34/34 ctest (330 GoogleTest cases); `verify-determinism.sh` is byte-identical for `validate`, `schema`, `run`, `check`, `simulate`, `balance`, `matchup`, `archive`, `replay`, `replay-verify`, and `replay-diff`; `verify-install.sh` checks the installed docs/examples and a live modern `server/discover` plus a docs resource read. ASan found a stack-use-after-return in the teaching-handler capture; it was fixed by moving capability flags into `BridgeContext` and ordering the bridge/server lifetimes. The full ASan+UBSan and TSan suites are green after the fix.
- **Status:** implemented 2026-12-07; P5.4 is next. External remote MCP/OAuth remains P5.7 (deferred).

## EV-74 - P5.4 Code workspace and `voyabon lsp` (2026-12-07, post-v1.0 implementation)

- **Context:** EV-70 decided that the Code workspace should start with external-editor integration and LSP, not an embedded editor. P5.4 needed a durable editor integration point for `cards/*.dsl`, a coder-facing workspace over the typed API, and consistent diagnostics between the CLI, GUI, and external editors.
- **Decision - LSP as a first-class module and CLI subcommand.** New `voyabon-lsp` static library (`src/lsp/`) links `voyabon-dsl`; `voyabon-cli` links it and exposes `voyabon lsp [--project PATH]`. The server speaks Content-Length framed JSON-RPC over stdio and supports `initialize`/`initialized`/`shutdown`/`exit`, full-sync `didOpen`/`didChange`/`didSave`/`didClose`, `textDocument/publishDiagnostics`, `textDocument/hover`, and `textDocument/completion`. The library is transport-free at its core (`Server::handle`) so the protocol is unit-testable without a subprocess; `runStdioServer` owns framing. stdout is protocol-only and diagnostics/logs go to stderr.
- **Decision - the compiler is the diagnostic authority.** Diagnostics call `dsl::compileCardSource` and `dsl::compileProjectInMemory`; no rule or message is duplicated in the LSP. A new read-only overload, `compileProjectInMemory(projectPath, sourceOverrides)`, replaces on-disk sources with unsaved buffers and includes new unsaved sources under `cards/`, so duplicate-id checks and cross-file context remain correct while typing. Compiler 1-based lines map to LSP 0-based lines with whole-line ranges; UTF-16 LSP positions are converted to UTF-8 byte offsets. File-level errors (missing required directives) use line 0.
- **Decision - project and URI resolution.** Explicit `--project` wins; otherwise initialization options (`projectPath`/`project`), `rootUri`, `rootPath`, `workspaceFolders[0]`, then the process cwd. `file://` URIs are percent-encoded/decoded; non-file URIs are ignored. Hover documents directives, effect types, `to`, and targets. Completion is context-aware: directives at line start, `damage|heal|draw` after `effect`, `to` after an amount, and `self|enemy` after `to`; comments suppress completion.
- **Decision - the Code workspace is a headless model plus a thin ImGui view.** `CodeWorkspace` owns the project tree (config, `cards/*.dsl|json`, `decks`, `templates`, non-`.cache` assets), saved-tree DSL diagnostics using the same LSP mapping, the `describe()` manifest and schema explorer, one background deterministic mass simulation with aggregate counts, a bounded activity log, and curated gate commands. It has no ImGui/SDL dependency, so the behavior is tested headless; the Code panel renders it with Files/Diagnostics/API/Run/Gates/Log tabs.
- **Decision - external editor, not an embedded editor.** The workspace launches a user-configured command (`VISUAL`, then `EDITOR`) with a shell-quoted path; `{}` is replaced by the path, otherwise it is appended. Launch uses a double-fork detached `/bin/sh -c` so terminal editors do not block the GUI. There is no embedded text editor or webview; that remains deferred until real demand appears (EV-70).
- **Decision - gate shortcuts copy commands; the GUI does not spawn builds.** Running `cmake --build build`/`./verify.sh` from inside the GUI can relink the running `voyabon-gui` (ETXTBSY on Linux) and long gates would block or destabilize the editor. The Gates tab therefore copies curated commands to the clipboard and leaves execution to the WSL terminal. Check and simulation controls run in-process; the Code workspace adds no mutation path.
- **Decision - workspace preset and focus.** The Code workspace shows Project + Code (not the card editor, diagnostics, console, Balance, or Replay panels). Switching to Code requests focus so the docked Code tab becomes active instead of leaving another central tab selected.
- **Alternatives considered:** (a) an embedded ImGui editor or webview - rejected/deferred by EV-70; (b) a separate `voyabon-lsp` executable - rejected; the library + CLI subcommand avoids another install target and keeps one binary path; (c) duplicating DSL parsing/rules in the LSP - rejected; compiler authority prevents drift; (d) running the editor with `std::system` - rejected; it blocks the GUI and holds the process; (e) applying incremental LSP changes - rejected for the first slice; full sync keeps the server small and correct; (f) running build gates in the GUI - rejected for relink/blocking reasons; clipboard shortcuts keep the workflow explicit.
- **Docs updated:** `documents/roadmap.md` (P5.4 removed; P5.5 next), `documents/known-issues.md` (Q-15 narrowed; tables/status), `AIHelper.md` (architecture, folder/core components, data flow, dependencies, commands, status/metadata), `README.md`, `llms.txt`, `documents/engine-design.md` (status, targets, test coverage, LSP reuse note), `documents/ai-context.md` (P5.4 status/rollout), `documents/blueprint.md` (status note), and this log. The MCP surface is unchanged.
- **Verification:** `ctest` is 37/37 (358 GoogleTest cases) green; ASan+UBSan and TSan are green; `verify-determinism.sh` is byte-identical for the existing CLI commands (`validate`, `schema`, `run`, `check`, `simulate`, `balance`, `matchup`, `archive`, `replay`, `replay-verify`, `replay-diff`), and `verify-install.sh` is green with the installed CLI/service/MCP/docs. New coverage: `voyabon-lsp` 13 cases (diagnostics/override/duplicate-id, hover, completion, URI round-trip, framing and malformed/oversized-frame rejection, lenient malformed positions, server lifecycle/initialize gate, hover/completion responses, shutdown/exit); `voyabon-lsp-stdio` drives the real `voyabon lsp` CLI through initialize/didOpen/hover/completion/shutdown/exit and checks compiler diagnostics; `voyabon-code-workspace` 9 cases (tree/filter/selection, diagnostics, API/schema, background simulation, check/log bounds, editor helpers, gate list); `voyabon-gui-shell` +1 and `voyabon-gui-interaction` +1 cover the Code preset and the real panel refresh callback. The LSP is not part of the CLI output-determinism contract. `clang-format` is unavailable; new files were checked manually for 4-space/100-column style; `git diff --check` is clean.
- **Status:** P5.4 complete 2026-12-07; P5.5 skills/evals delivered in EV-75; the AI Ops panel remains. External remote MCP/OAuth remains P5.7 (deferred).

## EV-75 - P5.5 Agent Skills and transcript evals (2026-12-07, post-v1.0 implementation)

- **Context:** EV-71/EV-70 decided that agents should learn Voyabon through resources, prompts, skills, diagnostics, and evals rather than fine-tuning. P5.5 needed a shipped skills surface that works for both stdio and service-hosted MCP, a deterministic way to regress tool/skill descriptions, and an honest held-out gate. The AI Ops panel was explicitly left for a later slice.
- **Decision - a small skills library instead of MCP-only parsing.** New `voyabon-skills` static library (`src/skills/`) owns frontmatter parsing, validation, reference discovery, and root precedence. `skills/<name>/SKILL.md` uses the open Agent Skills shape: required `name`/`description`, optional `license`, `compatibility`, `allowed-tools`, body instructions, and optional `references/*.md`. The frontmatter name must match the directory; names are lowercase kebab-case; file/reference sizes and counts are capped; reference reads are contained. No YAML dependency: the parser supports simple scalars, quoted values, `|`/`>` block scalars, bracketed/comma tool lists, and ignores nested metadata.
- **Decision - precedence and overrides.** Roots are searched project > docs > cwd > installed, first root wins, so a project can override a shipped skill. `--skills-root` selects one explicit root (MCP and CLI). The installed root is `<exe-dir>/../share/doc/voyabon/skills`; skills and the eval suite are installed under `share/doc/voyabon`. Duplicate names in later roots are skipped before parsing, so a shadowed malformed copy does not break the catalog.
- **Decision - five shipped skills.** `card-design` (cost/effect budgets, DSL constraints, baseline cards), `deck-tuning` (curve/redundancy, balance/matchup report fields, sample size), `replay-debugging` (checksum verify, tick seek, first divergence, regression test), `project-conventions` (layout, C++/JSON/DSL rules, gates, one mutation path), and `architecture-review` (module boundaries, invariants, security, review checklist). Each has one reference note to exercise progressive disclosure. They are instructions, not authority; `allowed-tools` is a hint and scopes/approvals remain authoritative.
- **Decision - MCP and CLI discovery.** `list_skills` returns metadata only; `get_skill` returns the body and reference links. Both are read-only tools in the curated catalog (19 total) and appear on both legacy stdio and modern HTTP; the modern metadata transform strips the bound `projectPath`. Modern `resources/list` includes concrete `voyabon://skills/<name>` resources; templates serve the body and `voyabon://skills/<name>/references/<file>`. `voyabon skills list|get|validate [--root PATH] [--project PATH]` is the CLI/CI adapter.
- **Decision - evals are transcript-based and deterministic.** New `voyabon-eval` library (`src/eval/`) and `voyabon eval list|run` CLI. A suite (`evals/<name>.json`, format version 1) declares tasks with `id`, `prompt`, optional `skill`, `held_out`, allowed/required tools, turn/token budgets, and `expect_check_pass` (true/false/null). A transcript records `task`, `model`, `tokens`, `turns`, `calls` (`tool`, `arguments`, optional `result`), and the final `check`; `evals/transcripts/` holds one file per task. The harness validates arguments against the MCP input schemas (using the modern shape, with `projectPath` stripped but still allowed), checks unknown/disallowed tools, required-tool coverage, check pass/fail, budgets (missing token data fails a token-bounded task), and skill presence. Held-out totals are reported separately and gate the exit code. It never executes tools or mutates project state.
- **Decision - fixture status is explicit.** The shipped transcripts are hand-authored fixtures that validate the harness, schema, and gate; they are not a claim about model quality. Replace them with recorded model transcripts as they become available, keeping held-out tasks out of tuning. The suite covers the five skills (two held out) and installs with the runtime docs.
- **Alternatives considered:** (a) a YAML dependency for frontmatter - rejected; the standard subset is small and a dependency needs a pin/license/security review; (b) parsing SKILL.md only inside MCP - rejected; the CLI, service, and eval harness need the same validated catalog; (c) live model calls in the eval gate - rejected; nondeterministic, costly, and not replayable; (d) counting held-out tasks in the visible pass rate - rejected; it hides overfitting; (e) allowing references to escape the skill directory - rejected; containment and caps are part of the trust boundary; (f) putting skills under `documents/` only - rejected; the open standard uses a top-level `skills/` directory and the installed docs root already hosts it.
- **Docs updated:** `documents/roadmap.md` (P5.5 split: skills/evals delivered, AI Ops panel remains), `documents/known-issues.md` (Q-15 narrowed; counts), `AIHelper.md` (status, modules, commands, decisions, metadata), `README.md`, `llms.txt`, `AGENTS.md` (skills/evals docs map), `documents/engine-design.md` (targets, teaching layer, test coverage), `documents/ai-context.md` (skills/evals sections, rollout), `documents/mcp-conformance.md` (resources/tool count), `documents/service-security.md` (skill resource containment), `documents/blueprint.md` (status note), `verify-install.sh`, and this log.
- **Verification:** `ctest` is 40/40 (377 GoogleTest cases) green; ASan+UBSan and TSan are green; `verify-determinism.sh` is byte-identical for the existing CLI commands, and `verify-install.sh` is green with the installed CLI/service/MCP/skills/evals (including a live `voyabon://skills/card-design` read and `list_skills`). New coverage: `voyabon-skills` 8 cases (shipped catalog, metadata/references, missing/mismatched frontmatter, first-root-wins, traversal, size caps, block descriptions/tool lists); `voyabon-eval` 9 cases (schema subset, disallowed/unknown tools, required tools, check expectation, budgets/missing token data, held-out gate, duplicate ids, shipped baseline); `voyabon-skills-eval` drives the real CLI through `skills validate|get` and `eval run`; `voyabon-mcp` +1 (legacy list/get/error and tools/list) and `voyabon-mcp-http` +1 (skill resources, reference read, list/get, missing skill). `clang-format` is unavailable; new files were checked manually for 4-space/100-column style; `git diff --check` is clean.
- **Status:** implemented 2026-12-07; P5.5 skills/evals complete. The AI Ops panel and P5.6 code mode remain.

## EV-76 - P5.5 AI Ops control-plane panel (2026-12-07, post-v1.0 implementation)

- **Context:** EV-75 completed Agent Skills and the transcript eval harness but left the AI Ops panel. EV-70/EV-71 explicitly rejected an in-process chat panel: AI Ops is a control plane over sessions/clients, token scopes, audit, approvals, diffs, skills, and code-mode status, and it must not execute agent code in the UI process. The service, approval queue, skills catalog, and eval harness were already implemented, so the remaining work was a headless model, a real panel, and tests.
- **Decision - headless `AiOpsConsole`, thin ImGui panel.** New `src/gui/src/ai_ops.*` owns connection state, service metadata, approval list/detail/decisions, the audit tail, the skills catalog/references, and eval suite discovery/reports. It has no ImGui/SDL dependency and is tested against a real in-process `voyabon-service`. The AI Ops panel renders the model in Overview/Approvals/Audit/Skills/Evals tabs and performs no direct project mutation.
- **Decision - token handling and authority.** The panel connects with a token typed into a password field or copied from `VOYABON_TOKEN`; the token is used once for `service.hello`, cleared on success, never persisted, and never rendered. `approval.list|get|approve|reject` use the connected token's scopes; a non-admin token sees an explicit explanation instead of a queue. Token creation/revocation remains in `voyabon token`; the panel is not a second token-administration surface. The service remains the authority for scopes, approvals, audit, and exactly-once decisions.
- **Decision - diff review and stale re-review.** Approval details show only the service's public view (target/operation, summary, actions, compile file list with nested file diffs, decision/result/error, params hash) and never raw write params. `approve` on a stale preview returns the service's `approval-stale` error, replaces the detail with the refreshed diff, and sets a re-review warning; the next approve executes the reviewed snapshot. Reject records an optional reason.
- **Decision - audit and local artifacts.** The audit tab reads the project's append-only `audit.jsonl` tail (bounded to 200 records) read-only, filters by method/client/token/decision, and skips malformed lines with a visible warning. Skills use the same `skills::Catalog` and precedence as MCP/CLI; references stay contained. Eval discovery checks the project/ancestor/cwd/installed `evals/` roots, and running a suite calls `eval::evaluate` with the same schemas/budgets/held-out gate as `voyabon eval`; it makes no live model calls.
- **Decision - explicit non-claims.** Code mode is shown as not implemented (P5.6), external remote MCP/OAuth as deferred (P5.7), and the panel states that it does not chat, embed a model, execute agent code, display secrets, or add another mutation path. The service does not expose a live connected-client list, so the panel shows the status counters plus client names from audit rather than inventing one.
- **Alternatives considered:** (a) an in-process agent chat panel - rejected by EV-70/EV-71; wrong trust boundary and duplicates the MCP/API; (b) a separate AI Ops process - rejected; the GUI already links the same libraries and the panel is a thin client; (c) reading `TokenStore` to list/revoke tokens - rejected; it would expose secrets/admin outside the service boundary; (d) embedding a second audit/approval implementation - rejected; the panel uses `service::Client`; (e) raw approval params in the diff - rejected; the public view is the review contract; (f) running evals asynchronously in a new thread - deferred; local suites are small and synchronous keeps determinism and lifetime simple.
- **Dependency/build:** no new third-party dependency. `voyabon-gui` now links the existing `voyabon-service`, `voyabon-skills`, and `voyabon-eval` libraries; test targets that compile `viewport.cpp`/`render.cpp` link the same. CMake target counts are unchanged.
- **Docs updated:** `documents/roadmap.md` (P5.5 complete, P5.6 next), `documents/known-issues.md` (Q-15 closed; status/history), `documents/AIWorkflow.md` (this entry), `AIHelper.md` (status, components, data flow, dependencies, decisions, metadata), `README.md`, `llms.txt`, `documents/ai-context.md` (rollout), `documents/engine-design.md` (status, editor/test sections), `documents/service-security.md` (AI Ops boundary), and `documents/blueprint.md` (status note).
- **Verification:** `ctest` is 41/41 (386 GoogleTest cases) green, including the new `voyabon-ai-ops` (7 cases: connection/status/scopes and token clearing, service-backed approval approve/reject, stale re-review, non-admin explanation, bounded audit parsing, skill/reference containment, eval discovery and held-out failure) and `voyabon-gui-interaction` +2 (AI Ops panel lazy-loads skills/eval suites without a service, and every connected tab draws real service data). ASan+UBSan and TSan gates are green; `verify-determinism.sh` is byte-identical for the existing CLI commands; `verify-install.sh` is green. `clang-format` is unavailable; new files were checked manually for 4-space/100-column style, and `git diff --check` is clean.
- **Status:** implemented 2026-12-07; P5.5 complete. P5.6 server-side code mode is next; external remote MCP/OAuth remains P5.7 (deferred).

## EV-77 - P5.6 server-side code mode (2026-12-07, post-v1.0 implementation)

- **Context:** EV-70 chose server-side code mode with a generated SDK, capability-bound runtime, and scopes/approvals/audit inside every host function. P5.1-P5.5 delivered the authenticated service, approval queue, local modern MCP surface, Agent Skills, eval harness, and AI Ops panel. The remaining work was the runtime/SDK/search slice and its service/MCP/CLI adapters.
- **Decision - new `voyabon-code` module and `CodeRuntime` boundary.** `src/code` generates a JavaScript SDK prelude and TypeScript declarations from `api::Client::describe()`, provides deterministic manifest/schema/docs search, and owns the runtime interface. The first implementation is QuickJS-ng v0.18.0 (MIT) compiled from pinned sources; `voyabon-quickjs` is a third-party static library, `voyabon-code` is the first-party module. A fresh JSRuntime/JSContext is created per run. A WASM/Wasmtime or Deno subprocess can replace the runtime later without changing the service, SDK, or tests.
- **Decision - capability-bound execution, not a sandbox.** The context has JavaScript built-ins plus one injected `__voyabon_host(method, paramsJson)` bridge. There is no std/os module loader, filesystem, network, process, timer, or dynamic import path; `JS_SetCanBlock(false)` disables blocking atomics. Caps: 64 KiB script, 32 calls default (hard 256), 1 s default timeout (hard 5 s, plus a 20 M-interrupt step ceiling), 16 MiB memory (hard 64 MiB), 512 KiB stack, 128 KiB output (hard 1 MiB), 1 MiB host result, and 1 MiB results per doc file. The SDK validates parameter names/types locally; the service remains authoritative for required fields and semantics.
- **Decision - service methods `code.search` and `code.execute`.** `code.search` (read scope) searches the API manifest, `$defs` schemas, the whole service method surface (approval/service/code included for discovery), and contained Markdown docs (`mcpDocsRoot`); results are deterministic, scored, capped, and sorted. `code.execute` has no static scope because the script decides the operations: each host call re-enters the service dispatch table, checks that method's scopes, applies dynamic write checks, and routes queue-mode writes through the existing preview/enqueue/approve path. `service.*`, `approval.*`, and `code.*` are not callable from a script. Every nested call appends an audit record with its actual method, required scopes (including dynamic `write`), decision/outcome, error code, params hash, and approval id.
- **Decision - exposure.** The standalone legacy stdio MCP server keeps its 19 tools and does not expose `execute` (it has no token scopes or approval queue). The service-hosted modern `2026-07-28` MCP surface adds `search` and `execute` (21 tools on that surface), and both map to the service methods. The CLI adds `voyabon code search|sdk|run`: search/sdk are local and deterministic; run requires `--token`/`VOYABON_TOKEN` and a running service.
- **Alternatives considered:** (a) expose code mode on legacy stdio - rejected; no scope/approval authority there; (b) implement the service surface as a second mutation path - rejected; host calls use `detail::dispatch` and the existing approval queue; (c) make the interpreter the boundary - rejected; the exposed function list and the service are the boundary; (d) allow `approval.*`/`service.*`/recursive `code.execute` - rejected; administration must stay outside the script; (e) execute queue-mode writes directly - rejected; they are previewed and enqueued for human approval; (f) add Wasmtime/Deno now - deferred to the hardening path; QuickJS-ng is the smaller prototype.
- **Dependency/build:** QuickJS-ng v0.18.0 is pinned by URL + SHA256 (`28bcd89a...`) and compiled from `quickjs.c`, `libregexp.c`, `libunicode.c`, and `dtoa.c` to avoid upstream's global CMake definitions. `LICENSES/quickjs-ng.txt` and `THIRD_PARTY_NOTICES.md` were updated in the same change. Service protocol stays 2; service version is 1.3.0 and the service-hosted modern MCP server version is 1.2.0 (stdio remains 1.1.0). No other dependency changed.
- **Docs updated:** `documents/roadmap.md` (P5.6 complete, Phase 5 complete, QuickJS pin/hardening note, risk row), `documents/known-issues.md` (status/history, new limitations), `documents/AIWorkflow.md` (this entry), `AIHelper.md` (status, module/folder/components/data flow/dependencies/libraries/commands/decisions/metadata), `README.md`, `llms.txt`, `AGENTS.md`, `documents/ai-context.md` (rollout/security), `documents/mcp-conformance.md` (service tool count and code-mode tools), `documents/service-security.md` (code-mode boundary), `documents/engine-design.md` (status/targets), `documents/blueprint.md` (status note), and `THIRD_PARTY_NOTICES.md`.
- **Verification:** `ctest` is 44/44 (414 GoogleTest cases) green. New coverage: `voyabon-code` 18 cases (SDK/types from `describe()`, deterministic search over methods/schemas/docs, docs containment, JSON results, host routing, local arg validation, service-error propagation/catch, no ambient capabilities, call/time/memory/output/script-size caps, determinism); `voyabon-service-code` 9 cases (manifest/docs search, read-only execution, scope denial with audit and no mutation, queued write plus admin approval/execution, auto-approved write, simulate-scope enforcement, call caps and service-method denial, timeout/output caps, manifest/SDK separation); `voyabon-mcp-http` +1 (search/execute tools, denial, recursive-call refusal) and scope-filter updates; `voyabon-code-cli` drives the real `code sdk|search` adapters for deterministic output and docs discovery; cross-build determinism now compares `code sdk` and `code search` between `-O0` and `-O2`. ASan+UBSan and TSan gates are green; `verify-determinism.sh` and `verify-install.sh` remain green. `clang-format` is unavailable; new files were checked manually for 4-space/100-column style, and `git diff --check` is clean.
- **Status:** implemented 2026-12-07; P5.6 and Phase 5 are complete. External remote MCP/OAuth remains P5.7 (deferred); the Phase 6 vault and Phase 8 renderer remain planned.

## EV-78 - Q-18 balance certainty and Q-19 ID robustness (2026-12-07, post-v1.0 quality items)

- **Context:** EV-70 listed balance confidence intervals/sample-size warnings and asset duplicate-ID/move-rename/index work as small Phase 5 quality items. Q-18/Q-19 were the last open Phase 5 items after P5.6. Balance reports were deterministic point estimates that could look more certain than the sample justified, and project ids could be duplicated or references broken by copy/move/rename without a project-wide diagnostic.
- **Decision - Q-18 integer Wilson intervals.** `BalanceReport` format version is 2. Each `PlayerBalance` gains `win_rate_milli`, `win_rate_low_milli`, `win_rate_high_milli` (Wilson score interval, z=1.96, 950 permille confidence), and `low_sample`. The report gains `win_rate_confidence_permille` and a `warnings` array with `low_sample_size` below `kMinReliableBalanceMatches` (400 matches, roughly +/-5% at 95%). The calculation uses a hand-rolled integer square root and `unsigned __int128` intermediates, not floating point, so reports stay byte-identical. Version 1 reports are still readable and are upgraded on read by recomputing intervals from the stored win/match counts.
- **Decision - Q-18 one-card sensitivity is opt-in and leave-one-out.** `runCardSensitivity` runs one unchanged baseline plus one variant per (card, deck) pair, removing a single copy of the card from that deck and rerunning the same match budget. It reports baseline/variant matches, wins, rates, and an integer delta, with low-sample flags. Caps are 64 selected cards and 100,000 total variant matches, checked before simulation. `cardIds` empty selects every card used by a deck. Seeds change with deck contents, so the result is a deterministic paired experiment, not a causal proof; the docs say so. Sensitivity is a separate report/command rather than part of every balance run because it multiplies runtime by the number of variants.
- **Decision - Q-19 tolerant project-wide ID index.** `api::Client::projectIndex` scans raw project files instead of requiring a valid loader session, so duplicate ids and broken references can be inspected before repair. It indexes cards/decks/assets (recursive `*.meta.json`, skipping `.cache`)/templates, reports duplicate ids per kind with all files, and collects card `visual.art`/`visual.template`/override asset+font, deck `cards[].card`, template layer asset/font, and `duel.json` `deck_ids` references with a resolved flag. Malformed files become structured `errors`, not a failed scan; `ok()` is false when any duplicate, unresolved reference, or error exists. Files are reported project-relative and deterministically sorted. The scan never mutates state.
- **Decision - adapters and coverage.** New CLI `voyabon index <project>` (exit 1 on findings) and `voyabon sensitivity <project> --matches N [--jobs J] [--cards a,b]`; service methods `project.index` (read) and `simulation.sensitivity` (simulate); `describe()` and the service manifest include both. Tests cover Wilson values at 3 and 400 matches, warning boundaries, sensitivity determinism/explicit selection/bounds, duplicate card/template/asset ids, unresolved references, malformed files, and card/deck/template/asset-sidecar renames (references survive because ids, not filenames, are authoritative). CLI determinism and cross-build determinism now include `index` and `sensitivity`.
- **Alternatives considered:** (a) floating-point Wilson bounds - rejected; compiler/libm differences could break byte identity; integer arithmetic is exact enough at permille resolution; (b) running sensitivity inside every balance report - rejected; the runtime multiplies by variants and most callers only need the aggregate; (c) presenting sensitivity as causal - rejected; removing a card changes deck hashes/seeds and is a paired experiment, not proof; (d) requiring a valid project for the index - rejected; the index exists to diagnose invalid projects; (e) a cached/persisted index file - rejected; staleness and another write path for little gain; (f) adding duplicate detection only at write time - rejected; copy/move/rename bypasses the API and must be detectable by a scan; (g) a new dependency - rejected; no new third-party code is needed.
- **Docs updated:** `documents/known-issues.md` (Q-18/Q-19 closed, counts, remaining order), `documents/roadmap.md` (quality items removed, status), `documents/AIWorkflow.md` (this entry), `AIHelper.md` (status, API/balance components, data flow, commands, metadata, stale "planned" code-mode/teaching wording), `README.md`, `llms.txt`, `documents/ai-context.md` (balance fields/sensitivity), `documents/engine-design.md` (status, test counts, design/balance section, determinism list), and the CLI/API/service tests/gates.
- **Verification:** `ctest` is 44/44 (418 GoogleTest cases) green; `voyabon-api` +2, `voyabon-balance` +2, and service assertions cover `project.index`/`simulation.sensitivity`; CLI determinism and cross-build determinism compare `index` and `sensitivity` byte-for-byte. ASan+UBSan and TSan, `verify-determinism.sh`, and `verify-install.sh` are green. `clang-format` is unavailable; changed files were checked manually for 4-space/100-column style, and `git diff --check` is clean.
- **Status:** implemented 2026-12-07; Q-18/Q-19 complete. The next major phase is Phase 6 (secure vault); P5.7 external remote MCP/OAuth, Q-08 cross-architecture determinism, Q-20 code-mode hardening, and Phase 8 remain planned/deferred.

## EV-79 - Phase 6 vault foundation and libsodium pin (2026-12-08, post-v1.0 implementation)

- **Context:** Phase 6 (secure object store/sealed projects) was the next major phase after Phase 5 and Q-18/Q-19. EV-72 defined envelope encryption with a master key -> project KEK -> per-object DEK, XChaCha20-Poly1305 secretstream, Argon2id, AAD-bound headers, and crypto-shredding. The first slice needed a reviewed crypto boundary before any storage/service integration.
- **Decision - new `voyabon-vault` module.** `src/vault/` is a static library depending only on `voyabon-core` and libsodium. It owns the crypto boundary and deliberately does not read/write project files: no `voyabon-service`, API, CLI, or sealed-project changes yet. `MasterKey` and `ProjectKey` are move-only, non-copyable, zeroized on destruction/reset, and hold a 16-byte public key id derived from BLAKE2b of the key material; `WrappedKey` carries a nonce plus XChaCha20-Poly1305 ciphertext and is safe to store.
- **Decision - key hierarchy and AAD.** `deriveMasterKeyWithSalt` uses Argon2id (`crypto_pwhash_ALG_ARGON2ID13`, 64 MiB / t=2 / p=1 default) with a 16-byte salt; empty passphrases and out-of-range KDF parameters are rejected. `wrapProjectKey` binds `master id || project key id || project id` into the AEAD AAD, so the wrong master, project, or a tampered key id fails unwrap. Object headers bind project id, canonical object path, object version, project key id, stream header, plaintext size, and chunk size through the DEK-wrapping AAD.
- **Decision - object format.** Sealed bytes are `header || secretstream chunks`: a versioned binary header (magic `VYBV`, version 1, algorithm 1) with big-endian fields, the wrapped per-object DEK, and the 24-byte secretstream header; payload chunks are 64 KiB with a required final tag. `openObject` verifies the context, key id, DEK authentication, every stream tag, chunk order, absence of trailing data, final tag, and exact plaintext size. Empty objects are represented by one final empty chunk. Caps: 4 GiB plaintext, 4 KiB context strings, fixed chunk size.
- **Decision - crypto-shredding.** `reset()` zeroes the key and invalidates it; `openObject`/`unwrapProjectKey` reject invalid keys. Per-object DEKs live only inside the header envelope, so destroying the project KEK makes all its objects unrecoverable; deleting a per-object envelope is the planned object-level shred.
- **Decision - libsodium pin/build.** libsodium 1.0.22 (released 2026-04-09) is pinned by URL and SHA256 `adbdd8f16149e81ac6078a03aca6fc03b592b89ef7b5ed83841c086191be3349`. Upstream ships an autotools tarball but no CMake build, so configure downloads it via `FetchContent_Populate` and builds a private static library with `ExternalProject_Add` (`--disable-shared --enable-static --with-pic`, local prefix under the build dir); sanitizer flags do not instrument third-party code. `LICENSES/libsodium.txt` and `THIRD_PARTY_NOTICES.md` were updated, and `verify-install.sh` checks the installed license.
- **Alternatives considered:** (a) compile libsodium sources directly - rejected; it needs an autotools-generated config and would be fragile; (b) use a third-party CMake port - rejected; extra supply-chain surface; (c) use OpenSSL/sodium alternatives - rejected; EV-72 chose libsodium's secretstream/Argon2id profile; (d) integrate storage/service in the same change - rejected; the crypto boundary should be reviewed and tested before it holds real object paths; (e) random key ids - rejected after testing; deterministic ids from key material make re-derivation/wrap AAD stable and let unwrap verify the id; (f) AES-GCM instead of secretstream - rejected for long-lived keys/nonce safety (EV-72).
- **Dependency/build:** new `voyabon-vault` static library and `voyabon-vault` test target (9 cases). CMake target count is now seventeen modules / nineteen production targets; tests are 45 ctest / 427 GoogleTest cases. `voyabon-vault` links the private libsodium archive; no installed runtime binary links it yet, so package contents are unchanged except the license/notices/docs.
- **Docs updated:** `documents/roadmap.md` (Phase 6 status/work items/dependency), `documents/known-issues.md` (Q-12/Q-17 partially addressed, status, counts), `documents/AIWorkflow.md` (this entry), `AIHelper.md` (architecture, module/folder/components, dependency graph, libraries, status, decisions, targets, metadata), `README.md`, `llms.txt`, `documents/engine-design.md` (status, targets, tests, secure-object-store section), `THIRD_PARTY_NOTICES.md`, `LICENSES/libsodium.txt`, and `verify-install.sh`.
- **Verification:** `voyabon-vault` 9 cases: Argon2id stability/salt binding, master/project context and tamper binding for KEK wrap, empty and 200 KB multi-chunk round-trips, wrong key/path/version rejection, header/stream tamper detection, chunk reordering, truncation/trailing data, unsupported version/algorithm, KDF bounds, and crypto-shredding by key reset. Full `ctest` is 45/45 (427 GoogleTest cases); ASan+UBSan and TSan, cross-build determinism, and `verify-install.sh` are green. `clang-format` is unavailable; new files were checked manually for 4-space/100-column style, and `git diff --check` is clean.
- **Status:** implemented 2026-12-08; Phase 6 foundation complete. Next Phase 6 slices: project-key envelope persistence/unlock, encrypted object file I/O (`0600`/`0700`, atomic writes), service integration and sealed-project opt-in, recovery/rotation, text projection/diff, and path/fuzz tests.

## EV-80 - Phase 6 vault key-envelope persistence and sealed-object files (2026-12-08, post-v1.0 implementation)

- **Context:** EV-79 delivered the `voyabon-vault` crypto boundary (Argon2id master keys, project-KEK wrapping, per-object DEKs, secretstream object sealing, context-bound headers, crypto-shredding) but deliberately no persistence. Phase 6 could not be used for real projects until a key envelope could be stored/unlocked and sealed objects could be written safely. This slice adds those persistence primitives; service integration and sealed-project opt-in remain future work.
- **Decision - canonical key-envelope JSON.** `KeyEnvelope` persists `format_version`, `project_id`, `source`, Argon2id `salt`/`kdf` parameters, the derived `master_key_id`, and the wrapped project KEK (`key_id`, `nonce`, `ciphertext`) as canonical 2-space JSON with 0x-prefixed lowercase hex. `KeyEnvelope::toJSON`/`fromJSON` validate every field, reject newer versions (`unsupported-version`) and unknown sources (`unsupported-source`), and keep binary key material wrapped. `createKeyEnvelope` derives a fresh master key from a passphrase (fresh salt), generates a project key, and wraps it; `unlockProjectKey` re-derives, verifies the master-key id, and unwraps with the project id bound into the AAD. Wrong passphrases, modified project ids, and tampered ciphertext fail as `authentication-failed`.
- **Decision - private atomic storage.** `ensurePrivateDirectory` creates missing path components with 0700 permissions but deliberately leaves existing directories unchanged: chmod-ing an arbitrary caller-supplied parent such as `/tmp` would be unsafe. Files are written to a `mkstemp` temporary in the target directory, forced to 0600, `fsync`-ed, atomically `rename`-d over the target, and followed by a best-effort directory `fsync` (some WSL/9p/network filesystems reject it). Reads use `O_NOFOLLOW`, require a regular file, enforce a byte cap, detect short reads, and return structured `not-found`/`read-error`/`too-large` errors with `file` context.
- **Decision - sealed-object file helpers.** `writeSealedObject` seals in memory then atomically writes the self-contained `header || stream` bytes; `readSealedObject` reads with a caller-supplied cap (default `kMaxSealedObjectBytes`, the crypto format maximum) and opens with the same context. No plaintext or additional file wrapper is written. Key-envelope reads are capped at 64 KiB; sealed-object reads default to the 4 GiB plaintext cap plus chunk/header overhead, so services should pass their own policy cap.
- **Decision - fuzzing and tests.** The deterministic mutation gate gains two targets: `KeyEnvelope::fromJSON` over mutated envelope JSON and `openObject` over mutated sealed bytes; the latter asserts that any successful open returns the original plaintext. The vault suite grows from 9 to 15 cases (envelope round-trip/unlock/wrong passphrase/project/tamper, malformed fields, private directory creation, key-envelope files, sealed-object files, invalid targets) and the fuzz suite from 7 to 9.
- **Alternatives considered:** (a) a binary envelope format - rejected; JSON matches the project's machine-readable files and the fields are non-secret or ciphertext; (b) chmod-ing existing parent directories - rejected as unsafe for caller paths; (c) verifying existing directory modes and failing - deferred; WSL/9p permission reporting is unreliable, and the file itself is still 0600; (d) streaming file encryption - deferred; whole-file helpers match the existing in-memory crypto API, with policy caps for untrusted input; (e) storing the master key or a recovery code in this slice - rejected; that is the separate service/recovery work; (f) service integration now - rejected; persistence must be reviewed and tested first; (g) random/service-held master-key source - deferred to a future envelope source/version.
- **Docs updated:** `documents/roadmap.md` (Phase 6 status/work items), `documents/known-issues.md` (Q-12/Q-17 progress, counts, remaining order), `documents/AIWorkflow.md` (this entry), `AIHelper.md` (status, module/component/data flow, decisions, metadata), `README.md`, `llms.txt`, and `documents/engine-design.md` (status, test counts, vault section).
- **Verification:** `voyabon-vault` is 15 cases and `voyabon-fuzz` is 9 cases; full `ctest` is 45/45 (435 GoogleTest cases) green. ASan+UBSan and TSan, cross-build determinism, and `verify-install.sh` are green. `clang-format` is unavailable; new/changed files were checked manually for 4-space/100-column style, and `git diff --check` is clean.
- **Status:** implemented 2026-12-08. Phase 6 now has crypto plus persistence primitives. Next: service-held key/object APIs, sealed-project opt-in and migration, recovery/rotation, code-like text projection and semantic diff/export, metadata-leakage policy, and path/security coverage.

## EV-81 - Unscheduled gap register and consented dataset assessment (2026-12-08, documentation)

- **Context:** The user asked for research on highly requested engine features, semantic/RAG search, and a late-stage consented gameplay dataset pipeline, then asked to reflect the findings in the roadmap and other docs without expanding the must-haves. The engine is still mid-build: Phase 6 integration is the current phase and the Phase 8 runtime is the next tier, still deferred. If turned into scheduled work, the research list would delay the card product and duplicate Phase 8.
- **Decision - record gaps, do not schedule them.** New [`gap-register.md`](gap-register.md) lists only gaps **not already planned** by the roadmap, with impact/effort, evidence, and dispositions. Phase 6/7/8/P5.7 items are explicitly excluded to avoid double-counting. The register is a decision aid, not scope.
- **Decision - priority guardrail.** Phase 6 integration is the current must-have; the Phase 8 runtime tier is the next priority and remains deferred pending explicit activation. No multiplayer, card-depth, runtime-UI, save/meta, localization, plugin/store, or dataset work starts before Phase 8 is activated and shipped. Any accepted gap needs a user decision, a new roadmap phase with exit criteria, and its own EV; it must not be folded into Phase 8 as an unplanned expansion.
- **Decision - the research does not add Phase 8 scope.** Audio, animation, scene/authoring, physics, tilemaps, input actions, and the standalone player are already Phase 8b. The register records runtime UI, save/meta, localization, multiplayer, and similar gaps as unscheduled. The Godot/Unreal/Unity vote data is evidence of post-table-stakes demand, not a roadmap; Unity exposes no public feature-vote totals, and card-game gaps are a product decision, not a vote result.
- **Decision - no semantic/RAG layer now.** At the current corpus scale (about 5.6k lines of docs, five skills, small card projects), deterministic `code.search`, `voyabon://` resources, progressive disclosure, and agentic tool calls are cheaper, testable, and auditable. Classic RAG was already rejected as a teaching-layer replacement in EV-71; semantic retrieval remains an unscheduled candidate, not a plan.
- **Decision - consented dataset pipeline is a late candidate (G-25).** It reuses deterministic replays; if activated, it is local-first and opt-in, emits JSONL in TRL/Axolotl/LLaMA-Factory SFT schemas with a manifest/dataset card/Croissant metadata, validates replay checksums, emits only causal observations, splits by player/match, and runs no training stack on the player's PC. Consent must be granular, revocable, and minimized (ICO/UK GDPR; Belgian DPA video-game guidance; Unity Analytics `EndUserConsent` precedent). Erasure limits for trained models are disclosed. It is not scheduled and has no code.
- **Alternatives considered:** (a) add the gaps as roadmap work items now - rejected; scope creep against the must-haves; (b) create a new phase for the dataset pipeline now - rejected; it depends on the Phase 8 runtime and a legal/consent design; (c) treat engine vote counts as a roadmap - rejected; they measure marginal demand in engines that already have the table stakes; (d) build semantic/RAG retrieval now - rejected; no demonstrated need at the current scale and it adds a model/index dependency; (e) keep the findings only in chat - rejected; agents need a durable, labeled, unscheduled record.
- **Docs updated:** new [`gap-register.md`](gap-register.md); [`roadmap.md`](roadmap.md) (unscheduled-gap section, risk row, current-phase note); [`known-issues.md`](known-issues.md) (remaining-order pointer); [`AIHelper.md`](../AIHelper.md) (docs table, non-goals, design rule, decision log, status, metadata); `README.md`, `AGENTS.md`, and `llms.txt` (docs maps/status); this log.
- **Verification:** documentation-only; no source, CMake, dependency, or format changes. `git diff --check` clean. No build/test was required; the existing gate state is unchanged.
- **Status:** accepted 2026-12-08. No gap is scheduled and no dataset feature is implemented.

## EV-82 - Phase 6 service-held vault key and sealed object APIs (2026-12-09, post-v1.0 implementation)

- **Context:** EV-79/EV-80 delivered the `voyabon-vault` crypto and persistence primitives but no service integration. Phase 6 needs the service process to own the unlocked project key so scoped clients never receive key material, and it needs authenticated virtual object APIs instead of raw file access.
- **Decision - the service owns the key.** New `VaultKeyHolder` (`src/service/src/vault_key.*`) holds a move-only `vault::ProjectKey` behind a mutex, zeroized on `vault.lock`/destruction. `unlock` reads the envelope, checks the envelope project id against the service project, derives/unwraps, and never returns key material. `withKey` rejects a locked vault with `vault-locked` before any handler can observe object existence.
- **Decision - admin lifecycle methods.** `vault.create` (fresh envelope + unlock, refuses to overwrite without `force`, and a forced re-key shreds prior objects), `vault.unlock`, `vault.lock`, and `vault.status` are admin-scoped. Passphrases are non-empty (<=1024 bytes), never persisted in approvals (vault methods are never queued), and erased from audit params before hashing. `vault.*` and `object.*` are excluded from code mode; the legacy stdio MCP server does not expose them.
- **Decision - virtual sealed objects.** `object.list|read|write|delete` operate on `.voyabon/objects/<canonical-path>.sealed`; object bytes are only written through `vault::sealObject`, so plaintext never hits disk. Paths reject absolute paths, traversal, empty/`.`/`..` segments, odd separators, and non-safe characters; segments are <=128 bytes and the path <=4096. Reads/writes cap plaintext at 1 MiB and accept either `content` (text) or `contentHex` (0x hex). `expectedEtag` gives optimistic concurrency; read returns `content_hex`, `content` when textual, `bytes`, `version`, and `etag`. `object.delete` authenticates the object under the live key before removing it.
- **Decision - approvals and audit.** Queue-mode tokens' `object.write`/`object.delete` are previewed as `object-write`/`object-delete` diffs (existence/etag/bytes) and go through the existing approval queue; the object is not created until an admin approves. Every call is audited through the existing service records; passphrase methods hash redacted params.
- **Alternatives considered:** (a) exposing vault keys to clients - rejected; the service-held key is the Phase 6 boundary; (b) persisting the vault key in the envelope and unlocking on every call - rejected; Argon2id per call is wasteful and reintroduces passphrase handling in every client; (c) queueing `vault.*` - rejected; approvals.json must never store a passphrase; (d) exposing `object.*` through code mode - rejected; sealed objects stay behind scoped, audited service calls; (e) storing object metadata in a separate index - rejected for this slice; listing derives metadata from sealed files.
- **Dependency/build:** `voyabon-service` privately links `voyabon-vault`; no new third-party dependency. Service protocol stays 2; the service version was 1.3.0 at this commit and is bumped by EV-83. New `voyabon-vault-service` ctest target with 5 cases (create/write/list/read/delete/lock, binary content + path policy, scopes/audit redaction, queue-mode approval, manifest).
- **Docs updated:** `documents/roadmap.md` (Phase 6 status), `documents/known-issues.md` (Q-12/Q-17 progress), `documents/service-security.md` (vault/object boundary), `AIHelper.md` (status, modules, commands, data flow), `README.md`, `llms.txt`, and this log.
- **Verification:** `ctest` is 46/46 (440 GoogleTest cases) green at this commit; the new `voyabon-vault-service` target passes. (The follow-up EV-83 adds history/diff/rotation and records the final counts.)
- **Status:** implemented 2026-12-09; service-held key and sealed object APIs complete. History/diff, rotation, recovery, sealed projects, and the code-like text view remained.

## EV-83 - Phase 6 object history, diff, and master-key rotation (2026-12-09, post-v1.0 implementation)

- **Context:** EV-82 delivered the service-held key and `object.list|read|write|delete`, but Phase 6's object API item also calls for diff/history, and its key-hierarchy item calls for rotation. Without history every write destroyed the prior revision; without rotation a passphrase could never change without re-keying the whole project.
- **Decision - bounded revision history.** Before replacing an existing object, `object.write` archives the current sealed bytes under `.voyabon/history/<canonical-path>/<8-digit-revision>-<version>.sealed`. Entries use the same atomic 0600 helper, are ordered by the numeric prefix (no timestamps), and are capped at 20; the oldest are pruned. Object mutations serialize on a process-wide mutex so etag checks, archiving, pruning, and replacement are consistent. A failed replacement can leave a duplicate history entry, which is harmless. `object.delete` removes every revision; keeping history would defeat deletion.
- **Decision - read by etag.** `object.read` accepts an optional `etag` and resolves the current object or a history entry, opening with the version recorded in the history filename. Unknown etags return `object-version-not-found`; a locked vault still returns `vault-locked` first so existence is not leaked. Results add `revision` and `current`.
- **Decision - history listing.** `object.history` returns the current revision (newest history revision + 1) plus past revisions newest-first with `revision`, `version`, `sealed_bytes`, `etag`, and `current`; `limit` is 1..20. It is read-only, requires `read`, and works while the vault is locked (like `object.list`) because it exposes only sealed-file metadata.
- **Decision - deterministic diff.** `object.diff` defaults `from` to the newest history revision and `to` to current; explicit `from`/`to` etags select revisions. Text revisions produce `{op: add|remove, text}` line entries using prefix/suffix trimming and a bounded LCS (1M cells, 10k lines). When both revisions parse as JSON objects/arrays, it also emits JSON Pointer `add`/`remove`/`replace` changes (cap 500), scalar values for replacements, and type names for container changes. Binary revisions return `text:false, binary:true`. No new dependency.
- **Decision - master-key rotation.** `vault.rotate` (admin) rewraps the held project key under a fresh passphrase-derived master key (`rewrapKeyEnvelope`), writes the new envelope atomically, and re-unlocks it to verify. The project KEK is unchanged, so object ciphertext and per-object DEKs stay valid and existing objects remain readable; the old passphrase stops working. Project-KEK rotation (re-encrypting object headers) and recovery codes remain planned.
- **Decision - force re-key shreds history.** A forced `vault.create` now also removes `.voyabon/objects` and `.voyabon/history` in addition to replacing the envelope, so prior ciphertext does not linger; the response reports `objects_shredded`. Passphrases for `vault.rotate` are redacted from audit params like create/unlock.
- **Alternatives considered:** (a) storing plaintext history/diffs - rejected; it adds leakage and a second storage format; (b) unbounded history - rejected; sealed objects would grow without limit; (c) mtime-based revision ordering - rejected; timestamps are nondeterministic and unreliable across copies; (d) re-encrypting all objects during passphrase rotation - rejected for this slice; rewrapping the KEK achieves the passphrase change without touching object headers, and project-KEK rotation can be a later explicit operation; (e) keeping history on delete - rejected; deletion must shred everything recoverable with the live key; (f) external diff/JSON-patch libraries - rejected; the bounded algorithms are small and deterministic.
- **Dependency/build:** no new dependency. `voyabon-vault` gains `rewrapKeyEnvelope`; `voyabon-service` gains `object.history`, `object.diff`, and `vault.rotate`; service version is 1.5.0. `voyabon-vault` is 16 cases and `voyabon-vault-service` is 13 cases; full `ctest` is 46/46 (449 GoogleTest cases).
- **Docs updated:** `documents/roadmap.md` (Phase 6 status/work items), `documents/known-issues.md` (Q-12/Q-17 progress and remaining order), `documents/service-security.md` (history/diff/rotation boundary), `documents/engine-design.md` (vault/service section and counts), `documents/mcp-conformance.md` (service version), `documents/blueprint.md`/`documents/ai-context.md` (status notes), `AIHelper.md` (status, components, data flow, decisions, metadata), `README.md`, `llms.txt`, and this log.
- **Verification:** `ctest` is 46/46 (449 GoogleTest cases) green; `voyabon-vault` 16 cases cover envelope rotation and legacy unlock rejection; `voyabon-vault-service` 13 cases cover revision history, bounded retention, read-by-etag, text/JSON/binary diffs, locked/scope gating, nested-parent history isolation, force-shredding, and rotation with audit redaction. ASan+UBSan and TSan are green (46/46 each), cross-build determinism is byte-identical for `validate`, `schema`, `run`, `check`, `simulate`, `balance`, `sensitivity`, `matchup`, `index`, `code sdk`, `code search`, `archive`, `replay`, `replay-verify`, and `replay-diff`, and `verify-install.sh` passes.
- **Status:** implemented 2026-12-09. Phase 6 now has service-held keys, sealed object APIs, bounded history, diff, and master-key rotation. Recovery codes, project-KEK rotation, idle lock/mlock hardenings, sealed-project opt-in/migration, code-like text projection, and `voyabon diff`/`export --plaintext` remain.

## EV-84 - Phase 6 one-time recovery codes (2026-12-09, post-v1.0 implementation)

- **Context:** EV-79/EV-80/EV-82/EV-83 delivered the vault, service-held key, object APIs, history/diff, and master-key rotation, but losing the passphrase still meant permanent data loss and Phase 6's recovery item was unimplemented. The envelope had exactly one path to the project KEK.
- **Decision - a second KEK wrap, not a second KDF path.** The key envelope gains an optional `recovery` block: the same project KEK wrapped under a fresh random 256-bit key (via `createRecovery`), with its own key ID and nonce. The envelope format version stays 1 because the block is optional and older readers ignore unknown keys; old envelopes without it remain valid. `createKeyEnvelopeWithRecovery` returns the envelope plus the one-time code, and `unlockProjectKeyWithRecovery` unwraps through the recovery master key.
- **Decision - human-transferable, project-bound code.** Recovery keys are shown as `VYB1-` Crockford base32 (32-char alphabet, aliases O/I/L accepted) over `key || checksum`, grouped in fours. The 4-byte checksum is BLAKE2b over a domain label, the project id, and the key, so a mistyped, truncated, or wrong-project code fails as `invalid-recovery-code` before any key wrap is attempted. Recovery bypasses Argon2id: the code is already 256-bit random, so a KDF adds cost without adding strength.
- **Decision - one-shot consumption.** `vault.create` defaults to `recovery: true` and returns `recovery_code` once; `recovery: false` opts out. `vault.recover` (admin) unlocks with the code and removes the recovery wrap from the envelope in the same call, so a reused code returns `recovery-missing`. `vault.recovery` (admin) mints a fresh wrap while the vault is unlocked, replacing the old code. The code itself is never written to the envelope or audit log.
- **Decision - rotation preserves recovery.** `vault.rotate` reads the existing envelope and carries the recovery wrap into the passphrase-rewrapped envelope. The wrap protects the unchanged project KEK, so the current recovery code keeps working after a passphrase change; minting a new code is the explicit way to replace it. The passphrase wrap and recovery wrap remain independent.
- **Alternatives considered:** (a) deriving recovery from an Argon2id passphrase-like code - rejected; a 256-bit random code needs no KDF, and requiring one would make recovery as expensive as unlock without improving security; (b) storing the recovery code in the envelope - rejected; the envelope is on disk and the code must be shown once; (c) a persistent recovery code that survives use - rejected for this slice; the roadmap calls for a one-time code, and re-minting covers repeat use; (d) removing the wrap before verifying the code - rejected; a typo would destroy the backup; (e) a separate recovery file - rejected; one envelope keeps the key hierarchy in one atomic artifact; (f) Shamir 2-of-3 now - deferred; it is a team feature and needs its own design.
- **Dependency/build:** no new dependency. `voyabon-vault` gains `createRecovery`, `encodeRecoveryCode`/`decodeRecoveryCode`, `masterKeyFromBytes`, `createKeyEnvelopeWithRecovery`, and `unlockProjectKeyWithRecovery`; `voyabon-service` gains `vault.recover` and `vault.recovery`, default-on recovery in `vault.create`, and rotation preservation. Service version is 1.6.0.
- **Docs updated:** `documents/roadmap.md` (Phase 6 status/work items), `documents/known-issues.md` (Q-12/Q-17 and counts), `documents/service-security.md` (recovery boundary), `documents/engine-design.md` (vault/service section and counts), `documents/gap-register.md` (remaining order), `documents/mcp-conformance.md` (service version), `AIHelper.md` (status, components, data flow, decisions, metadata), `README.md`, `llms.txt`, and this log.
- **Verification:** focused `voyabon-vault` (19 cases) and `voyabon-vault-service` (15 cases) pass, including recovery round-trip, checksum/project binding, one-shot consumption, re-minting, rotation preservation, scope gating, and audit redaction; `voyabon-fuzz` adds a recovery-code mutation target. Full `ctest` is 46/46 (455 GoogleTest cases); ASan+UBSan and TSan are green (46/46 each), cross-build determinism is byte-identical for `validate`, `schema`, `run`, `check`, `simulate`, `balance`, `sensitivity`, `matchup`, `index`, `code sdk`, `code search`, `archive`, `replay`, `replay-verify`, and `replay-diff`, and `verify-install.sh` passes.
- **Status:** implemented 2026-12-09. Phase 6 now has service-held keys, sealed object APIs, bounded history, diff, master-key rotation, and one-time recovery codes. Project-KEK rotation, idle-lock/mlock hardening, sealed-project opt-in/migration, code-like text projection, and `voyabon diff`/`export --plaintext` remain.

## EV-85 - Phase 6 idle lock, mlock, and core-dump hardening (2026-12-09, post-v1.0 implementation)

- **Context:** EV-79/EV-80/EV-82/EV-83/EV-84 delivered the vault, service-held key, object APIs, history/diff, rotation, and recovery, but the service kept the unlocked project key resident until an explicit `vault.lock`, key memory was not locked against swap, and a crash could write key material into a core dump. The roadmap's Phase 6 key item called out `mlock`, core-dump suppression, and idle lock as remaining.
- **Decision - page-level `mlock` on held keys.** `vault::MasterKey` and `vault::ProjectKey` now call `sodium_mlock` when they are created and re-lock after moves; `reset()` calls `sodium_munlock` (which zeroes) and `memoryLocked()` reports whether the best-effort lock succeeded. Locking is page-level and failure is non-fatal; the bytes are still zeroized. Envelope/transient buffers keep their existing `sodium_memzero` treatment.
- **Decision - disable core dumps at service start.** `Server::start()` lowers `RLIMIT_CORE` to 0 and fails closed with `core-dump-hardening-failed` when the limit cannot be lowered; on Linux it also clears `PR_SET_DUMPABLE`. `service.status` reports `core_dumps_disabled` and `process_not_dumpable`. The hardening happens before the audit/token stores are opened, so a failure never leaves a key-holding service running without the controls.
- **Decision - idle auto-lock with audit.** `ServiceOptions::vaultIdleTimeoutMs` defaults to 900000 ms (15 minutes) and `0` disables the timer; `--vault-idle-timeout-ms` exposes it on the service executable. `VaultKeyHolder` records the last successful key use (unlock, recovery adopt/mint, or a successful `withKey` call) and a 100 ms watchdog thread zeroizes the key once the window elapses. The watchdog appends a synthetic audit record (`method: "vault.lock"`, `outcome: "ok"`, `error: "idle-timeout"`, `client: "service"`). `vault.status` adds `key_mlocked`, `idle_timeout_ms`, `idle_remaining_ms`, and `last_lock_reason` (`idle` or `explicit`).
- **Decision - key use, not metadata reads, counts as activity.** `object.list` and `object.history` read sealed-file metadata and already work while locked, so they do not refresh the idle timer; `vault.status` does not either. Reads/writes/history reads that actually unwrap keys, recovery minting, and unlock operations do.
- **Decision - a lazy check backstops the watchdog.** `withKey` still rejects and zeroizes an expired key if a request arrives between watchdog ticks, so the timeout is an upper bound, not a guarantee that a stale key can be used until the next tick.
- **Alternatives considered:** (a) `mlockall` - rejected; it locks the whole address space, needs a large memlock limit, and is not WSL-friendly; (b) failing key creation when `mlock` fails - rejected; memlock limits vary and the key is still zeroized, so the status flag is honest rather than making the vault unusable; (c) unlocking key pages on every reset without re-checking overlaps - accepted with page-level semantics documented; (d) locking only on explicit `vault.lock` - rejected; disconnecting clients should not leave the key resident indefinitely; (e) a per-connection timer - rejected; the service holds one project key, so a single holder-level timer is the correct boundary; (f) suppressing core dumps in the CLI wrapper only - rejected; the key lives in the service process.
- **Dependency/build:** no new dependency; `voyabon-vault` now uses libsodium's `sodium_mlock`/`sodium_munlock`, and `voyabon-service` uses POSIX `getrlimit`/`setrlimit` plus Linux `prctl`. Service version is 1.7.0.
- **Docs updated:** `documents/roadmap.md` (Phase 6 status/work items), `documents/known-issues.md` (Q-12/Q-17 and remaining order), `documents/service-security.md` (key hardening and idle-lock boundary), `documents/engine-design.md` (vault/service section and counts), `documents/mcp-conformance.md` (service version), `documents/ai-context.md` (status), `documents/gap-register.md` (remaining order), `AIHelper.md` (status, components, data flow, decisions, metadata), `README.md`, `llms.txt`, and this log.
- **Verification:** focused `voyabon-vault` (20 cases), `voyabon-vault-service` (17 cases), and `voyabon-service` (8 cases) pass, including mlock/move/reset, idle lock/countdown refresh, audit, and process-hardening status. Full `ctest` is 46/46 (459 GoogleTest cases); ASan+UBSan and TSan are green (46/46 each), cross-build determinism is byte-identical for `validate`, `schema`, `run`, `check`, `simulate`, `balance`, `sensitivity`, `matchup`, `index`, `code sdk`, `code search`, `archive`, `replay`, `replay-verify`, and `replay-diff`, and `verify-install.sh` passes.
- **Status:** implemented 2026-12-09. Phase 6 now has service-held keys, sealed object APIs, bounded history, diff, master-key rotation, one-time recovery codes, and key/idle hardening. Project-KEK rotation, sealed-project opt-in/migration, isolated-service guidance, metadata policy, code-like text projection, and `voyabon diff`/`export --plaintext` remain.

## EV-86 - Phase 6 sealed-project opt-in and migration (2026-12-10, post-v1.0 implementation)

- **Context:** EV-79/EV-80/EV-82/EV-83/EV-84/EV-85 delivered the vault, service-held key, sealed object APIs, history/diff, master-key rotation, recovery codes, and key hardening, but card projects themselves were still plaintext. Phase 6's remaining item was the opt-in sealed project: migrate a project into ciphertext, keep the typed API usable through the service, and make the plaintext-absence guarantee testable.
- **Decision - a Git-visible ciphertext store per project.** `project.seal` migrates `project.json`, `match_config.json`, `duel.json`, `cards/**`, `decks/**`, `templates/**`, and `assets/**` (excluding the derived `assets/.cache`) into `sealed/objects/<project-relative path>.sealed` and writes a canonical `sealed/manifest.json` (format version 1, project id, sorted entries with plaintext bytes, plaintext FNV etag, and sealed-file FNV etag). `sealed/` is not ignored, so ciphertext can be committed; `.voyabon/` stays service state. The AAD domain uses object version `seal-v1` and the project-relative path, so sealed-project objects cannot be confused with `object.*` store entries under the same project KEK.
- **Decision - a service-owned working tree while unlocked.** The typed API still needs ordinary files, so while the vault is unlocked the service keeps `.voyabon/worktree` (directories 0700, files 0600) and roots `api::Client` there for document methods. `DispatchContext` gains `apiRoot` (documents) separate from `projectPath` (vault/audit/approvals); approval previews compute targets against `apiRoot`. Document requests hold a shared lock for their whole duration while seal/unseal/lock take it exclusively, so a migration cannot race an in-flight API call. Locking the vault, the idle watchdog, service shutdown, and service startup remove the working tree. `vault.unlock`/`vault.recover` materialize it from the sealed store; a sealed project with a locked vault rejects document methods with `vault-locked` but still permits `project.sealStatus`, `service.*`, `vault.*`, `object.*`, and approval metadata.
- **Decision - write-through reseal.** After every successful service write that touches project documents, `dispatch()` reseals files whose plaintext hash changed and rewrites the manifest, so committed ciphertext never lags a successful API response. Deleted documents remove their sealed blob. Writes that skip resealing are only vault/object/approval/project-lifecycle methods. `authoring.compile` and `check.run` are covered because they pass through the same API.
- **Decision - explicit migration lifecycle.** `project.sealStatus` (read) reports sealed state and object metadata without a key; `project.seal` (admin) seals or refreshes changed files and cleans duplicate plaintext; `project.unseal` (admin) reseals pending working-tree edits, verifies every object before writing, refuses to overwrite existing plaintext, restores the documents, and removes the sealed store and working tree. `vault.create` refuses a sealed project so a forced re-key cannot silently orphan its ciphertext. Service version is 1.8.0.
- **Decision - bounds and verification.** Sealing is capped at 4096 files, 64 MiB per file, and 512 MiB total; symlinks are rejected and paths must be canonical object paths. Manifest entries must also stay in the sealable set (top-level configs or `assets/`, `cards/`, `decks/`, `templates/`; `.cache` excluded), so a modified manifest cannot direct materialize/unseal at arbitrary project paths. `project.sealStatus`/unseal fail closed on a malformed or foreign-project manifest; `project.seal` verifies object AEAD and both hashes; `project.unseal` checks the sealed-file and plaintext hashes before touching the project tree.
- **Alternatives considered:** (a) a fully vault-backed API filesystem / per-request decrypt-to-memory — deferred; it is the cleaner long-term boundary but a much larger loader/API refactor; (b) keep plaintext files and add encrypted copies — rejected; no at-rest protection; (c) store ciphertext under `.voyabon/objects` — rejected; `.voyabon/` is Git-ignored, so ciphertext would not reach Git; (d) a single sealed archive object — rejected; the object API caps plaintext at 1 MiB and incremental updates would rewrite everything; (e) materialize only for the first request and leave the tree forever — rejected; lock/idle/shutdown/start must remove plaintext; (f) delete the project on a failed cleanup — rejected; cleanup conflicts are reported and never delete differing user files.
- **Limits (documented, honest):** while unlocked the working tree is same-UID readable, so this does not stop a same-user process; a crash between a write and the next reseal can lose the newest working-tree edit because startup removes the tree; manifest paths/sizes/timestamps still leak; logs, reports, approvals, audit, skills, and `.voyabon` state stay plaintext; embedded CLI/GUI/MCP-stdio file access is not supported for a sealed project (service mode only);
  the project id is derived from the canonical project path, so moving a sealed project invalidates its
  manifest/AAD and requires unsealing first. Project-KEK rotation, the code-like text view,
  isolated-service guidance, and Shamir recovery remain planned.
- **Dependency/build:** no new dependency. New `src/service/src/project_seal.{hpp,cpp}`, `project.sealStatus|seal|unseal` service methods, sealed-project state in `vault.lock/status/unlock/recover`, and a `voyabon-project-seal` ctest target (7 cases). `context.apiRoot` and document-root approval previews are the only cross-cutting changes. The fuzz gate adds a sealed-project manifest mutation target.
- **Docs updated:** `documents/roadmap.md` (Phase 6 status/work items), `documents/known-issues.md` (Q-12/Q-17 and remaining order), `documents/service-security.md` (sealed-project boundary and limits), `documents/engine-design.md` (vault/service section and test counts), `documents/fuzzing.md` (manifest target), `documents/mcp-conformance.md` (service version), `documents/ai-context.md`/`documents/blueprint.md` (status notes), `AIHelper.md` (status, modules, data flow, decisions, metadata), `README.md`, `llms.txt`, and this log.
- **Verification:** full `ctest` is 47/47 (467 GoogleTest cases) green, including `voyabon-project-seal` (seal/edit/lock/unlock/unseal, queue-mode write reseal, tampered-ciphertext refusal, re-key refusal, idle working-tree removal, and startup cleanup), `voyabon-fuzz` (manifest target), and all existing service/vault/API/gui gates. `./verify-sanitizers.sh` (ASan+UBSan and TSan, 47/47 each), `./verify-determinism.sh` (`-O0` vs `-O2` byte-identical for `validate`, `schema`, `run`, `check`, `simulate`, `balance`, `sensitivity`, `matchup`, `index`, `code sdk`, `code search`, `archive`, `replay`, `replay-verify`, and `replay-diff`), and `./verify-install.sh` (installed binaries, modern MCP discover, docs/skills resources, CPack TGZ) are green.
- **Status:** implemented 2026-12-10. Phase 6 now has sealed project opt-in/migration in addition to the vault, object APIs, history/diff, master-key rotation, recovery, and hardening. Project-KEK rotation, isolated-service guidance, metadata policy, the code-like text/schema view, `voyabon diff`/`export --plaintext`, and Shamir recovery remain.

## EV-87 - Phase 6 project-KEK rotation, code-like views, and diff/export (2026-12-10, post-v1.0 implementation)

- **Context:** EV-86 delivered sealed-project migration but left three Phase 6 items: project-KEK rotation (retiring a compromised project KEK, not just the passphrase wrap), the code-like text/schema view promised by EV-57, and the `voyabon diff`/`export --plaintext` Git adapters. The service could read/write sealed objects and project documents but had no way to rotate object headers or project plaintext through the CLI.
- **Decision - header-only project-KEK rotation.** `vault.rotateProject` (admin) verifies the caller's passphrase against the current envelope and held key, generates a new project KEK, and rewraps every object DEK/header without re-encrypting payloads: `.voyabon/objects` (version `v1`), `.voyabon/history` (per-revision versions), and `sealed/objects` (version `seal-v1`). The new envelope wraps the new KEK under a fresh passphrase-derived master key; if the old envelope had a recovery wrap, a fresh recovery code is minted for the new KEK and returned once, so the old code cannot unlock retired ciphertext. The sealed-project manifest's `sealed_etag` values are recomputed; `plaintext_etag` values stay unchanged. The operation holds the sealed-project exclusive lock and the object mutation mutex, so no request can observe a mixed store.
- **Decision - journal-backed completion or rollback.** Before touching a file, rotation writes `.voyabon/project-key-rotation.json` (0600) with the old envelope, old/new key ids, original manifest text, and every file's original header. If a rewrap, manifest refresh, or envelope write fails in-process, rotation restores the original headers and manifest and removes the journal. If the process crashes, the next `vault.unlock` inspects the journal: when the envelope is still old it restores the original headers (rollback); when the envelope is already new it unlocks the old key from the journal, rewraps any remaining old-key files, refreshes the manifest, and removes the journal (completion). `vault.status` reports `rotation_pending`; `vault.create`, `vault.recover`, `vault.rotate`, and a second `vault.rotateProject` refuse while a journal exists. Recovery with a one-time code is refused during a pending rotation because the old envelope needs the passphrase; the error points at `vault.unlock`.
- **Decision - code-like view with schema diagnostics.** `object.view` (read) and `project.view` (read) return a deterministic pretty JSON text projection, canonical JSON, the inferred project-file schema kind/schema, and parse/schema diagnostics with JSON Pointer, line, and column. The view uses the existing exported schemas (`project`, `card`, `match_config`, `deck`, `duel`, `asset`, `template`) and a bounded validator for the keywords those schemas use (`type`, `required`, `properties`, `items`, `enum`, `minimum`/`maximum`, `minLength`/`maxLength`, `pattern`, `minItems`/`maxItems`, local `$ref`). Binary content returns `content_hex`; non-JSON text is returned as-is with no schema. The projection is not a storage format; writes still go through the typed API or `object.write`.
- **Decision - project document adapters.** `project.list|read|view|diff` (read) operate on the sealable document set for both sealed and plaintext projects. `project.read` returns exact plaintext bytes/text, `project.view` adds the schema view, and `project.diff` compares two project documents with the same bounded line/JSON-Pointer diff used by `object.diff`. Full inline reads cap at 4 MiB; larger documents use 1 MiB `offset`/`length` hex chunks (the CLI export loops them), and `project.view` omits the text/schema body above 4 MiB. These methods read `sealed/` directly, so they do not materialize a working tree and work while the vault is locked for metadata (`project.list`) or require the unlocked key for content.
- **Decision - CLI adapters.** `voyabon diff <project> --token T --path PATH [--from ETAG] [--to ETAG] [--format json|text]` calls `object.diff`; `voyabon diff <project> --token T --left PATH --right PATH` calls `project.diff`. `voyabon export --plaintext <project> --out DIR --token T [--kind project|objects] [--path PATH]` calls `project.list|read` or `object.list|read` and writes the exact decrypted bytes under the output directory with traversal-safe paths. Both require a token/scope and the service; they do not read ciphertext locally.
- **Alternatives considered:** (a) re-encrypt every payload during project-KEK rotation - rejected; header-only rewrap changes the KEK boundary without rewriting large objects, and the payload DEK is unchanged; (b) require a full unseal/reseal cycle - rejected; it creates plaintext at the project root and is slower; (c) keep the old recovery wrap on the new envelope - rejected; it would keep the retired KEK reachable and make the old code appear valid; (d) no journal, rely on in-process rollback - rejected; a crash between files would leave an unreadable mixed store; (e) store the journal in memory - rejected; it cannot survive a crash; (f) implement a general JSON-Schema library - rejected; the exported schemas use a small keyword subset and a bounded validator avoids a new dependency; (g) make the CLI decrypt sealed files directly - rejected; that would bypass scopes, audit, and the unlocked-key boundary.
- **Dependency/build:** no new dependency. `voyabon-vault` gains `sealedObjectHeader`, `sealedObjectKeyId`, and `rewrapObject`; `voyabon-service` gains `vault.rotateProject`, `object.view`, `project.list|read|view|diff`, `VaultKeyHolder::adopt`, a rotation journal, and shared `content_diff` helpers. `voyabon-cli` gains `diff` and `export --plaintext`; a `voyabon-sealed-cli` shell gate starts a real service and exercises them. Service version is 1.9.0.
- **Docs updated:** `documents/roadmap.md` (Phase 6 status/work items/exit criteria), `documents/known-issues.md` (Q-12/Q-17 and counts), `documents/service-security.md` (rotation journal and view/export boundary), `documents/engine-design.md` (vault/service section and counts), `documents/fuzzing.md` (object-view target), `documents/gap-register.md` (remaining Phase 6 order), `documents/mcp-conformance.md` (service version and service-only methods), `documents/blueprint.md`/`documents/ai-context.md` (status notes), `AIHelper.md` (status, modules, commands, data flow, decisions, metadata), `README.md`, `llms.txt`, and this log.
- **Limits (documented, honest):** project-KEK rotation changes every sealed-file etag, so clients holding an old object/history etag must re-list/read; the journal is service state and the original headers are stored there (0600) until rotation completes. A crash before the journal write leaves the old store untouched; a crash after the envelope commit is completed on the next passphrase `vault.unlock`, but `vault.recover` is refused while a journal is pending because the old envelope needs the passphrase. `project.view` omits the text/schema body above 4 MiB and `project.read` uses 1 MiB chunks for large documents. Isolated-service guidance, metadata policy, and Shamir recovery remain.
- **Verification:** full `ctest` is 48/48 (473 GoogleTest cases) green, including `voyabon-vault` 21 cases, `voyabon-vault-service` 19 cases, `voyabon-project-seal` 9 cases, `voyabon-fuzz` 12 cases (new object-view target), and the `voyabon-sealed-cli` gate (diff/export/rotation against a live service). `./verify-sanitizers.sh` (ASan+UBSan and TSan), `./verify-determinism.sh` (`-O0` vs `-O2` byte-identical), `./verify-install.sh`, and `git diff --check` are green.
- **Status:** implemented 2026-12-10. Phase 6 now has the vault, service-held key, object APIs, history/diff, master-key and project-KEK rotation, recovery codes, key hardening, sealed-project migration, code-like views, and diff/export. Remaining Phase 6 items are isolated-service guidance, metadata policy, and optional Shamir recovery.

## EV-88 - Phase 6 completion: Shamir recovery, isolation guidance, and metadata policy (2026-12-11, post-v1.0 implementation)

- **Context:** EV-79/EV-80/EV-82/EV-83/EV-84/EV-85/EV-86/EV-87 delivered the vault, service-held key, sealed object APIs, history/diff, master-key and project-KEK rotation, one-time recovery codes, key hardening, sealed-project migration, code-like views, and diff/export. Phase 6's last three items were optional Shamir 2-of-3 team recovery, isolated-service deployment guidance (the roadmap explicitly required it "to be written"), and an explicit metadata-leakage policy. The user asked to finish Phase 6.
- **Decision - Shamir splits the recovery key, not the KEK.** `createRecoveryShares` generates the same fresh random 256-bit recovery key used by `createRecovery`, wraps the project KEK under it, and splits only that recovery key with Shamir secret sharing over GF(2^8) (AES reduction polynomial). The default set is three shares with threshold two. Shares are `VYS1-...` Crockford-base32 payloads carrying version, threshold, total, index, the 32-byte share, and a 4-byte BLAKE2b checksum over a domain label, the project id, and the payload. One share reveals nothing; any two reconstruct the same recovery key. `vault.recover` accepts `recoveryShares` instead of a single code; duplicate indexes, insufficient/excess shares, mixed share sets, wrong-project shares, and tampered checksums fail before any key material is returned.
- **Decision - code and share modes are explicit and one-shot.** The envelope `recovery` block gains optional `shares`/`threshold` fields (absence means the single-code mode). `vault.create` accepts `recoveryMode: "code"|"shares"`; `vault.recovery` mints a code and clears share metadata, while `vault.recoveryShamir` mints the 2-of-3 set. `vault.recover` consumes the wrap under the key lock for both modes, so a reused code or share set returns `recovery-missing`. A code supplied to a share-mode envelope, or shares supplied to a code-mode envelope, return `recovery-shares-required`/`recovery-code-required` rather than a generic authentication failure.
- **Decision - rotation preserves the mode.** `vault.rotate` carries the wrap unchanged, so the current code/share set remains valid. `vault.rotateProject` re-wraps the new project KEK and mints a fresh recovery artifact in the envelope's existing mode: a new code for code mode, or a new three-share set for share mode. Old shares stop working after the project KEK changes, as with the old code.
- **Decision - isolated-service guidance, not a second process.** [`service-security.md`](service-security.md) section 13 documents the recommended container/VM boundary, the separate-OS-user option (and that the `0600` Unix socket means clients outside that user need a broker or must run inside the boundary), loopback-only transports, memlock/core-dump/backup guidance, and the honest same-UID limits. The repository still ships one service process; it does not implement a separate isolated key-holding service or socket-activation proxy.
- **Decision - metadata policy: accept and disclose.** Section 14 records that the plaintext `sealed/manifest.json`, ciphertext paths/sizes, `.voyabon` object/history metadata, key-envelope parameters/key ids, audit/approval state, and unsealed side state leak by design. The Phase 6 decision is to keep the manifest readable for Git review, diffing, and repair; owners must treat a sealed project's file layout as repository-visible and use neutral names when names/sizes are sensitive. An encrypted manifest/opaque-id scheme is explicitly not implemented and would need its own format/EV.
- **Alternatives considered:** (a) Shamir-split the project KEK directly - rejected; it would make any threshold of shares equivalent to the live key and bypass the recovery wrap; splitting the recovery key keeps one wrap and one lifecycle. (b) A second wrap per share - rejected; N wraps multiply ciphertext and cannot express "any two"; a single Shamir split is simpler. (c) Making share mode the default - rejected; single-user projects benefit from one code, and the share workflow is a team feature. (d) Persisting the share set in the envelope - rejected; shares are shown once and must never be stored. (e) An encrypted manifest/opaque-id scheme now - rejected for Phase 6; it would trade Git review and repair for metadata confidentiality and needs an explicit format decision. (f) Claiming the existing same-UID service is isolated - rejected; the guidance says plainly that it is not.
- **Dependency/build:** no new dependency; GF(2^8) Shamir and share encoding are hand-rolled next to the existing recovery-code codec. `voyabon-vault` gains `createRecoveryShares`, `unlockProjectKeyWithRecoveryShares`, `RecoveryWrap::shares/threshold`, and share JSON validation; `voyabon-service` gains `vault.recoveryShamir`, share-based `vault.recover`, `recoveryMode` on `vault.create`, share-aware `vault.rotateProject`, `VaultKeyHolder::mintRecoveryShares`/`unlockWithRecoveryShares`, and audit redaction of `recoveryShares`. Service version is 1.10.0; protocol stays 2.
- **Docs updated:** `documents/service-security.md` (recovery/shares, isolated-service guidance, metadata policy, audit/tests), `documents/roadmap.md` (Phase 6 complete, work items/exit criteria/risk row), `documents/known-issues.md` (Q-12/Q-17 closed with documented limits, counts, remaining order), `documents/gap-register.md` (Phase 6 delivered), `documents/engine-design.md` (vault/recovery section), `AIHelper.md` (status, modules, service surface, data flow, decision log D-70, metadata), `README.md`, `llms.txt`, `documents/mcp-conformance.md` (service version), and this log.
- **Verification:** focused `voyabon-vault` (22 cases), `voyabon-vault-service` (20 cases), and `voyabon-fuzz` (13 cases, new recovery-share target) pass, including any-two reconstruction, single-share/duplicate/tampered/wrong-project rejection, code/share mode separation, one-shot consumption, re-minting, rotation preservation, audit redaction, and envelope JSON round-trip. Full `ctest` is 48/48 (476 GoogleTest cases) green; `./verify-sanitizers.sh` (ASan+UBSan and TSan, 48/48 each), `./verify-determinism.sh` (`-O0` vs `-O2` byte-identical), `./verify-install.sh` (installed binaries, modern MCP discover, docs/skill resources, CPack TGZ), and `git diff --check` are green.
- **Status:** implemented 2026-12-11. Phase 6 is complete. Remaining project work is Q-08 cross-architecture determinism, Q-06 (accepted local gate), Q-20 code-mode hardening if the threat model changes, P5.7 external remote MCP (deferred), and Phase 8 (deferred, requires explicit activation).

## EV-89 - Phase 7 identified as the next phase and docs reconciled (2026-12-11, post-v1.0 planning)

- **Context:** Phase 6 closed in EV-88, but the closing status line and the "remaining, in order" lists in `known-issues.md` and `gap-register.md` omitted the still-unstarted Phase 7 while `roadmap.md` retained it. The user asked what was next, then chose to reconcile the docs and start Phase 7 before Phase 8 activation.
- **Decision - Phase 7 is the next unstarted phase.** Asynchronous collaboration follows Phase 6 because its dependencies (Phase 5 auth/audit and the Phase 6 object store) are complete. Phase 8 remains deferred and requires its own explicit activation decision and `EV` entry; no Phase 8 code starts now. The gap register stays unscheduled, and no gap work starts before Phase 7 completes and Phase 8 is activated.
- **Scope - Phase 7 (planned, not yet implemented).** Deliverables: optimistic-concurrency conflict detection with actionable merge guidance for JSON documents; locks/reservations for binary assets; semantic document history/diffs and audit/history views; asynchronous role handoff workflows (artist -> designer -> coder -> AI); and a Git-plus-API review guide. Foundations already delivered are content-hash ETags/atomic writes, approval previews with stale re-review, append-only audit, sealed-object history/diff, `project.diff`, and the AI Ops audit tail; Phase 7 must build on these and must not add a second mutation path.
- **Docs updated:** `documents/roadmap.md` (Phase 7 status/current phase), `documents/known-issues.md` (remaining order), `documents/gap-register.md` (priority rule and current order), `AIHelper.md` (not-done/status/metadata), `README.md`, `llms.txt`, `documents/engine-design.md` (status), and this log.
- **Verification:** documentation-only change; no source, CMake, dependency, or format changes. `git diff --check` clean; no build/test was required.
- **Status:** accepted 2026-12-11; Phase 7 is next and not started. The initial implementation slice will be scoped and reviewed before code changes.

## EV-90 - Phase 7.1 JSON merge preview and 7.2 asset reservations (2026-12-11, post-v1.0 implementation)

- **Context:** EV-89 made Phase 7 the next phase. The two nearest roadmap items were conflict detection/merge guidance and binary asset locks. Content ETags and `expectedEtag` preconditions already covered card/deck/asset/template writes, approval stale re-review already snapshotted etags, and sealed-object history/diff plus `project.diff` already existed. The missing pieces were deterministic three-way merge semantics/reporting and an enforced reservation store for binary assets.
- **Decision - merge is a pure API helper with read-only adapters.** `api::mergeJsonDocuments` merges objects per key and treats arrays as atomic; identical changes coalesce, one-sided changes apply, and scalar/add-add/delete-modify/type/array clashes become conflicts. Conflicts carry a JSON Pointer path, a stable reason, base/local/remote values, and presence flags. `merged` is best-effort and prefers the local side; `clean: false` (or `truncated`) means callers must not apply it. Depth and conflict caps fail closed or mark truncation. `project.mergePreview` is read-only and reads the current document through the same sealed/plaintext path as `project.read`; `voyabon merge` exposes local `--remote` and service `--path` modes. Applying a clean merge still uses the typed API write with `expectedEtag`, so no second mutation path is added.
- **Decision - asset reservations are service-owned advisory state.** `asset.lock|unlock|lockStatus` use `<project>/.voyabon/asset-locks.json` (0600, atomic replacement, 4 MiB cap, at most 4096 entries) plus a sibling `asset-locks.lock` for cross-process advisory locking. Entries record asset id, owner token id/name/role, optional note, and a monotonic sequence; there are no timestamps. A revoked or missing owner is `stale` and can be taken over; an admin can break an active lock with `force: true`. Enforcement runs on `asset.update|reimport|delete` before a queued preview and again at dispatch. Queued approvals execute with `DispatcherContext::writeOwnerTokenId` set to the submitting token, so the admin decision does not inherit or bypass the owner's reservation. `isQueueableWrite` keeps lock metadata out of the approval queue; `requiresProjectData` excludes `asset.unlock`/`asset.lockStatus`; resealing excludes lock operations; the API manifest omits service-only lock/merge methods from `api_methods`.
- **Alternatives considered:** (a) service-only merge - rejected; local Git conflict repair and the CLI need the pure helper; (b) JSON Merge Patch semantics - rejected; null-as-delete and missing-vs-null ambiguity are worse for review; (c) element-wise array merge - rejected; arrays have no stable identity here and would invent ordering conflicts; (d) wall-clock lock leases - rejected; nondeterministic, and explicit release/admin break is simpler; (e) approval-queued locks - rejected; lock metadata is not project content and queueing would add latency/deadlock risk; (f) a database/index for locks - rejected; a small atomic file matches the approval/audit pattern and stays inspectable; (g) treating locks as security - rejected; they are advisory and documented as such.
- **Dependency/build:** no new third-party dependency. New `src/api/src/json_merge.cpp`, `src/service/src/asset_locks.{hpp,cpp}`, CLI `merge`, and three test targets (`voyabon-json-merge`, `voyabon-service-merge`, `voyabon-asset-locks`) plus `voyabon-merge-cli`. `voyabon-cli`/`voyabon-service` links are unchanged. Service version is 1.11.0; protocol stays 2.
- **Docs updated:** `documents/roadmap.md` (Phase 7.1/7.2 delivered), `documents/known-issues.md` (remaining order, progress, counts), `documents/gap-register.md` (current order), `documents/service-security.md` (merge/lock boundary and limits), `documents/mcp-conformance.md` (service version and service-only methods), `documents/engine-design.md` (collaboration section, test counts), `AIHelper.md` (status, modules, data flow, commands, decisions, metadata), `README.md`, `AGENTS.md`, `llms.txt`, and this log.
- **Verification:** full `ctest` is 52/52 (497 GoogleTest cases) green; `voyabon-cli-determinism` and `cross_build_determinism.cmake` include the local merge path; `voyabon-merge-cli` exercises local clean/conflict and service-backed merge; asset-lock tests cover acquire/status/enforce/release, admin force-unlock, revocation takeover, queue-mode immediacy, preview rejection, and submitter-identity approval execution. `./verify-determinism.sh` (same-host -O0 vs -O2), ASan+UBSan (52/52), TSan (52/52), and `./verify-install.sh` are green; `git diff --check` is clean; cross-architecture determinism remains unproven because `VOYABON_SECOND_CLI_BIN` was not set.
- **Status:** implemented 2026-12-11; Phase 7.1/7.2 complete. Remaining Phase 7 work is semantic document history views, role handoff, and the full Git-plus-API review guide.

## EV-91 - Phase 7.3 audit-backed document history (2026-12-11, post-v1.0 implementation)

- **Context:** EV-90 left the "audit/history views and semantic diffs" roadmap item partial: the append-only audit recorded method/identity/outcome but not which document changed or the resulting etag, approval entries had structured previews but no durable target metadata after execution, and `project.diff` only compares two current documents. Sealed object history exists, but sealed-project documents have no revision store. A review view was needed that works for plaintext and sealed projects without leaking document content into `.voyabon/`.
- **Decision - history is audit-backed and content-free.** Document-affecting calls add `change` (create/update/delete/import/reimport/compile/seal/unseal), the project-relative `document` or `asset` id, the resulting `etag`, `token_role`, and `approval_id` to the existing audit line. Approval entries persist the same fields so the enqueue and execution lines link, including after the service restarts. The new read-only `project.history` filters a bounded 8 MiB tail window, returns at most 500 entries (default 100) newest-first, supports `limit`/`before` paging and `truncated`, skips malformed lines, and computes a `previous_etag` chain. `voyabon history` exposes local mode (direct audit read, optional `--audit-log`) and scoped service mode (`--token`). Content diffs stay in `project.diff`, `object.history|diff`, and approval previews linked by `approval_id`.
- **Decision - no new revision store and no content snapshots.** Storing plaintext snapshots would undo sealed-project confidentiality; storing ciphertext snapshots would require history retention, rotation rewrap, and a second history subsystem. Git remains the plaintext content history, while sealed projects use the existing object history and diff adapters. Because history stores only metadata, it works while the sealed vault is locked and never requires materializing the worktree.
- **Decision - Read scope, not Admin.** Collaboration review needs artists/designers/coders to see the timeline, not just admins. The view exposes token names/roles and document paths already present in audit/manifest metadata, but no secrets, params, content, or content hashes beyond the document etag. The local CLI reads the same-user audit file directly; service mode keeps scopes and audit.
- **Alternatives considered:** (a) Git-backed service history - rejected; the service should not spawn Git, packaging does not guarantee it, and it fails for sealed ciphertext; (b) plaintext or ciphertext snapshot history - rejected as above; (c) a new append-only journal store - rejected; the audit log already is the append-only, deterministic, restart-safe record; (d) storing approval diffs in history - rejected; diff values are document content and would leak sealed plaintext; (e) Admin-only history - rejected; it would make routine review impossible; (f) timestamps - rejected; the project forbids wall-clock nondeterminism and sequence numbers already order events.
- **Dependency/build:** no new third-party dependency. New `src/service/src/document_history.{hpp,cpp}`, a CLI `history` command, the `voyabon-document-history` test target, and the `voyabon-history-cli` shell gate. `voyabon-service` version is 1.12.0; protocol stays 2; the service-hosted MCP server version and API manifest are unchanged (the method is service-only and not a new mutation path).
- **Docs updated:** `documents/roadmap.md` (7.3 delivered), `documents/known-issues.md` (progress, counts, remaining order), `documents/gap-register.md` (current order), `documents/service-security.md` (history metadata/scope/limits), `documents/mcp-conformance.md` (service version and service-only method), `documents/engine-design.md` (collaboration section, tests, counts), `documents/ai-context.md`, `AIHelper.md` (status, modules, data flow, commands, decision, metadata), `README.md`, `AGENTS.md`, `llms.txt`, and this log.
- **Verification:** full `ctest` is 54/54 (505 GoogleTest cases) green; `voyabon-document-history` covers card create/update/delete timelines with actor/role and etag chains, project-wide compile events, pending-plus-executed approval linkage, pending asset import preview targets, denied-write capture, asset filtering and `limit`/`before` paging, code-mode writes, and invalid targets; `voyabon-history-cli` covers local JSON/text determinism, filtering, missing logs, and mutual exclusion. `voyabon-cli-determinism` and `cross_build_determinism.cmake` include local history; `./verify-determinism.sh` (same-host -O0 vs -O2), ASan+UBSan (54/54), TSan (54/54), and `./verify-install.sh` are green; `git diff --check` is clean; cross-architecture determinism remains unproven because `VOYABON_SECOND_CLI_BIN` was not set.
- **Status:** implemented 2026-12-11; Phase 7.3 complete. Remaining Phase 7 work is asynchronous role handoff and the full Git-plus-API review guide.

## EV-92 - Phase 7.4 durable role handoffs (2026-12-12, post-v1.0 implementation)

- **Context:** EV-91 left asynchronous role handoff and the Git-plus-API review guide as the remaining Phase 7 items. Collaboration already had ETags/merge guidance, advisory asset reservations, approval previews, and a content-free audit history, but no durable way to say "this card/asset is the designer's next task" across restarts and roles. The user chose the handoff slice and approved a role-targeted queue model.
- **Decision - handoffs are service-owned advisory coordination, not authorization.** `handoff.create|list|get|accept|decline|complete|cancel` target one card/deck/template/asset by `kind`+`id` at a role (`artist|designer|coder|agent|admin`). A handoff records the target's derived document path or asset id, the source token identity, `to_role`, an optional note (<=256 chars, no controls) and etag snapshot (<=128 chars), state, assignee, closer, and short transition notes. It never stores document content and may target an object that does not exist yet. It does not grant scopes, lock an asset, block writes, or bypass approvals; `asset.lock` and the approval queue remain authoritative. Handoff methods are never queued for approval, even for queue-mode tokens.
- **Decision - durable role queue with a small state machine.** Pending handoffs are accepted or declined by any token whose role matches `to_role`; the assignee completes an accepted handoff; the creator cancels while pending; an admin may cancel any open handoff. Admin `force: true` can accept/decline/complete across roles. Terminal states are `declined`, `completed`, and `cancelled`. One `pending` or `accepted` handoff may exist per target, so responsibility is unambiguous; a new handoff can be created after the previous one closes. State lives in `<project>/.voyabon/handoffs.json` (file `0600`, directory `0700`, atomic replacement, 4 MiB cap, at most 4096 entries) with a sibling `handoffs.lock` for cross-process advisory locking. Ids are monotonic (`hnd_<n>`); there are no timestamps, so outputs stay deterministic. Terminal entries are pruned oldest-first at the cap; if only open entries remain, creation fails with `handoff-cap`.
- **Decision - audit/history linkage without changing the etag chain.** Handoff mutations add `change: "handoff"`, the target `document`/`asset`, the optional snapshot etag, and a new `handoff_id` to the existing audit line. They appear in `project.history` but are coordination events, so the history reader excludes them from `previous_etag` advancement/regression. The new `handoff.*` methods do not require project data, so they work for sealed projects and while the vault is locked; this was verified directly. Notes and target ids are plaintext service metadata under `.voyabon/`, like asset-lock notes.
- **Decision - CLI adapter, no GUI/MCP surface in this slice.** `voyabon handoff list|get|create|accept|decline|complete|cancel` is a scoped service client with `--mine`, state/role/target filters, `--limit`/`--before`, notes, etag snapshots, and admin `--force`. The service manifest exposes the methods in `service_methods`, excludes them from `api_methods`, and lists `handoff_states`. The modern/legacy MCP tool sets and the GUI AI Ops panel are unchanged; the workflow is available to agents through the CLI/service, and GUI/MCP surfacing can consume the same methods later without changing the model.
- **Alternatives considered:** (a) target a specific token id/name - rejected; role-targeted work queues fit `artist -> designer -> coder -> agent` and multiple agents sharing a role; (b) reuse the approval queue - rejected; approvals authorize writes, while handoffs coordinate work and must not become a second gate; (c) auto-acquire an asset lock on acceptance - rejected; implicit locking is surprising and conflates coordination with reservation; (d) gate writes on an accepted handoff - rejected; it would be a second permission system; (e) wall-clock expiry/leases - rejected; nondeterministic, and explicit cancel/admin close is simpler; (f) store handoffs in Git - rejected; notes/state would conflict across clones and sealed projects cannot expose them; (g) allow multiple open handoffs per target - rejected; responsibility must be unambiguous; (h) store etag snapshots as content - rejected; only the optional caller-supplied token is stored.
- **Dependency/build:** no new third-party dependency. New `src/service/src/handoff.{hpp,cpp}`, `handoff.*` entries in the dispatch table/manifest, a CLI `handoff` command, the `voyabon-handoff` GoogleTest target (10 cases), and the `voyabon-handoff-cli` shell gate. `voyabon-service` version is 1.13.0; protocol stays 2; the service-hosted MCP server version and the typed API manifest are unchanged.
- **Docs updated:** `documents/roadmap.md` (7.4 delivered), `documents/known-issues.md` (progress, counts, remaining order), `documents/gap-register.md` (current order), `documents/service-security.md` (handoff store/scopes/advisory boundary), `documents/mcp-conformance.md` (service version and service-only methods), `documents/engine-design.md` (collaboration section, tests, counts), `documents/ai-context.md`, `AIHelper.md` (status, modules, data flow, commands, decision, metadata), `README.md`, `AGENTS.md`, `llms.txt`, and this log.
- **Verification:** full `ctest` is 56/56 (515 GoogleTest cases) green; `voyabon-handoff` covers the create/accept/complete lifecycle, role filters, queue-mode immediacy, audit/history links and etag-chain isolation, permission denials and admin force, cancel rules and terminal-state conflicts, open-target conflicts and validation, asset targets, persistence/permissions across restart, sealed/locked operation, manifest exposure, and malformed-store fail-closed behavior; `voyabon-handoff-cli` covers CLI create/list/mine/accept/complete, JSON determinism, history linkage, terminal-state errors, and argument validation. `./verify-determinism.sh` (same-host -O0 vs -O2), ASan+UBSan (56/56), TSan (56/56), `./verify-install.sh`, and `git diff --check` are green; cross-architecture determinism remains unproven because `VOYABON_SECOND_CLI_BIN` was not set.
- **Status:** implemented 2026-12-12; Phase 7.4 complete. Remaining Phase 7 work is the full Git-plus-API review guide.

## EV-93 - Phase 9 documentation/onboarding after the renderer (2026-12-12, planned; renumbered Phase 10 by EV-97)

- **Context:** The README review compared GitHub's README guidance, Make a README, the jehna template, and the Godot, Bevy, raylib, O3DE, and Unreal Engine READMEs. The official `EpicGames/UnrealEngine` repository is gated, so a public UE5-era source mirror was used. Voyabon's README is technically strong but lacks visual proof, a quick-start block, a TOC, a compact status/platform callout, and contribution/security/support sections; its status prose is long, and screenshots would be stale before Phase 8a.
- **Research basis:** [GitHub Docs - About READMEs](https://docs.github.com/en/repositories/managing-your-repositorys-settings-and-features/customizing-your-repository/about-readmes), [Make a README](https://www.makeareadme.com/), [jehna/readme-best-practices](https://github.com/jehna/readme-best-practices), and the [Godot](https://github.com/godotengine/godot/blob/master/README.md), [Bevy](https://github.com/bevyengine/bevy/blob/main/README.md), [raylib](https://github.com/raysan5/raylib/blob/master/README.md), [O3DE](https://github.com/o3de/o3de/blob/development/README.md), and [UE5 source mirror](https://github.com/Modding-Zaibatsu/ue5-polaris/blob/main/README.md) READMEs.
- **Decision - add Phase 9 after Phase 8a (renumbered Phase 10 by EV-97).** What was then Phase 9 is a docs-only phase that activates after Phase 8a's renderer/editor integration and a presentable GUI/viewport (now also after Phase 9's cross-platform distribution). It does not require Phase 8b; screenshots are refreshed if 8b materially changes the visuals. It is the final documentation phase in the current roadmap.
- **Decision - hybrid README style.** Use Godot's beginner-friendly product/quick-start approach (pitch, visuals, feature highlights, community) plus Unreal's source-onboarding rigor (platform prerequisites, build-from-source, branch/release policy, licensing, contribution terms, limitations/troubleshooting). Keep the detailed commands and docs map, but shorten phase history and link to the roadmap and decision log.
- **Scope - Phase 10 deliverables (originally Phase 9).** README rewrite with a TOC, screenshot/GIF from the real renderer, quick start, status/platform/maturity, feature highlights, docs map, workspace/architecture, build/test/install, branch/release policy, limitations/troubleshooting, contributing, security, and license; `CONTRIBUTING.md`, `SECURITY.md`, and `SUPPORT.md`; `CODE_OF_CONDUCT.md` only if external contributions are opened; clean-checkout command/link verification and count refresh.
- **Not in scope:** a docs site, a marketing site, hosted CI, runtime/API changes, Phase 8 implementation, or a second mutation path. No screenshot mockups.
- **Alternatives considered:** (a) rewrite the README now - rejected because pre-renderer screenshots would be stale and less convincing; (b) copy Unreal's style wholesale - rejected because Voyabon is small and needs a friendlier entry point; (c) copy Godot's style wholesale - rejected because Voyabon is source-first and needs build/platform/licensing detail; (d) make docs a Phase 8 work item - rejected; docs should follow the visual milestone and remain separately verifiable; (e) add a docs site now - rejected as scope creep until the README and contribution surface are complete.
- **Docs updated:** `documents/roadmap.md` (Phase 9 section, current phase, gap guardrail, risk row), `AIHelper.md` (status, not-done, decision D-74, metadata), `documents/known-issues.md` (remaining order), `documents/gap-register.md` (exclusion/order), `documents/ai-context.md`, `documents/engine-design.md`, `README.md`, `AGENTS.md`, `llms.txt`, and this log.
- **Verification:** docs-only change; `git diff --check` and `./verify.sh` are the gates. Phase 10 execution adds the README/screenshot/link check and clean-checkout quick-start verification.
- **Status:** planned 2026-12-12; renumbered Phase 10 by EV-97 (Phase 9 is now cross-platform builds and distribution); queued after Phase 9 and Phase 8a's renderer/editor integration, not activated.

## EV-94 - Phase 7 completion: Git-plus-API review guide (2026-12-12, post-v1.0 documentation)

- **Context:** EV-92 left the Git-plus-API review guide as the final Phase 7 item. The primitives were implemented and tested, but users and agents had no single reference for ETag write discipline, merge-preview application, asset reservations, history/diff review, queue-mode approvals, role handoffs, plaintext versus sealed Git practice, or the advisory limits.
- **Decision - one dedicated guide, no new code or authority.** `documents/collaboration.md` is the Phase 7 review reference. It documents the service-mediated and embedded/Git-only modes, token roles and approval modes, `expectedEtag` write loops and `version-mismatch` recovery, deterministic three-way merge semantics and CLI/service usage, applying a clean merge with the preview ETag, asset lock acquire/status/release and advisory limits, content-free history plus content-diff tools, approval stale re-review and exactly-once decisions, handoff state transitions and admin force, a review checklist, sealed-project review, troubleshooting, and the Phase 7 exit-criteria evidence. The guide explicitly records that embedded CLI/GUI writes bypass service audit/locks/approvals/handoffs and that the GUI's card/deck saves currently omit `expectedEtag`.
- **Decision - Phase 7 is complete.** The roadmap exit criteria are satisfied by the delivered ETag preconditions, merge previews with JSON Pointer conflicts, asset reservations, history, handoffs, sealed-project coverage, and this review guide. No service version, schema, dependency, API, or mutation path changes. Phase 8 remains deferred and the documentation/onboarding phase (now Phase 10 after EV-97) stays queued after Phase 8a.
- **Docs updated:** new `documents/collaboration.md`; `documents/roadmap.md` (Phase 7 complete and exit criteria; gap guardrail/risk row); `documents/known-issues.md` (status, Phase 7 progress, remaining order, final summary); `documents/gap-register.md` (Phase 7 delivered, current order, guardrail); `documents/service-security.md` (status and guide link); `documents/engine-design.md` (status and collaboration section); `documents/ai-context.md` (status and related docs); `AIHelper.md` (status, not-done, docs map/data flow, decisions D-63/D-73/D-75, current status, metadata); `README.md`; `AGENTS.md`; `llms.txt`; and this log.
- **Alternatives considered:** (a) extend `service-security.md` only - rejected because it is the security/threat-model reference, not a day-to-day review workflow; (b) put the guide in the README - rejected because it would lengthen an already long entry point and be replaced in Phase 10; (c) add a GUI/MCP guide surface now - rejected; the CLI/service paths are complete, and GUI/MCP surfacing is a separate decision; (d) claim the guide enforces behavior - rejected; locks and handoffs are advisory and the guide says so.
- **Verification:** documentation-only change. `git diff --check` is clean, and `./verify.sh` is green (configure/build + 56/56 ctest) even though no source, CMake, schema, dependency, or format files changed. Link/path review covers the new guide and the updated references.
- **Status:** implemented 2026-12-12; Phase 7 complete. Remaining project work is Phase 9 cross-platform builds and distribution (EV-97), Q-08 cross-architecture determinism, Q-06's public-repo CI workflow, Q-20 code-mode hardening if the threat model changes, deferred P5.7 external MCP, the paused Phase 8 renderer milestones, and the queued Phase 10 documentation/onboarding pass.

## EV-95 - Phase 8a activation and M8.0 SDL_GPU/ImGui spike (2026-12-12, post-v1.0 activation)

- **Context:** Phases 1-7 were complete and no implementation phase was active. The user asked what was next and chose to activate Phase 8a rather than defer it behind P5.7 or Q-20. The Phase 8 activation gate required Phases 1-7 to be stable (they are), an explicit user decision, an `EV` entry, and the open activation decisions to be recorded (`2d-renderer.md` section 13). This entry records that activation and the first slice.
- **Decision - Phase 8a is activated; Phase 8b is not.** The approved slice is M8.0-M8.5: SDL_GPU renderer foundation, headless draw list/camera/batcher, pixel renderer, editor SDL_GPU migration, paper tier, and mobile path. Phase 8b (runtime, scene/authoring, physics, audio, player) remains deferred until Phase 8a completes. No gap-register work is activated.
- **Activation decisions:**
  1. "Main renderer" means game content only. ImGui remains the editor UI and is not replaced.
  2. Desktop/WSL first. SDL_GPU is the only game-viewport backend; the GLES3/bgfx fallback decision moves to M8.5, where mobile coverage is evaluated.
  3. Lighting starts at tier 0/1 (baked plus forward normal-mapped sprites, 4-8 lights). Shaped light/shadow textures remain the optional paper-tier item, not M8.0 scope.
  4. Sprite/atlas/animation document paths and atlas pack layout are decided in M8.1; no typed sprite documents exist yet.
  5. The first integration renders game content into an offscreen texture shown through ImGui; direct swapchain presentation belongs to Play/player.
- **M8.0 result.** New `src/render2d/` CMake target `voyabon-render2d-spike` (diagnostic, not installed): SDL_GPU device, claimed window, swapchain, an offscreen 480x270 RGBA8 target, the ImGui SDL_GPU3 backend, a nearest-sampled `ImGui::Image` composite, `--probe`, bounded `--frames`, and a windowless `--verify` pixel readback. It deliberately uses ImGui's embedded SPIR-V shaders; custom sprite/composite pipelines and the SDL_shadercross decision remain M8.1/M8.2 work. The spike is presentation-only and does not read or write project/duel state.
- **Alternatives considered:** (a) activating Phase 8b or the gap register now - rejected; the renderer foundation is the prerequisite and the gap register is unscheduled by rule; (b) replacing ImGui with the new renderer - rejected; M8.0's scope is game content and ImGui is the editor UI; (c) adding SDL_shadercross in M8.0 - rejected; ImGui's embedded shaders prove the device/swapchain/offscreen/composite path, and the pinned dependency process is only needed when custom pipelines land; (d) making `--verify` a ctest gate - rejected; a Vulkan device is not guaranteed on every machine, and the plan says GPU smoke is not part of the default headless gate; (e) reading back the swapchain - rejected; swapchain readback is not portable, so verify renders into an offscreen target instead.
- **Dependency/build:** no new third-party dependency. SDL3 3.4.22 and the pinned ImGui commit already provide SDL_GPU and the SDL_GPU3 backend. New `src/render2d/CMakeLists.txt` and `src/render2d/src/spike_main.cpp`; the root CMake adds `src/render2d`. The spike compiles the ImGui core and SDL3/SDL_GPU3 backends directly, like `voyabon-gui`; M8.1 introduces the `voyabon-render2d` library target.
- **Docs updated:** `documents/roadmap.md` (Phase 8a activated, current phase, risks/gap guardrail), `documents/2d-renderer.md` (status and activation checklist), `documents/known-issues.md` (Q-13 and remaining order), `documents/engine-design.md` (deferred 2D section status), `documents/gap-register.md` (activation note), `AIHelper.md` (status, folder structure, decisions, metadata), `README.md`, `llms.txt`, and this log.
- **Verification:** `voyabon-render2d-spike --probe` creates a Vulkan device with SPIR-V; `--frames 120` and `--debug --frames 30` render and exit 0 with swapchain `B8G8R8A8_UNORM`; `--verify` renders the composite into an offscreen target, downloads the center pixel, and returns exactly `0,255,0`, proving the offscreen target and nearest composite path. All runs used **llvmpipe/Mesa 25.2.8 software Vulkan** under WSLg/XWayland; no hardware Vulkan ICD was available in this session, so the milestone's real-GPU run remains open. The full `./verify.sh` gate (build + 56/56 ctest) and `./verify-sanitizers.sh` (ASan+UBSan and TSan builds + 56/56 each) are green; the spike is not added to ctest. A direct ASan run of the spike's `--verify` reports third-party one-time leaks in SDL's X11 driver and the Vulkan loader; those allocations are outside the project's own code and are not part of the gate.
- **Status:** Phase 8a activated 2026-12-12; M8.0 delivered. M8.1 (headless draw list/camera/batcher/NullDevice) is next. The `voyabon-render2d` library, pixel renderer, editor SDL_GPU migration, paper tier, mobile path, and Phase 8b do not exist yet.

## EV-96 - Phase 8a M8.1 headless renderer core (2026-12-12, post-v1.0 implementation)

- **Context:** EV-95 activated Phase 8a and delivered only the diagnostic M8.0 SDL_GPU/ImGui spike. M8.1 was the next milestone: a headless draw-list/camera/batcher foundation with a `NullDevice`, before any custom shaders, SDL_GPU pipelines, or editor migration. The user asked what was next, chose the headless-core recommendation, and authorized implementation.
- **Decision - SDL-free core first.** The new `voyabon-render2d` static library contains `types.hpp` (`Vec2`, `Rect`, `Color`, `Mat3`, typed handles), `draw_list.hpp` (flat sprite/quad/text records plus separate lights), `camera.hpp`, `atlas.hpp`, `batcher.hpp`, `gpu_device.hpp`, `null_device.hpp`, and `renderer.hpp`. The library has no SDL or ImGui dependency; `voyabon-render2d-spike` remains a separate diagnostic executable. The SDL_GPU backend (`backend_sdlgpu.cpp`) and shaders stay M8.2.
- **Decision - painter's order is not texture-sorted.** The implemented sort key is `(layer, order, ySortDepth)`, with stable insertion order for ties. Texture, material, and blend are batch-compatibility keys, not reordering keys: reordering equal-layer/equal-order sprites by texture would change overlap results. Only consecutive compatible draws batch; overlap-aware reordering remains deferred. Non-y-sorted items on the same layer/order draw before y-sorted items, which compare destination bottom/quad base and keep insertion order for equal depths.
- **Decision - allocation-light, deterministic batching.** `DrawList` stores one flat variant vector and separate lights; `QuadBatcher` sorts an index vector with `std::stable_sort`, culls sprites by rotated world AABB and quads by rect, then emits four vertices/six indices per visible quad into reusable vertex/index streams with 32-bit indices. `BatchData` records texture/material/blend batch breaks and `firstIndex`/`indexCount`. Text is stored but emits no geometry and acts as an explicit batch barrier until the M8.2 bitmap-font pipeline; lights feed the later light-accumulation pass, not the sprite stream.
- **Decision - atlas metadata and document paths.** `Atlas` uses 1-based page/region ids, validates source bounds/pivot/PPU/nine-slice/trim, and computes a normalized UV rect with a configurable half-texel inset. Sprite draws carry texture size and source inset explicitly so UV normalization is deterministic and does not require a device lookup. M8.1 decides the project-relative sprite directories: `sprites/`, `atlases/`, and `animations/`; typed schemas and asset-pipeline adapters remain M8.2/M8.3 work.
- **Decision - headless frame capture.** `NullDevice` owns the frame sequence, copies submitted vertices/indices/batches (shifting offsets across multiple submissions), rejects out-of-order begin/submit/end calls, and records FNV-1a hashes. `Renderer2D` builds, submits, and returns batch/draw-call stats. This gives deterministic batch snapshots without a display or Vulkan device.
- **Alternatives considered:** (a) start with the SDL_GPU pixel renderer - rejected; batch semantics and camera math would be untestable without a GPU; (b) sort by texture within equal layer/order - rejected because it changes painter's order for overlapping sprites; (c) use a full ECS/scene model now - rejected; the flat `DrawList` is the boundary and a scene can feed it later; (d) batch text via ImGui or a placeholder font - rejected; M8.2 owns the bitmap-font pipeline; (e) add SDL_shadercross now - rejected; no custom shaders exist until M8.2, and the pinned dependency process should run with that work; (f) use normalized UVs in the sprite record - rejected for M8.1 because source-pixel rects match atlas metadata and make the half-texel inset explicit; (g) use `std::sort` with a sequence tie-breaker - rejected; `stable_sort` expresses the documented requirement directly and 1,000 items are trivial.
- **Dependency/build:** no new third-party dependency. New `src/render2d/include/voyabon/render2d/*.hpp`, `src/render2d/src/{atlas,backend_null,batcher,camera,draw_list,renderer}.cpp`, the `voyabon-render2d` static library target, and the `voyabon-render2d-tests` target/test. The spike and root subdirectory registration are unchanged; the library is not installed and no GUI target links it yet.
- **Verification:** 26 GoogleTest cases cover camera pan/zoom/rotation/pixel-perfect snapping/invalid configuration, atlas UV insets and validation, draw-list storage, single-sprite/quad geometry, rotation around pivots, texture/material/blend batch breaks, stable insertion order, layer/order/y-sort ordering, culling and margins, text barriers, invalid sprites, 1,000 sprites in one batch, 1,000 alternating-texture batch breaks, rebuild determinism, and `NullDevice` capture/ordering. The 1,000-sprite snapshot is pinned to vertex hash `0x1cffd96ec2b37c69` and index hash `0x0938a3ce8d8806a5`. `./verify.sh` is 57/57 ctest green (541 GoogleTest cases); `./verify-sanitizers.sh` is green for ASan+UBSan and TSan (57/57 each); `./verify-determinism.sh` is green for the CLI gate; `./verify-install.sh` is green (the library is not installed); the new sources pass clang-format dry-run; `git diff --check` is clean. The M8.0 hardware-GPU run remains pending and is unaffected by this milestone.
- **Status:** implemented 2026-12-12; M8.1 complete. M8.2 (low-res pixel renderer, nearest composite, sprite/text shaders, SDL_GPU backend) is next. The `voyabon-render2d` library now exists, but the pixel/paper renderers, shader toolchain, editor SDL_GPU migration, mobile path, and every Phase 8b system do not.

## EV-97 - Phase 9 cross-platform builds and distribution (2026-12-12, post-v1.0 planning)

- **Context:** The user asked for multi-OS buildability, with Windows x64 binaries first, then native SteamOS/Steam Linux Runtime 4.0, macOS arm64, major Linux distributions, and ChromeOS. The repository is currently WSL/Linux-only: the root `CMakeLists.txt` hard-fails libsodium on non-UNIX and `src/service/CMakeLists.txt` hard-fails on `WIN32`; the service/vault use POSIX sockets, `flock`, `mkstemp`, `O_NOFOLLOW`, `0600`/`0700` permissions, `getuid`, `/dev/urandom`, and Linux core-dump suppression. The user approved the portability plan and asked for it to be the next and final major phase before small roadmap items. The detailed matrix, toolchains, recipes, and limits are in [`platforms.md`](platforms.md).
- **Research basis (2026-12-12):** Valve's Steam Runtime README recommends **Steam Runtime 4 'steamrt4'** and the `registry.gitlab.steamos.cloud/steamrt/steamrt4/sdk` container for new native Linux games, with **Steam Linux Runtime 4.0** selected in Steamworks; SteamOS 3.9.x is current and the 2026 Steam Machine (x86_64)/Steam Frame (arm64) run SteamOS. Microsoft's Visual Studio 2026 18.11 ships **MSVC 14.51** (C++23 feature-complete except modules in IntelliSense; full `/std:c++23` with 14.52) and Windows SDK 10.0.26100. **libsodium 1.0.22** (April 2026) supports VS 2026 and ships pinned prebuilt MSVC (`/MT`) and MinGW archives. **macOS 27 Golden Gate** (September 2026) ended Intel support; Xcode 27 requires Apple silicon and ships Apple Clang 21. CMake 4.5.1 is current. GitHub Actions standard runners are free for public repositories (this repository is public), so a Windows/macOS/Linux matrix costs nothing; larger runners and private-repository minutes are excluded. Google is reported to be rebasing ChromeOS on Android ("Project Aluminium"); Crostini remains the immediate Linux path.
- **Decision - add Phase 9 now and make it the next/final major phase.** Phase 9 is "Cross-platform builds and distribution"; the existing documentation/onboarding phase (EV-93) is renumbered **Phase 10** and remains the small follow-up. Phase 8a stays active with M8.0/M8.1 delivered; M8.2-M8.5 are paused/re-sequenced after Phase 9 unless the user reorders. Phase 8b remains deferred. Phase 9 is scheduled, not started; the user will trigger implementation.
- **Decision - target matrix and toolchains:**
  1. **Windows x64:** MSVC 14.51+ (VS 2026) authoritative, static CRT `/MT`, UCRT, Windows 10 1809+; clang-cl 21 + xwin for WSL-local builds and Wine smoke tests; first artifact `voyabon-mcp` plus the engine libraries, then service/vault, then CLI/GUI; ZIP + NSIS and PDBs.
  2. **SteamOS:** build in the pinned **steamrt4 SDK container** and target **Steam Linux Runtime 4.0**; Wayland/gamescope/Vulkan; the editor ships via Flatpak/Steam and exported games use SLR4; a Steamworks account/app id is required only for actual distribution, not for local runtime testing.
  3. **macOS:** arm64, deployment target macOS 14+, Xcode 27/Apple Clang 21, Metal, `.app`/DMG; ad-hoc signing now, notarization later (requires an Apple Developer account).
  4. **Linux distros:** manylinux_2_28 (glibc 2.28) release build; DEB/RPM/TGZ/AppImage/Flatpak; distro matrix.
  5. **ChromeOS:** Crostini `.deb`/tarball now; Android APK later.
  6. **CI:** GitHub Actions on public-repo standard runners (`windows-2025`, `macos-26`, `ubuntu-24.04/26.04`, steamrt4/manylinux container jobs); this supersedes the "no hosted CI by design" decision (EV-27) for release gates.
  7. **Determinism:** same-architecture cross-OS gate (x86_64 Windows/Linux; arm64 macOS separately); cross-architecture remains Q-08.
- **Decision - a platform layer, not per-call `#ifdef`s.** Add an internal `voyabon-platform` library for atomic file writes, bounded reads, owner-only permissions/ACLs, file locks, temp/user directories, random bytes, process ids, memory locking, core-dump policy, console/argv UTF-8, detached process spawn, and sockets. The service/vault/GUI/CLI use it; it is not a mutation path. Windows service transport is AF_UNIX (Windows 10 1803+) with a short `%LOCALAPPDATA%` path and a loopback-TCP fallback, `LockFileEx`, and final-path, case-insensitive, reparse-point-safe containment. macOS needs `SO_NOSIGPIPE`, `sun_len`, and `<sys/time.h>`. All file I/O becomes binary; LLP64 and UTF-8 path bugs are fixed first.
- **Not in scope:** Phase 8b runtime/scene/physics/audio, an Android editor, a web/WASM player, bitwise cross-architecture determinism, a separate isolated key process, an encrypted manifest, hosted CI for private repositories/larger runners, or any second mutation path. Windows/macOS service parity has documented same-user, ACL, and core-dump limits.
- **Alternatives considered:** (a) MinGW/llvm-mingw as the primary Windows toolchain - rejected; MSVC is the most future-proof Windows ABI and libsodium/SDL3/QuickJS support it; (b) native MSVC only - rejected because the user develops in WSL, so clang-cl+xwin is the local convenience path; (c) build only the CLI first - rejected; CLI/GUI link `voyabon-service`, so `voyabon-mcp` + engine is the earliest real Windows artifact; (d) target SteamOS by linking host libraries - rejected; Valve recommends the SLR4 SDK container; (e) universal macOS binary - rejected for now because macOS 27 ended Intel support and it doubles signing/validation; (f) cross-architecture determinism now - rejected; same-arch cross-OS is the release gate and Q-08 remains open.
- **Docs updated:** `documents/roadmap.md` (new Phase 9, Phase 10 renumber, current phase, scope, dependencies, risks, gap guardrail), new `documents/platforms.md`, `AIHelper.md`, `AGENTS.md`, `documents/known-issues.md` (Q-06/Q-08/Q-13 and new platform limits), `documents/engine-design.md` (build/platform layer), `documents/blueprint.md` (platform target), `documents/service-security.md` (Windows/macOS transport and limits), `documents/2d-renderer.md` (DXBC/DXIL/MSL/METALLIB and SDL_shadercross), `documents/migration-to-native-linux.md` (addendum), `documents/gap-register.md` (Phase 9/10, hosted CI), `documents/ai-context.md`, `README.md`, `llms.txt`, and this log.
- **Verification:** documentation-only at this point. `git diff --check` and a full doc link/path review are the gates; `./verify.sh` remains the code gate and is unaffected. Phase 9 implementation adds the Windows/macOS/SteamOS/manylinux build and test gates.
- **Status:** scheduled 2026-12-12; Phase 9 is the next major phase, not started. Implementation awaits the user's go-ahead.

## EV-98 - Phase 9 P9.0 foundation: voyabon-platform, presets, and portability fixes (2026-12-12, updated 2026-12-13, post-v1.0 implementation)

- **Context:** EV-97 scheduled Phase 9 but left implementation awaiting a user go-ahead. The user asked what was next and then authorized P9.0. The repository was Linux-only: no `src/platform/`, no `CMakePresets.json`, the root CMake hard-failed libsodium on non-UNIX, and the vault/service used POSIX file APIs directly. P9.0 is the shared foundation for every later platform, so it starts before Windows P9.1.
- **Decision - one internal portability library, no new mutation path.** New `voyabon-platform` static library (`src/platform/`) exposes a small dependency-free API: `PlatformError`, `FileLock`/`acquireFileLock` (shared/exclusive, blocking or try), `readFileBounded` (regular files only, symlink/reparse rejection, size caps), `writeFileAtomic` (same-directory temp, owner-only file, flush, atomic replace), `ensurePrivateDirectory`, `randomBytes`, `processId`, `hardenProcess`, `lockMemory`/`unlockMemory`, `configureStandardStreams`, UTF-8 path conversions, `commandLineArguments` (wide command line on Windows), `spawnDetached`, `LocalSocket` (AF_UNIX listen/connect/accept/send/receive), and per-user config/runtime directory resolution. It is linked by the vault, service, CLI, GUI, and MCP but is not a second API and does not change the typed mutation path.
- **Decision - POSIX first, Windows source present but unverified.** The POSIX implementation is complete and tested. A Windows implementation is included (`CreateFileW`/`ReadFile`/`WriteFile`, `MoveFileExW`, `LockFileEx`, `BCryptGenRandom`, `VirtualLock`, `_setmode` binary stdio, UTF-8 console code pages, `CommandLineToArgvW`, `CreateProcessW`, Winsock AF_UNIX) but is not compiled or tested in this environment; owner-only NTFS ACLs, the service Winsock transport, and reparse-point containment remain P9.2. No platform is claimed as supported.
- **Migrations in this slice:** `voyabon-vault` storage uses the platform for private directories, atomic sealed/envelope writes, and bounded reads; the service `internal.cpp` uses the platform for directory creation, `0600` atomic writes, process hardening, and OS randomness (randomHex now returns `std::expected`); the approval, asset-lock, and handoff guards hold `platform::FileLock` instead of `flock` descriptors. The CLI, MCP, service, and GUI entry points reconstruct UTF-8 arguments through the platform; the GUI external editor uses `spawnDetached`; vault/service state directories resolve through the platform user config/runtime helpers; the vault test uses `platform::processId`; CLI unsigned options use `std::from_chars` (LLP64-safe, no locale dependence). Replay JSONL writer/reader open in binary mode; CLI, MCP, and service set binary/UTF-8 standard streams at startup.
- **Build system:** `cmake_minimum_required` is now 3.24. New `CMakePresets.json` defines the verified `linux-debug`/`linux-release`/`linux-asan`/`linux-tsan` presets plus planned `windows-msvc-release`, `windows-clangcl-xwin-release`, `steamrt4-release`, `macos-arm64-release`, and `manylinux-release` presets. New `cmake/toolchains/windows-clangcl-xwin.cmake`. libsodium is now an imported target; Unix keeps the pinned autotools `ExternalProject`, while non-Unix configures from `VOYABON_SODIUM_ROOT` (prebuilt `include/sodium.h` + `lib`) and fails closed when missing. `Threads::Threads` is linked explicitly by replay, service, MCP, and GUI. Portable gate scripts (`cmake/verify.cmake`, `cmake/verify-sanitizers.cmake`, `cmake/verify-determinism.cmake`) replace the bash logic; the `verify*.sh` files are thin wrappers. Windows-specific test guards keep POSIX transport/shell gates out of the Windows ctest set until P9.2/P9.3.
- **Alternatives considered:** (a) start P9.1 Windows directly - rejected; the shared file/lock/random/preset layer is the prerequisite and would otherwise be duplicated; (b) rewrite the service socket transport now - rejected; sockets and ACLs are P9.2 and would expand this slice; (c) make Windows CI the first deliverable - rejected; no Windows build exists yet and a failing matrix would prove nothing; (d) use `std::filesystem` permissions only - rejected; they do not provide `O_NOFOLLOW`/reparse-safe bounded reads or advisory locks; (e) keep the vault's private POSIX helpers - rejected; that is the duplication P9.0 exists to remove.
- **Verification:** `cmake -B build -G Ninja` and a full build are green. `ctest` is 58/58 (new `voyabon-platform` 12 cases covering atomic replace, 0600/0700 modes, bounded/symlink/directory reads, missing paths, lock contention, randomness, UTF-8 paths/argv, process helpers, detached spawn, user/runtime directories, and local-socket exchange). `voyabon-vault` (22 cases) and `voyabon-service` (8 cases) pass after the migration. `./verify-sanitizers.sh` is green for ASan+UBSan and TSan (58/58 each) and `./verify-determinism.sh` is green with every CLI gate byte-identical between `-O0` and `-O2`; both now run through the portable CMake scripts. `./verify-install.sh` is green (install, installed CLI/GUI/MCP/service smoke, TGZ + checksum, license bundle). Windows/macOS/SteamOS/manylinux presets are defined but not yet exercised.
- **Docs updated:** `documents/platforms.md` (status, presets, libsodium root), `documents/roadmap.md` (Phase 9 P9.0 started), `documents/known-issues.md` (Q-21 partial), `AIHelper.md` (status, folder/targets, current phase, metadata), `AGENTS.md`, `README.md`, `llms.txt`, and this log.
- **Status:** implemented 2026-12-12; P9.0 foundation started (not the whole phase). P9.1 Windows engine/MCP, P9.2 Windows service/vault (ACLs + Winsock transport), P9.3 CLI/GUI packaging, P9.4-P9.7 other platforms, and P9.8 cross-OS verification remain. The service-adapter shell gates and install/package smoke are still POSIX-only. No platform support is claimed beyond WSL Linux.

## EV-99 - Phase 9 P9.1 started: engine/MCP component split and clang-cl+xwin cross-build (2026-12-13, post-v1.0 implementation)

- **Context:** P9.0 closed and the user asked for the next step. P9.1 is the Windows engine/MCP gate, but no Windows toolchain or libsodium prefix was installed. The engine/MCP modules themselves are portable; the blocker was that the service/vault/CLI/GUI (and libsodium) were unconditional.
- **Decision - component options.** Added `VOYABON_BUILD_SERVICE`, `VOYABON_BUILD_CLI`, and `VOYABON_BUILD_GUI` (default ON). Disabling the service also disables the CLI/GUI, skips libsodium/vault/service, and removes service-backed tests; install/package target lists and test registrations follow the options. This makes the engine/MCP subset buildable without libsodium and is required for P9.1 before P9.2.
- **Decision - engine-only presets.** `linux-engine-release`, `windows-engine-msvc-release`, and `windows-engine-clangcl-xwin-release` configure the subset; the full presets remain the release recipes. Windows tests that still require POSIX transport or bash stay unregistered on Windows until P9.2/P9.3.
- **Decision - portable Wilson interval.** `src/balance/src/report.cpp` replaced `unsigned __int128` with explicit high/low-word 128-bit multiply/divide helpers because MSVC has no `__int128` and clang-cl required `__udivti3` from compiler-rt. The output was compared byte-for-byte against the pre-change `voyabon balance` report and is identical.
- **Toolchain findings.** The xwin MSVC STL requires clang 19 or newer (Clang 18 fails with STL1000), so the documented convenience floor is clang-cl 19+ (20.1.2 tested). Cross-build manifest linking requires `llvm-mt`; the toolchain now sets `CMAKE_MT`. The xwin SDK was downloaded locally (not vendored).
- **Verification:** Linux full gate is 58/58 and the engine-only configuration is 29/29 (`build-engine`); `./verify-determinism.sh` remains byte-identical. The clang-cl 20 + xwin `windows-engine-clangcl-xwin-release` configure and build succeed, compiling `platform_win32.cpp` and producing x64 PE files including `voyabon-mcp.exe` and the engine test executables. Windows test execution was attempted under a locally extracted Wine 9; Wine could not initialize its prefix cleanly in this image (`SHGetFolderPathW`/`CreateDialogParamW` stubs, `kernel32.dll` load failure), so **no Windows test has run**. The MSVC gate and cross-OS output comparison also remain.
- **Docs updated:** `documents/roadmap.md` (P9.1 started), `documents/platforms.md` (engine-only recipes, clang 19+, honest status), `documents/known-issues.md` (Q-21), `documents/engine-design.md`, `documents/migration-to-native-linux.md`, `AIHelper.md`, `README.md`, `llms.txt`, `AGENTS.md`, the manual `.github/workflows/windows-engine.yml` job, and this log.
- **Status:** P9.1 in progress, not complete. Next: native MSVC build, Windows test execution/CI, MCP smoke, then P9.2 service/vault with a pinned libsodium archive.

## EV-100 - Phase 9 P9.1 native MSVC engine/MCP gate and cross-OS fixed-seed check (2026-12-13, post-v1.0 verification)

- **Context:** EV-99 left P9.1 with an engine-only clang-cl+xwin cross-build but no native MSVC build,
  no Windows test execution, and no cross-OS output comparison. The Windows host has VS 2026
  Community 18 (MSVC 14.52.37025), Windows SDK 10.0.26100, and the VS-bundled CMake 4.3.1 + Ninja, so
  the native engine/MCP gate could be exercised directly through the Windows toolchain while keeping
  WSL as the working environment.
- **Finding - presets broke exception handling.** The Windows presets replaced `CMAKE_CXX_FLAGS` with
  only `/utf-8 /permissive- /Zc:__cplusplus`, dropping the MSVC defaults (including `/EHsc`, `/GR`,
  `/DWIN32`, `/D_WINDOWS`). Caught `nlohmann::json` parse errors then aborted with exit code 3 (the
  invalid-card and malformed-report tests) and `voyabon-mcp-transport` terminated with 0xC0000409
  after the malformed-JSON line. The encoding flags now come from `add_compile_options` under MSVC;
  the presets no longer replace the compiler flags, so `/EHsc` and the other defaults survive.
- **Windows portability fixes:**
  - New `platform::pathFromGenericUtf8` drops the URI-style leading slash before a Windows drive
    letter (`/C:/x` -> `C:/x`); `voyabon-lsp` uses it for `file://` URIs and uses
    `pathFromUtf8`/`pathToUtf8` instead of ANSI `path::string()` for plain paths and URI output.
  - The platform test compares UTF-8 paths through `pathToUtf8`; `path::string()` uses the ANSI code
    page on Windows and throws for `café-λ`.
  - The MCP audit logger truncates once at launch and appends/closes per record, so Windows can
    remove a project tree while the server is alive; tests close their read handles before cleanup
    and clear stale counter-named temp directories.
- **Verification:** `windows-engine-msvc-release` (Ninja from a Developer Prompt, MSVC 14.52) and the
  VS "18 2026" generator build of the same subset both configure, build, and pass **29/29** tests on
  Windows 11. The Linux full gate remains **58/58** (554 GoogleTest cases); `./verify-determinism.sh`,
  `./verify-install.sh`, and `./verify-sanitizers.sh` are green. Cross-OS: identical MCP session
  bytes for `initialize` + fixed-seed `run_simulation` (16 matches, one job, seed override 424242) +
  `check_project` with simulation on Linux x86_64 and Windows x64 (4,955 bytes, SHA256
  `3a95cfb1...`). The hosted `windows-2025` workflow has not run, the clang-cl+xwin path was not
  re-run in this session, and the Windows service/CLI/GUI remain P9.2/P9.3.
- **Docs updated:** `documents/platforms.md` (native status, recipes, determinism evidence),
  `documents/roadmap.md` (P9.1 workstream), `documents/known-issues.md` (Q-06/Q-21/Q-22),
  `documents/engine-design.md`, `documents/ai-context.md`, `documents/migration-to-native-linux.md`,
  `AIHelper.md`, `README.md`, `llms.txt`, `AGENTS.md`, and this log.
- **Status:** P9.1 native MSVC build, Windows test execution, MCP smoke, and same-architecture
  cross-OS fixed-seed comparison are verified locally. Remaining P9.1: a green hosted
  `windows-2025` workflow run; the full Windows service/vault (P9.2) and CLI/GUI packaging (P9.3)
  follow.

## EV-101 - Phase 9 P9.1 closeout: green hosted Windows engine/MCP gate (2026-12-13, post-v1.0 verification)

- **Context:** EV-100 verified the P9.1 engine/MCP subset natively but left the hosted `windows-2025`
  run as the only promotion gate. The first `workflow_dispatch` run failed before setup:
  `actions/checkout@v4` initialized a SHA-1 repository and then tried to fetch this repository's
  64-character SHA-256 commit id, which it treated as a missing ref (`fatal: couldn't find remote
  ref cf600f...`).
- **Decision - plain clone for SHA-256 repositories.** The workflow replaces checkout with
  `git clone --depth 1`, `git fetch --depth 1 origin "$GITHUB_REF"`, and
  `git checkout --force FETCH_HEAD`. A clone negotiates the object format from the server; fetching
  the event ref avoids raw-SHA wants and keeps the step correct for push/pull-request triggers.
  The constraint is recorded in [`platforms.md`](platforms.md) section 4.
- **Decision - promote the gate.** The second run (commit `2898a7b`) configured, built all 432
  targets, and passed 29/29 tests in 2.17 s on `windows-2025-vs2026` (Windows Server 2025, VS 18
  Enterprise, MSVC 14.52.37025). The workflow now runs on `push` to `main`, every `pull_request`,
  and manual dispatch, with a per-ref concurrency group that cancels superseded runs.
- **Alternatives considered:** (a) convert the repository to SHA-1 - rejected; it rewrites every
  hash and forces reclones; (b) pass `ref: main` to `actions/checkout` - rejected because checkout
  still runs `git init` in SHA-1 format before fetching; (c) hard-code
  `git init --object-format=sha256` plus a SHA fetch - rejected because it bakes one object format
  into the workflow and still relies on raw-SHA wants; (d) keep the workflow manual-only - rejected;
  the hosted green run is the documented promotion criterion; (e) add path filters - deferred;
  correctness is worth more than skipping a few free public-runner minutes while the matrix is
  small.
- **Verification:** hosted run green at commit `2898a7b`: checkout, MSVC 14.52 setup, configure
  (35.7 s), build (432 steps), and `ctest` 29/29. The warnings are third-party flag overrides
  (`/W4` overridden by SDL3/QuickJS) and five first-party `/W4` warnings (hidden members in
  `atlas.cpp`/`balance_dashboard.cpp`, `sscanf`/`getenv` deprecations), not failures. The local
  Linux gate remains 58/58; no C++ changed in this closeout, so the sanitizer, determinism, and
  install gates are unaffected. `git diff --check` is clean.
- **Docs updated:** `documents/roadmap.md` (P9.1 complete), `documents/platforms.md` (hosted status,
  workflow triggers, SHA-256 note), `documents/known-issues.md` (Q-06/Q-21), `AIHelper.md`,
  `README.md`, `AGENTS.md`, `llms.txt`, `documents/engine-design.md`,
  `documents/migration-to-native-linux.md`, and this log.
- **Status:** P9.1 complete (native + hosted engine/MCP gate). Phase 9 continues with P9.2 Windows
  service/vault, P9.3 CLI/GUI packaging, P9.4-P9.7 platforms, and P9.8 cross-OS verification.
  Windows is still not a supported release platform; the full Windows service/CLI/GUI and
  macOS/SteamOS/manylinux remain unverified.

## EV-102 - Phase 9 P9.2 stage 1: pinned libsodium and Windows owner-only ACLs (2026-12-13, post-v1.0 verification)

- **Context:** P9.1 closed the Windows engine/MCP gate with `VOYABON_BUILD_SERVICE=OFF`, which also
  excluded libsodium and the vault. P9.2 starts with the vault because the service depends on it;
  the POSIX socket transport is still unported.
- **Decision - split the vault component.** `VOYABON_BUILD_VAULT` is now independent of
  `VOYABON_BUILD_SERVICE`, so the crypto/store layer can be built and tested before the transport.
  `VOYABON_BUILD_SERVICE=ON` forces the vault on; the hidden `engine-only` preset (and therefore the
  P9.1 presets) sets both off, preserving the libsodium-free engine gate. The new
  `windows-vault-msvc-release` preset sets service/CLI/GUI off and the vault on.
- **Decision - pinned MSVC archive.** A Windows configure without `VOYABON_SODIUM_ROOT` fetches the
  official `libsodium-1.0.22-msvc.zip` (SHA-256
  `3e03a726fac4bc09cb61d8f29d658ef7a5eca0811de59082130414f7ca2e4279`) through `FetchContent`, uses
  the `x64/Release/v143/static` library, and defines `SODIUM_STATIC` for consumers. The x64 static
  archive uses the `/MT` CRT, matching the preset. `VOYABON_SODIUM_ROOT` remains the override for
  MinGW, other architectures, or offline builds.
- **Decision - owner-only ACLs at creation.** `voyabon-platform` builds a protected DACL with one
  full-control ACE for the current user SID (inheritance flags for directories) and passes it to
  `CreateFileW`/`CreateDirectoryW`. Private files and directories therefore never exist with the
  parent's inherited permissions, and `ignore-inheritance` prevents later propagation. Existing
  directories stay untouched, matching the POSIX contract; lock files are created owner-only too.
- **Alternatives considered:** (a) keep `VOYABON_BUILD_SERVICE` gating the vault - rejected; it
  couples the vault to the unported transport and blocks an independently verifiable gate;
  (b) require a manual `VOYABON_SODIUM_ROOT` on every Windows build - rejected; a clean configure
  should be reproducible, and the archive is pinned and hashed; (c) create files normally then
  tighten them with `SetNamedSecurityInfo` - rejected; the inherited-permission window is avoidable;
  (d) include Administrators or SYSTEM in the DACL - rejected for the private-path contract;
  administrators can take ownership, but ordinary objects should name only the owner; (e) port the
  service transport in the same slice - deferred to stage 2; the vault gate stands on its own.
- **Verification:** native Windows 11 + VS 2026 Community (MSVC 14.52.37025), Windows SDK 10.0.26100,
  CMake 4.3.1, Ninja: `windows-vault-msvc-release` configured, built, and passed 30/30 tests in
  13.97 s. `voyabon-vault` covers owner-only ACLs for created directories, key envelopes, and sealed
  objects (including atomic replacement), and `voyabon-platform` covers private directory creation,
  lock files, and atomic writes. Linux remains 58/58. The new hosted `windows-vault` job ran on
  `windows-2025-vs2026` at commit `703caf3` and passed, alongside the engine/MCP job
  (run 49118803176). The remaining first-party MSVC warnings in P9.1 (`C4458` in
  `atlas.cpp`/`balance_dashboard.cpp`) and the `C4996` deprecations are unchanged.
- **Docs updated:** [`roadmap.md`](roadmap.md) (P9.2 started), [`platforms.md`](platforms.md)
  (vault preset/libarchive), [`known-issues.md`](known-issues.md) (Q-21/Q-22),
  [`service-security.md`](service-security.md) (ACL status), [`AIHelper.md`](../AIHelper.md),
  `README.md`, `AGENTS.md`, `llms.txt`, this log, and the workflow comments.
- **Status:** P9.2 stage 1 complete (native and hosted Windows vault gate). Stage 2 (AF_UNIX/Winsock
  service transport, token-store integration, reparse-point-safe containment, core-dump policy, and
  the service/vault/approval/asset-lock/handoff/sealed-project tests) is next; Windows is still not
  a supported release platform.

## EV-103 - Phase 9 P9.2 stage 2: Windows service transport, audit appender, and containment (2026-12-13, post-v1.0 verification)

- **Context:** EV-102 closed the vault subset but `voyabon-service` still hard-failed on Windows and
  used POSIX sockets, `poll`, `open/fchmod/fsync`, and `fs::permissions` directly. The service-backed
  suites could not compile or run on the Windows gate.
- **Decision - extend the platform boundary.** `voyabon-platform` now exposes loopback TCP listeners
  (`TcpListener`), TCP connect and bounded connect timeouts, readable-wait and send timeouts,
  bidirectional shutdown, owner-only `FileAppender`, case-insensitive `pathIsWithin`, and local
  socket path inspection/removal. The service, client, and MCP HTTP layer use these primitives; no
  new `#ifdef _WIN32` blocks were added to the service. Windows AF_UNIX `sun_path` is UTF-8 (verified
  with a non-ASCII endpoint test), and bound endpoints receive a protected owner-only DACL.
- **Decision - progress hardening is best-effort on Windows.** `ProcessHardening` gains
  `bestEffort`; Windows suppresses error dialogs and asks WER not to show UI, but crash-dump
  collection remains system policy. `service.status` reports `dump_policy_best_effort`, and the
  service starts on Windows with the honest limit instead of claiming dumps are disabled.
- **Decision - containment and cleanup.** `internal.cpp` uses `platform::pathIsWithin`, which is
  component-wise and case-insensitive on Windows; `weakly_canonical` still resolves junctions and
  symlinks before the check, so a link inside the project cannot escape it. Sealed-project worktree
  creation uses `ensurePrivateDirectory` instead of `create_directories` + `fs::permissions`, and the
  idle watchdog removes plaintext before reporting the key locked. Audit storage uses the platform
  appender (owner-only, append-at-end, explicit flush).
- **Verification:** the new `windows-service-msvc-release` preset (service + vault on, CLI/GUI off)
  configured, built, and passed **44/44 tests** natively on Windows 11 with MSVC 14.52, including
  `voyabon-service`, `voyabon-vault-service`, `voyabon-project-seal`, `voyabon-asset-locks`,
  `voyabon-document-history`, `voyabon-handoff`, `voyabon-service-merge`, `voyabon-service-code`,
  `voyabon-service-security`, and `voyabon-mcp-http`. The reparse/junction containment test and the
  AF_UNIX frame/ACL tests run on Windows. Linux remains 58/58. The hosted `windows-service` job ran
  on `windows-2025-vs2026` at commit `5ac85cc` and passed (run 49148009631, 9m34s), alongside the
  engine/MCP and vault jobs. The first hosted attempt failed only on three test-path assumptions
  (`RUNNER~1` vs the canonical long temp path); canonicalizing the shared fixture fixed all three
  without changing service behavior.
- **Alternatives considered:** (a) keep POSIX sockets and add Windows-specific service code -
  rejected by the platform boundary rule and it would duplicate transport logic; (b) expose raw
  `SOCKET`/file descriptors through the service - rejected; the platform types own lifetime and
  error mapping; (c) claim core dumps are disabled on Windows - rejected; WER policy is not a
  per-process guarantee; (d) delete the worktree after marking the vault locked - rejected; that
  lets a status poll observe a locked vault with plaintext still on disk; (e) keep `std::ifstream`
  test handles open across service rewrites - rejected; Windows sharing rules make that a test bug,
  and the tests now close before mutation.
- **Docs updated:** [`roadmap.md`](roadmap.md), [`platforms.md`](platforms.md),
  [`known-issues.md`](known-issues.md), [`service-security.md`](service-security.md),
  [`AIHelper.md`](../AIHelper.md), `README.md`, `AGENTS.md`, `llms.txt`, this log, and the workflow.
- **Status:** P9.2 complete (native and hosted vault/service gates). P9.3 (Windows CLI/GUI and
  packaging) is next; Windows remains unsupported as a release platform until that gate lands.

## EV-104 - Phase 9 P9.3: Windows CLI, GUI, and packaging (2026-12-13, post-v1.0 verification)

- **Context:** P9.1/P9.2 made the Windows engine/MCP, vault, and service build and test natively, but
  the full `windows-msvc-release` preset had never been configured: the CLI and GUI were unproven, the
  only Windows tests with POSIX system calls (`service_approval_test.cpp`) failed to compile, and the
  LSP stdio gate wrote CRLF frames twice on Windows. There was no Windows install/package gate and
  CPack only produced a TGZ.
- **Decision - GUI subsystem and entry point.** `voyabon-gui` is marked `WIN32_EXECUTABLE` on Windows
  and includes SDL3's header-only `SDL_main.h`; SDL's WinMain parses the wide command line and calls
  the existing `main`. The CLI stays a console binary. Both link
  `cmake/windows/voyabon.manifest` through `/MANIFESTINPUT`: per-monitor-v2 DPI, long-path awareness,
  UTF-8 active code page, and Windows 10/11 `supportedOS`. The linker merges the manifest with the
  default `asInvoker` trust info. `--smoke` continues to work under ctest/redirected handles; the GUI
  no longer opens a console window.
- **Decision - UTF-8 argv stays platform-based.** The CLI and GUI keep `int main(argc, argv)` and
  reconstruct UTF-8 arguments with `platform::commandLineArguments` (`CommandLineToArgvW`). This is
  equivalent to a `wmain` shim without duplicating entry points, and a non-ASCII project path passes
  `voyabon check` and `voyabon-gui --smoke` on Windows.
- **Decision - editor launch/config parity.** Windows `platform::spawnDetached` now runs
  `cmd.exe /c` in a hidden detached process, matching the POSIX `/bin/sh -c` contract, so `VISUAL`/
  `EDITOR` values may be `.cmd` shims; the command is wrapped in outer quotes to avoid cmd's
  leading-quote parsing rule. `CodeWorkspace::quoteShellArgument` uses double quotes on Windows
  (headless tests are platform-conditional), and `window.cpp` resolves `editor.ini` through
  `platform::userConfigDirectory("voyabon")` instead of `$HOME` so Windows uses `%LOCALAPPDATA%`.
- **Decision - test and packaging portability.** `service_approval_test.cpp` uses `_popen`/`_pclose`
  through cmd on Windows (with the extra quoting workaround), and `lsp_stdio.cmake` strips message
  trailing newlines and writes LF framing so CMake's text-mode CRLF translation cannot invalidate
  `Content-Length`. The full preset enables `ProgramDatabase` debug info plus `/DEBUG` in Release;
  the install rules ship release PDBs; CPack emits ZIP always and NSIS when `makensis` is found, with
  NSIS display/executable settings. `cmake/verify-windows-package.cmake` installs into
  `_package-smoke/install`, runs the installed CLI help/check, GUI smoke, and MCP help, optionally
  requires the four PDBs, and validates ZIP/NSIS layout. `.github/workflows/windows-engine.yml` gains
  a `windows-full` job (Chocolatey NSIS, configure/build/ctest, package gate, artifact upload).
- **Verification:** native Windows 11, MSVC 14.52.37025, CMake 4.4.4, Ninja. The full preset
  configured and built all targets; `ctest` passed **54/54** (Linux remains 58/58; the four
  POSIX-only CLI shell gates are not registered on Windows and their service behavior is covered by
  the C++ suites). The GUI links as Windows GUI subsystem and the embedded manifest contains the DPI,
  long-path, UTF-8, and supportedOS settings. A project copied to a non-ASCII temp path
  (`voyabon-unicode-é-测试`) passes `voyabon check` and `voyabon-gui --smoke`. The package gate passed
  with PDBs and produced `voyabon-1.0.0-Windows-AMD64.zip` (32 MiB) and a 21 MiB NSIS installer, each
  with a SHA-256 sidecar, after installing and smoke-running the installed binaries. NSIS was
  exercised with a portable 3.11 `makensis`; the CI job installs NSIS before configure.
- **Alternatives considered:** (a) implement `wmain` in both executables - rejected as duplicated
  entry-point plumbing when the platform wide-command-line path is already tested; (b) keep the GUI
  as a console binary - rejected; a console window behind the editor is not a release artifact and
  the roadmap explicitly calls for SDL main; (c) use ShellExecuteEx for the editor - rejected; it does
  not give shell-style command lines or POSIX contract parity; (d) skip the approval CLI subtest on
  Windows - rejected after the cross-platform `_popen` wrapper worked; (e) make NSIS unconditional -
  rejected; a missing `makensis` should degrade to ZIP with a warning rather than fail configure;
  (f) package only the EXEs without PDBs - rejected by the P9.3 artifact requirement.
- **Docs updated:** [`roadmap.md`](roadmap.md), [`platforms.md`](platforms.md),
  [`known-issues.md`](known-issues.md), [`AIHelper.md`](../AIHelper.md), `README.md`, `AGENTS.md`,
  `llms.txt`, this log, and the Windows workflow.
- **Status:** P9.3 complete natively (hosted confirmation in EV-105). The hosted `windows-full` job
  first ran green on 2026-12-13; Windows is still not a supported release platform until the
  remaining Phase 9 targets (P9.4-P9.8) land.

## EV-105 - Phase 9 P9.3 closeout: green hosted full Windows gate (2026-12-13, post-v1.0 verification)

- **Context:** EV-104 delivered the full Windows CLI/GUI/package gate natively and added the
  `windows-full` CI job. The first push containing it (`f5d968b`) ran the complete Windows workflow.
- **Result:** run [49165253187](https://github.com/Parsa-Mah/Voyabon/actions/runs/49165253187)
  completed successfully (21:19:20Z-21:31:03Z). All four jobs passed: engine/MCP 7m54s, vault 7m16s,
  service/vault 8m30s, and full build+package 11m41s. The full job installed NSIS, configured/built
  the full preset, passed 54/54 ctest, ran `cmake/verify-windows-package.cmake` with PDB checks and
  ZIP/NSIS generation, and uploaded the `voyabon-windows-x64` artifact.
- **Notes:** the only annotation is GitHub's Node.js 20 deprecation warning for
  `ilammy/msvc-dev-cmd@v1`; it is non-fatal and unrelated to the build. No code or configuration
  change was required after the native gate.
- **Status:** P9.3 complete natively and in hosted CI (EV-104/EV-105). Windows artifacts are produced
  and tested; Windows remains unsupported as a release platform until P9.4-P9.8 complete the
  platform matrix and full-product cross-OS determinism.

## EV-106 - Phase 9 P9.4 start: pinned SteamRT4 container gate and clean-configure fix (2026-12-13, post-v1.0 implementation)

- **Context:** P9.4 needs a SteamOS/SLR4 build against Valve's SDK, not the host distribution. The
  registry (`registry.gitlab.steamos.cloud`) is unreachable from this WSL machine and from Docker
  Desktop, so the image could not be pulled locally; web search was unavailable. GitHub code search
  (reachable) showed dated SDK tags in public projects, including the current pin
  `4.0.20261110.268882`.
- **Decision - container gate.** `verify-steamrt4.sh` mounts the repository at `/src`, runs the
  `steamrt4-release` preset with the SDK's CMake/Ninja/compiler, and runs ctest. The image is pinned
  to `registry.gitlab.steamos.cloud/steamrt/steamrt4/sdk:4.0.20261110.268882` (not `latest`), with
  `VOYABON_STEAMRT4_IMAGE`/`VOYABON_STEAMRT4_ENGINE` overrides. It auto-selects docker or podman and
  falls back to `docker.exe` with a `wslpath` mount when Docker Desktop's WSL integration is off.
  `.github/workflows/linux-steamrt4.yml` runs the same gate on `ubuntu-24.04`.
- **Decision - clean-configure fix.** A clean Unix configure failed before the libsodium
  `ExternalProject` could build because the top-level CMake required the imported archive to exist
  at configure time and CMake validates imported include directories during generation. The check
  now applies only to caller/prebuilt paths; for the autotools path the include directory is created
  at configure, and `voyabon-vault` already depends on `voyabon-libsodium-external` so the library
  is built before compilation. This also makes a fresh `./verify.sh` / CI checkout configure
  correctly.
- **Verification:** a clean `cmake --preset steamrt4-release` configured, built, and passed **58/58**
  ctest on the WSL host with the fix (the host run validates the preset and ordering, not the SDK).
  Linux `./verify.sh` remains 58/58 and Windows `windows-msvc-release` remains 54/54. The container
  gate and Deck/Machine/display/Vulkan verification are pending; the registry must be reachable
  from the CI runner.
- **SteamOS packaging path:** documented in [`platforms.md`](platforms.md) - pinned SDK image,
  Steamworks Linux Runtime 4.0 selection, depot content from the installed `bin/` tree, launch
  `voyabon-gui` for the editor, Flatpak (P9.6) or Steam app for SteamOS installs, and the
  `arm64-on-amd64` SDK image as the Steam Frame cross-build path.
- **Alternatives considered:** (a) distrobox on the host - rejected for CI/reproducibility; (b)
  `sdk:latest` - rejected; dated pins are required; (c) prebuilding libsodium outside CMake -
  rejected; the dependency graph now orders it correctly; (d) claiming SteamOS verified without a
  Deck/Machine or container run - rejected by the Phase 9 exit criteria.
- **Docs updated:** [`roadmap.md`](roadmap.md), [`platforms.md`](platforms.md),
  [`known-issues.md`](known-issues.md), [`AIHelper.md`](../AIHelper.md), `README.md`, `AGENTS.md`,
  `llms.txt`, this log, and the new workflow.
- **Status:** P9.4 build gate implemented; hosted run and SteamOS hardware/display verification
  pending. P9.4 is not complete.

## EV-107 - Phase 9 P9.4 closeout: green hosted SteamRT4 gate (2026-12-13, post-v1.0 verification)

- **Context:** EV-106 added the pinned SDK container gate but could not run it locally because the
  SteamOS registry is unreachable. The first hosted attempt failed before pulling because DrvFs
  checkouts do not preserve the executable bit; invoking `bash verify-steamrt4.sh` fixed CI. The
  first real container run built the full product and passed 57/58 tests; only
  `Platform.UserDirectoriesResolveUnderTheEnvironment` failed because the container has no
  `XDG_RUNTIME_DIR` and `userRuntimeDirectory` correctly returns `<app>-<uid>`. The test now accepts
  that documented fallback. Executable bits were recorded for the `verify*.sh` scripts so native
  Linux clones can run them directly.
- **Result:** the first green container run
  [49174908945](https://github.com/Parsa-Mah/Voyabon/actions/runs/49174908945) completed the SDK
  configure/build and passed **58/58** ctest. After the Wayland/X11/Vulkan assertions were added,
  final run [49176511654](https://github.com/Parsa-Mah/Voyabon/actions/runs/49176511654) passed in
  **8m49s**, pulling
  `registry.gitlab.steamos.cloud/steamrt/steamrt4/sdk:4.0.20261110.268882` and asserting
  `SDL_WAYLAND=ON`, `SDL_X11=ON`, and `SDL_VULKAN=ON` (video drivers include
  wayland/x11/kmsdrm/offscreen). The Windows workflow for the same commits remains green.
- **Decision - keep the SDK assertions.** The gate fails if SDL silently drops Wayland, X11, or
  Vulkan, so a future SDK toolchain change cannot quietly remove the SteamOS display path. Runtime
  gamescope/Deck behavior is still a hardware check, not a container test.
- **Verification limits:** the SDK build is headless; Deck/Machine, gamescope, and real Vulkan/GPU
  rendering are still pending. The editor install path is the documented Steam app (SLR4) or P9.6
  Flatpak. P9.4 is not complete until that hardware verification lands.
- **Docs updated:** [`roadmap.md`](roadmap.md), [`platforms.md`](platforms.md),
  [`known-issues.md`](known-issues.md), [`AIHelper.md`](../AIHelper.md), `README.md`, `AGENTS.md`,
  `llms.txt`, this log, and the workflow.
- **Status:** P9.4 build gate complete natively and hosted (EV-106/EV-107); SteamOS hardware/display
  verification pending.

## EV-108 - Phase 9 P9.8: automated CLI/MCP cross-OS determinism gate (2026-12-14, post-v1.0 implementation)

- **Context:** P9.1/EV-100 compared one fixed-seed MCP session manually on Windows x64 and Linux
  x86_64 (4,955 bytes, SHA256 match), and the per-OS `*-determinism` ctests only compared runs on
  the same machine. The Phase 9 exit criteria require same-architecture cross-OS fixed-seed
  evidence, and Q-08 still lists the broader cross-OS gate as open. The existing hosted workflows
  built and tested each OS independently, so a platform-specific serialization or path-separator
  regression could pass both.
- **Decision - hash a canonical manifest per OS and compare it in a third job.** A new
  `tests/cross_os_determinism.cmake` runs the release CLI and stdio MCP server over a fixed,
  read-only input set from the repository root with relative paths, hashes every stdout/report/log,
  and writes `<label> <sha256>` lines. `tests/compare_cross_os_manifests.cmake` parses both
  manifests, normalizes only the manifest file's own line endings, compares labels and hashes, and
  fails with per-label mismatches. The manifest has 33 checks: validate/schema/run/check/compile/
  simulate/balance/sensitivity/matchup/index/assets/templates/code/merge/history/archive/replay/
  skills/eval, generated reports and compiled cards, the archive JSONL log, and the MCP stdout plus
  audit log. A ctest entry (`voyabon-cross-os-manifest`) keeps the generator exercised on every
  full build; the hosted comparison is the cross-OS gate.
- **Decision - scope and path discipline.** The gate covers the full CLI and MCP machine-readable
  surface, not the GUI (no fixed-seed output) or the service transport (tokens are random by
  design); a deterministic service fixture is a possible follow-up, not part of this gate. Every
  command uses relative paths from the repository root so path echoes match, and
  `voyabon-dsl`'s compile report now serializes `files` with `generic_string()` instead of the
  native separator; `file(COPY)` keeps the DSL compile check from mutating the showcase project.
- **Implementation:** `tests/cross_os_determinism.cmake`,
  `tests/compare_cross_os_manifests.cmake`, the `voyabon-cross-os-manifest` ctest entry,
  `.github/workflows/windows-engine.yml` (workflow renamed "Cross-platform builds"; `windows-full`
  emits the Windows manifest, new `linux-cross-os` job builds `voyabon-cli`/`voyabon-mcp-server`
  with `linux-release -DVOYABON_BUILD_GUI=OFF`, and `cross-os-determinism` compares both artifacts),
  `src/dsl/src/dsl.cpp`, and `tests/dsl_test.cpp` (generic-separator regression assertion).
- **Verification:** on Linux, the manifest generated twice was byte-identical (33/33 checks) and
  the comparator accepted it; a mutated hash was rejected with the expected label; the new ctest
  passes and the full Linux gate is **59/59**. The first hosted run remains to be recorded. The
  Windows run is expected to exercise the same CMake script and MCP/CLI paths, but it is not
  claimed green until the hosted `cross-os-determinism` job passes.
- **Docs updated:** [`roadmap.md`](roadmap.md) (P9.8 started), [`platforms.md`](platforms.md)
  (CI matrix, determinism scope, scope limits), [`known-issues.md`](known-issues.md)
  (Q-06/Q-08/Q-21), [`AIHelper.md`](../AIHelper.md), `README.md`, `AGENTS.md`, `llms.txt`, and this
  log.
- **Status:** P9.8 CLI/MCP cross-OS gate implemented; first hosted run and full-product fixed-seed
  evidence remain. P9.8 is not complete.

## EV-109 - Phase 9 P9.8: first hosted CLI/MCP cross-OS comparison green (2026-12-14, post-v1.0 verification)

- **Context:** EV-108 added the 33-check CLI/MCP manifest gate, but its first hosted run failed
  before configure. The GUI-off Linux job still fetches SDL3 unconditionally, and the
  `ubuntu-24.04` runner has no X11/Wayland development headers. A local comparison against the
  Windows artifact also exposed CRLF-inflated skill reference byte counts.
- **Fix:** the `linux-cross-os` configure passes `-DSDL_UNIX_CONSOLE_BUILD=ON` (headless SDL; no
  X11/Wayland packages), and the `windows-full` checkout sets `core.autocrlf=false` so skill
  reference sizes match the LF Linux checkout.
- **Verification:** hosted run **49247597561** at commit `81c4eec` is green. The Linux manifest job
  hashed 33 outputs; the Windows full preset passed **55/55** tests (54/54 before the added
  `voyabon-cross-os-manifest` ctest), ran the package smoke, and uploaded its artifacts;
  `cross-os-determinism` reported **33 outputs identical** in 14s. The local Linux full gate is
  **59/59**, including the manifest test.
- **Known limit:** the MCP `run_simulation` schema advertises `jobs.maximum` as four times
  `hardware_concurrency`, so the manifest is stable only while the Linux and Windows runners have
  the same vCPU count (currently 4/4 public, 2/2 private). A fixed cap or gate normalization is a
  P9.8 follow-up, not part of this gate.
- **Docs updated:** [`roadmap.md`](roadmap.md), [`platforms.md`](platforms.md),
  [`known-issues.md`](known-issues.md), [`AIHelper.md`](../AIHelper.md), `README.md`, `AGENTS.md`,
  `llms.txt`, this log, and the workflow.
- **Status:** P9.8's CLI/MCP cross-OS gate is recorded green; P9.8 remains incomplete because
  full-product fixed-seed evidence and the remaining verification scope (deterministic service
  fixture, Windows ASan, fuzzing on new platforms, per-OS package smoke, and the doc/CI link check)
  are open.

## EV-110 - Phase 9 P9.5: macOS arm64 build and signed package gate green (2026-12-14, post-v1.0 verification)

- **Context:** P9.5 is the third Tier A release target. macOS shares the POSIX platform layer but
  differs on BSD socket addressing, process introspection, and Apple's libsodium build environment;
  no local Apple hardware is available, so the gate runs on a hosted `macos-26` arm64 runner.
- **Implementation:** `.github/workflows/macos-arm64.yml` configures `macos-arm64-release` (macOS
  14+ deployment target), builds the full product, runs ctest with a raised descriptor limit, then
  runs `cmake/verify-macos-package.cmake`. The GUI is a real `Voyabon.app` (`MACOSX_BUNDLE`, custom
  `cmake/macos/Info.plist.in` with bundle id `com.voyabon.editor`, high-DPI and minimum-system
  metadata), installed at the package root; the script signs it ad-hoc, installs the runtime, runs
  the installed CLI and headless GUI smoke, builds a TGZ and a DragNDrop DMG, mounts the DMG, and
  re-verifies the packaged signature and GUI smoke.
- **Portability fixes:** BSD/macOS `sockaddr_un` now carries `sun_len`; skill discovery uses
  `_NSGetExecutablePath` instead of `/proc/self/exe`; libsodium's autotools build inherits
  `MACOSX_DEPLOYMENT_TARGET=14.0`.
- **Verification:** hosted run **49271131063** at commit `f8daf1d` is green. The job passed
  **59/59** tests, produced `Voyabon.app` + `voyabon`/`voyabon-mcp`/`voyabon-service`, and generated
  the TGZ and DMG; the DMG mounted, `codesign --verify --deep --strict` passed, and the packaged
  `Voyabon --smoke` returned `ok: true`. The local Linux gate remains **59/59**.
- **CI iterations:** the first full run was green; packaging exposed two script/layout issues
  rather than product defects: CMake list expansion split a quoted `TGZ;DragNDrop` generator
  argument (fixed by invoking each generator), and CPack archive generators include a top-level
  package directory (fixed by asserting against the archive listing).
- **Known limit:** ad-hoc signing still triggers Gatekeeper warnings; Developer ID signing and
  notarization need an Apple Developer account and remain a recorded follow-up, not a P9.5 blocker.
- **Docs updated:** [`roadmap.md`](roadmap.md), [`platforms.md`](platforms.md),
  [`known-issues.md`](known-issues.md), [`AIHelper.md`](../AIHelper.md), `README.md`, `AGENTS.md`,
  `llms.txt`, this log, and the new workflow/package script.
- **Status:** P9.5 is complete. P9.4 hardware/display verification, P9.6 Linux packaging, P9.7
  ChromeOS, and the remaining P9.8 verification scope are still open.

## EV-111 - 1.0 definition and post-Phase-9 sequencing (2026-12-14, roadmap decision)

- **Context:** The user defined 1.0 as a minimalistic full-feature engine plus GUI that AI can use to
  design and make elements, test, build, and deploy a playable project. The engine can currently
  design, make, test, and compile project content, but there is no player/export path, so the loop
  stops before deploy. The user required Phase 9 to finish uninterrupted and in its current order;
  no Phase 9 work item may be reordered or inserted before its exit.
- **Decision - freeze Phase 9.** P9.4 hardware/display, P9.5 (now complete), P9.6, P9.7, and P9.8
  remain in their recorded order. Phase 10 starts only after Phase 9's exit criteria are green.
- **Decision - insert Phase 10 (1.0 completion and release).** Add the player/build-deploy path
  (`voyabon-player`, `voyabon-gui --play`, a deterministic `build/<project>/` package with a
  manifest), `voyabon init`, a recorded real-agent design -> deploy acceptance run, the MCP
  `jobs.maximum` fix, and a minimal tagged release. No viewport, multiplayer, or general rules
  authoring.
- **Decision - resume Phase 8a after Phase 10.** M8.2/M8.3 are the 1.1 viewport; M8.4/M8.5 and
  Phase 8b follow later. This replaces the prior "resume after Phase 9" wording.
- **Decision - renumber documentation/onboarding.** The queued Phase 10 docs phase becomes Phase 11
  and stays after Phase 10 and M8.3; EV-93 remains its decision record.
- **Decision - version boundary.** Phase 10 is the product 1.0 release boundary. If a public
  `v1.0.0` tag already exists, the release cut at Phase 10 is v1.1.0 and the viewport is v1.2.0;
  the work and exit criteria are unchanged.
- **Scope guardrails:** deployment means a local self-contained package plus install smoke, not
  Steam/store submission or notarization; the player is read-only presentation over the existing
  engine and packaging writes only `build/`; no second mutation path; determinism and headless
  testing remain mandatory.
- **Implementation:** roadmap and status docs only; no player, `init`, or packaging code has been
  written. Phase 10 is blocked on Phase 9 exit.
- **Docs updated:** [`roadmap.md`](roadmap.md), [`AIHelper.md`](../AIHelper.md),
  [`known-issues.md`](known-issues.md) (Q-23), `README.md`, `AGENTS.md`, `llms.txt`,
  [`platforms.md`](platforms.md), [`2d-renderer.md`](2d-renderer.md),
  [`engine-design.md`](engine-design.md), [`gap-register.md`](gap-register.md),
  [`ai-context.md`](ai-context.md), [`collaboration.md`](collaboration.md), and this log.
- **Status:** decision recorded; Phase 10 not started.

## EV-112 - Judge audit findings recorded as prioritized TODO backlog (2026-12-15, post-v1.0 documentation)

- **Context:** An independent judge audit reviewed the documents and source, ran the local ctest gate
  (**59/59** passed on 2026-12-15, 77.9 s), and reproduced several defects with targeted checks. The
  audit did not rerun sanitizer, determinism, install, or hosted CI gates. Confirmed findings
  included: `voyabon service call` overwriting payload `valid`; card ID/filename mismatch and path
  traversal in card deletion; forced card delete invalidating the project; uncaught replay/eval
  parser exceptions aborting the CLI; the API's predictable non-fsynced `.tmp` write primitive and
  raw DSL writes; token-store read-modify-write revocation race; project/skill symlink and
  export-permission windows; service client/HTTP transport timeout and serialization issues;
  sealed-project path-derived IDs and key-envelope policy conflict; 64-bit JSON number
  interoperability; `jobs` metadata contradicting a byte-identical determinism claim; GUI saves
  omitting ETags; MCP/SDK manifest gaps; false CI matrix job claims and doc drift; and
  product/card-depth questions.
- **Decision - record findings in existing documents; no new audit file.** Detailed evidence,
  acceptance criteria, and checkboxes live in `documents/known-issues.md` section 6 as
  AUD-P0-01..AUD-P0-09, AUD-P1-01..AUD-P1-10, AUD-P2-01..AUD-P2-07, and AUD-P3-01..AUD-P3-03. No
  source fixes were made in this documentation-only change.
- **Decision - ordering and Phase 9 quality gates.** Phase 9 remains active, frozen, and in its
  recorded order (P9.4/P9.6/P9.7/P9.8); do not interrupt or reorder it for this backlog. P0 tasks are
  Phase 9 output-quality gates and are priority-first: complete and re-verify them on affected Phase 9
  targets before declaring Phase 9 complete or promoting its artifacts. P1 tasks are post-Phase-9
  hardening before the Phase 10 1.0 release unless explicitly waived by the user. P2/P3 do not
  preempt Phase 9. No new roadmap phase and no activation of `gap-register.md` items.
- **Docs updated:** `documents/known-issues.md` (audit notice, section 6 backlog, and pre-audit
  defect wording), `documents/roadmap.md` (ordering note), `AGENTS.md` (read-first and workflow
  rule), `AIHelper.md` (links, limits, durable decisions, metadata), `documents/platforms.md`
  (audit note beside the CI matrix), `llms.txt` (known-issues pointer), and this log.
- **Status:** backlog recorded; fixes deferred to a new session; Phase 9 remains active.

## EV-113 - AUD-P0-01..04 output-quality fixes (2026-12-15, Phase 9 P0)

- **Context:** The EV-112 audit backlog's first four P0 items were selected for immediate work
  (AUD-P0-01 service-call `valid` overwrite, AUD-P0-02 card ID/filename traversal, AUD-P0-03 forced
  card delete corrupting the project, AUD-P0-04 malformed replay/eval CLI aborts).
- **Decision - service call envelope separates command success from payload.** `voyabon service
  call` preserves the payload's `valid` field and adds `command_ok: true` plus `method` instead of
  overwriting payload data. Regression covers `project.validate` returning `valid: false`.
- **Decision - card identity and file safety.** `core::isSafeFileId` is the shared safe-filename
  alphabet; the loader rejects unsafe card ids (`invalid-card-id`) and unsafe filenames
  (`invalid-card-filename`). Card source files are resolved by scanning `cards/*.json` by JSON `id`
  (like decks), never by trusting the id as a path; renamed files remain supported. Every card API
  path validates ids defensively. Duplicate card ids remain rejected by the loader.
- **Decision - card deletion preserves validity.** Referenced cards cannot be deleted even with
  `force`; `card.in-use` lists the decks and the project stays valid. `force` remains accepted for
  compatibility but no longer bypasses deck references. Collaboration docs and API/service
  descriptions were updated.
- **Decision - structured malformed-input errors.** Replay event fields (list/seek/diagnose),
  eval suites/transcripts, balance report baselines, GUI replay action parsing, and service client
  responses use typed field checks with structured errors and field context instead of throwing
  `.value()`/`.get<T>()`; the CLI has a top-level exception boundary that emits structured JSON
  with nonzero exit. Service internal-error messages and malformed-store errors no longer include
  raw `what()` text.
- **Validation:** Linux build and full `ctest` 60/60 passed (new `voyabon-cli-errors` gate plus
  malformed replay/eval/balance/API tests). Targeted ASan+UBSan run passed 7/7 (`voyabon-core`,
  `voyabon-api`, `voyabon-replay`, `voyabon-balance`, `voyabon-eval`,
  `voyabon-service-approval`, `voyabon-cli-errors`).
- **Docs updated:** `known-issues.md` (AUD-P0-01..04 checked off), `collaboration.md` (card
  delete contract), `api.hpp`/API manifest and service dispatch descriptions, and this log.

## EV-114 - AUD-P0-05..08 output-quality hardening (2026-12-15, Phase 9 P0)

- **Context:** The next four P0 items from EV-112 were selected after EV-113 cleared
  AUD-P0-01..04: safe/unified API+DSL writes, the token-store read-modify-write race, path/skill
  containment and sealed-export hardening, and CI-matrix/doc claim reconciliation.
- **Decision - one bounded atomic write primitive.** `platform::writeFileAtomicBounded` adds a
  size check with structured `too-large` errors before the existing unique-temp, owner-only,
  fsync, atomic-replace implementation. API cards/decks/assets/templates write through
  `detail::writeFileAtomicBytes`/`writeFileAtomic`; DSL compilation writes through the platform
  helper with a 4 MiB card bound; sealed-worktree/unseal writes use the bounded service helper.
  DSL compilation preflights existing JSON cards before touching outputs: exact canonical
  recompiles are allowed, while duplicate ids or a different card at the target path are rejected
  with no files written. Regression tests cover permissions, no temp leftovers, bounded rejects,
  concurrent atomic writers, concurrent card updates, and DSL JSON-conflict preflight.
- **Decision - token-store locking and reload-modify-save.** All token-store mutations
  (`create`, `revoke`, `markUsed`, `save`) take an exclusive sibling `<store>.lock` via the
  platform lock, reload the current store, apply the change, and atomically replace the store;
  reads take a shared lock when the store exists. `markUsed` never clears a concurrent revoke or
  overwrites concurrent token changes. Tests cover stale-snapshot resurrection, concurrent
  markUsed/revoke, and a live service concurrent hello/revoke loop.
- **Decision - no-follow bounded project reads.** `platform::resolveContainedPathNoFollow`,
  `readFileContained`, and `fileSizeContained` reject absolute/dot-dot paths, symlink or reparse
  components below the root, and oversized files. The core loader (4 MiB cap), duel config
  loader, API card/deck/asset/template/index reads, Agent Skills loading/references, and service
  `project.list`/`project.read`/`project.diff` now use the contained helpers; symlinked project
  files/directories are rejected. Tests add loader, API, skills, and service intermediate-symlink
  escape regressions plus the loader oversize regression.
- **Decision - hardened sealed export.** `voyabon export --plaintext` refuses a symlinked
  destination, symlinked target/parent components (via the contained path helper), accumulates at
  most 64 MiB per file, and writes each file atomically owner-only through the platform helper
  (permission setup failures fail the command). `tests/sealed_cli.sh` now checks 0600 files/0700
  directories and confirms symlink targets/parents are not followed or overwritten. The same-UID
  limit is documented in `service-security.md` and `collaboration.md`.
- **Decision - CI matrix matches real workflows.** `documents/platforms.md` now marks
  `linux-gcc`, `linux-manylinux`, and `windows-clangcl` as planned/not defined, lists the actual
  workflow jobs, and states that no hosted job runs the normal Linux sanitizer/determinism/
  install gates. Stale counts/claims were reconciled in `README.md`, `known-issues.md`,
  `engine-design.md`, and `fuzzing.md` (60 ctest / 584 GoogleTest cases on Linux; 13 fuzz targets
  including the object-view target).
- **Validation:** Linux build and full `ctest` 60/60 passed (584 GoogleTest cases);
  `./verify-sanitizers.sh` passed ASan+UBSan and TSan 60/60 each, and after the final source edits
  the 13 affected suites passed under both sanitizers. No hosted CI or Windows/macOS/SteamRT4 rerun
  was performed in this local session; those targets remain to be re-verified by their existing
  workflows.
- **Docs updated:** `known-issues.md` (AUD-P0-05..08 checked off; AUD-P0-09 remains),
  `platforms.md`, `engine-design.md`, `fuzzing.md`, `service-security.md`,
  `collaboration.md`, `README.md`, and this log.
- **Status:** implemented 2026-12-15; Phase 9 remains active and frozen with P9.4/P9.6/P9.7/P9.8
  and AUD-P0-09 remaining.

## EV-115 - AUD-P0-09 service transport timeouts and bounded MCP HTTP (2026-12-15, Phase 9 P0)

- **Context:** AUD-P0-09 was the last open P0 gate after EV-114: the service client blocked
  indefinitely on a silent server, authenticated connections had no idle deadline after handshake,
  and the MCP HTTP listener handled one connection at a time on its accept loop while the 5 s
  timeout covered only request upload.
- **Decision - client read/request deadlines.** `ClientOptions::requestTimeoutMs` (default 30000
  ms, 0 disables the relative deadline) and `Client::setRequestDeadline` bound each request; the
  client sets a send timeout, uses `waitReadable` with the remaining budget, returns a structured
  `request-timeout` error on expiry, and closes the timed-out connection. The MCP HTTP listener
  passes its absolute request deadline to the upstream service client so every call shares the
  same budget.
- **Decision - bounded MCP HTTP worker pool and total request deadline.** `McpHttpServer` starts a
  bounded worker pool (default 4 threads, `--mcp-http-workers`) and accepts at most
  `--max-connections` concurrent connections per listener; the accept loop only enqueues. The total
  request deadline (default 5 s, `--mcp-http-timeout-ms`) covers request read, authentication, and
  the upstream service call: stalled uploads, slow upstream calls, and long simulations return HTTP
  408 with `service_code: "request-timeout"`, and concurrent requests are not serialized behind one
  stalled client.
- **Decision - authenticated connection idle timeout.** `ServiceOptions::connectionIdleTimeoutMs`
  (default 300000 ms, `--connection-idle-timeout-ms`) closes authenticated JSON-RPC connections
  that send no request, freeing `maxConnections` slots; unauthenticated connections keep the
  existing handshake timeout.
- **Validation:** Linux build and full `ctest` 60/60 passed (589 GoogleTest cases, including the
  new client-timeout, idle-slot, stalled-client, upstream-deadline, and long-simulation
  regressions). The service, service-security, and full MCP HTTP suites passed under both
  ASan+UBSan and TSan (MCP HTTP 16/16 each). No hosted CI or Windows/macOS/SteamRT4 rerun was
  performed in this local session; those targets remain to be re-verified by their existing
  workflows.
- **Docs updated:** `known-issues.md` (AUD-P0-09 checked off; all Phase 9 P0 gates cleared),
  `service-security.md`, `mcp-conformance.md`, `engine-design.md`, `roadmap.md`, `README.md`,
  `llms.txt`, `AGENTS.md`, `AIHelper.md`, and this log.
- **Status:** implemented 2026-12-15; Phase 9 remains active and frozen with P9.4/P9.6/P9.7/P9.8;
  all audit P0 output-quality gates are cleared. P1 hardening remains a Phase 10 release
  prerequisite unless explicitly waived.

## EV-116 - Phase 9 P9.6: manylinux_2_28 Linux distro packaging (2026-12-15, post-v1.0 implementation)

- **Context:** After EV-115 cleared the audit P0 gates and P9.4 hardware verification remains
  external, P9.6 was the next recorded Phase 9 workstream: a manylinux_2_28 release build, CPack
  DEB/RPM/TGZ, AppImage, Flatpak manifest, Ubuntu/Debian/Fedora/Arch/Crostini matrix, and glibc
  baseline documentation.
- **Decision - pinned manylinux_2_28 container build.** `cmake/toolchains/manylinux_2_28.Dockerfile`
  derives from `quay.io/pypa/manylinux_2_28_x86_64:2026.12.11-1` (AlmaLinux 8, glibc 2.28, GCC 14
  toolset) and installs Ninja, CPack DEB/RPM tools (`rpm-build`, `dpkg`, `dpkg-dev`, `fakeroot`),
  `squashfs-tools`, AppStream/desktop validation, and SDL's Wayland/X11/Vulkan/OpenGL headers
  (including `libXtst-devel` for SDL's X11 XTEST dependency); dnf repos use direct
  AlmaLinux/EPEL endpoints so CI does not depend on slow mirrorlists. The `manylinux-release` preset
  is `Release` with `-static-libstdc++ -static-libgcc` and `VOYABON_LINUX_GLIBC_MIN=2.28`.
- **Decision - CPack Linux packages and desktop integration.** Linux packages use `/usr` as their
  install prefix; the Linux generator list is TGZ always plus DEB (`dpkg-deb`) and RPM (`rpmbuild`)
  when those tools exist. The DEB declares `libc6 (>= <baseline>)` explicitly (no
  `dpkg-shlibdeps` in the non-Debian container; non-manylinux builds detect the host `ldd` glibc
  version), and the RPM uses automatic symbol requirements plus `Apache-2.0 AND MIT AND ISC AND
  Zlib` and excludes standard shared desktop directories to avoid Fedora `filesystem` conflicts.
  The install tree now includes `share/applications/org.voyabon.Voyabon.desktop`,
  `share/metainfo/org.voyabon.Voyabon.metainfo.xml`, and a scalable icon under
  `share/icons/hicolor/scalable/apps/`.
- **Decision - pinned AppImage pipeline.** `packaging/linux/build-appimage.sh` downloads pinned
  appimagetool 1.9.1 and type2-runtime 20251108 with SHA256 verification, builds from an install
  tree, validates AppStream/desktop metadata when the tools exist, runs appimagetool via
  extract-and-run (no FUSE needed) with an explicit runtime file (no moving "continuous" download),
  and emits `Voyabon-1.0.0-x86_64.AppImage` + SHA256. AppImage tool/runtime licenses and notices
  were added (`LICENSES/appimage.txt`, `LICENSES/appimage-runtime.txt`, `THIRD_PARTY_NOTICES.md`).
- **Decision - Flatpak manifest.** `packaging/flatpak/org.voyabon.Voyabon.yml` targets freedesktop
  25.08, builds the full product with cmake-ninja from the local checkout (build sandbox network
  for the pinned FetchContent archives), and declares Wayland/X11/DRM/home permissions. It is a
  manifest only, not built in CI.
- **Decision - distro matrix and hosted workflow.** `verify-manylinux.sh` copies the source into
  the container filesystem (fast local builds independent of the mount), configures/builds/tests,
  asserts `SDL_WAYLAND`/`SDL_VULKAN`/`SDL_X11`, checks every runtime executable's highest
  `GLIBC_*` symbol against 2.28 and that `libstdc++`/`libgcc_s` are not dynamically linked, checks
  package listings and SHA256 sidecars, and copies artifacts to
  `build-presets/manylinux-release/_packages/`. `packaging/linux/container-smoke.sh` installs or
  extracts packages in pinned containers (Ubuntu 24.04 `.deb` + AppImage, Debian 12 `.deb` +
  tarball, Fedora 43 `.rpm` + tarball, Arch tarball + AppImage, Crostini Debian 12 userland proxy
  `.deb` + tarball), re-including Debian/Ubuntu container-excluded docs, without package-manager
  network access. `.github/workflows/linux-manylinux.yml` runs the build/package job and the
  five-distro matrix on pushes, PRs, and dispatch; its first hosted run is pending.
- **Validation:** local `./verify-manylinux.sh --build-only` passed in the pinned manylinux_2_28
  container: build + ctest **60/60**, SDL Wayland/X11/Vulkan asserted, glibc 2.28 baseline and
  static C++ runtime checks green, TGZ/DEB/RPM/AppImage generated with SHA256 sidecars
  (`voyabon-1.0.0-Linux-x86_64.tar.gz` 17M, `voyabon_1.0.0_amd64.deb` 17M,
  `voyabon-1.0.0-1.x86_64.rpm` 14M, `Voyabon-1.0.0-x86_64.AppImage` 16M after switching the
  manylinux preset to Release). Local `./verify-manylinux.sh --matrix-only` passed all five
  distro containers. Host `./verify.sh` (60/60), `./verify-install.sh` (install + TGZ + service/MCP
  smoke), `desktop-file-validate`, `appstreamcli validate` (one info: old appstreamcli does not
  know the newer `<developer>` tag), `git diff --check`, and YAML parsing passed. No
  Windows/macOS/SteamRT4 rerun was performed; Flatpak was not built (manifest only); the hosted
  `linux-manylinux.yml` run is pending.
- **Docs updated:** `documents/platforms.md`, `documents/roadmap.md`, `documents/known-issues.md`
  (Q-06/Q-21 and section 6.2), `documents/engine-design.md`, `documents/ai-context.md`,
  `README.md`, `AGENTS.md`, `llms.txt`, `THIRD_PARTY_NOTICES.md`, `LICENSES/`, and this log.
- **Status:** implemented and locally verified 2026-12-15; Phase 9 remains active and frozen for
  P9.4 hardware/display verification, P9.6 hosted confirmation, P9.7 ChromeOS, and the remaining
  P9.8 verification scope.

## EV-117 - Phase 9 P9.6 closeout: green hosted manylinux packaging and distro matrix (2026-12-16, post-v1.0 verification)

- **Context:** EV-116 implemented P9.6 and verified it locally. The first hosted run at `9a58b71`
  (run 49635524812) passed the `manylinux_2_28 build + packages` job, Debian 12, Fedora 43, and
  Crostini Debian 12, but `distro smoke (ubuntu-24.04)` and `(archlinux)` failed with
  `Permission denied` when extracting the AppImage: GitHub artifact downloads do not preserve the
  executable bit, and the package mount is read-only.
- **Fix:** `packaging/linux/container-smoke.sh` copies the AppImage from the read-only mount into
  the writable temp work directory and restores `+x` before `--appimage-extract`. Committed as
  `2da9ca4`.
- **Validation:** Hosted `Linux manylinux packaging` run 49642468803 at `2da9ca4` is green:
  `manylinux_2_28 build + packages` succeeded and all five distro smoke jobs (Ubuntu 24.04,
  Debian 12, Fedora 43, Arch, Crostini Debian 12) succeeded. The local Ubuntu 24.04 and Arch
  distro smokes were rechecked after the fix. No C++ source changed. The Windows workflow's
  pre-existing test failures at the earlier `7c9ab74`/`8036036` runs remain outside P9.6.
- **Docs updated:** `documents/platforms.md`, `documents/roadmap.md`, `documents/known-issues.md`,
  `documents/engine-design.md`, `documents/ai-context.md`, `README.md`, `AGENTS.md`, `llms.txt`,
  `AIHelper.md`, and this log.
- **Status:** P9.6 complete (EV-116/EV-117). Phase 9 remains active and frozen for P9.4
  hardware/display verification, P9.7 ChromeOS, and the remaining P9.8 verification scope.

## EV-118 - Phase 9 P9.7: Googlebook OS Terminal Debian VM support and Android/APK decision (2026-12-16, post-v1.0 documentation/decision)

- **Context:** P9.6 completed Linux packaging; P9.7 remained the final Phase 9 convenience target.
  Research on 2026-12-16 confirmed that Google merged ChromeOS and Android and released the
  Android-based **Googlebook OS** (codenamed Aluminium OS) on 2026-10-04 as the consumer successor
  to ChromeOS, with a **Terminal** app that provides a Debian Linux VM. Sources:
  <https://en.wikipedia.org/wiki/Googlebook_OS>,
  <https://www.theverge.com/tech/928479/google-googlebook-laptops-android-tease-aluminium-chromebook>,
  <https://support.google.com/googlebook/answer/18119222?hl=en>. The generic web-search tool failed
  with 403/timeouts, so direct RSS and page fetches were used; the user then directed that ChromeOS
  be dropped and P9.7 support Googlebook OS instead.
- **Decision - Googlebook OS via the Terminal Debian Linux VM.** P9.7 targets Googlebook OS x86_64
  `.deb`/tarball in the Terminal app Debian VM. Added `documents/googlebook.md` (install/test,
  validation checklist, limits, sources) and `packaging/linux/googlebook-verify.sh`
  (`--deb`/`--tarball`/installed smoke: CLI help/check, skills validation, service help, MCP stdio,
  GUI `--smoke`). Renamed the Debian 12 userland proxy from `crostini` to `googlebook` in
  `packaging/linux/container-smoke.sh`, `verify-manylinux.sh` (`--distro googlebook`,
  `VOYABON_DISTRO_GOOGLEBOOK`), and `.github/workflows/linux-manylinux.yml`; the Debian 12 image and
  smoke checks are unchanged. ChromeOS/Crostini is no longer a Phase 9 target; legacy ChromeOS
  devices are outside the support matrix.
- **Decision - no native Android APK.** A native Android build remains a separate port (Android
  NDK/Gradle + SDL3 integration, touch/lifecycle, storage/permission mapping) tied to the paused
  M8.5 mobile path. It is not scheduled, no editor APK is built in Phase 9, and it requires a new
  user decision/EV entry.
- **Validation:** `bash -n` passed for `packaging/linux/googlebook-verify.sh`,
  `packaging/linux/container-smoke.sh`, and `verify-manylinux.sh`; `git diff --check` passed.
  `./verify.sh` rebuilt and passed **60/60 ctest** on Linux (no C++ source changes). Running
  `packaging/linux/googlebook-verify.sh --tarball
  build-presets/manylinux-release/_packages/voyabon-1.0.0-Linux-x86_64.tar.gz` on Ubuntu 24.04.5
  x86_64 (glibc 2.39) passed all packaged smoke checks (`VERIFIED: Googlebook OS Terminal userland
  smoke green`); the `--deb` path was syntax-checked only (no host install was performed). No
  Docker daemon was available, so the Docker-based Debian 12 `googlebook` proxy and the renamed
  hosted workflow job were not rerun; the previously green hosted run 49642468803 used the legacy
  `crostini` job name with the same Debian 12 image and smoke checks. Actual Googlebook OS Terminal
  VM/device validation, windowed GUI, and ARM64 packages remain pending.
- **Docs updated:** `documents/googlebook.md`, `documents/platforms.md`, `documents/roadmap.md`,
  `documents/known-issues.md`, `documents/engine-design.md`, `documents/blueprint.md`,
  `documents/service-security.md`, `documents/gap-register.md`,
  `documents/migration-to-native-linux.md`, `documents/ai-context.md`, `README.md`, `AGENTS.md`,
  `llms.txt`, `AIHelper.md`, and this log. Also fixed `AIHelper.md` metadata drift: EV-116/EV-117
  docs are committed at `df87f2f`, not an uncommitted `2da9ca4` working tree.
- **Status:** implemented and locally verified 2026-12-16; Phase 9 remains active and frozen for
  P9.4 SteamOS hardware/display, actual Googlebook OS Terminal VM/device validation, and the
  remaining P9.8 verification scope; P1 hardening remains a Phase 10 release prerequisite unless
  waived.

## EV-119 - Phase 9 P9.8 verification closeout: 35-check manifest, scope decisions, SteamRT4 install smoke, and docs/CI link check (2026-12-16, post-v1.0 verification)

- **Context:** EV-118 pushed `5bfb2d2`; the hosted `linux-manylinux.yml` run **49650429872** was
  green, including the renamed `distro smoke (googlebook-debian-12)` job, confirming the EV-118
  proxy rename (the earlier run 49642468803 used the legacy `crostini` name). P9.8 still had open
  scope: full-product fixed-seed evidence and the service/GUI decision, a deterministic service
  fixture decision, optional Windows ASan, fuzzing on new platforms, headless GUI smoke,
  install/package smoke for remaining OS targets, and a doc/CI link check.
- **Decision - expand the cross-OS gate to the full product surface.** `voyabon-gui --smoke`
  already emits deterministic JSON, so the GUI is no longer excluded. `tests/cross_os_determinism.cmake`
  now hashes 35 outputs: the prior 33 CLI/MCP checks, `cli-service-manifest` (`voyabon service
  manifest`), and `gui-smoke` when `CROSS_OS_GUI_BIN` is supplied. `tests/CMakeLists.txt` passes the
  GUI binary when built; `windows-full` passes the Windows GUI binary; `linux-cross-os` now builds
  the full product with `-DSDL_UNIX_CONSOLE_BUILD=ON` (local console-SDL configure/build/GUI smoke
  verified) and builds `voyabon-cli`, `voyabon-mcp-server`, and `voyabon-gui`. Local 35-check
  manifests are byte-repeatable; the 35-check hosted run is pending the next push.
- **Decision - service/GUI scope; no deterministic service fixture.** The live service transport
  stays outside the cross-OS manifest because tokens are random by design; no deterministic service
  fixture is added. The deterministic service schema is covered by `service manifest` in the
  manifest, and transport/audit behavior is covered by the cross-platform service suites
  (Windows service 44/44, macOS 59/59, Linux/manylinux/SteamRT4 ctest/install smokes). The GUI is
  included via its deterministic `--smoke` JSON and existing ctest/package smoke checks.
- **Decision - Windows ASan deferred out of Phase 9.** MSVC ASan requires the dynamic CRT
  (`/MD`/`/MDd`), while the Windows release line and pinned libsodium archive use static `/MT`.
  `cmake/verify-sanitizers.cmake` now records this rationale instead of "not implemented yet";
  Windows coverage remains the full ctest + ZIP/NSIS package smoke. Revisit if the runtime policy
  changes.
- **Fuzzing on new platforms.** The deterministic `voyabon-fuzz` ctest target (13 targets, fixed
  seed/budget) already runs in the Windows full, macOS arm64, SteamRT4, and manylinux suites; an
  extended local run with `VOYABON_FUZZ_ITERATIONS=1000` passed 13/13 in 1.03 s. No
  coverage-guided campaign or platform-specific fuzzer is added.
- **Headless GUI smoke and install/package smoke.** GUI smoke is covered by `voyabon-gui-smoke`
  ctest across full presets, the Windows/macOS/manylinux package smokes, and now the cross-OS
  manifest `gui-smoke` hash. `verify-steamrt4.sh` now installs the built tree into a temporary
  prefix and smoke-runs the installed CLI/check/skills/service/MCP/GUI plus packaged docs/licenses
  (SteamRT4 hosted rerun pending). Windows/macOS/manylinux packaging and `verify-install.sh`
  remain covered.
- **Doc/CI link check.** Added portable `cmake/verify-docs-links.cmake`: scans root/documents/
  skills/evals Markdown and `llms.txt` for relative Markdown links and referenced
  `.github/workflows/*.yml` files, runs from `cmake/verify.cmake` (`./verify.sh`) and as a
  `linux-manylinux.yml` step. It found and EV-119 fixed seven preexisting broken `AIHelper.md`
  links in `documents/AIWorkflow.md` (now `../AIHelper.md`). Current result: **PASS: 30 files,
  282 relative links, 22 workflow references**.
- **Validation:** `./verify.sh` rebuilt and passed **60/60 ctest** plus the docs/CI link check
  (Linux, no C++ source changes); 35-check manifest run twice on Linux with byte-identical output
  (`CROSS-OS MANIFEST PASS: 35 outputs hashed`); extended fuzz run 13/13 passed; `bash -n` for
  `verify-steamrt4.sh`; YAML parse passed for the edited workflows; console-SDL full-product
  configure/build and `voyabon-gui --smoke` passed locally; `git diff --check` passed. No Docker
  daemon was available, so the SteamRT4 install smoke and updated manylinux workflow steps were
  not run locally; hosted confirmation is pending the next push. No Windows/macOS rerun happened
  locally.
- **Docs updated:** `documents/platforms.md`, `documents/roadmap.md`, `documents/known-issues.md`,
  `documents/engine-design.md`, `documents/ai-context.md`, `documents/fuzzing.md`,
  `documents/googlebook.md`, `README.md`, `AGENTS.md`, `llms.txt`, `AIHelper.md`, and this log;
  also `tests/cross_os_determinism.cmake`, `tests/CMakeLists.txt`,
  `.github/workflows/windows-engine.yml`, `.github/workflows/linux-manylinux.yml`,
  `cmake/verify.cmake`, `cmake/verify-docs-links.cmake`, `cmake/verify-sanitizers.cmake`, and
  `verify-steamrt4.sh`.
- **Status:** P9.8 in-repo verification scope implemented and decided 2026-12-16; Phase 9 remains
  active and frozen for P9.4 SteamOS hardware/display, actual Googlebook OS Terminal VM/device
  validation, and the next hosted run confirming EV-119; P1 hardening remains a Phase 10 release
  prerequisite unless waived.

## EV-120 - EV-119 hosted confirmation: 35-check manifest, SteamRT4 install smoke, docs/CI link check (2026-12-17, post-v1.0 verification)

- **Context:** EV-119 implemented P9.8's 35-check cross-OS manifest (adding `voyabon service manifest`
  and `voyabon-gui --smoke`), the SteamRT4 installed-package smoke, the docs/CI link check, and the
  service/GUI and Windows ASan decisions, leaving hosted confirmation pending the next push. Two
  follow-up fixes were pushed before the hosted runs: `ddf4e4f` (quote into valid check inside
  `verify-steamrt4.sh`) and `efdc8ff` (retry transient Windows atomic replaces).
- **Verification (hosted runs at `efdc8ff`, 2026-12-15T23:04Z):**
  - Cross-platform builds run **49669949707**: all six jobs green - `windows-engine` (29/29),
    `windows-vault` (30/30), `windows-service` (44/44), `windows-full` (55/55 ctest, 35-check
    Windows manifest, ZIP package gate), `linux-cross-os` (35 outputs hashed), and
    `cross-os-determinism` (`CROSS-OS DETERMINISM PASS: 35 outputs identical`).
  - Linux SteamRT4 run **49669949774**: 60/60 ctest and `VERIFIED: SteamRT4 install smoke green`
    (installed CLI/check/skills/service/MCP/GUI plus packaged docs/licenses).
  - macOS arm64 run **49669949699**: 60/60 ctest, ad-hoc signed `Voyabon.app`, TGZ + DragNDrop DMG
    package smoke.
  - Linux manylinux run **49669949645**: 60/60 ctest, `DOCS/CI LINK CHECK PASS: 30 files, 282
    relative links, 22 workflow references`, packages, and all five distro smoke jobs
    (archlinux/debian-12/fedora-43/googlebook-debian-12/ubuntu-24.04) green.
- **Caveat:** in run 49669949707 the `windows-full` package gate passed ZIP but skipped NSIS
  (`makensis not found` after the Chocolatey NSIS install); the earlier run 49247597561 produced
  both ZIP and NSIS. The NSIS-on-PATH issue is a CI environment follow-up, not a code failure.
- **Event:** Recorded the hosted confirmation in `documents/platforms.md`, `documents/roadmap.md`,
  `documents/known-issues.md`, `documents/engine-design.md`, `documents/ai-context.md`, `README.md`,
  `AGENTS.md`, `llms.txt`, and this log; no code changed.
- **Status:** EV-119 hosted confirmation complete (2026-12-17). Phase 9 remains active and frozen
  for the external P9.4 SteamOS hardware/display and P9.7 Googlebook OS Terminal VM/device
  validation only. Phase 10 remains blocked on Phase 9 exit; P1 hardening remains a Phase 10
  release prerequisite unless waived.

## EV-121 - Hosted robustness follow-up: Windows read retry, NSIS PATH, manylinux EPEL mirror (2026-12-17, post-v1.0 CI hardening)

- **Context:** The docs-only EV-120 push (`50199bb`) exposed three CI issues unrelated to the docs:
  - `windows-full` failed `Platform.ConcurrentAtomicWritersNeverExposePartialContent` because
    `readFileBounded` hit a transient `ERROR_ACCESS_DENIED` while another thread replaced the file
    with `MoveFileEx`.
  - `windows-full` passed the ZIP package gate but skipped NSIS because Chocolatey installed
    `makensis` outside `PATH`.
  - `linux-manylinux` failed in runs 49907226279 (`50199bb`) and 49911022829 (`4e5f19b`) because
    `mirrors.kernel.org` timed out while fetching the EPEL `appstream`, `dpkg`, and `dpkg-dev`
    RPMs on hosted runners.
- **Fixes:**
  - `2ebdfae` - `readFileBounded` retries transient `ERROR_ACCESS_DENIED`,
    `ERROR_SHARING_VIOLATION`, and `ERROR_LOCK_VIOLATION` opens for up to 100 x 1 ms, sharing an
    `isTransientSharingError` helper with `writeFileAtomic` so concurrent readers observe one
    complete version.
  - `4e5f19b` - append `C:\Program Files (x86)\NSIS` to `GITHUB_PATH` after `choco install nsis`
    so CPack enables the NSIS generator.
  - `228a479` - switch the derived manylinux image's EPEL baseurl from
    `mirrors.kernel.org/fedora-epel` to `mirror.rackspace.com/epel` and add
    `--setopt=retries=5 --setopt=timeout=60` to the `dnf install` step.
- **Verification (hosted):**
  - Cross-platform run **49911023222** at `4e5f19b` (all six jobs green): `windows-engine` 29/29,
    `windows-vault` 30/30, `windows-service` 44/44, `windows-full` 55/55 with 35-check manifest,
    `Packaging: ZIP;NSIS`, the NSIS installer produced, and `Windows package gate PASS`;
    `linux-cross-os` 35 outputs hashed; `cross-os-determinism` 35 outputs identical.
  - macOS run **49911022789** at `4e5f19b`: 60/60 ctest plus the signed `.app`/TGZ/DMG smoke;
    SteamRT4 run **49911022696** at `4e5f19b`: 60/60 ctest plus install smoke.
  - Linux manylinux run **49917062318** at `228a479`: 60/60 ctest,
    `DOCS/CI LINK CHECK PASS: 30 files, 283 relative links, 22 workflow references`, glibc 2.28
    baseline verified, `VERIFIED: manylinux_2_28 build/packages/distro matrix green`, and all five
    distro smokes green (ubuntu-24.04, debian-12, fedora-43, archlinux, googlebook-debian-12).
  - All four workflows green at `228a479`: cross-platform run **49917062206** (Windows full 55/55,
    35-check manifest, `Packaging: ZIP;NSIS`, package gate PASS; 35/35 identical; engine/vault/service
    green), macOS **49917062141** (60/60), SteamRT4 **49917062527** (60/60 + install smoke), and
    manylinux **49917062318**.
- **Event:** Recorded the fixes, hosted re-verification, and EV-120 caveat resolution in
  `documents/platforms.md`, `documents/roadmap.md`, `documents/known-issues.md`,
  `documents/engine-design.md`, `documents/ai-context.md`, `README.md`, `AGENTS.md`, `llms.txt`,
  `AIHelper.md`, and this log.
- **Status:** All hosted workflows are green at `228a479`; the EV-120 NSIS caveat is resolved.
  Phase 9 remains active and frozen for the external P9.4 SteamOS hardware/display and P9.7
  Googlebook OS Terminal VM/device validation only. Phase 10 remains blocked on Phase 9 exit; P1
  hardening remains a Phase 10 release prerequisite unless waived.

## EV-122 - Phase 9 exit sign-off with hardware/display validation deferred (2026-12-17, user decision)

- **Context:** Phase 9's only remaining items were external hardware/display checks: P9.4 SteamOS
  3.9+ runtime/display verification on a Steam Deck or Steam Machine (gamescope, Wayland,
  Vulkan/GPU) and P9.7 actual Googlebook OS Terminal app Debian Linux VM/device validation (VM
  Debian/glibc versions, graphics backend, windowed GUI). The user stated on 2026-12-17 that no
  Steam Deck/SteamOS hardware or Googlebook OS device/VM is available, and no hosted runner or
  documented VM image can supply either check. All in-repo, container, hosted, and package scope
  is complete and green (EV-119/EV-120/EV-121: 60/60 Linux ctest, 35/35 cross-OS manifest,
  SteamRT4 60/60 + install smoke, manylinux packages + five distro smokes, Windows full 55/55 +
  ZIP+NSIS, macOS 60/60 + signed `.app`/DMG).
- **Decision - close Phase 9 with deferred best-effort hardware/device validation.** Narrow the
  Phase 9 exit criteria by user decision instead of claiming untested hardware:
  - **SteamOS/SLR4:** the exit gate is the pinned steamrt4 SDK container build + 60/60 ctest +
    installed-package smoke with SDL Wayland/X11/Vulkan enabled, plus the documented
    Steamworks/SLR4 launch setup and Flatpak/Steam editor install path. SteamOS 3.9+ runtime/display
    verification on Deck/Machine is deferred as best-effort external validation and is not claimed
    verified.
  - **Googlebook OS:** the exit gate is the documented Terminal Debian VM install/test procedure,
    `packaging/linux/googlebook-verify.sh`, the no-native-APK decision (EV-118), and the green
    Debian 12 userland proxy (`googlebook-debian-12`). Actual Googlebook OS Terminal VM/device
    validation and windowed GUI behavior are deferred as best-effort external validation and are
    not claimed verified.
  - **Phase status:** Phase 9 is complete (EV-122) with those two external checks deferred. Phase 10
    (1.0 completion and release, EV-111) is next and no longer blocked by Phase 9; it remains not
    started. The EV-112 audit ordering otherwise stands: P0 gates were cleared by EV-113..EV-115,
    P1 hardening remains a Phase 10 release prerequisite unless explicitly waived, P2 follows the
    ordering rule, and P3 remains explicit decisions. Nothing in this decision changes code,
    packaging, determinism, or the typed-API/trust boundaries.
  - Documentation must not claim SteamOS hardware/display or actual Googlebook OS device/windowed
    GUI verification until a real run is recorded in a new EV entry.
- **Validation:** docs-only change; `cmake -P cmake/verify-docs-links.cmake` and `git diff --check`
  pass. No code or tests changed, so `./verify.sh` is not rerun.
- **Docs updated:** `documents/roadmap.md`, `documents/platforms.md`,
  `documents/known-issues.md`, `documents/googlebook.md`, `documents/engine-design.md`,
  `documents/ai-context.md`, `documents/service-security.md`, `documents/gap-register.md`,
  `documents/migration-to-native-linux.md`, `documents/blueprint.md`,
  `documents/collaboration.md`, `documents/2d-renderer.md`, `README.md`, `AGENTS.md`,
  `llms.txt`, `AIHelper.md`, and this log.
- **Status:** Phase 9 complete (EV-122); SteamOS hardware/display and actual Googlebook OS Terminal
  VM/device validation are deferred as best-effort external checks and not claimed verified.
  Phase 10 is next and not started; P1 hardening remains a Phase 10 release prerequisite unless
  waived.

## EV-123 - Phase 10 P10.1: lightweight player and deterministic build/deploy packaging (2026-12-17, implementation)

- **Context:** Phase 10 (1.0 completion and release, EV-111) started after Phase 9 closed (EV-122).
  The 1.0 loop could design/make/test content but had no player or deploy path.
- **Decision - lightweight player boundary.** Add `voyabon-player` over a headless
  `voyabon-player-core` library (duel/replay/platform only; no service, vault, MCP, or ImGui), with
  an SDL3 minimal play view and `--smoke` fixed-seed JSON output. `voyabon-player` reads a project
  or a packaged `build/<project>/` directory (auto-detected via `build-manifest.json`), requires
  `duel.json` and referenced assets/templates, and routes every action through
  `duel::getLegalActions()` -> `duel::applyAction()`; it never mutates project documents.
  `voyabon-gui --play` opens the existing Play workspace directly. The fixed match-0 seed is
  `replay::deriveMatchSeed(replay::projectSeedHash(project), 0)` so the player smoke checksum
  (fnv1a64 of `DuelSummary` JSON) equals `voyabon simulate`/`replay::runSimulation`.
- **Decision - deterministic packaging.** `api::Client::buildPackage()` (CLI adapter:
  `voyabon build <project-path> [--player PATH]`) writes only `build/<project>/` and never edits
  project documents: `bin/<player>`, `project/` (root documents plus `cards/`, `decks/`, `assets/`
  excluding `.cache/`, `templates/`; `.voyabon` is not copied), and `build-manifest.json` with
  `format_version` 1, engine version, project name/version/content hash, target platform/arch,
  fixed seed, duel config, and layout paths, with no wall-clock timestamp. The output root must be
  named `build` and cannot equal the project directory. Packaging validates duel config, asset
  sidecars/binaries, template/card references, and the player binary. Platform APIs gained
  `copyFileAtomic`, `targetPlatform`, `targetArchitecture`, and `currentExecutablePath`; CLI locates
  the sibling `voyabon-player` in installed or build-tree layouts. `include/voyabon/version.hpp`
  exposes the CMake project version as `core::kEngineVersion`. Packaging script smoke coverage was
  added to `verify-install.sh`, `cmake/verify-windows-package.cmake`,
  `cmake/verify-macos-package.cmake`, `verify-steamrt4.sh`, `verify-manylinux.sh`,
  `packaging/linux/container-smoke.sh`, `packaging/linux/googlebook-verify.sh`,
  `packaging/linux/build-appimage.sh`, and `packaging/linux/AppRun`.
- **Validation:** `./verify.sh` (Linux configure/build + **63/63 ctest** + docs/CI link check):
  `DOCS/CI LINK CHECK PASS: 30 files, 283 relative links, 22 workflow references`; new suites
  `voyabon-player` (8 GoogleTest cases), `voyabon-package` (3 cases), and `voyabon-player-package`
  (end-to-end CLI build + manifest + packaged player smoke + missing-duel/missing-asset errors);
  total 600 GoogleTest cases. `./verify-install.sh` green (installed player binary, `voyabon build`
  player package smoke, TGZ contains `bin/voyabon-player`). `git diff --check` clean. Windows/macOS/
  SteamRT4/manylinux package smokes were updated to build and smoke the player package; this local
  gate did not run those remote/container gates.
- **Docs updated:** `documents/engine-design.md`, `documents/roadmap.md`,
  `documents/known-issues.md` (Q-23 partially closed), `documents/platforms.md`,
  `documents/AIWorkflow.md`. `AIHelper.md` intentionally left for `maintain-aihelper` per the
  `use-aihelper` skill rule and is now stale about Phase 10/player status.
- **Status:** Phase 10 P10.1 delivered; P10.2 (`voyabon init`), P10.3 (real-agent acceptance),
  P10.4 (release hygiene), and P10.5 (verification) remain open. P1 audit hardening remains the
  release prerequisite unless waived.

## EV-124 - Phase 10 P1 audit hardening: AUD-P1-01..10 completed locally (2026-12-17, implementation)

- **Context:** Judge audit backlog `documents/known-issues.md` section 6.4 listed ten P1 items as
  Phase 10 release prerequisites (EV-112). The user asked to complete the entire P1 item without
  slicing it. All ten are now implemented locally with tests and documentation; P10.2-P10.5 remain
  open, and the new hosted `linux-quality` workflow has not yet been confirmed on GitHub Actions.
- **AUD-P1-01 - Persistent portable project id.** `projectVaultId()` now reads a persistent
  `proj_` id from `sealed/manifest.json` (format v2) or `project.json` (`project_id`) instead of
  hashing the checkout path. New ids are generated as random `proj_<32 hex>`;
  `ensureProjectVaultId` migrates legacy path-derived envelope ids into `project.json`, and
  `readSealedProjectState` parses the manifest standalone (v1 and v2 accepted). `core::Project`
  parses/validates optional `project_id`; schema updated. Tests cover v1 refresh, moving a sealed
  project, cloning it to another checkout, and legacy envelope migration.
- **AUD-P1-02 - Key-envelope policy reconciled.** Policy is project-local, Git-ignored service
  state at `<project>/.voyabon/key-envelope.json` with project-confined `envelopePath`;
  `service-security.md` section 14 and backups/host-hardening guidance updated to match and
  `collaboration.md` notes the envelope is backed up separately, never committed.
- **AUD-P1-03 - KDF bounds.** Shared bounds in `vault.hpp` (`ops_limit` 1..16, `mem_limit_bytes`
  8 MiB..1 GiB, parallelism 1) enforced by `KeyEnvelope::fromJSON` and `deriveMasterKeyWithSalt`
  with explicit range context; `vault_test` covers excessive ops/memory, zero ops, and direct
  derivation rejection.
- **AUD-P1-04 - 64-bit JSON interoperability.** Replay log format v4 writes `seed_hash` as hex in
  `match_start` and `DuelState` snapshots; `SimulationResult.match_checksums`,
  `ReplayMatchInfo.seed_hash`, and `PackageResult.seed_hash` are hex strings. `seedHash`/
  `seedHashOverride` inputs accept a 16-digit hex string or non-negative integer in service/MCP/
  API describe (`SeedHash` def). Replay v2/v3 numeric `seed_hash` logs remain readable and verify
  with unchanged state checksums (legacy numeric checksum representation preserved); balance
  report format bumped to v3 and sensitivity to v2 (legacy balance v1/v2 `jobs` accepted on read).
  CLI/MCP/replay gates and the cross-OS manifest are recomputed from the new output;
  `player_package.cmake` compares the hex `match_checksum`.
- **AUD-P1-05 - Deterministic aggregates vs `jobs`.** `jobs` is omitted from `SimulationResult`,
  `BalanceReport`, and `SensitivityReport` JSON while kept as internal metadata; engine-design
  states `jobs` is host-dependent scheduling metadata and checked bytes are un-serialized. MCP
  `jobs.maximum` is the fixed cap 64 on every runner (also resolves the P10.4 host-dependence
  item); tests assert `--jobs 1` vs `--jobs 3` byte identity.
- **AUD-P1-06 - GUI ETag discipline.** `CardEditor`/`DeckEditor` retain the loaded document ETag,
  pass `expectedEtag` to `updateCard`/`updateDeck`, update the baseline/ETag after save, and
  surface `version-mismatch`; tests cover concurrent external updates for both; collaboration docs
  updated.
- **AUD-P1-07 - MCP protocol/manifest/scope fidelity.** `McpServer::handleMessage` validates a
  string `"jsonrpc":"2.0"` field and returns `-32600` otherwise; the HTTP service bridge enforces
  the `read` scope for locally handled `list_skills`/`get_skill`; `describe()` publishes
  `write_when` for `check.run` (`compile`) and `simulation.massSimulate`/`simulation.balance`
  (`logPath`) plus `SeedHash`, and `Catalog` carries `write_when` into search results and
  TypeScript docs. `ai-context.md` section 3.1 narrowed to the actual manifest and points schemas/
  scopes/errors to their focused surfaces; `mcp-conformance.md` refreshed; tests added.
- **AUD-P1-08 - Mutation serialization and approval atomicity.** Added recursive
  `projectMutationMutex` held by every write dispatch and by queue-mode preview snapshots;
  `approveApproval` holds it across the precondition recheck and dispatch. Tests run simultaneous
  card writers (one success, one `version-mismatch`) and simultaneous approvals (one success, one
  `approval-stale`) plus the existing stale/restart suites.
- **AUD-P1-09 - Fuzz/regression/hosted coverage.** Fuzz gate expanded from 13 to 18 deterministic
  targets: added replay logs, eval suites/transcripts, skills parsing, asset/template/sidecar JSON,
  and service response JSON; the latter extracted `interpretServiceResponse` and fixed empty
  `service_code`/`message` defaults, while the skills target found and fixed non-UTF-8 skill file
  acceptance (`skill-utf8-invalid`). `performance_test` uses a unique temp path; concurrent tests
  added; forced-delete invariant assertions retained; added `.github/workflows/linux-quality.yml`
  running `verify-sanitizers.sh`, `verify-determinism.sh`, `verify-install.sh`, and docs/CI link
  check (workflow defined; hosted confirmation pending).
- **AUD-P1-10 - Release/tag truthfulness.** Status prose aligned to EV-111's tag-boundary decision
  and records that no local `v1.0.0` Git tag exists; Phase 10 P10.4 cuts the release tag. Updated
  `README.md`, `AGENTS.md`, `llms.txt`, `documents/roadmap.md`, `documents/known-issues.md`,
  `documents/engine-design.md`, `documents/platforms.md`, and `documents/blueprint.md`. New
  claims are limited to local gates actually run; hosted `linux-quality` confirmation is marked
  pending.
- **Docs updated:** `documents/known-issues.md` (all AUD-P1-01..10 checked with evidence, Q-06/Q-08
  refreshed), `documents/roadmap.md`, `documents/engine-design.md`, `documents/service-security.md`,
  `documents/collaboration.md`, `documents/ai-context.md`, `documents/mcp-conformance.md`,
  `documents/fuzzing.md`, `documents/platforms.md`, `documents/blueprint.md`, `documents/AIWorkflow.md`,
  `README.md`, `AGENTS.md`, `llms.txt`. `AIHelper.md` intentionally left for `maintain-aihelper` per
  the `use-aihelper` skill rule; it is now stale about P1 completion, the portable project id,
  the fixed `jobs.maximum`, the new workflow, and test counts.
- **Validation (local Linux, WSL):** `./verify.sh` green: configure/build + **63/63 ctest** + docs/CI
  link check (`DOCS/CI LINK CHECK PASS: 30 files, 284 relative links, 26 workflow references`);
  **614 GoogleTest cases** across the gtest binaries. `./verify-install.sh` green (installed
  binaries + modern MCP discover/docs/skill smoke + CPack TGZ). `./verify-determinism.sh` green
  (`-O0` vs `-O2` and `g++` vs `clang++` byte-identical). `git diff --check` clean.
  `./verify-sanitizers.sh` and the Windows/macOS/SteamRT4/manylinux workflows plus the new hosted
  `linux-quality.yml` were not run in this task.
- **Status:** AUD-P1-01..10 completed locally; Phase 10 P10.1 delivered (EV-123), P10.2 (`voyabon
  init`), P10.3 (real-agent acceptance), P10.4 (tag/notes/docs hygiene), and P10.5 (verification)
  remain open. No commit was made.

## EV-125 - Phase 10 P10.2/P10.3, Flatpak build, MCP SDK 2.x conformance, hosted CI fixes (2026-12-17, implementation)

- **Context:** The user asked to continue from the previous session with Phase 10 P10.2
  (`voyabon init <dir>` project scaffolding), Phase 10 P10.3 (real-agent acceptance run), hosted
  `linux-quality` confirmation (P1/EV-124), the unbuilt Flatpak manifest (P9.6), the MCP legacy
  conformance re-run (P5.3), and the hosted `windows-clangcl` job / wider CI matrix (Phase 9),
  then run `maintain-aihelper`, commit, and push.
- **P10.2 `voyabon init <dir>`:** added `api::InitResult` and
  `api::initProject(directory, name)` (`src/api/src/init.cpp`) plus CLI `voyabon init <dir>
  [--name NAME]`. It scaffolds `project.json` (format_version 1, version `0.1.0`),
  `match_config.json`, `duel.json` (2 players, hp 20, starter deck), `cards/strike.json` (cost 1,
  damage 2) and `decks/starter.json` (10x strike), then validates the new project via
  `Client::requireValid()`. Non-empty directories return `already-exists`; files return
  `invalid-path`; symlinks return `symlink-not-allowed`; existing contents are never overwritten.
  Tests: `ApiClient.InitProjectScaffoldsPlayableProject` and
  `ApiClient.InitProjectRejectsNonEmptyAndNonDirectoryTargets` in `tests/api_test.cpp`, plus the
  `voyabon-init-cli` gate (`tests/init_cli.cmake`: init -> validate -> check -> simulate and
  repeat-init rejection).
- **P10.3 real-agent acceptance:** recorded a real OpenCode agent run (model
  `opencode-go/deepseek-v4.1-flash`, provider opencode-go, session
  `ses_d7cbe380dffeR7pmBqaN3XRJvV`, 2026-12-17, 15 turns, 26,632 tokens) in
  `evals/design-to-deploy.json` and `evals/transcripts/design-to-deploy.json`. The agent
  scaffolded a project with `voyabon init`, read the `card-design` skill (`get_skill`), created
  `ember_lance` (cost 2, 4 damage) and `aegis_mend` (cost 3, heal 5 + draw 1) through MCP
  `create_card`, ran `check_project` (`ok=true`), updated `starter` through service `deck.update`
  (8 strike, 6 ember_lance, 4 aegis_mend), ran 8-match simulate and 32-match balance
  (`all_ok=true`, low-sample warning), built the deterministic player package (`voyabon build`
  content hash `0x332819b4a7ebc295`), and ran the packaged `voyabon-player --smoke` (`ok=true`,
  match checksum `0x1a965a9c13589d95`, seed hash `0x889ba0dbfd69cc6b`). The transcript records
  two non-fatal failures (one player invocation without the package path, and a query for a
  nonexistent `api.manifest` method) and confirms no direct project-file edits. New ctest gate
  `voyabon-acceptance-eval` (`tests/acceptance_eval.cmake`) runs `voyabon eval run` on the suite
  and requires `ok=true` and `passed: 1`.
- **Hosted CI from the EV-124 push (`07d61d7`):** `linux-quality` run 50009978626 passed both
  sanitizer gates and failed `Cross-build determinism` because Ubuntu 24.04's clang-18 +
  libstdc++ 13 does not expose `std::expected` under C++23; the workflow now installs `clang-19`
  and symlinks `/usr/local/bin/clang`/`clang++`. `linux-manylinux` run 50009978581 failed because the P10.1 player smoke embedded single-quoted
  `'"valid": true'`/`'"ok": true'` inside the single-quoted `bash -lc '...'` container script,
  producing a syntax error before the smoke ran; `verify-manylinux.sh` now uses escaped double
  quotes and `bash -n` is clean. `macos-arm64` run 50009978700 was cancelled because the job was
  not acquired by a hosted runner (capacity, not code). Added hosted `windows-clangcl` to
  `.github/workflows/windows-engine.yml` (ubuntu-24.04, clang-19/lld-19/llvm-19, pinned xwin
  0.10.0 tarball SHA256 `d870eb4b2f390878af6da1ccd3cf321d22fcb72720984853b4be732ae597fc88`,
  `windows-engine-clangcl-xwin-release` configure/build, PE artifact checks); locally verified
  with clang-19 + xwin 0.10 producing PE32+ `voyabon-mcp.exe`, `voyabon-core-tests.exe`, and
  `voyabon-mcp-tests.exe`. Hosted confirmation of the EV-125 workflow changes
  is pending the push that lands this entry.
- **Flatpak manifest (P9.6 leftover):** built `packaging/flatpak/org.voyabon.Voyabon.yml`
  locally in a Docker `ubuntu:24.04` container with `flatpak-builder` and the freedesktop 25.08
  SDK/runtime (`--state-dir`, `--disable-rofiles-fuse`, `--repo`; export/commit
  `8ab5eabcdbaca2e04800d03603f698fc2a319121e1387da795f302f93aab50cd`, 236 MB repo, full product
  and debug binaries stripped). Fixes required to make the manifest build: flatpak-builder's
  `skip` entries are exact relative paths, not globs, so the local `build*` directories,
  `cross-build-gate`, `.flatpak-builder`, and `.opencode` are listed explicitly (`.flatpak-builder/`
  is now Git-ignored); AppStream 1.0.2 `appstreamcli compose` in the Flatpak SDK rejects SVG icons
  (`Unrecognized image file format`), so `packaging/linux/org.voyabon.Voyabon.png` (128x128,
  rendered from the SVG) is installed alongside the SVG, RPM excludes the new hicolor directories,
  and the Flatpak `post-install` removes `/app/share/icons/hicolor/scalable/apps/org.voyabon.Voyabon.svg`
  before appstream compose. Normal Linux packages and AppImage keep the SVG and gain the PNG.
- **MCP legacy conformance re-run (P5.3 leftover):** updated `tests/mcp_conformance.mjs` to the
  TypeScript SDK 2.x packages (`@modelcontextprotocol/client` 2.5.0 +
  `@modelcontextprotocol/core` 2.5.0) and expanded it to all 19 legacy tools, nine schema
  definitions, assets/templates, five skills (`--skills-root`) and `get_skill(card-design)`,
  check/simulation/compile, unknown-method `-32601`, and the write gate. Confirmed locally on
  Node 22.24.0 (`ok: true`) and recorded the 2026-12-17 run in `documents/mcp-conformance.md`,
  superseding the 2026-12-05 SDK 1.32.2 six-tool run.
- **Validation (local Linux, WSL):** `./verify.sh` green: configure/build + **65/65 ctest** + docs/CI
  link check (`DOCS/CI LINK CHECK PASS: 30 files, 284 relative links, 30 workflow references`;
  2 new tests: `voyabon-init-cli`, `voyabon-acceptance-eval`); **616 GoogleTest cases** across the
  gtest binaries. `git diff --check` clean. The new hosted workflows and the
  `verify-manylinux.sh` quoting fix were not yet hosted-confirmed in this task; the Flatpak build
  was verified locally in Docker (not hosted CI).
- **Docs updated:** `documents/roadmap.md`, `documents/known-issues.md`, `documents/platforms.md`,
  `documents/engine-design.md`, `documents/ai-context.md`, `documents/mcp-conformance.md`,
  `documents/collaboration.md`, `documents/fuzzing.md`, `documents/googlebook.md`,
  `documents/migration-to-native-linux.md`, `documents/AIWorkflow.md`, `README.md`, `AGENTS.md`,
  `llms.txt`, `AIHelper.md` (via maintain-aihelper).
- **Status:** P10.2 and P10.3 delivered; P10.4 (release hygiene/tag) and P10.5 (verification)
  remain; no Git release tag is cut. AUD-P1-01..10 remain complete locally; hosted `linux-quality`
  confirmation pending the EV-125 push.

## EV-126 - EV-125 hosted confirmation: linux-quality, manylinux, windows-clangcl green; macOS runner-capacity cancel (2026-12-17, verification)

- **Context:** EV-125 was pushed as `3e98304`; its workflow fixes and the new hosted `windows-clangcl`
  job ran on GitHub Actions.
- **Verification (hosted runs at `3e98304`, 2026-12-17):**
  - **Linux quality gates** run **50091534283** is green: the single job passed all steps —
    ASan+UBSan and TSan sanitizer gates, the clang-19 cross-build determinism gate, install/package
    smoke, and the docs/CI link check. This closes the EV-124 hosted `linux-quality` confirmation.
  - **Linux manylinux packaging** run **50091533900** is green: the manylinux_2_28 build/packages
    job and all five distro smokes (ubuntu-24.04, debian-12, fedora-43, archlinux,
    googlebook-debian-12) passed, confirming the `verify-manylinux.sh` quoting fix and the PNG icon
    install.
  - **Cross-platform builds** run **50091533998** is green: all seven jobs passed, including the new
    `windows-clangcl` engine/MCP cross-build job (clang-19 + pinned xwin 0.10.0), `windows-engine`,
    `windows-vault`, `windows-service`, and `windows-full`, plus the Linux manifest and cross-OS
    determinism jobs.
  - **Linux SteamRT4** run **50091533893** is green.
  - **macOS arm64** run **50091533771** was cancelled after 15 minutes because the job was not
    acquired by a GitHub-hosted runner ("not acquired by Runner of type hosted even after multiple
    attempts") — runner capacity, not a build/test failure. The last green macOS run remains
    49917062141 at `228a479` (EV-121); EV-125 changes no macOS code.
- **Docs updated:** hosted-green status recorded in `documents/roadmap.md`,
  `documents/known-issues.md`, `documents/platforms.md`, `documents/fuzzing.md`, `AGENTS.md`,
  `llms.txt`, `README.md`, and `AIHelper.md`.
- **Status:** EV-124 hosted `linux-quality` confirmation complete; EV-125 hosted confirmation
  complete for Linux quality, manylinux (with all distro smokes), Windows clang-cl, and the wider
  cross-platform workflow; macOS hosted confirmation remains blocked by runner capacity, not code.
  Phase 10 P10.2/P10.3 remain delivered; P10.4/P10.5 remain open.

## EV-127 - Phase 10 P10.4/P10.5: v1.0.0 release hygiene and local verification (2026-12-17, release/verification)

- **Context:** Phase 10 P10.1-P10.3 were delivered (EV-123/EV-125); P10.4 (release hygiene/tag) and
  P10.5 (verification) remained, and no local or remote `v1.0.0` Git tag existed (EV-124). The user
  asked to complete P10.4+P10.5, refresh `AIHelper.md`, then commit and push the release.
- **P10.4 release hygiene:**
  - Created [`RELEASE_NOTES.md`](../RELEASE_NOTES.md) (v1.0.0 highlights, platform/distribution
    status, verification, known limitations, links), [`CONTRIBUTING.md`](../CONTRIBUTING.md),
    [`SECURITY.md`](../SECURITY.md), and [`SUPPORT.md`](../SUPPORT.md) (minimal, honest
    contribution/security/support guidance grounded in the recorded boundaries; no
    `CODE_OF_CONDUCT.md` because external contributions are not opened by this task).
  - Added a minimal README "Quick start" (`voyabon init` -> validate -> check -> build -> packaged
    player `--smoke`, and `voyabon-gui projects/cardforge --play`) and embedded one real screenshot
    captured from the windowed SDL3/ImGui editor in the CardForge Play workspace under WSLg/X11
    (`documents/images/v1.0.0-play.png`, 1280x860 PNG). The full README/onboarding rewrite stays
    Phase 11 (EV-93).
  - Added the four root release docs and screenshot check to the runtime install bundle
    (`CMakeLists.txt`, `verify-install.sh`).
  - Cut the annotated `v1.0.0` tag on this release-hygiene commit and pushed it (no public `v1.0.0`
    existed; EV-111 tag-boundary rule).
- **P10.5 verification (local Linux/WSL):**
  - **Clean checkout:** built a clean snapshot of the final source tree (tracked + new files, no
    build artifacts or `.git`) from scratch: configure + build + **65/65 ctest** (616 GoogleTest
    cases) + docs/CI link check (`DOCS/CI LINK CHECK PASS: 34 files, 340 relative links, 30
    workflow references`) green. Ran the README quick start sequence on that tree: `voyabon init`
    -> `validate` -> `check` -> `voyabon build` -> packaged `voyabon-player --smoke` (`ok: true`,
    seed hash `0x371e886807946ba5`), and launched `voyabon-gui projects/cardforge --play` under
    WSLg X11 (window stayed running until timeout); the README screenshot was captured from the
    windowed CardForge Play workspace.
  - **Main gate (final tree):** `./verify.sh` green: **65/65 ctest**, 616 GoogleTest cases,
    docs/CI link check (`DOCS/CI LINK CHECK PASS: 34 files, 340 relative links, 30 workflow
    references`); `./verify-sanitizers.sh` green (ASan+UBSan and TSan,
    **65/65** each); `./verify-determinism.sh` green (`-O0` vs `-O2` byte identity plus clang++
    comparison); `./verify-install.sh` green (installed binaries + player package smoke + TGZ with
    new docs); `tests/cross_os_determinism.cmake` hashed **35 outputs** locally with CLI/MCP/GUI
    binaries (Linux side of the cross-OS manifest; hosted cross-OS comparison pending push);
    `git diff --check` clean. No new platform matrix was added. One timing-sensitive
    `voyabon-mcp-http` deadline test failed when several heavy gates ran concurrently, then passed
    on isolated reruns of the full `./verify.sh` and sanitizer gates with no code changes.
  - Hosted CI for this commit was not available before the push; existing hosted green evidence
    remains EV-126 at `3e98304` (macOS hosted run remains capacity-blocked per EV-126). Deferred
    SteamOS hardware/display and Googlebook OS Terminal VM/device checks remain external and are
    not claimed verified.
- **Docs updated:** `README.md` (status, quick start, screenshot, counts), `RELEASE_NOTES.md`,
  `CONTRIBUTING.md`, `SECURITY.md`, `SUPPORT.md`, `CMakeLists.txt`, `verify-install.sh`,
  `documents/roadmap.md` (Phase 10 complete), `documents/known-issues.md` (Q-23 closed, status,
  audit ordering), `documents/platforms.md`, `documents/engine-design.md`, `documents/blueprint.md`,
  `documents/ai-context.md`, `documents/collaboration.md`, `documents/gap-register.md`,
  `documents/2d-renderer.md`, `AGENTS.md`, `llms.txt`, `documents/AIWorkflow.md`, and `AIHelper.md`
  (via `maintain-aihelper`).
- **Status:** Phase 10 is complete (P10.4/P10.5 delivered; annotated `v1.0.0` tag cut and pushed;
  Q-23 closed). Next is Phase 8a M8.2/M8.3 (the 1.1 viewport, EV-111); Phase 11 remains queued
  (EV-93); P2/P3 follow `known-issues.md` section 6.1. Hosted confirmation of this commit is
  pending the push.

## EV-128 - M8.2 pixel renderer research and implementation plan recorded (2026-12-17, Phase 8a planning)

- **Context:** Phase 10 is complete (EV-127, `v1.0.0`), M8.0/M8.1 are delivered, and M8.2/M8.3 are
  the next 1.1 viewport work. The user chose M8.2 as the next task, asked for fresh research on new
  GPU architectures, rendering quality/techniques, and the most Linux-compatible rendering path,
  then approved the M8.2 six-section plan and asked that it be recorded before implementation.
  This entry records the research and plan only; no source code changed.
- **Research (searxng; abstracts/excerpts of papers via `web_url_read`, not full PDFs; some search
  engines timed out but results were sufficient, so the builtin search fallback was not needed):**
  - *Architecting the Next Generation of Asynchronous, Distributed GPUs for the AI Era*
    (arXiv:2608.22602, 2026-08-23): MCM/chiplet topologies, async execution, larger SRAM and
    inter-GPU prefetch; non-uniform memory increases locality/bandwidth sensitivity.
  - *Real-time Rendering with a Neural Irradiance Volume* (arXiv:2602.12949, Eurographics 2026,
    2026-02-13): compact precomputed neural diffuse GI (~1 ms/frame at 1080p, 1-5 MB, G-buffer
    input). Relevant only to a future 3D/lighting tier, not unlit 2D pixel art.
  - *Inferred Shading: GPU-Guided Neural Rendering* (arXiv:2612.25612, 2026-12-15): rasterized
    visibility/ID buffers feed a neural network inferring ray-traced-quality shading at fixed
    compute cost (~200x faster than ray tracing); requires learned models and is out of scope for a
    deterministic, dependency-light 2D renderer.
  - *Patch-Based Generalized Neural Texture Upscaling* (arXiv:2611.07289, 2026-11-05): generalized
    MLP upscales low-res textures on-the-fly at sampling time; would blur intentionally crisp pixel
    art, so nearest-neighbor/integer scaling remains correct (neural upscaling only a possible
    far-future high-res-art option).
  - SIGGRAPH 2026 *Advances in Real-Time Rendering in Games* course (2026-07): ML upscaling (PSSR
    redesign) and volumetric/3D effects dominate; no reason to add ML to the 2D pixel baseline.
  - Godot 4.6 2D renderer overhaul (dev snapshot 5, 2025-12-01; CPU rendering optimization article,
    2026-09-15): automatic 2D batching saves CPU but can raise GPU cost on low-end/mobile hardware;
    the 4.6 overhaul cut GPU-bound cost 1.1x-7x across devices. Keep CPU batching but make its GPU
    output cheap and measure both CPU and GPU cost.
  - Mesa 26.0 (2026-02-11), 26.2 (2026-08-05), 26.3 (2026-11): RADV/ANV/NVK/lavapipe implement
    Vulkan 1.4; current WSL exposes `/dev/dri/renderD128` plus Mesa ICDs including `lvp`.
  - Linux compatibility: SDL3's GPU API has only DX12/Metal/Vulkan backends; SDL's FAQ says it cannot
    run on OpenGL, and upstream issue `libsdl-org/SDL#13292` closed the OpenGL-backend request as not
    planned. SDL_GPU's Linux path is Vulkan (X11/Wayland via SDL3). Vulkan Roadmap 2026 profiles are
    a new mid/high-end baseline, not required for broad Linux compatibility.
- **Decision - Linux-compatible rendering baseline (M8.2 and later):**
  - Stay on SDL_GPU; on Linux that is Vulkan via SDL3/Mesa (RADV/ANV/NVK + lavapipe software).
  - Keep to SDL_GPU's baseline Vulkan feature set: no optional extensions, ray tracing, mesh
    shaders, descriptor buffers, dynamic-rendering requirements, or Roadmap-2026 profile dependency;
    RGBA8 scene target (no HDR/MSAA/mipmaps), nearest sampler, two passes (scene + composite).
  - Keep the core `voyabon-render2d` SDL-free; land the SDL-linked backend as a separate optional
    target. Headless `NullDevice` tests stay in `ctest`; GPU smoke runs opt-in on lavapipe (and
    hardware where available) and never requires a display for the default gate. Keep the existing
    `SDL_Renderer` GUI/player path as the fallback until M8.3 migrates the editor, and report a
    clear error if `SDL_CreateGPUDevice` fails.
  - Do not adopt neural rendering/upscaling in M8.2; fixed-function rasterization plus minimal
    shaders remains the baseline. New GPU architecture trends reinforce small resident buffers,
    few passes, low bandwidth, and no compute dependency.
- **M8.2 scope decision:** M8.2 delivers the low-res pixel renderer backend, bitmap text, and the
  read-only Play card/table scene producer with a direct-swapchain Play preview/demo path. Full
  editor migration to SDL_GPU + ImGui SDL_GPU3 (replacing `SDL_Renderer`, `AssetTextureCache`, and
  ImGui texture IDs) remains M8.3; editor embedding follows there.
- **M8.2 plan (large; six sections, three checkpoints):**
  - **A - Preflight and locked decisions (small):** run `voyabon-render2d-spike --probe/--verify` on
    the available device (hardware if usable, else lavapipe) and record driver/shader formats; lock
    shader source/toolchain/pinning strategy, scene target format (`R8G8B8A8_UNORM` proposed over
    sRGB for pixel-art blending/ImGui compatibility), letterbox/DPI rules, fallback policy, and the
    Play presentation boundary in this doc + `2d-renderer.md`.
  - **B - Headless pixel pipeline, text batching, and device boundary (medium; no SDL):**
    `CompositeLayout` (integer scale, centered letterbox/pillarbox, physical-pixel DPI handling,
    nearest fallback when the window is smaller than virtual resolution) with tests for common,
    odd, and high-DPI sizes; camera/sprite pixel snapping; bitmap-font interface and `TextDraw` ->
    glyph-quad batching with an embedded deterministic pixel font, updated stats and snapshots;
    extend `GpuDevice`/`Renderer2D`/`NullDevice` for texture resources, pipelines, scene and
    composite passes without exposing SDL in public headers.
  - **C - Shader sources and cross-compiled artifacts (medium):** tiny sprite (pos/UV/color/tint,
    one sampled texture) and composite (letterboxed fullscreen quad, nearest sample) shader pairs;
    pin SDL_shadercross (exact release/commit + SHA256; Zlib; update `THIRD_PARTY_NOTICES.md` and
    `LICENSES/`); reproducible offline generation script/target and committed SPIR-V (Vulkan),
    DXBC (D3D12), MSL/METALLIB (Metal) artifacts with checked hashes; select via
    `SDL_GetGPUShaderFormats`.
  - **D - SDL_GPU backend and pixel composite (large):** optional SDL-linked backend
    (`backend_sdlgpu.cpp` + PIMPL header with no SDL types exposed); device/swapchain helper,
    offscreen RGBA8 target create/resize, `TextureHandle` registry and upload, nearest+clamp
    sampler, cached pipelines per blend mode, dynamic vertex/index + transfer buffers with correct
    `cycle`/fence handling; scene pass -> sprite pipeline -> indexed batches -> composite pass to
    swapchain/offscreen target with integer letterbox; extend GPU smoke to render a deterministic
    test scene (sprites, atlas seam/bleed, text, letterbox sizes), download pixels and assert
    crisp edges/colors/bars on lavapipe; opt-in/labeled so headless ctest needs no GPU.
  - **E - Bitmap font/asset textures and Play cards/table scene (medium-large):** embedded
    deterministic pixel font atlas; upload project image assets; adapter from
    `gui::CardRenderPlan` -> `render2d::DrawList` (rects, images, nine-slice/corners, text as
    glyphs) and read-only Play table/card scene builder from `ViewportState`/duel snapshot; present
    via direct-swapchain Play preview/demo (and/or player view) without touching the typed API
    mutation path.
  - **F - Validation, performance, cross-platform shader verification, docs (medium):** full
    `./verify.sh`, `format-check`, `git diff --check`, sanitizers, determinism; extend headless
    render2d tests; scene-smoke JSON if deterministic (only then consider cross-OS manifest);
    performance target <20 draw calls typical / <50 worst case and 60 FPS desktop on hardware if
    available (llvmpipe validates correctness only), measuring 1,000-2,000 sprite scenes; Windows
    DXBC via `windows-msvc-release`/hosted CI and macOS MSL/METALLIB via hosted `macos-arm64.yml`
    (local environment cannot run Windows/macOS GPU paths natively); update `2d-renderer.md`,
    `roadmap.md`, `AIWorkflow.md`, notices/licenses; run `maintain-aihelper` afterward.
- **Checkpoints:** (1) Section A+B; (2) Section C+D; (3) Section E+F. Each leaves the tree green.
- **Status:** M8.2 plan recorded and approved by the user (2026-12-17); implementation starts at
  Section A next. No source code changed in this step. M8.0 hardware-GPU run remains pending.

## EV-129 - M8.2 Checkpoint 1 delivered: preflight/locked decisions and headless pixel/text/device boundary (2026-12-17, Phase 8a)

- **Context:** The user chose M8.2 as the next task and then selected option 1 (EV-128 Checkpoint 1:
  Sections A+B). The tree starts clean at `d06c231` (EV-128 plan). This entry delivers Section A
  preflight/locked decisions and Section B headless work only; Sections C-F (shader artifacts,
  SDL_GPU backend/pixel composite, Play scene producer, validation/performance/cross-platform)
  remain pending and are not claimed.
- **Section A preflight (WSL Linux, 2026-12-17):** `voyabon-render2d-spike --probe` and `--verify`
  selected SDL_GPU driver `vulkan`, device `llvmpipe (LLVM 22.1.2, 256 bits)`, driver name
  `llvmpipe`, driver version `26.2.4`, shader formats `spirv` only. `/dev/dri/renderD128` exists
  but the hardware freedreno/TU ICD fails `VK_ERROR_INCOMPATIBLE_DRIVER`, so software Vulkan
  (lavapipe/llvmpipe) is the available device. `--verify` returned `gpu.verify.center=0,255,0` and
  `gpu.verify.ok=true` at 480x270 and 320x180. Hardware-GPU validation remains pending.
- **Section A locked decisions (recorded in `2d-renderer.md` section 14.0):**
  - Scene target format `R8G8B8A8_UNORM` over sRGB (no HDR/MSAA/mips).
  - Shader source/toolchain: offline HLSL sprite/composite pairs compiled by SDL_shadercross CLI to
    SPIR-V/DXBC/DXIL/MSL/METALLIB, committed with hashes; SDL_shadercross pinned to commit
    `2397ead46af80e99ee859d07738b06075d93f930`
    (`f4264ecdde501f082e01a6bdaad910251643b93b8f695f948be04d167733e839`, Zlib; no tagged release at
    preflight); Section C adds notices/licenses and generation target; no runtime shader compiler.
  - Letterbox/DPI rules: physical-pixel DPI conversion, integer minimum scale with centered
    floor-pixel offsets above virtual resolution, fractional nearest-downscale fallback below it.
  - Fallback policy: keep `SDL_Renderer` GUI/player path until M8.3; clear SDL_GPU error on device
    creation failure, no hidden software backend fallback.
  - Play presentation boundary: read-only `ViewportState`/duel snapshot -> Play scene producer ->
    `DrawList` -> `Renderer2D`; direct swapchain for Play preview/player, editor embedding stays
    M8.3; no second mutation path or game-state writeback.
- **Section B implemented (SDL-free render2d core; no new dependency):**
  - `composite_layout.hpp/.cpp`: `CompositeLayout` + `computeCompositeLayout` with integer scaling,
    centered floor-offset letterbox/pillarbox, physical-pixel DPI conversion, fractional nearest
    fallback (`downscaled`/`integerScale` flags), and invalid-input handling.
  - Pixel snapping: `Camera2D::snapScreen()` plus batcher snapping for axis-aligned
    sprites/quads/text and pivot translation snapping for rotated sprites.
  - `font.hpp/.cpp`: `BitmapFont`/`Glyph` interface, embedded deterministic 5x7 ASCII pixel font
    (95 glyphs, 8x8 cells, 128x48 atlas, advance 6, line height 8), generated RGBA atlas pixels,
    reserved `kEmbeddedPixelFontTexture` handle, missing-codepoint '?' fallback, whitespace/non-visible
    glyph handling; `TextDraw` gains `scale` and font-metric culling; `QuadBatcher` now batches
    glyph quads with newline/tab/UTF-8 handling, updates stats (`glyphCount`, `skippedTextCount`),
    and keeps deterministic text vertex/index snapshot hashes.
  - Device boundary: `GpuDevice` adds `TextureDesc`/`TextureHandle` creation-destruction,
    `PipelineDesc`/`PipelineHandle` creation-destruction, `ScenePassDesc` and `CompositePassDesc`
    with ordered `beginScenePass`/`submitBatches`/`endScenePass`/`composite`; `Renderer2D` owns a
    resizable RGBA8 scene target (or caller-supplied target via `RenderOptions`), records scene and
    composite passes, and reports `CompositeLayout` in `RenderStats`; `NullDevice` tracks resource
    lifecycles, captures pass descriptors, and rejects invalid resource/pass sequences. Public
    headers stay SDL-free.
- **Tests:** `tests/render2d_test.cpp` grows to 38 tests (was 26) covering `CompositeLayout`
  common/odd/high-DPI/downscale/invalid cases, camera/sprite/quad/text snapping, font metrics/atlas/
  fallback, text newline/tab/UTF-8/culling/invalid cases, a pinned text-scene vertex/index hash
  snapshot, scene-target reuse/resize/destruction, options/external target flow, and NullDevice
  resource/pass validation.
- **Validation:** `voyabon-render2d-tests` 38/38 passed; full `./verify.sh` green (65/65 ctest,
  docs/CI links 34 files / 344 relative links / 30 workflow references); edited render2d files
  clang-format clean (`format-check` still reports pre-existing violations in untouched
  `src/render2d/src/spike_main.cpp` and `tests/vault_test.cpp` under clang-format 21); `git diff
  --check` clean. Docs updated:
  `2d-renderer.md` (status, module layout, text/pixel-perfect/testing/milestone/checklist/section
  14.0), `roadmap.md` (current status/phase 8 M8.2 row), this entry. `AIHelper.md` left for
  `maintain-aihelper` (recommended after this task).
- **Status:** M8.2 Checkpoint 1 complete; next is Checkpoint 2 (Sections C+D: shader artifacts and
  SDL_GPU backend/pixel composite). Sections E/F follow. No change to Phase 8b/9/10/11 ordering.

## EV-130 - M8.2 Checkpoint 2 delivered: shader artifacts and optional SDL_GPU backend (2026-12-18, Phase 8a)

- **Context:** The user selected option 4 from the advisory ("Checkpoint 2 as one unit: Sections
  C+D") after EV-129 was committed as `90a2a51`. This entry delivers Section C and Section D
  only; Sections E-F (Play scene producer/preview, cross-platform DXBC/MSL runtime verification,
  performance/docs) remain pending and are not claimed.
- **Section C (shader sources/artifacts):**
  - Added HLSL sources `src/render2d/shaders/sprite.vert.hlsl`, `sprite.frag.hlsl`,
    `composite.vert.hlsl`, and `composite.frag.hlsl`. The sprite vertex shader consumes the
    20-byte `Vertex` layout (TEXCOORD0 position in virtual pixels, TEXCOORD1 UV, TEXCOORD2 packed
    RGBA8 uint tint) plus a vertex uniform `float4 viewportSize` at `register(b0, space1)`; the
    fragment shader samples a nearest-filtered `Texture2D`/`SamplerState` at `register(t0|s0,
    space2)` and multiplies by the unpacked tint. The composite vertex shader generates a
    full-screen triangle from `SV_VertexID` (UV 0..1) and the fragment shader nearest-samples the
    scene texture.
  - SDL_shadercross stays pinned to commit `2397ead46af80e99ee859d07738b06075d93f930`
    (archive SHA256 `f4264ecdde501f082e01a6bdaad910251643b93b8f695f948be04d167733e839`, Zlib);
    added `LICENSES/sdl-shadercross.txt` and the `THIRD_PARTY_NOTICES.md` row (build-time-only
    tool, no runtime dependency). `src/render2d/shaders/generate.sh` regenerates the 16 committed
    artifacts (`compiled/*.{spv,dxbc,dxil,msl}`) offline from the pinned CLI and rewrites
    `shaders.hashes` (20 source+artifact entries, checked across two identical runs). Local
    generation used DXC 1.10.2611 for DXIL and vkd3d 2.2 for DXBC; these are build-time-only.
    The Metal artifact is MSL source (SDL_GPU Metal compiles MSL directly; no precompiled
    METALLIB is produced on Linux).
  - `cmake/embed-render2d-shaders.cmake` embeds the committed artifacts as C++ byte arrays at
    build time; `cmake/verify-render2d-shaders.cmake` is the headless ctest
    `voyabon-render2d-shaders` that verifies all 20 SHA256 hashes.
- **Section D (SDL_GPU backend/pixel composite):**
  - Added SDL-free PIMPL header `src/render2d/include/voyabon/render2d/sdlgpu_device.hpp` and
    `src/render2d/src/backend_sdlgpu.cpp` as the optional `voyabon-render2d-sdlgpu` target
    (`VOYABON_BUILD_RENDER2D_SDLGPU`, default ON; the headless `voyabon-render2d` library stays
    SDL-free). `SdlGpuDevice::create` initializes video if needed, creates the SDL_GPU device with
    SPIR-V/DXBC/DXIL/MSL requested, selects the first format supported by
    `SDL_GetGPUShaderFormats()` (SPIR-V -> DXBC -> DXIL -> MSL; entrypoint `main0` for MSL),
    uploads a 1x1 white fallback texture and the embedded deterministic font atlas (reserved
    `kEmbeddedPixelFontTexture` handle), and creates a nearest+clamp sampler.
  - Device/window helper: `attachWindow`/`detachWindow` claim/release an SDL window, select
    SDR/VSYNC swapchain parameters, and track the swapchain format/size. `beginFrame` handles
    both offscreen textures and swapchain acquisition (minimized/zero-size frames skip cleanly);
    `composite` validates the layout against the actual output and renders either to the
    swapchain or an offscreen target with integer letterbox/pillarbox bars. Swapchain/window
    presentation is implemented but was not exercised in the headless smoke; hardware/Windows/
    macOS runtime validation remains Section F.
  - Resource/pass handling: RGBA8 texture registry handles `Sampled`, `RenderTarget`, and
    `SampledRenderTarget` with upload/readback; textures and pipelines cache per
    kind/material/blend/target format (`createPipeline`/`destroyPipeline` remain available for
    standalone callers); vertex/index/transfer buffers grow/reuse and use `cycle=true` for
    per-frame uploads and scene/offscreen targets; `downloadTexture` uses a download transfer
    buffer plus `SDL_SubmitGPUCommandBufferAndAcquireFence`/`SDL_WaitForGPUFences`; destructor
    waits idle and releases resources. Scene batches are accumulated until `endScenePass`, then
    uploaded, cleared/drawn with indexed draws, and composited in the same command buffer.
  - Added `src/render2d/src/gpu_smoke.cpp` (`voyabon-render2d-gpu-smoke`), a headless no-window
    deterministic scene smoke: 4x4 atlas, red/green sprites with a crisp seam, untextured yellow
    quad via the white fallback, bitmap text "A" checked pixel-by-pixel against the embedded font
    atlas, additive and opaque blend quads, three integer-letterbox outputs (96x60 scale 3,
    100x60 pillarbox offset x=2, 96x64 letterbox offset y=2), and a 16x10 scene-target resize at
    scale 4; downloads pixels and asserts colors/bars/glyph pixels. Registered in ctest only with
    `-DVOYABON_RENDER2D_GPU_TESTS=ON` as the `gpu` label; default headless gate unchanged.
  - Smoke debugging found and fixed a pipeline-cache indexing bug (cached 1-based handle ids were
    read as 0-based vector indices, causing later frames to use the wrong cached pipeline);
    public pipeline creation was also decoupled from the internal cache, and frame-active guards
    were added for window/download calls.
- **Validation:** with `VOYABON_RENDER2D_GPU_TESTS=ON`, ctest `voyabon-render2d` / `-shaders` /
  `-gpu-smoke` passed 3/3; GPU smoke reported driver `vulkan`, device `llvmpipe (LLVM 22.1.2, 256
  bits)`, shader format `spirv`, all four scenes `gpu.smoke.ok=true` (96x60 hash
  `b621c2758e44e4f5`, 100x60 pillarbox `f8896b65925cad75`, 96x64 letterbox `b962336a297a60f5`,
  16x10 resize `4051430d41dbf325`). Reconfigured the default option OFF and ran `./verify.sh`:
  66/66 ctest passed (adds the shader hash test; GPU smoke not in the headless gate; 628
  GoogleTest cases) plus docs/CI links 34 files / 344 relative links / 30 workflow references.
  Touched C++ files are clang-format clean; `git diff --check` clean. `AIHelper.md` refreshed via
  `maintain-aihelper`; status pointers synchronized across `README.md`, `AGENTS.md`, `llms.txt`,
  `documents/engine-design.md`, `documents/platforms.md`, `documents/known-issues.md`,
  `documents/gap-register.md`, `documents/collaboration.md`, and `documents/ai-context.md`.
- **Status:** M8.2 Checkpoint 2 complete; next is Checkpoint 3 (Sections E+F: Play card/table scene
  producer + direct-swapchain preview, Windows DXBC/macOS MSL runtime verification, performance).
  No change to Phase 8b/9/10/11 ordering.

## EV-131 - M8.2 Checkpoint 3 Section E delivered: Play scene producer, card adapter, asset cache, and player --render2d preview (2026-12-18, Phase 8a)

- **Context:** The user selected option 1 from the advisory ("M8.2 Checkpoint 3, Section E - Play
  card/table scene builder + direct-swapchain preview") after EV-130 was committed as `eb5af5a`.
  This entry delivers Section E only; Section F (validation/performance, Windows DXBC/macOS MSL
  runtime verification, window-swapchain/hardware runtime validation, docs) remains pending and is
  not claimed.
- **Shared card composer (`voyabon-gui-visuals`):** moved
  `src/gui/src/card_composer.hpp` to public
  `src/gui/include/voyabon/gui/card_composer.hpp`, added the headless `voyabon-gui-visuals`
  library (`src/gui/src/card_composer.cpp`, PUBLIC `voyabon-api`), and linked it from
  `voyabon-gui`, the template-editor test, and the Play scene library. `src/gui` always
  contributes the visual library even when `VOYABON_BUILD_GUI=OFF`; the ImGui executable remains
  gated.
- **Play scene library (`voyabon-play-scene`, `src/play/`):**
  - `play_scene.hpp` + `asset_texture_cache.cpp`: `ImageTextureCache` decodes project image
    assets with the already-pinned `stb_image` and uploads RGBA8 sampled textures through
    `GpuDevice`, caching by path and file mtime and invalidating/destroying on change/clear/
    destruct; SDL-free and testable with `NullDevice`.
  - `card_plan_draw_list.cpp` + `text_layout.*`: `appendCardPlan` maps a `gui::CardRenderPlan`
    into `render2d::DrawList` with uniform contain-fit/centering; background and rect quads;
    images with cover/contain fit and 3x3 nine-slice source/destination slices; wrapped, aligned,
    max-lines, line-spaced text via the embedded pixel font; missing textures draw placeholder
    outlines and stable diagnostics. M8.2 limits: `cornerRadius`/circular badges render as square
    quads (no shape/SDF pass in the locked shader set), and custom font assets fall back to the
    embedded pixel font.
  - `play_scene.cpp`: `capturePlayScene(project, duel)` builds a read-only `PlaySceneSnapshot`
    (project name/version, tick, current player, match-over/outcome with the same winner/
    max-ticks/stalemate rules as the existing views, per-player HP/mana/deck/played counts and
    hand cards with playability from `duel::getLegalActions()`); `buildPlayScene` clears/sets the
    pixel-perfect camera and emits a 640x360 design scene contain-scaled into the requested
    virtual size: background/table surface, panels with bars/counts/current-turn highlight,
    outcome/turn line, current-player hand cards composed through `gui::composeCard` when
    templates are available or a built-in fallback card otherwise, dim/highlight overlays, and an
    End Turn button. It returns card/EndTurn hit targets and diagnostics, never mutates project/
    duel state, and stays deterministic (pinned in tests via vertex/index batch hashes +
    `Renderer2D`/`NullDevice`).
- **Direct-swapchain preview/player path:** `voyabon-player` adds `--render2d`
  (`src/player/src/render2d_view.cpp`, declarations in `player.hpp`). It loads templates/assets
  read-only through `api::Client`, captures a snapshot from `PlayerState`, builds the scene, and
  presents through `SdlGpuDevice::attachWindow` + `Renderer2D` on the window swapchain; left-click
  hit targets route through `legalActions()`/`applyPlayerAction()`, `R` restarts, and `Esc` quits.
  When the GPU backend/window is unavailable it returns `std::nullopt` so `main.cpp` prints a
  clear error and falls back to the existing SDL_Renderer `runWindowed` view; builds with
  `VOYABON_BUILD_RENDER2D_SDLGPU=OFF` compile a stub (`render2dBackendAvailable() == false`). The
  existing SDL_Renderer view remains the default/fallback until M8.3; the windowed `--render2d`
  swapchain path is built and headless-tested only (runtime window/hardware validation not
  claimed).
- **Tests:** new `tests/play_scene_test.cpp` (6 GoogleTest cases; ctest `voyabon-play-scene`) covers
  PNG cache load/cache/mtime invalidation/missing/clear with `NullDevice`, card-plan nine-slice/
  cover/contain/missing-texture diagnostics, text wrap/right-align/centered-badge truncation,
  read-only snapshot capture + playability + outcome states, fallback scene composition + hit
  targets + deterministic batch hash + `Renderer2D` integer-scale render + tick-cap outcome +
  virtual-size scaling/invalid size, and template nine-slice composition + missing-template
  fallback.
- **Validation:** `./verify.sh` passed 67/67 ctest (adds `voyabon-play-scene`; 634 GoogleTest
  cases; docs/CI link check 34 files / 346 relative links / 30 workflow references);
  `voyabon-render2d-gpu-smoke` still passed on llvmpipe SPIR-V (same four scene hashes);
  new/edited C++ files are clang-format clean (`src/gui/src/render.cpp` has pre-existing
  clang-format drift and was only touched at one include line); `git diff --check` clean. Docs
  updated: `2d-renderer.md` (status, module layout, card adapter, testing, milestone, section 14
  Section E), `roadmap.md`, `known-issues.md`, `engine-design.md`, `platforms.md`,
  `gap-register.md`, `collaboration.md`, `ai-context.md`, `README.md`, `AGENTS.md`, `llms.txt`,
  and `AIHelper.md` via `maintain-aihelper`.
- **Status:** M8.2 Checkpoint 3 Section E complete; next is Section F (validation/performance,
  Windows DXBC/macOS MSL runtime verification, window-swapchain/hardware validation) before M8.3.
  No change to Phase 8b/9/10/11 ordering.

## EV-132 - M8.2 Section F delivered: draw-call/performance budgets, GPU smoke modes, and hosted shader-smoke steps (2026-12-18, Phase 8a)

- **Context:** The user selected option 1 from the advisory ("M8.2 Section F - validation,
  performance, cross-platform shader checks") after EV-131 was committed as `79ada61`. This entry
  delivers Section F only; M8.2 Sections A-F are now delivered locally. No change to
  Phase 8b/9/10/11 ordering; hosted Windows DXBC/macOS MSL confirmation and hardware-GPU/60 FPS
  validation remain pending and are not claimed.
- **Headless render2d tests (38 -> 42 cases):**
  - `buildTypicalCardScene` 480x270 tableau with 1,000/2,000 sprites (one atlas texture),
    background panels, additive glows, and two bitmap-font labels -> 4 batches/draw calls,
    asserted < 20 through `Renderer2D`/`NullDevice`; captured vertex/index sizes match.
  - 40-layer `buildWorstCaseCardScene` with 2,000 sprites -> 40 batches/draw calls, asserted < 50,
    deterministic rebuild; vertex/index counts 8,000/12,000.
  - Pinned 2,000-sprite snapshot FNV-1a hashes: vertex `0x2726dba3a4d30ee9`, index
    `0xddae5ce10a844725` (rebuilt twice and compared).
  - `TwoThousandSpriteFrameBudget`: 60 frames (30 typical + 30 worst-case) through
    `Renderer2D`/`NullDevice` at 1280x720 composite layout with a generous 3000 ms budget (local
    release run took tens of ms; recorded via RecordProperty).
- **GPU smoke extensions (`src/render2d/src/gpu_smoke.cpp` / `voyabon-render2d-gpu-smoke`):**
  - `--expect-format spirv|dxbc|dxil|msl` fails unless `SdlGpuDevice` selected that committed
    shader format (exit 1 on mismatch with a clear error; unknown arguments exit 2).
  - `--benchmark` builds deterministic 1,000-sprite and 2,000-sprite typical scenes and a 40-layer
    2,000-sprite worst case (1280x720 offscreen output, 480x270 scene target), asserts the
    draw-call budgets (4 < 20, 4 < 20, 40 < 50), sprite counts, and letterbox readback pixel, and
    prints frame-time/FPS measurements over 20 frames without asserting a frame rate. Local WSL
    llvmpipe SPIR-V run: typical_1000 4 draws / ~5.3 ms per frame; typical_2000 4 draws / ~4.3 ms
    per frame; worst_2000 40 draws / ~4.8 ms per frame (informational only; llvmpipe validates
    correctness, not hardware performance, so the 60 FPS desktop target remains unverified/not
    claimed).
  - `--swapchain` creates a hidden 640x360 SDL window, attaches it to `SdlGpuDevice`, renders 3
    frames through the real swapchain path, checks composite layout and device state, and prints
    swapchain size/frames. Local WSL X11/llvmpipe run passed (`gpu.swapchain.size=640x360`,
    `gpu.swapchain.frames=3`, `gpu.swapchain.ok=true`); hardware swapchain remains unverified and
    `voyabon-player --render2d` shares the validated flow but was not run interactively.
  - Default headless smoke output/hashes unchanged (96x60 `b621c2758e44e4f5`, 100x60
    `f8896b65925cad75`, 96x64 `b962336a297a60f5`, 16x10 resize `4051430d41dbf325`);
    `--expect-format spirv` passes on llvmpipe; `--expect-format dxbc` fails locally with the
    expected mismatch error.
- **Hosted CI wiring:** `.github/workflows/windows-engine.yml` (`windows-full`) adds a
  `GPU shader smoke (DXBC)` step running `voyabon-render2d-gpu-smoke.exe --expect-format dxbc`;
  `.github/workflows/macos-arm64.yml` (`macos-arm64`) adds a `GPU shader smoke (MSL)` step running
  `--expect-format msl`. These workflow edits are not yet hosted-confirmed; their first hosted runs
  are pending, so Windows DXBC/macOS MSL runtime verification is not claimed yet.
- **Sanitizer validation finding/fix:** `./verify-sanitizers.sh` exposed a heap-use-after-free in
  `tests/play_scene_test.cpp` (`PlaySceneImageCache.LoadsCachesAndClearsPng` dereferenced the old
  `ImageTexture*` after reloading the same path, which erases the old unordered_map entry) from
  EV-131. Fixed by copying `first->handle` before reload and comparing against the copy; documented
  the pointer invalidation rule in `ImageTextureCache::load` (`play_scene.hpp`). No production
  behavior change.
- **Decision - no scene-smoke JSON / cross-OS manifest change:** no deterministic scene-smoke
  JSON was added because the CPU batch streams are already pinned in the headless `voyabon-render2d`
  tests that run on every OS, while GPU pixel readback hashes are driver-dependent; the 35-check
  cross-OS manifest stays unchanged.
- **Validation:** `./verify.sh` green: 67/67 ctest (638 GoogleTest cases; render2d 42), docs/CI link
  check 34 files / 346 relative links / 32 workflow references. `voyabon-render2d-gpu-smoke` on
  llvmpipe SPIR-V: default hashes unchanged; `--expect-format spirv`, `--swapchain`, and
  `--benchmark` green. `./verify-sanitizers.sh` is green (ASan+UBSan and TSan, 67/67 each; the
  first ASan run exposed the play-scene test use-after-free above, fixed before the re-run), and
  `./verify-determinism.sh` is green (17 fixed-seed outputs identical for `-O0` vs `-O2` and
  `g++` vs `clang++`; external/architecture check skipped because `VOYABON_SECOND_CLI_BIN` was not
  set). Changed C++ files pass
  `clang-format --dry-run --Werror`; the repo-wide `format-check` target still reports pre-existing
  drift in unrelated files under clang-format 21 (for example `src/render2d/src/spike_main.cpp` and
  `tests/vault_test.cpp`); `git diff --check` clean. No dependency or license change
  (`THIRD_PARTY_NOTICES.md`/`LICENSES/` unchanged). Docs updated: `2d-renderer.md`, `roadmap.md`,
  `known-issues.md`, `platforms.md`, `engine-design.md`, `gap-register.md`, `collaboration.md`,
  `ai-context.md`, `README.md`, `AGENTS.md`, `llms.txt`, and `AIHelper.md` via `maintain-aihelper`.
- **Status:** M8.2 Section F delivered; M8.2 Sections A-F complete locally. Hosted DXBC/MSL
  confirmation, hardware-GPU/60 FPS validation, and M8.3 (the 1.1 viewport) remain.

## EV-133 - M8.3 editor SDL_GPU integration: ImGui SDL_GPU3 GUI, GPU asset textures, and render2d Play viewport (2026-12-18, Phase 8a)

- **Context:** The user selected work 2 from the advisory ("Start M8.3 editor SDL_GPU migration
  (the 1.1 viewport)") after EV-132 was committed as `ab7fd5a`. This entry delivers M8.3; M8.4
  paper tier and M8.5 mobile remain. No change to Phase 8b/9/10/11 ordering; hosted Windows/macOS
  build confirmation and hardware-GPU/60 FPS validation remain pending and are not claimed.
- **Shared SDL_GPU device and native texture ids:**
  - `GpuDevice` gains `virtual std::uintptr_t nativeTextureId(TextureHandle) const` (default 0,
    SDL-free) so presentation layers can look up a backend-native texture identifier without
    breaking the headless `NullDevice` boundary. `SdlGpuDevice` overrides it (returns the
    `SDL_GPUTexture*` value for live handles, including the embedded font atlas) and adds
    `void* nativeDevice() const` to share the owned `SDL_GPUDevice` with ImGui. The device remains
    owned by `SdlGpuDevice`.
- **GUI SDL_GPU migration (`src/gui/`):**
  - `src/gui/src/window.cpp`: creates the `SdlGpuDevice`, shares its device with
    `ImGui_ImplSDL3_InitForSDLGPU(window)` + `ImGui_ImplSDLGPU3_Init` (swapchain format from
    `SDL_GetGPUSwapchainTextureFormat`), claims the window, sets SDR/vsync swapchain parameters,
    and renders each frame with the mandatory `ImGui_ImplSDLGPU3_PrepareDrawData` before the
    swapchain render pass. Device/window/swapchain failures report a clear error; there is no
    `SDL_Renderer` fallback.
  - `src/gui/CMakeLists.txt`: replaces `imgui_impl_sdlrenderer3.cpp` with
    `imgui_impl_sdlgpu3.cpp`, links `voyabon-render2d`, `voyabon-render2d-sdlgpu`, and
    `voyabon-play-scene`, and requires `VOYABON_BUILD_RENDER2D_SDLGPU=ON` when the GUI is built.
  - `src/gui/src/asset_textures.*`: `AssetTextureCache` now takes a `render2d::GpuDevice*`,
    decodes with stb_image, uploads through `GpuDevice::createTexture`, stores the
    `TextureHandle` plus `nativeTextureId`, and destroys handles on reload/clear/destruction. A
    null device returns null (headless panels/tests keep working); GUI asset thumbnails/previews
    use `ImTextureID` values backed by `SDL_GPUTexture*`.
  - New `src/gui/src/play_view.*`: `PlayView` owns an offscreen RGBA8 `SampledRenderTarget`
    (default 640x360) plus `Renderer2D` and `play::ImageTextureCache`, builds the read-only
    `PlaySceneSnapshot` scene each frame and renders it through `Renderer2D`; exposes the native
    texture id, hit targets, draw calls, and deterministic scene stats. Pure helpers
    `computePlayImageViewport` (integer pixel-perfect scale when >=1x fits, else fractional
    contain), `mapPlayImagePoint`, and `playSceneHitAt` (topmost-first) keep mapping testable
    without a GPU.
  - `src/gui/src/render.*`: the Duel/Play panel now displays the `PlayView` offscreen texture with
    nearest sampling (`DrawCallback_SetSamplerNearest` + `ResetRenderState`) and routes clicks on
    PlayScene hit targets through `duel::getLegalActions` / `applyDuelAction` (PlayCard/EndTurn);
    ImGui remains the editor chrome, action log, End turn/Restart controls, and card preview. The
    old ImGui hand-card/player-panel game rendering (`drawPlayerPanel`/`drawComposedHandCard`) was
    removed. `drawViewport` takes an optional `PlayView*` (default null) so headless interaction
    tests still draw the panels without a GPU and show an unavailable notice in Play.
- **Direct Play player:** `voyabon-player` now uses the direct-swapchain render2d view
  (`runRender2dWindowed` in `src/player/src/render2d_view.cpp`) as its only windowed view; the
  old `SDL_Renderer` `src/player/src/view.cpp` and `runWindowed` were removed. `--render2d` is
  still accepted as a compatibility flag. GPU/window/swapchain failure or an SDLGPU-OFF build
  prints a clear error and exits 1; headless `--smoke` and packaging are unchanged.
- **Tests:** new `tests/play_view_test.cpp` (2 GoogleTest cases: pixel-perfect layout/click
  mapping/topmost hit; NullDevice render determinism, read-only state, target lifecycle);
  `tests/asset_texture_test.cpp` migrated from a software `SDL_Renderer` to `NullDevice`
  (decode/cache/mtime invalidation/clear/null-device paths); `voyabon-gui-play-view` ctest added.
- **Validation:** `./verify.sh` green: 68/68 ctest (640 GoogleTest cases; render2d 42);
  docs/CI link check 34 files / 346 relative links / 32 workflow references.
  `./verify-sanitizers.sh` green (ASan+UBSan and TSan, 68/68 each). `./verify-determinism.sh`
  green (17 fixed-seed outputs identical for `-O0` vs `-O2` and `g++` vs `clang++`; external
  architecture check skipped because `VOYABON_SECOND_CLI_BIN` was not set). `./verify-install.sh`
  green (install smoke + CPack TGZ). `voyabon-render2d-gpu-smoke` and `--swapchain` green on WSL
  llvmpipe SPIR-V with unchanged hashes. Local windowed launch smoke on WSL X11/llvmpipe:
  `voyabon-gui projects/cardforge --play` and `voyabon-player projects/cardforge` each ran until a
  6 s timeout without errors (only the expected freedreno ICD probe messages); this is a
  startup/liveness check on llvmpipe, not an interactive click pass or hardware performance claim.
  Changed/new C++ files are clang-format clean; `src/gui/src/render.cpp` only has the pre-existing
  drift outside the touched region; `git diff --check` clean. No dependency or license change
  (the pinned ImGui already ships `imgui_impl_sdlgpu3`).
- **Status:** M8.3 delivered locally. Hosted Windows/macOS confirmation (including GUI/player
  builds and the EV-132 DXBC/MSL smoke steps), hardware-GPU/60 FPS validation, M8.4, M8.5, and
  Phase 11 remain pending.

## EV-134 - M8.4 paper tier: materials, normal maps, forward lights, and quality tiers (2026-12-18, Phase 8a)

- **Context:** The user selected option 1 from the advisory ("Start M8.4 paper tier") after EV-133
  was committed as `5eac642`. This entry delivers M8.4 locally; M8.5 mobile, tier-2 shaped
  lights/shadows/lightmaps/post, hosted Windows/macOS confirmation, and hardware-GPU/60 FPS
  validation remain pending. No change to Phase 8b/9/10/11 ordering.
- **Paper profile (`paper.hpp`/`paper.cpp`):**
  - New public header/source with `QualityTier` (`Low`, `Medium`, `High`), `kMaxForwardLights = 8`,
    `kMaskedAlphaCutoff = 0.5f`, `kDefaultAmbientLight = Color::rgba(64, 64, 64, 255)`,
    `LightingSettings` (`qualityTier = Medium`, `ambientColor`), `ForwardLight`, `LightingDesc`
    (`qualityTier`, `ambientColor`, `lightCount`, fixed 8-light array, `enabled`, `valid()`),
    `LightingStats` (input/active/dropped/ignored counts, enabled flag), `maxForwardLights`
    (0/4/8), `qualityTierName`, and `prepareLighting(list, camera, settings, stats)`.
  - `prepareLighting` validates and supports `LightKind::Point` and `LightKind::Global` only
    (`Spot`/`Sprite`/`Freeform` and invalid records are ignored and counted in
    `ignoredLightCount`), converts point-light positions with `camera.worldToScreen()`, caps active
    lights by tier in list order (excess valid lights counted in `droppedLightCount`), and sets
    `enabled` when tier != Low and at least one light is active.
  - Materials: `Unlit`/`Translucent` share the unlit sprite shader (distinct material/batch/
    pipeline keys), `Masked` discards texels whose sampled alpha times tint alpha is below 0.5,
    and `Lit` applies ambient + forward lights to RGB with alpha preserved. `SpriteDraw` gains
    optional `normalTexture` (shared albedo UV layout; `kNoTexture` uses a 1x1 flat-normal fallback
    `(128,128,255,255)`); `Batch` carries `normalTexture` and the batch key is `(texture,
    normalTexture, material, blend)` with normal maps ignored for non-Lit materials.
  - `ScenePassDesc::lighting` carries the validated `LightingDesc` (and `ScenePassDesc::valid()`
    checks it); `RenderOptions::lighting` and `RenderStats::lighting` expose settings/stats. The
    renderer records the converted lighting descriptor and reports tier/cap counts.
- **Shaders and backend:**
  - New `shaders/masked.frag.hlsl` (alpha cutoff `discard`) and `shaders/lit.frag.hlsl` (albedo +
    normal sample, ambient, up to 8 forward lights: point squared radius falloff with
    `normalize(float3(direction, 1))` N dot L, global `color * intensity`; final
    `saturate(albedo * lighting)`). Committed SPIR-V/DXBC/DXIL/MSL artifacts generated with the
    same pinned SDL_shadercross `2397ead4` toolchain; `generate.sh`, `shaders.hashes` (30 entries:
    6 sources + 24 compiled), `cmake/embed-render2d-shaders.cmake`, `src/render2d/CMakeLists.txt`,
    and `cmake/verify-render2d-shaders.cmake` updated. No dependency or license change.
  - `backend_sdlgpu.cpp`: creates masked/lit fragment shaders and a flat-normal fallback texture;
    selects fragment shader by material when creating/caching pipelines; binds one sampler for
    unlit/masked/translucent and two (albedo + normal) for Lit; pushes one 288-byte
    `LightingUniforms` fragment uniform buffer (`ambientAndEnabled`, `lightParams`,
    `lightPosRadius[8]`, `lightColor[8]`, `register(b0, space3)`) when the scene contains Lit
    batches. No extra render pass or target.
- **Tests and GPU smoke:**
  - `tests/render2d_test.cpp`: 8 new GoogleTest cases (50 render2d tests total): quality-tier
    defaults/caps, distinct material batch keys, Lit normal-map batch keys, point/global lighting
    conversion, invalid/unsupported light filtering, scene-pass lighting propagation, invalid
    lighting descriptor rejection, and a deterministic paper scene (`0xc2a0374330999f05` /
    `0xf21d0ef71a9ccaa5`). Suite total: 648 GoogleTest cases; ctest count unchanged at 68.
  - `gpu_smoke.cpp`: default smoke now runs a paper scene checking masked cutout discard with
    opaque blend, translucent alpha blend, point-light falloff, normal-map directional response
    (light-facing vs light-away), global light, ambient-only fallback, and Low tier disabling
    forward lights; verified on WSL llvmpipe SPIR-V (`gpu.paper.hash=1ebfb3e235f77d94`) with
    unchanged existing scene hashes.
- **Validation:** `./verify.sh` green (68/68 ctest; 648 GoogleTest cases; render2d 50; shader
  hash check 30 files; docs/CI link check 34 files / 346 relative links / 32 workflow refs);
  `./verify-sanitizers.sh` green (ASan+UBSan and TSan, 68/68 each); `./verify-determinism.sh`
  green (17 fixed-seed outputs identical `-O0` vs `-O2` and `g++` vs `clang++`; external
  architecture check skipped because `VOYABON_SECOND_CLI_BIN` was not set); `./verify-install.sh`
  green (install smoke + CPack TGZ). `voyabon-render2d-gpu-smoke`, `--swapchain`, and
  `--benchmark` green on WSL llvmpipe SPIR-V (paper hash above; 4/4/40 draw calls for
  typical_1000/typical_2000/worst_2000; existing scene hashes unchanged). Changed/new C++ files
  are clang-format clean (clang-format 21.1.8); `git diff --check` clean.
- **Status:** M8.4 paper tier delivered locally. Tier-2 screen-space lightmap/shadow geometry,
  shaped lights, post-processing, independent normal-map UV rects, configurable mask cutoff,
  sprite document schema/API integration, M8.5 mobile, hosted Windows DXBC/macOS MSL confirmation,
  and hardware-GPU/60 FPS validation remain pending and are not claimed. `AIHelper.md` was not
  edited in this task (the `use-aihelper` skill leaves refresh to `maintain-aihelper`); it still
  needs an M8.4/EV-134 refresh.

## EV-135 - M8.5 mobile path slice: mobile profile/layout/touch/lifecycle, ASTC/RGBA8 formats, player wiring, and Android preset foundation (2026-12-18, Phase 8a)

- **Context:** The user selected option 1 from the advisory ("Start M8.5 mobile path") after
  `54efa83` (the AIHelper refresh for M8.4/EV-134) and `794e5bd` (EV-134). This entry delivers the
  first M8.5 slice locally on WSL Linux; actual Android/iOS builds, Gradle/SDLActivity and Xcode
  projects, on-device profiling, and the 60 FPS/device-coverage exit measurements are deferred
  external checks because this environment has no NDK, Xcode, emulator, or mobile hardware and are
  not claimed verified. No Phase 8b/9/10/11 ordering change.
- **Decisions (EV-95 follow-through):** mobile stays on **SDL_GPU** (Vulkan on Android, Metal on
  iOS); no GLES3/bgfx fallback is added in M8.5. Unsupported devices get a clear error instead of a
  hidden fallback; revisiting GLES3/bgfx requires a new user decision/EV. Mobile defaults to
  `QualityTier::Low` (480x270 internal, 0 forward lights, no post-processing, no new pass); Medium
  is 640x360 (4 lights) and High is 960x540 (8 lights), with width/height swapped in portrait.
  RGBA8 stays the universal texture baseline; ASTC4x4 is an optional sampled-only compressed format
  selected by `selectMobileTextureFormat` only when the backend supports it; no ASTC asset cooking
  or GPU validation exists yet. Safe-area insets (physical pixels from the logical window rect)
  constrain the scene composite while letterbox bars still clear the full output.
- **SDL-free mobile presentation core (`voyabon-render2d`):**
  - New `src/render2d/include/voyabon/render2d/mobile.hpp` and `src/render2d/src/mobile.cpp`:
    `MobileOrientation`, `mobileOrientationForSize`, `MobileProfile`/`mobileProfile`,
    `kDefaultMobileQualityTier`, `SafeAreaInsets`, `safeAreaRect`,
    `safeAreaInsetsFromWindowRect` (clamped/rounded logical-rect conversion), and
    `computeMobileCompositeLayout` (integer/downscale layout centered inside the safe rect with the
    full output size preserved).
  - Input: `mapLogicalPointToVirtual` maps SDL mouse logical points through the window logical size
    and DPI to physical output pixels then the composite viewport; `mapNormalizedPointToVirtual`
    maps SDL3 finger coordinates (0..1) through the same viewport. Both reject points outside the
    half-open viewport and invalid/non-finite inputs.
  - Lifecycle: thread-safe `MobileLifecycle` (`Foreground`/`Background`/`Terminated`) with
    `renderAllowed`, `terminated`, `onWillEnterBackground`, `onWillEnterForeground`,
    `onDidEnterForeground`, `onLowMemory` + one-shot `consumeResourceRelease`, and sticky
    `onTerminating`.
  - Texture formats: `TextureFormat` gains `ASTC4x4`; `textureFormatByteSize`/`textureFormatName`
    (`RGBA8` = width*height*4; `ASTC4x4` = block-aligned 4x4 blocks, 16 bytes/block, rejects
    non-multiples and zero sizes); `TextureDesc::valid` uses the byte-size check;
    `GpuDevice::supportsTextureFormat` (default RGBA8 only); `NullDevice` accepts valid sampled
    ASTC4x4 (records/hashes block data) and rejects non-sampled/non-aligned ASTC;
    `SdlGpuDevice::supportsTextureFormat` queries `SDL_GPUTextureSupportsFormat` and
    `createTexture`/`uploadTexture` map ASTC4x4 to `SDL_GPU_TEXTUREFORMAT_ASTC_4x4_UNORM` with
    tightly packed compressed upload (sampled-only, unsupported format error).
  - Renderer: `RenderOptions::safeArea` applies `computeMobileCompositeLayout` when non-zero and
    valid (falls back to the regular layout on invalid/empty insets); new
    `Renderer2D::releaseSceneTarget()` drops the owned target for low-memory/background cleanup and
    the next render recreates it.
- **Platform identity (`voyabon-platform`):** `targetPlatform()` returns `android` on
  `__ANDROID__` and `ios` on iOS (`TARGET_OS_IOS`) in addition to `linux`/`macos`/`windows`; new
  `isMobilePlatform()` (false on Windows/desktop) with a portable build-identity test.
- **Player host (`src/player/`):** `render2d_view.cpp` registers an `SDL_AddEventWatch` callback
  feeding `MobileLifecycle` from `SDL_EVENT_TERMINATING`/`LOW_MEMORY`/`WILL|DID_ENTER_BACKGROUND`/
  `WILL|DID_ENTER_FOREGROUND`; the loop pauses rendering in background (16 ms delay), clears
  `ImageTextureCache` + releases the scene target on a low-memory request, exits on terminate, and
  routes mouse (`mapLogicalPointToVirtual`) and `SDL_EVENT_FINGER_DOWN` taps
  (`mapNormalizedPointToVirtual`) through the same Play hit-target action path. Per frame it reads
  `SDL_GetWindowSafeArea` into `RenderOptions::safeArea`. The window is fullscreen on Android/iOS
  and resizable on desktop. `main.cpp` includes `<SDL3/SDL_main.h>` on Android/iOS; on Android
  `src/player/CMakeLists.txt` builds `voyabon-player` as shared `libmain.so` (SDLActivity resolves
  `SDL_main`), while desktop stays an executable.
- **Build-path foundation:** new `cmake/toolchains/android-ndk.cmake` (validates
  `ANDROID_NDK_HOME`/`ANDROID_NDK_ROOT`, clear missing-NDK error, includes the NDK toolchain file);
  `CMakePresets.json` adds configure/build preset `android-arm64-release` (Release, arm64-v8a,
  android-26, service/vault/CLI/GUI/tests off, player + SDL_GPU renderer on); root `CMakeLists.txt`
  adds `VOYABON_BUILD_TESTS` (default ON) and selects shared SDL3 on Android (static elsewhere).
  The Gradle/SDLActivity app wrapper, APK packaging, and iOS Xcode project are not added yet.
- **Tests:** new `tests/mobile_test.cpp` (8 GoogleTest cases: profile tiers/orientation, safe-area
  rect/insets, safe-area composite layouts, logical/normalized input mapping, lifecycle transitions,
  ASTC/RGBA8 policy + NullDevice ASTC acceptance/rejection, Renderer2D safe-area fallback +
  `releaseSceneTarget`, desktop host not mobile) registered as ctest `voyabon-mobile`;
  `tests/platform_test.cpp` adds a portable target-identity test. Suite total: 69 ctest, 657
  GoogleTest cases (render2d 50, mobile 8, platform 23).
- **Validation:** `./verify.sh` green (69/69 ctest; 657 GoogleTest cases; docs/CI link check 35
  files / 368 relative links / 32 workflow references); `./verify-sanitizers.sh` green
  (ASan+UBSan and TSan, 69/69 each); `./verify-determinism.sh` green (17 fixed-seed outputs
  identical `-O0` vs `-O2` and `g++` vs `clang++`; external architecture check skipped because
  `VOYABON_SECOND_CLI_BIN` was not set); `./verify-install.sh` green (install smoke + CPack TGZ).
  `voyabon-render2d-gpu-smoke` green on WSL llvmpipe SPIR-V with unchanged scene/paper hashes
  (ASTC upload not exercised); `voyabon-player --smoke projects/cardforge --seed 0` exit 0.
  `cmake --preset android-arm64-release` without NDK fails with the expected clear
  `ANDROID_NDK_HOME` error (no Android compile was run). New `mobile.hpp`/`mobile.cpp`/
  `mobile_test.cpp` are clang-format clean (clang-format 21.1.8); the repo-wide `format-check`
  target still reports pre-existing drift; `git diff --check` clean. No dependency or license change.
  New `documents/mobile.md` records decisions, current slice, build-path status, and deferred
  on-device work; `roadmap.md`, `2d-renderer.md`, `known-issues.md`, `platforms.md`,
  `gap-register.md`, `engine-design.md`, `ai-context.md`, `README.md`, `llms.txt`,
  `collaboration.md`, `AGENTS.md`, and `googlebook.md` updated.
- **Status:** M8.5 first slice delivered locally (mobile profile/layout/touch/lifecycle/ASTC
  policy/player wiring/Android preset foundation). Android/iOS builds, Gradle/Xcode projects,
  on-device profiling, and 60 FPS/device coverage remain pending/deferred and are not claimed;
  hosted Windows/macOS DXBC/MSL confirmation, hardware-GPU validation, tier-2 paper lightmaps/
  shadows/post, and Phase 11 remain pending. `AIHelper.md` was not edited in this task (the
  `use-aihelper` skill leaves refresh to `maintain-aihelper`); it needs an M8.5/EV-135 refresh.

## EV-136 - M8.5 Android Gradle/SDLActivity wrapper, APK packaging script, and staging gate (2026-12-18, Phase 8a)

- **Context:** The user selected option 1 from the advisory after EV-135 ("advance the M8.5 mobile
  build path: Android Gradle/SDLActivity wrapper + APK packaging"). This environment still has no
  Android NDK/SDK, Java/Gradle, Xcode, emulator, or mobile hardware, so no native Android compile,
  Java compile, APK, or on-device run is claimed. No Phase 8b/9/10/11 ordering change.
- **Delivered (Android wrapper + packaging):**
  - `packaging/android/app/`: Gradle app module template (`build.gradle`: namespace/applicationId
    `org.voyabon.player`, compileSdk/targetSdk 35, minSdk 26, `@VOYABON_VERSION@` substitution,
    prebuilt `jniLibs`, `assets`, no `externalNativeBuild`), `AndroidManifest.xml` (requires
    `android.hardware.vulkan.version` 1.0, launches `org.voyabon.player.VoyabonActivity`),
    `strings.xml` ("Voyabon"), and `VoyabonActivity.java` extending `SDLActivity`. On the first
    `getArguments()` call (SDL thread) the activity recursively extracts bundled `assets/voyabon/`
    into `getFilesDir()/voyabon` and returns that path as the single `SDL_main` argument; the
    player auto-detects a package (`build-manifest.json`) or project (`project.json`) and remains
    read-only. Extraction is lazy/synchronized so activity recreation does not wipe a live tree.
  - `packaging/android/build-apk.sh`: copies SDL3's `android-project` (Gradle 8.12 wrapper,
    AGP 8.9.1, `org.libsdl.app` Java glue/resources), removes upstream `app/jni`, overlays the
    Voyabon wrapper, substitutes the CMake project version into `versionName`, copies
    `libSDL3.so`/`libmain.so` from the `android-arm64-release` build (or `--native-lib-dir` /
    `--skip-native-build`) into `jniLibs/arm64-v8a`, stages a project or package under
    `assets/voyabon` (excluding `.git`, `.voyabon`, `assets/.cache`, and a package's host `bin/`),
    and runs `./gradlew --no-daemon assembleDebug` to
    `dist/voyabon-player-android-arm64-debug.apk` by default. Flags: `--output`, `--work-dir`,
    `--skip-native-build`, `--native-lib-dir`, `--stage-only`, `--sdl-android-project`; clear
    errors for missing NDK, missing SDL android-project, missing Android SDK, and missing Java.
  - `tests/android_packaging.sh` + ctest `voyabon-android-packaging` (POSIX bash, `if(UNIX)`):
    script syntax, usage/unknown-option/input errors, project and package staging with fake
    native libraries, assertions on Gradle wrapper/glue copy, wrapper overlay, version
    substitution, manifest/Vulkan/Java content, jniLibs copy, exclusions (`.git`, `.voyabon`,
    `assets/.cache`, package host `bin/`), and bad SDL android-project error.
  - `cmake/toolchains/android-ndk.cmake` comment updated to point at the wrapper/packaging script.
- **Validation:** `./verify.sh` green: 70/70 ctest (657 GoogleTest cases unchanged; new 70th test
  is `voyabon-android-packaging`), docs/CI link check 35 files / 369 relative links / 32 workflow
  references; `./verify-sanitizers.sh` green (ASan+UBSan and TSan, 70/70 each);
  `./verify-determinism.sh` green (17 fixed-seed outputs identical `-O0` vs `-O2` and
  `g++` vs `clang++`; external architecture check skipped because `VOYABON_SECOND_CLI_BIN` was
  not set); `./verify-install.sh` green (install smoke + CPack TGZ). Manual checks:
  `packaging/android/build-apk.sh projects/cardforge --stage-only` with fake libs stages cleanly;
  default path without an NDK fails with the clear `ANDROID_NDK_HOME` error; `bash -n` clean;
  `git diff --check` clean. The Android Gradle/Java/NDK sources were not compiled by the real
  toolchains (absent here).
- **Status:** Android Gradle/SDLActivity wrapper + APK packaging/staging path delivered locally and
  staging-gated. Real Android NDK/Gradle builds (including Java compilation/APK), the iOS Xcode
  project, on-device smoke/profiling, and 60 FPS/device coverage remain deferred external checks
  and are not claimed verified. `AIHelper.md` was not edited in this task (the `use-aihelper` skill
  leaves refresh to `maintain-aihelper`); its metadata also still says "`54efa83` + uncommitted
  EV-135 changes" though EV-135 is committed at `3faa919`.

## EV-137 - Project-scoped review subagents, vendored docs-sync-audit skill, and docs drift fixes (2026-12-21)

- **Context:** Add committed repo-local read-only review subagents and a project-local
  `docs-sync-audit` skill without global OpenCode configuration, harden their permissions after
  review, and reconcile documentation drift exposed by the new review routing.
- **Delivered:** six agent definitions in `.opencode/agents/` (code, data-format, security,
  renderer/UI, platform/release, docs-sync); the `AGENTS.md` "Project subagents" section with
  triggers and local-only rules; generalized `.gitignore` allowlists for project agents and local
  skills while keeping `.opencode/index/` and scratch files ignored.
- **Permissions:** every agent is `mode: subagent`, has no model override (inherits the session
  model), and uses default-deny rules with explicit `read`/`glob`/`grep` access plus allowlisted
  read-only Git shell commands (`status`, `diff`, `log`, `show`, `ls-files`, `check-ignore`,
  `rev-parse`). `edit`, nested `subagent`, `execute` (Code Mode/MCP tools), `webfetch`, `websearch`,
  `external_directory`, and secret paths (`.env*`, `.voyabon`, key envelopes/keys) are denied;
  shell redirection and external-diff/output options are denied. Subagents do not run builds, tests,
  or project scripts; `docs-sync-auditor` may additionally run the docs link check and the vendored
  read-only docs-drift helper.
- **Vendored skill:** `.opencode/skills/docs-sync-audit/` from `github/awesome-copilot` commit
  `004b97dff6f1eaf29af0dbccaf6cc6bcabcadebc` (MIT, upstream provenance/hashes in `UPSTREAM.md`);
  `LICENSES/docs-sync-audit.txt` and `THIRD_PARTY_NOTICES.md` record the license; local script patch
  skips real `.env` files and the local skill text clarifies upstream `test-gap-audit`.
- **Docs/workflow fixes:** `cmake/verify-docs-links.cmake` now scans `.opencode/agents/*.md` and
  `.opencode/skills/**/*.md`; `AIHelper.md` gains a Where-to-look row, EV-137 decision, and refreshed
  metadata; stale replay-v4/ sealed-project/gate/module-map statements fixed in
  `skills/replay-debugging/*`, `skills/project-conventions/*`, `skills/architecture-review/SKILL.md`,
  `README.md`, `documents/known-issues.md`, and `AGENTS.md`.
- **Validation:** `./verify.sh` green (70/70 ctest; docs/CI link check 43 files, 370 relative
  links, 32 workflow references); `opencode debug agents` lists all six with expected rules;
  permission smoke test showed only `glob`/`grep`/`read`/`shell` exposed, `git status --short`
  allowed, `ls` and `python3 -c` shell commands denied, `.env` read denied, and no Code Mode/MCP
  tools exposed; `git check-ignore` confirms intended allowlists and ignored scratch/index paths;
  `docs_drift.py` syntax and `.env`-filter test pass; `git diff --check` clean.
- **Status:** implemented locally; not committed.

## EV-138 - Real Android arm64 native build and debug APK compile verification (2026-12-21)

- **Context:** M8.5 EV-135/EV-136 delivered the mobile presentation/player/preset foundation and
  Gradle/SDLActivity wrapper + staging gate, but no real Android NDK/Gradle build had run.
- **Delivered:** verified the documented Android build path with official toolchains installed
  outside the repo under `$HOME/android-tools`: Temurin JDK 21.0.13.1+2, Android SDK cmdline-tools
  19.0 with `platforms;android-35` and `build-tools;35.0.0`, NDK r27c (`27.2.12479018`, clang
  18.0.3), Gradle 8.12/AGP 8.9.1, CMake 4.2.3, Ninja 1.13.2. `cmake --preset android-arm64-release`
  + `cmake --build --preset android-arm64-release` built arm64 `libSDL3.so` (11 MB) and
  `libmain.so` (43 MB) for Android 26. `packaging/android/build-apk.sh projects/cardforge` ran
  Gradle `assembleDebug` (33 tasks, 4m16s) and produced the 53 MB
  `dist/voyabon-player-android-arm64-debug.apk` (`org.voyabon.player` versionName 1.0.0, minSdk
  26, target/compileSdk 35, Vulkan required, native-code `arm64-v8a`). `aapt2 dump badging` and
  `apkanalyzer dex packages` confirmed the launchable `VoyabonActivity`, its presence in
  `classes.dex`, `lib/arm64-v8a/libSDL3.so`, `lib/arm64-v8a/libmain.so`, and the staged
  `assets/voyabon/` tree; Java compilation produced `VoyabonActivity.class`. Only non-fatal Java
  source/target 8 deprecation and NDK-toolchain CMake 4.2 deprecation warnings remained.
- **Platform fix:** Android API 26 bionic does not declare `getrandom()`; `src/platform/src/
  platform_posix.cpp` now guards the Linux `getrandom()` fast path with `!defined(__ANDROID__)`
  so Android uses the existing `/dev/urandom` fallback (`randomBytes()`), while desktop Linux
  keeps `getrandom()`.
- **Validation:** Android native build and debug APK build green as above (33 Gradle tasks);
  targeted `voyabon-platform` and `voyabon-android-packaging` ctest tests pass after the platform
  fix; full local `./verify.sh` green (70/70 ctest; docs/CI link check green); `git diff --check`
  clean. The APK was not installed or launched on a device/emulator; on-device smoke/profiling,
  iOS Xcode project/build, ASTC device validation, and 60 FPS/device coverage remain deferred and
  not claimed. Build outputs (`build-presets/`, `build/android/`, `dist/`) and the local toolchain
  are not committed.
- **Status:** Android native build + debug APK compile verified locally; not committed.
  `AIHelper.md` was not edited in this task (the `use-aihelper` skill leaves refresh to
  `maintain-aihelper`).

## EV-139 - Defer Android and remaining mobile on-device validation to a later date (2026-12-21)

- **Decision (user):** defer Android and the remaining M8.5 mobile on-device/iOS validation to a
  later date, after substantial project work. It is no longer the next active work item.
- **Context:** a follow-up attempt to progress the EV-138 APK on an emulator found no attached
  device (`adb devices` empty) and no emulator or system image installed in the local SDK
  (`$HOME/android-tools/android-sdk` has only build-tools 35, platform-tools, platforms/android-35).
  Android SDK package downloads (`dl.google.com` repository manifests) were unreachable/404 or
  DNS-timed-out from this environment, so the emulator path could not be installed. The user chose
  to defer Android instead of blocking on emulator/network setup.
- **Delivered:** documentation-only decision update; no code, build scripts, tests, or delivered
  M8.5 slices are reverted (EV-135/EV-136/EV-138 remain delivered locally).
- **Status:** remaining M8.5 Android APK install/launch, on-device smoke/profiling, 60 FPS/device
  coverage, ASTC device validation, and the iOS Xcode project/build are deferred to a later date
  and remain not claimed verified. Hosted Windows/macOS DXBC/MSL confirmation, hardware-GPU
  validation, tier-2 lightmaps/shadows/post, the P2/P3 audit follow-ups, and queued Phase 11
  remain as recorded; Phase 8b stays deferred.
- **Validation:** `./verify.sh` green (70/70 ctest; docs/CI link check 43 files / 373 relative
  links / 32 workflow references); `git diff --check` clean; docs/status-only change, no code or
  tests modified.

## EV-140 - P2 audit cleanup: service-client split, headless SDL/ImGui gating, and docs consistency (2026-12-21)

- **Context:** AUD-P2-01..07 in `documents/known-issues.md` section 6.5. The user chose the
  code/build/decision items first; AUD-P2-03 (large-TU split/deduplication) and AUD-P2-04 (broad
  status-prose consolidation) remain open for a follow-up.
- **AUD-P2-01 delivered:** added `voyabon-service-client` static library (`client.cpp`, `tokens.cpp`,
  `internal.cpp`, `paths.cpp`, `history.cpp`, `manifest.cpp` + `manifest.hpp`/`path_policy.hpp`).
  It holds the JSON-RPC `Client`, scopes/roles/token store, default socket/audit paths,
  `canonicalObjectPath`/`isSealableProjectPath`, the `readDocumentHistory` reader, shared service
  helpers, and the deterministic `serviceManifest()` metadata. `voyabon-service` links the client
  library; `voyabon-gui` and `voyabon-cli` now link `voyabon-service-client` instead of the full
  service; `nm -C` checks on the rebuilt GUI/CLI binaries found no vault/libsodium, MCP-HTTP server,
  or QuickJS-runtime objects resolved into them. The CMake graph still links
  `voyabon-code` in the CLI (catalog object; QuickJS private) and `voyabon-eval` in both GUI/CLI
  (which carries the `voyabon-mcp` protocol core). Added a manifest-metadata/dispatch-handler parity
  test, eager method-table validation in `Server::start()` plus a `findMethod` guard, explicit
  standard includes, a `Threads::Threads` link dependency on the client target, and a
  `VOYABON_BUILD_TESTS` guard on the GPU-test SDL_GPU consumer. Also fixed a pre-existing
  `dispatch()` dynamic-write check that passed the method name instead of `params`, skipping the
  mutation guard/reseal for `logPath` writes. Full tests and `verify-install.sh` package smoke are
  green.
- **AUD-P2-02 delivered:** Dear ImGui is fetched only when `VOYABON_BUILD_GUI=ON`; SDL3 is fetched
  only for a GUI, player, or SDL_GPU-renderer consumer; `VOYABON_BUILD_RENDER2D_SDLGPU` is shadowed
  off when neither GUI, player, nor `VOYABON_RENDER2D_GPU_TESTS` is enabled; the M8.0 spike requires
  both GUI and SDL_GPU options; GUI interaction tests are gated on `VOYABON_BUILD_GUI` and the
  Android packaging staging test on the `SDL3::SDL3` target. Presets `engine-only`,
  `windows-vault-msvc-release`, and `windows-service-msvc-release` set
  `VOYABON_BUILD_RENDER2D_SDLGPU=OFF`; the `linux-cross-os` workflow comment was updated. A fresh
  headless configure/build (`VOYABON_BUILD_SERVICE/VAULT/CLI/GUI/PLAYER=OFF`) fetched no
  `sdl3`/`imgui` sources, printed the SDL_GPU skip status, and passed 33/33 ctest; full
  `./verify.sh` passed 70/70.
- **AUD-P2-05 delivered:** chose the reserved-utility disposition for `Fixed` (`voyabon-core` Q16.16
  helper) because the duel state is plain integer and no production caller uses it. Updated header
  wording: `fromDecimal` rounds the fractional part to nearest Q16.16 (half away from zero) after
  truncating digits beyond 4 fractional digits, while `mul`/`div`/`toString` truncate toward zero;
  corrected fixed-point claims in `engine-design.md`, `README.md`, `known-issues.md`,
  `ai-context.md`, `2d-renderer.md`, and `RELEASE_NOTES.md`; added fixed-point tests for rounding/
  digit truncation and toward-zero mul/div.
- **AUD-P2-06 delivered:** documented FNV-1a 64 as a fast non-cryptographic identifier for ETags,
  asset/project content hashes, package/manifest hashes, replay checksums, and audit `params_hash`
  in `engine-design.md` §3.2, `collaboration.md` §3, `service-security.md` §5, and
  `hash.hpp`/`api.hpp`/`service.hpp` comments. No format/hash change: SHA-256 is the recommended
  choice if a future content-addressed store or integrity boundary needs collision resistance.
- **AUD-P2-07 delivered:** verified export-file permissions and key-envelope guidance against
  source (already reconciled by EV-113/EV-124) and clarified that `voyabon diff`/`export` require
  `read` scope (`admin` alone is insufficient); added `vault.*`/`object.*`/`project.seal*` refusals
  to the code-mode docs (matching `isCallableMethod`); corrected error-guarantee wording to
  distinguish structured JSON failure records from plain CLI usage errors (exit 2); corrected
  `describe()`/`$defs`/generated-SDK and TypeScript/search metadata descriptions in `ai-context.md`
  and `engine-design.md`; updated `platforms.md` CI matrix to actual workflow/job ids and fixed
  stale "planned" claims in `known-issues.md` Q-06/Q-21. Docs/CI link check green.
- **Validation:** `./verify.sh` green (70/70 ctest; docs/CI link check 43 files, 373 relative links,
  31 workflow references); fresh engine-only headless configure/build green (33/33 ctest, no
  SDL3/ImGui fetch; SDL-dependent Android staging gate not registered); a service+vault/CLI/GUI/
  player-off configure also fetched no SDL3/ImGui and registered 47 tests on Linux (43 expected on
  the Windows service preset after excluding the ImGui-only interaction test); `./verify-install.sh` green (install smoke + CPack
  TGZ); `git diff --check` clean. Hosted/Windows/macOS/SteamRT4/manylinux/Android re-runs are still
  pending for the build-graph changes.
- **Status:** AUD-P2-01/02/05/06/07 implemented locally and checked in `known-issues.md` section 6.5;
  AUD-P2-03 and AUD-P2-04 remain open. `AIHelper.md` refreshed for EV-140. Validation is local WSL
  Linux only: Windows/macOS/Android/SteamRT4/manylinux/hosted re-runs for the new build graph are
  pending (the GUI-off `windows-service` preset now drops the ImGui-only interaction test, expected
  43 tests vs the recorded 44/44 pre-EV-140).

## EV-141 - Offline Android build cache and offline verification (2026-12-21)

- **Context:** the user needs Android builds to work without network access because internet is
  restricted outside the agent environment. EV-138's toolchain was already installed outside the
  repo, but the three SDK package archives were not retained and offline configure relied on
  pre-existing `build/_deps` source overrides; the build path was not yet documented/verified as
  offline.
- **Delivered (outside the repo, not committed):** verified official hosts (`dl.google.com`,
  `services.gradle.org`, Adoptium/GitHub, Maven Central) return HTTP 200. Downloaded the three
  missing SDK package archives from `dl.google.com`, checking size+SHA1 against the official
  `repository2-3.xml` manifest: `platform-35_r02.zip` (64,273,788 B, SHA1
  `0bb560a90a7a2cbd0dd8348224d518b638fe7949`), `build-tools_r35_linux.zip` (61,958,799 B,
  SHA1 `2cfaa0bbb2336e9ec18ed3ecea84fa2e2af607bc`), and `platform-tools_r37.0.3-linux.zip`
  (9,571,024 B, SHA1 `e1579b288a7ae4e9bc28dedec6a154d78b3c04ed`). Verified the existing
  `gradle-8.12-bin.zip` against `services.gradle.org` SHA256, the cmdline-tools zip against its
  official SHA1, and the SDL3/nlohmann_json/googletest/QuickJS-ng/stb tarballs against the
  SHA256 pins in `CMakeLists.txt`. Created `$HOME/android-tools/offline-cache/` (official
  archives + `sources/` + `SHA256SUMS`), `$HOME/android-tools/cmake-deps/` (extracted sources),
  `$HOME/android-tools/offline-env.sh`, and `$HOME/android-tools/OFFLINE-BUILD.md`. Updated
  `documents/mobile.md` (offline build section, validation, limits), `documents/known-issues.md`
  and `documents/platforms.md` status, and refreshed/compacted `AIHelper.md`.
- **Validation:** with all HTTP/HTTPS and Java proxies pointed at dead `127.0.0.1:9`, a fresh
  configure/build using `FETCHCONTENT_FULLY_DISCONNECTED=ON` plus
  `FETCHCONTENT_SOURCE_DIR_{NLOHMANN_JSON,GOOGLETEST,SDL3,STB,QUICKJS_NG}` from
  `$HOME/android-tools/cmake-deps` produced arm64 `libSDL3.so` (10,715,760 B) and `libmain.so`
  (43,760,848 B). Gradle `--no-daemon --offline assembleDebug` completed 33 tasks in 14s with a
  53 MB debug APK; the default `packaging/android/build-apk.sh` path with network blocked also
  passed (33 tasks, 13s). `./verify.sh` green (70/70 ctest; docs/CI link check 43 files,
  381 relative links, 31 workflow references); `git diff --check` clean. No APK install/launch,
  emulator/system image, or on-device validation was performed; the repository code is unchanged
  by this task.
- **Status:** Android arm64 native + debug APK build is documented and verified offline with
  official cached archives; EV-139 deferral of on-device/iOS validation is unchanged.
  `AIHelper.md` refreshed/compacted for EV-141.

## EV-142 - P3 audit decisions: playable card depth, v1.0.0 confirmed, consolidate and focus (2026-12-21, user decision)

- **Context:** AUD-P3-01..03 were the remaining open P3 user decisions in
  [`known-issues.md`](known-issues.md) section 6.6 after v1.0.0 and the post-v1.0 renderer work.
  The user reviewed the audit evidence and chose: invest in playable card depth (AUD-P3-01),
  confirm v1.0.0 release gates as-is (AUD-P3-02), and consolidate status prose / freeze platform
  breadth in favor of product work (AUD-P3-03).
- **Decision - AUD-P3-01: invest in playable card depth; new bounded Phase 12.** Voyabon targets a
  credibly playable deterministic card-game showcase, not only tooling. A new roadmap Phase 12
  activates the card-depth gaps G-02 (priority/stack, instant timing, triggered/continuous
  effects), G-03 (board/card entities, targeting, zones), and G-04 (conditions, alternative costs,
  keywords/abilities) incrementally: first make the default CardForge match terminate and be
  credibly playable (the current default `check` still ends in `winner: "timeout"` at
  `max_ticks: 32`), document/enforce the effect queue/ordering contract, then add the interaction
  model and expressive cards. Online multiplayer (G-01), meta formats (G-08/G-14), runtime UI/save/
  localization (G-05/G-06/G-07), and the rest of the gap register stay unscheduled; Phase 8b stays
  deferred; no new platform scope is added.
- **Decision - AUD-P3-02: confirm v1.0.0 as-is.** P1 hardening AUD-P1-01..10 was completed locally
  in EV-124 before release, so no waiver is needed and the Phase 10 release gates are not
  retroactively changed. v1.0.0 stands as the development-environment/toolchain 1.0 milestone;
  playable card-game completeness is a Phase 12 gate, not a retroactive blocker for the tagged
  release.
- **Decision - AUD-P3-03: consolidate and focus.** Prioritize AUD-P2-04 (one canonical status/
  test-count source; remove duplicated status prose) alongside the queued Phase 11 onboarding
  rewrite; freeze the platform matrix at current evidence (no new platforms or expansion; existing
  deferred SteamOS/Googlebook/Android/iOS/hardware-GPU external checks stay deferred, and hosted
  Windows/macOS shader confirmation is not expanded into new scope); order Phase 11 documentation
  and Phase 12 card-depth work ahead of further platform or tooling expansion. AUD-P2-03 (large-TU
  split/dedup) stays open and non-blocking.
- **Docs updated:** [`known-issues.md`](known-issues.md) (audit notice, section 6.1 ordering,
  section 6.6 AUD-P3 resolutions, remaining-order/status/product-1.0 framing),
  [`roadmap.md`](roadmap.md) (Phase 12 added, Phase 11 prerequisites/onboarding-file correction and
  AUD-P2-04 companion item, gap guardrail/dependency/risk/status updates),
  [`gap-register.md`](gap-register.md) (G-02/G-03/G-04 activated under Phase 12; all other gaps
  remain unscheduled), `AGENTS.md`, `README.md`, `CONTRIBUTING.md`, `llms.txt`,
  [`platforms.md`](platforms.md), [`engine-design.md`](engine-design.md),
  [`ai-context.md`](ai-context.md), [`collaboration.md`](collaboration.md),
  [`blueprint.md`](blueprint.md) (EV-142 status/framing/scope updates), and this log.
- **Validation:** docs/CI link check passed (43 files, 390 relative links, 31 workflow references);
  `git diff --check` clean. No code, test, or runtime behavior changed.
- **Status:** P3 audit decisions recorded; Phase 12 is activated for planning with no card-depth
  implementation started; Phase 11 remains queued; platform breadth is frozen. `AIHelper.md` was
  not edited in this task (run `maintain-aihelper` to refresh its status/decisions).

## EV-143 - Phase 12 P12.1: CardForge showcase match ends by elimination (2026-12-21)

- **Context:** Roadmap Phase 12 P12.1 (EV-142) required the default CardForge
  `voyabon check projects/cardforge`/simulate match to end decisively instead of
  `winner: "timeout"`/`reason: "max_ticks"` at tick 32 with an `undecided-match` warning (final HP
  player-1 2, player-2 12). Deck 1 (`fireball-main-1`) had only 5 cards and emptied by tick 9;
  deck 2 (`fireball-main-2`) then held only `sacrifice`, whose immediate policy score is
  non-positive, so both players passed turns to the tick cap.
- **Delivered:** Rebalanced the showcase decks only; no rule, policy, schema, or replay-format
  change. `fireball-main-1` is now an 8-card aggro curve (`spark` x3, `fireball` x3,
  `sword_attack` x2); `fireball-main-2` gains one `spark` (`insight` x2, `siphon` x3, `mend` x1,
  `fireball` x2, `sacrifice` x1, `spark` x1). The default match now ends `reason: "eliminated"`
  at tick 16, `winner: "player-2"`, final HP player-1 0 / player-2 4; all 16 ticks are card plays
  and the replay exercises damage, heal, draw, and every showcase card except `sacrifice`.
  `voyabon simulate` reports `reason_distribution: {"eliminated": 8}` with no `timeout`.
- **Regression gates:** `tests/check_determinism.cmake` now asserts the copied showcase `check`
  reports `reason: "eliminated"`, a `player-1`/`player-2` winner, and no `undecided-match` warning
  or `timeout` winner; `tests/cli_determinism.cmake` asserts the 8-match `simulate` run reports 8
  eliminated matches and no `timeout`.
- **Docs updated:** [`roadmap.md`](roadmap.md) (P12.1 marked delivered; P12.2-P12.4 pending;
  status/current phase), [`known-issues.md`](known-issues.md), [`gap-register.md`](gap-register.md),
  `AGENTS.md`, `README.md`, `llms.txt`, [`platforms.md`](platforms.md),
  [`collaboration.md`](collaboration.md), [`ai-context.md`](ai-context.md),
  [`engine-design.md`](engine-design.md) (check-gate description + EV-143 status), and this log.
  Historical EV-142 entry left unchanged.
- **Validation:** targeted ctest 12/12 passed; `./verify.sh` green (70/70 ctest; docs/CI link check
  43 files, 397 relative links, 31 workflow references); `git diff --check` clean. CLI
  `check`/`run`/`simulate`/`balance`/`archive` outputs and packaged player `--smoke` agree on the
  new deterministic match (player-package checksum gate green).
- **Status:** Phase 12 P12.1 delivered; P12.2-P12.4 remain pending. `AIHelper.md` was not edited
  in this task (run `maintain-aihelper` to refresh its status/decisions).

## EV-144 - Phase 12 P12.2: effect queue/ordering contract and card interaction model (2026-12-22)

- **Context:** Roadmap Phase 12 P12.2 (G-02, activated by EV-142) required the effect queue/ordering
  contract before triggered/continuous effects, then priority/stack, instant timing, and
  deterministic triggered/continuous effects. The post-P12.1 duel had strict one-action
  alternation, a single `damage`/`heal`/`draw` effect family resolved immediately in source order,
  and replay format v4.
- **Decision - ordering contract.** Documented in `engine-design.md` §5.4c: one applied action is
  one tick; main-phase `play`/`end_turn` plus response-window instant `play`/explicit `pass`;
  implicit passes when the priority holder has no affordable instant (no tick/replay entry, so
  legacy projects keep byte-identical behavior/checksums); LIFO stack; card plays push an item and
  fire `card_played` triggers; both-pass resolves the top item; a resolving item's immediate
  effects apply in source order as one batch; `trigger`/`continuous` records are static abilities
  active only from the controller's `played` pile after the card's batch; triggers caused during a
  batch queue after it in deterministic order (active player first, then played-pile order and
  effect index; earlier events first); continuous modifiers stack additively per controller/stat/
  target scope and clamp each final amount to `[0, kMaxDamage]`; zero amounts fire no
  `damage_taken`; resolution is bounded (`kMaxResolutionSteps = 4096`, `kMaxStackItems = 1024`)
  with structured `resolution-limit-exceeded`; death after each resolution batch (both dead ->
  active player loses) preserves legacy draw/alternate bookkeeping for legacy final states.
- **Decision - card/effect model.** `core::CardDefinition` gains optional generic `timing`
  (default `sorcery`, omitted from canonical JSON; duel accepts `sorcery`/`instant` with
  `invalid-timing`). `voyabon-duel` adds `trigger` records (`card_played`/`turn_start`/
  `damage_taken`, optional subject `self`/`enemy`/`any`, non-empty nested immediate effects up to
  64) and `continuous` records (`stat` damage/heal/draw, signed non-zero amount, optional target
  `self`/`enemy`/`any` default `any`); per-card bounds include nested trigger effects and absolute
  continuous totals. `sumEffects`/replay summaries count top-level immediate effects only.
  Additive card fields stay under project format 1 with the compatibility caveat documented in
  `engine-design.md` §5.4c (pre-EV-144 builds ignore `timing` and reject unknown effect types).
- **Decision - state, replay, policy, adapters.** `DuelState` adds `stack`, `priority_player`,
  `consecutivePasses`, `turnCompletionPending` serialized only while the stack is non-empty;
  legacy JSON/checksums are unchanged and `fromJSON` defaults legacy states with validation of
  stack shapes/bounds. `DuelActionType` adds `PassPriority` (`"pass"` JSON), replay format bumps
  to v5 (`kReplayFormatVersion = 5`) with v2 readable without checksum verification and
  v3/v4/v5 verifiable; v5 vocabulary/state fields are version-gated and missing checksums in
  v3+ logs fail verification. `actingPlayerIndex()` attributes response actions in replay
  logs/player/GUI/Play scene. The greedy policy scores declared immediate effects, choosing
  positive affordable instants else pass in response windows; the Play scene/GUI/player render the
  priority holder's hand/status and a Pass Priority control while the stack is non-empty; card
  views/composer/inspector render timing plus nested trigger/continuous lines; the card editor
  offers timing and treats trigger/continuous rows type-safely. Card definitions/effects are
  exposed through DSL (`timing`, `trigger`, `continuous`), LSP hover/completion, core/duel JSON
  Schemas (duel_effect `oneOf`, non-zero continuous amount), MCP `create_card` optional `timing`
  (validated/forwarded by both stdio and service HTTP/approval paths), and generic `add_effect`
  support with duel-shape validation.
- **Event - showcase unchanged.** Default CardForge cards/decks were not changed; the P12.1
  elimination-at-tick-16 match, legacy CLI run/simulate/player outputs, player smoke checksum,
  and legacy card/state/replay checkpoint encodings remain unchanged (legacy stack-free
  serialization). Schema output, eval suite output (six tasks), and replay format version (v5)
  intentionally reflect the EV-144 additions; cross-OS manifest identity remains
  same-architecture across OSes.
- **Docs/skills/evals:** `engine-design.md` §5.4b/§5.4c/§5.5 + replay format/version and test
  counts; `roadmap.md`, `known-issues.md`, `gap-register.md` (G-02 delivered), `AGENTS.md`,
  `README.md`, `llms.txt`, `platforms.md`, `collaboration.md`, `ai-context.md`, `fuzzing.md`,
  `mobile.md`, `2d-renderer.md`, and `AIHelper.md` status/decisions updated; `card-design` skill +
  reference teach timing/trigger/continuous and the ordering contract; `replay-debugging` skill
  updated to replay v5; `evals/cardforge-baseline.json` gains a sixth (held-out)
  `author-reactive-card` task + transcript and `eval_test` expects six tasks.
- **Tests:** `voyabon-duel` +22 Interaction cases (timing, validation, LIFO, explicit/implicit
  pass, response windows, timing rejection, lethal response, triggers, APNAP/batch ordering,
  resolution bound, continuous stacking/scope/clamp/order-independence/trigger interaction, state
  JSON round-trip/malformed/bounds, malformed player counts, deterministic policy with pass
  entries); `voyabon-replay` +4 (v5 passes/mid-stack checkpoints/seek every tick/checksum/list,
  v4 legacy checkpoints/readability, missing-checksum rejection, version-gated v5 vocabulary);
  `voyabon-dsl` +3 (timing/trigger/continuous canonical JSON and malformed directives);
  `voyabon-lsp` +1 (hover/completion); `voyabon-agent` +1 (`voyabon check` interaction DSL
  compile+simulate); `voyabon-mcp` +4 (instant timing, no-duel timing/effect validation,
  trigger/continuous add_effect); `voyabon-mcp-http` +2 (service-backed timing forwarding +
  approval queue); `voyabon-editor` +1 (timing/interaction preservation); `voyabon-play-scene` +1
  (priority-hand/pass-label response window); `voyabon-player` +1 (instant/pass-facing logging);
  `voyabon-template-editor` +1 (effectLines timing/trigger/continuous); `voyabon-fuzz` +1
  `Fuzz.DuelStateJson` (19 targets); schema tests updated for `timing`/`oneOf`/non-zero continuous
  amount; `eval_test` expects six tasks.
- **Validation:** `./verify.sh` green (70/70 ctest; 702 GoogleTest cases; docs/CI link check
  43 files, 399 relative links, 31 workflow references); `git diff --check` clean; default
  CardForge `voyabon check`/`voyabon-player --smoke` still report `reason: "eliminated"` at tick
  16 (`player-2`) with unchanged legacy run output. Post-review fixes added service-MCP timing
  forwarding, version-gated replay v5 vocabulary/missing-checksum rejection, non-zero schema
  constraint, UI/player priority-hand rendering + pass label + timing text/editor safety, and
  tests (re-verified via `./verify.sh`).
- **Status:** Phase 12 P12.2 delivered (G-02); P12.3-P12.4 pending. `AIHelper.md` was refreshed in
  this task.

## EV-145 - Phase 12 P12.3: board entities, explicit targeting, and zones (2026-12-23)

- **Context:** Roadmap Phase 12 P12.3 (G-03, activated by EV-142) required a card-entity/board model
  beyond hand/deck/played, targeting, and scoped zones with legal-action, state, replay, balance,
  and loader updates, while keeping legacy behavior/checksums and the default showcase match
  elimination contract. Before this task the duel had only hand/deck/played, effects targeted
  players only, decks had no sideboard, and replay format was v5.
- **Decision - cards and board entities.** `core::CardDefinition` gains optional generic `kind`
  (`"spell"` default, omitted from canonical JSON/ETags; `"entity"`) and `health` (0/omitted for
  spells; entities require an integer in `[1, kMaxEntityHealth]` = `[1, 1'000'000]`, errors
  `invalid-kind` / `invalid-health` from the duel parser). Entity cards resolve their immediate
  effect batch then enter their controller's `board` as `BoardEntity { instance_id, card_id,
  health }` (cap `kMaxBoardEntities = 1024`) instead of `played`; spells still enter `played`.
  Trigger/continuous abilities are active from `played` or the board, in played-pile then
  board-order (preserving legacy order when boards are empty). Damage reduces entity health
  (lethal moves the instance to the controller's `graveyard`); heal restores up to the card's
  `health`; `destroy` moves to graveyard and `exile` moves to exile; entity static effects stop
  as soon as it leaves play.
- **Decision - explicit targeting and new immediate effects.** Immediate effect set expands to
  `damage`, `heal`, `draw`, `destroy`, `exile`, `discard` (`EffectType`/`EffectTarget` extended;
  `parseEffect`/`parseCardEffects`/`sumEffects` shared). `damage`/`heal` accept `self`/`enemy`/
  `self_entity`/`enemy_entity` targets; `draw`/`discard` are player-only (`discard` defaults
  `enemy`); `destroy`/`exile` are entity-only (default `enemy_entity`) and take no `amount`.
  A card's top-level immediate effects may not mix `self_entity` and `enemy_entity`
  (`invalid-target`); nested trigger effects stay player-only `damage`/`heal`/`draw`.
  `DuelAction`/`StackItem`/`ReplayEntry` gain `targetInstanceId` (`target_id` in JSON, emitted
  only when nonzero). A card requiring an entity target is legal only when a matching board
  entity exists: `getLegalActions()` enumerates one play action per valid target in board order
  (and `hasAffordableInstant` reuses legal actions so targetless cards do not block auto-pass).
  `applyAction()` rejects missing/wrong/spurious targets with `invalid-target`, stores the target
  on the stack item, applies the target's effect at resolution (fizzling if the entity left
  play), and rejects malformed states as before. `discard <amount>` moves newest cards
  (`back()`) from the target hand into its `discard` zone.
- **Decision - zones and sideboard loader.** `DuelPlayer` gains `board`, `graveyard`, `exile`,
  `discard`, and `sideboard`; fields serialize only when non-empty so legacy state JSON and
  FNV-1a checksums stay byte-identical, and `fromJSON` validates types, board size/uniqueness,
  health range, and zone caps (`kMaxZoneCards = 1'000'000`). `core::Deck` gains optional
  `sideboard` entries with loader/schema/API/service/GUI validation (known cards, positive
  bounded quantities, uniqueness within the array, total <= `kMaxDeckSize`); `createDuel()`
  expands sideboard entries into sequential instance ids after that player's main-deck ids and
  never deals/draws them. `canonicalDeckString()` appends sorted sideboard lines only when
  non-empty, keeping legacy deck seeds unchanged; `api::deckToJSON` emits `sideboard` only when
  non-empty; `DeckEditor` preserves/validates sideboard.
- **Decision - policy.** The greedy policy keeps legacy player-effect weights (and legacy
  no-target tie-break hash) while adding entity board presence (`health` when playing an entity),
  effective entity damage/destroy/exile (2x, health-capped), entity heal (missing health capped)
  and enemy discard (cards actually discarded, self-discard penalized), with `target_id` appended
  to the tie-break key only when nonzero. Entity cards and entity-targeting cards therefore play
  automatically when legal; pure-static spells still score 0.
- **Decision - replay/format compatibility.** Replay format bumps to `kReplayFormatVersion = 6`:
  board/zone fields and stack/action `target_id` are version-gated (v5 or older logs carrying
  them, or a play action carrying `target_id` in v5, fail with
  `unsupported-format-version`); v2-v5 logs remain readable/verifiable/seekable and legacy
  states/actions/checksums are byte-identical. `ReplayEntry`/replay action summaries emit
  `entity_damage`/`entity_heal`/`destroy`/`exile`/`discard` only when nonzero. Balance deck
  analysis bumps to format v2 (entity card count/health plus entity/zone declared totals) and
  balance report to format v4 (entity/zone per-player/card totals; v1-v3 readable with missing
  fields defaulting to zero).
- **Decision - authoring/adapters/showcase.** DSL supports `kind`, `health`, entity targets,
  `effect destroy|exile|discard`, with validation and canonical defaults; LSP hover/completion,
  JSON Schema (core card kind/health, deck sideboard, duel effect 8 oneOf branches), MCP
  `create_card` kind/health + entity/zone effects, `add_effect` whole-card revalidation, service
  MCP HTTP kind/health forwarding/approval, GUI card editor/composer/card view, Play scene
  board/zone counts, and replay panel state display were updated. CardForge gains `sentinel`
  (entity health 3, cost 2, turn-start ping), `flame_lash`, `reinforce`, `sunder`, `banish`,
  `forbid`, rebalanced showcase decks referencing them, and deck sideboards. The default showcase
  match still ends `reason: "eliminated"` at tick 16 (`player-2`, final HP 0/11) with no timeout
  across the 8-match simulation; all legacy synthetic tests stay green.
- **Docs/skills/evals:** `engine-design.md` §5.4/§5.4b/§5.4c/§5.4d/§5.5 + test counts;
  `roadmap.md` (P12.3 delivered EV-145, P12.4 pending), `known-issues.md`, `gap-register.md`
  (G-03 delivered), `AGENTS.md`, `AIHelper.md`, `README.md`, `llms.txt`, `platforms.md`,
  `mobile.md`, `2d-renderer.md`, `collaboration.md`, `ai-context.md`, `mcp-conformance.md`,
  `fuzzing.md`; `skills/card-design` + baseline reference teach entities/targeting/zones; `evals/
  cardforge-baseline.json` gains a seventh held-out `author-entity-target-card` task/transcript.
- **Tests:** `voyabon-core` +2 (loader sideboard + card kind/health), `voyabon-duel` +8 (kind/health
  validation, board entry/board trigger, entity damage/heal/destroy/exile zones, targeting
  validation/fizzle, discard, sideboard, state serialization/malformed bounds, board continuous +
  deterministic policy), `voyabon-replay` +2 (v6 archive/seek/verify/list with board/target
  checkpoints + v5 readability/vocabulary rejection), `voyabon-dsl` +2 (new directives + malformed
  rejection), `voyabon-api` +3 (deck sideboard, entity card validation, sideboard
  delete/index references), `voyabon-mcp` +1,
  `voyabon-mcp-http` +2 (kind/health/zone forwarding + approval), `voyabon-lsp` +1,
  `voyabon-editor` +3 (entity/zone card model, deck sideboard preservation/validation, destroy/exile amount guard), `voyabon-template-editor` +1 (entity/zone lines and discard default), `voyabon-play-scene` +1,
  `voyabon-balance` +2 (deck v2 entity/zone totals + report v4 aggregation/legacy read);
  schema/replay/balance existing tests updated; `Fuzz.DuelStateJson` corpus includes
  board/zones/`target_id`; `eval_test` expects seven tasks.
- **Validation:** `./verify.sh` green (70/70 ctest; 730 GoogleTest cases; docs/CI link check
  43 files, 400 relative links, 31 workflow references); `git diff --check` clean; default
  CardForge `voyabon check`/`simulate` (8 eliminated, no timeout) and player package smoke
  checksum gate agree.
- **Status:** Phase 12 P12.3 delivered (G-03); P12.4/G-04 pending. Local review follow-ups and
  remaining checks (renderer/UI and docs-sync fixes applied; code-reviewer and data-format-reviewer
  findings recorded with no blocking findings) are in `known-issues.md` ("P12.3 follow-ups and
  checks to continue"). `AIHelper.md` was refreshed in this task.

## EV-146 - Phase 12 P12.4: conditions, alternative costs, and keywords (2026-12-23)

- **Context:** Roadmap Phase 12 P12.4 (G-04, activated by EV-142) required card expressiveness
  beyond the P12.3 board/zones model: conditions, alternative costs, and keywords/abilities in the
  closed effect model, DSL, and schema, with CardForge showcase cards and format-versioned replay
  compatibility. Before this task the duel had timing/priority/trigger/continuous/entity effects
  but no state-gated effects, no non-mana payment, no keywords, and replay format was v6.
- **Decision - conditions.** Added `condition` effect records:
  `{"check":"self_hp_at_most"|"enemy_hp_at_most"|"self_controls_entity"|
  "enemy_controls_entity"|"self_hand_at_least"|"enemy_hand_at_least","value":N?,"effects":[...]}`.
  HP checks bound `value` to `[0,kMaxHp]`, hand checks to `[0,kMaxDamage]`, board checks take no
  value; `effects` is a non-empty immediate array up to `kMaxNestedConditionEffects = 64` (no
  nested conditions/triggers/continuous/keywords). Checks evaluate at resolution for the
  resolving controller; false skips nested effects. Nested immediate effects count toward per-card
  cumulative bounds and the single `self_entity`/`enemy_entity` scope rule; `cardEntityTarget`
  scans into conditions and `sumEffects`/`cardEffectSummary` count declared conditional output as
  potential summaries. The greedy policy evaluates conditions against the current state when
  scoring.
- **Decision - alternative costs.** `core::CardDefinition` gains optional generic
  `alternative_cost` object (omitted from canonical JSON/ETags when empty; core schema exposes
  it). The duel layer validates `{"type":"life"|"discard","amount":N}` via
  `parseAlternativeCost` (`invalid-alternative-cost`; life `N` in `[1,kMaxHp]`, discard `N` in
  `[1,kMaxDamage]`). Mana remains the default payment; `getLegalActions()` emits mana-mode actions
  first then alternative-mode actions when payable. `life` requires HP > N and subtracts N HP at
  play time (not damage: no `damage_taken` trigger); `discard` requires at least N other hand
  cards and moves the newest N remaining hand cards to the discard zone. Unpayable alternatives
  fail with `insufficient-resource`; requesting an alternative on a card without one fails with
  `invalid-action` (`reason: "alternative-cost"`). `DuelAction`/`ReplayEntry`/replay action
  events carry `alternative_cost: true` only when used; policy prefers mana on score/cost ties
  and the tie-break key appends an alt marker only for alternative plays.
- **Decision - keywords.** Added `keyword` static records `{"name":"ward","amount":N}` (entity
  only, `N` in `[1,kMaxDamage]`: incoming entity damage reduced by N floored at 0; destroy/exile
  unaffected), `{"name":"hexproof"}` (entity only: excluded from opponent `enemy_entity` target
  choices in `getLegalActions()`, rejected by `applyAction()` with `invalid-target`
  `reason: "hexproof"`; controller's own `self_entity` effects may still target it), and
  `{"name":"lifesteal"}` (any card: opponent-player damage sourced from that card heals its
  controller by HP actually lost, capped at `maxHp`, including trigger-sourced effects;
  self-damage never heals). Duplicate keywords and ward/hexproof on spells fail with
  `invalid-keyword`. Keywords do not change declared summaries.
- **Decision - replay/format compatibility.** Replay format bumps to v7 for
  `alternative_cost: true` play actions (serialized only when alternative; v6-or-older logs
  carrying it fail `unsupported-format-version`; v2-v6 logs remain readable and seekable, with
  v3-v6 checksums verified and v2 read without checksum verification; non-play actions carrying
  `alternative_cost` fail `invalid-type`). No state fields were
  added; legacy states/actions/card JSON/checksums stay byte-identical. New card fields/effects
  are additive under project format 1 and require an EV-146-or-newer build.
- **Decision - DSL/schema/adapters/showcase.** DSL adds `condition <check> [value] <effect...>`,
  `alt_cost life|discard <n>`, and `keyword ward <n>|lifesteal|hexproof`; LSP adds hover and
  completions for all new directives/checks/keywords; `duel_effect` schema adds condition and
  keyword branches (top-level oneOf now 10) and the core card schema documents `alternative_cost`;
  MCP `create_card`/`add_effect` accept and validate the new shapes, and service HTTP forwards
  `alternative_cost`; GUI composer/CardView/editor/inspector/play-state and Play-scene accents
  show conditions, keywords, alternative costs, and hexproof/ward entity labels; replay viewer
  and logs show alt-cost markers. CardForge adds `ironclad` (ward entity), `dusk_stalker`
  (hexproof entity), `crimson_drain` (lifesteal damage), `execute` (enemy HP condition), `rally`
  (board condition + discard alternative cost), and `reckless_blast` (life alternative cost),
  wired into rebalanced decks. Default showcase match ends by elimination at tick 19
  (`player-2`, final HP 0/2) and exercises lifesteal, hexproof, ward, a condition, and an
  alternative-cost play; 8-match simulation is 8 eliminated, `player-2`.
- **Docs/skills/evals:** `engine-design.md` §5.4/§5.4b/§5.4c/§5.4d + new §5.4e/§5.5 + test
  counts; `roadmap.md` (P12.4 delivered EV-146, Phase 12 complete), `known-issues.md`,
  `gap-register.md` (G-04 delivered), `AGENTS.md`, `AIHelper.md`, `README.md`, `llms.txt`,
  `platforms.md`, `mobile.md`, `2d-renderer.md`, `collaboration.md`, `ai-context.md`,
  `mcp-conformance.md`, `fuzzing.md`; `skills/card-design` + baseline reference teach
  conditions/alternative costs/keywords and the new showcase cards; `skills/replay-debugging`
  updated for v7; `evals/cardforge-baseline.json` gains an eighth
  task (held out), `author-expressive-card`, plus its transcript.
- **Tests:** `voyabon-core` +1 (loader alternative_cost shape), `voyabon-duel` +13 (condition
  checks/nested order/entity/summary/validation, alternative-cost payments/legality/policy,
  life-payment non-damage trigger check, multi-card discard, ward, hexproof incl. destroy/exile/
  condition targets, lifesteal, keyword/alternative validation), `voyabon-replay` +2 (v7
  alternative-cost archive/seek/verify + v6 readability and preflighted vocabulary rejection across
  listMatches/tick-0 seek/compare; version assertions updated), `voyabon-replay-viewer` +1 (alt
  marker exposure + malformed/v6 rejection), `voyabon-play-scene` +1 (fallback expressive text/
  accents), `voyabon-dsl` +2 (condition/alt_cost/keyword compile + malformed rejection),
  `voyabon-schema` (10-branch oneOf schema + alternative_cost), `voyabon-lsp` +1,
  `voyabon-editor` +1, `voyabon-template-editor` +1 (composer lines), `voyabon-api` +1,
  `voyabon-mcp` +1, `voyabon-mcp-http` +1 (approval forwarding of alternative_cost/keyword/
  condition; HTTP create_card now shares core+duel validation), `voyabon-balance` +1 (conditional
  declared totals), fuzz corpus updates (card/DSL/replay seeds covering expressive and v6
  vocabulary); `eval_test` expects eight tasks.
- **Validation:** `./verify.sh` green (70/70 ctest; 757 GoogleTest cases; docs/CI link check);
  `git diff --check` clean; default CardForge `voyabon check` ends eliminated at tick 19
  (`player-2`, final HP 0/2), `simulate --matches 8` is 8 eliminated/`player-2`, and
  `voyabon-player --smoke` agrees with the package checksum.
- **Status:** Phase 12 P12.4 delivered (G-04); Phase 12 complete. P12.3 review follow-ups remain
  tracked in `known-issues.md` ("P12.3 follow-ups and checks to continue"; EV-146 updated the
  `Fuzz.ReplayLogs` corpus note). `AIHelper.md` was refreshed in this task.

## EV-147 - Phase 11 documentation/onboarding delivery and AUD-P2-04 status consolidation (2026-12-23)

- **Context:** Phase 11 was queued after Phase 10/Phase 8a M8.3/M8.4 with EV-142 prioritizing the
  README rewrite and AUD-P2-04. The README was ~690 lines of repeated phase/status history with no
  visual proof beyond the release Play screenshot; current status/test counts were repeated across
  `AIHelper.md`, `AGENTS.md`, `README.md`, `roadmap.md`, `known-issues.md`, `engine-design.md`,
  `gap-register.md`, and supporting docs with no machine-checked canonical source, and AUD-P2-04
  remained open.
- **Decision - canonical status/test-count source.** Added `documents/status.json` as the single
  machine-readable source (release framing, phase states, active phase, latest decision, platform
  breadth, test/artifact counts, open audit items, deferred external checks) and generated
  `documents/status.md` as its human-readable view. Added portable `cmake/verify-status.cmake`
  (wired into `cmake/verify.cmake`/`./verify.sh`, the hosted `linux-quality` + `linux-manylinux`
  docs steps, and inside the manylinux container after ctest): it validates JSON format version,
  regenerates/compares `status.md` (CRLF-normalized), counts GoogleTest declarations from
  `tests/*.cpp` (total plus render2d/mobile/platform/fuzz), validates artifact counts (shader
  hashes, shipped skills, eval tasks, replay/project format constants, cross-OS manifest outputs
  from source and CardForge DSL cards), compares CTest counts only for the canonical default Linux
  full build (prints an explicit skip note for platform/subset/no-build contexts; honors
  `VOYABON_CTEST`/`CTEST`), and requires the current-status docs to contain a Markdown link to the
  canonical status. Regeneration command:
  `cmake -DVOYABON_WRITE_STATUS=ON -P cmake/verify-status.cmake`. Also corrected the current
  cross-OS manifest count to 47 outputs with GUI smoke (46 without; recorded hosted evidence is for
  the earlier 35-check manifest) and made `.md`/`.json`/`.txt` LF in `.gitattributes`.
- **Decision - README rewrite (Phase 11).** Replaced the README with a focused front door: pitch,
  choose-your-path router, real screenshots/Paper2D visual, quick start with Linux/WSL
  prerequisites, scaffold/test/package/player commands, concise feature overview, documentation
  map, architecture/invariants, build/test/install and platform summary, `main`/tag release policy,
  known limitations, and contributing/security/license links. Long-form material stays in
  `documents/` and is linked rather than duplicated.
- **Screenshots captured from the real product.** Added `documents/images/phase11-{play,design,art,code,ai-ops,home}.png`
  (1280x860 real `voyabon-gui` SDL_GPU/ImGui captures on the WSLg X11 display) and
  `phase11-paper2d.png` (1280x720 from `voyabon-render2d` High tier with lit sprites, masked/tree
  sprites, translucent panel, point/global forward lights, and nearest 2x composite). The Play
  capture is a mid-match state (tick 4, played cards/action log); the Art capture uses a scratch
  CardForge copy with a sample CC0 pixel-art sprite, frame, and template to exercise the asset
  browser/live composer, documented as such in the README. Also corrected the stale AI Ops empty-
  state string (`P5.6 code mode ... not implemented` -> P5.7 external remote MCP/OAuth deferred,
  P5.6 code mode available through service-hosted tools) in `src/gui/src/render.cpp` and recaptured
  the AI Ops screenshot; no API/behavior change. The historical
  `documents/images/v1.0.0-play.png` is retained for the v1.0.0 release record.
- **Decision - status-prose consolidation (AUD-P2-04).** Reduced repeated current-status paragraphs
  and stale phase/count claims across `AIHelper.md`, `AGENTS.md`, `README.md`, `roadmap.md`,
  `known-issues.md`, `engine-design.md`, `gap-register.md`, `platforms.md`, `mobile.md`,
  `2d-renderer.md`, `ai-context.md`, `collaboration.md`, and `llms.txt`; marked Phase 11 complete
  and AUD-P2-04 fixed in `known-issues.md`/roadmap/AIHelper; appended only a current-status note to
  the append-only `AIWorkflow.md` header and preserved historical entries/counts as snapshots;
  refreshed `CONTRIBUTING.md`/`SUPPORT.md` and added a historical note to `RELEASE_NOTES.md`.
  AUD-P2-03 remains open and non-blocking. No runtime/API/format behavior changes.
- **Validation:** `./verify.sh` green: 70/70 ctest, 757 GoogleTest cases, docs/CI link check
  44 files / 456 relative links / 28 workflow references, and status check PASS (ctest 70,
  GoogleTest 757, render2d 50, mobile 8, platform 23, fuzz 19; artifact checks include cross-OS
  manifest 47). Verified the README quick start (`voyabon init -> validate -> check -> build ->
  packaged player --smoke`) and `voyabon-gui projects/cardforge --smoke`; `git diff --check`
  clean; screenshots visually inspected. No commit/push performed.
- **Status:** Phase 11 complete (EV-147); AUD-P2-04 fixed; no active phase; platform breadth frozen.
  `AIHelper.md` refreshed in this task.

## EV-148 - Repair hosted Windows Cross-platform builds test failures (2026-12-23)

- **Context:** The hosted `Cross-platform builds` workflow (`windows-engine.yml`) failed
  repeatedly from EV-139 through EV-147 (recorded failures include runs 50860572463, 51307775888,
  and 51345523036). `windows-engine`/`windows-vault`/`windows-service` failed
  `voyabon-render2d-shaders` with `render2d shader hash mismatch for composite.frag.hlsl` because
  `.gitattributes` pinned only `*.md`/`*.json`/`*.txt` to LF and Windows checkouts normalized
  `*.hlsl` and compiled artifacts to CRLF. `windows-engine` and `windows-full` failed
  `Performance.ProjectLoadBudget` (1115-1122 ms against the 1000 ms budget on hosted
  `windows-2025` runners); `windows-full` disables autocrlf for skill reference sizes, so it
  passed the shader check. The failed Windows jobs blocked the Linux-vs-Windows manifest
  comparison.
- **Decision:** Pin hash-verified render2d shader sources to LF (`*.hlsl`, `*.hashes` `text eol=lf`)
  and compiled shader artifacts (`src/render2d/shaders/compiled/** -text`) so SHA-256 verification
  is checkout-stable on every OS; also pin `*.dsl` to LF since DSL cards feed hashed cross-OS
  manifest outputs (hardening from the platform review; no current failure). Keep the project-load test a gross-regression guard and raise the
  budget from 1000 ms to 4000 ms with the hosted-timing rationale recorded in the test.
- **Files:** `.gitattributes`, `tests/performance_test.cpp`.
- **Validation:** `ctest --test-dir build -R "voyabon-render2d-shaders|voyabon-performance"` passed
  locally; `git check-attr` confirms the shader attributes. Hosted re-run and 47-check manifest
  confirmation remain pending the next push and are not claimed.
- **Status:** fixed locally; hosted confirmation pending.

## EV-149 - Complete AUD-P2-03 large-TU split and shared-helper consolidation (2026-12-23)

- **Context:** AUD-P2-03 was the only open (non-blocking) judge-audit item: five large translation
  units plus duplicated UTF-8 validators, JSON field helpers, path normalization, hex codecs, and
  write helpers.
- **Decision - shared helpers:** Added `voyabon-core` `src/core/include/voyabon/util.hpp` and
  `src/core/src/util.cpp` so the core/DSL/skills/service/vault/GUI layers share UTF-8 sequence
  length/validation/sanitizing, ASCII trim/lower/prefix, `0x` hex encode/decode, best-effort
  `normalizePath`, non-throwing JSON field readers, string byte views, and a module-neutral bounded
  atomic-write error mapping over `voyabon-platform`. Replaced duplicated local implementations
  (including service `fromVaultError` moved to `internal.hpp`/`internal.cpp`); `voyabon-skills` now
  links `voyabon-core` privately for the shared header.
- **Decision - translation units:** Split `src/vault/src/vault.cpp` into key/stream/key-wrap and
  `vault_recovery.cpp` with `vault_internal.hpp`; split `src/service/src/vault_store.cpp` into
  shared helpers/key holder, vault handlers, rotation, and object handlers with
  `vault_store_internal.hpp`; split `src/service/src/mcp_http.cpp` into HTTP parser/server, tool
  bridge, and teaching units with `mcp_http_internal.hpp`; split CLI `src/cli/src/main.cpp` into
  `main.cpp` (dispatch/entry) plus usage, common helpers, project, assets, service, collaboration,
  and AI command units with `cli_internal.hpp`; split GUI `src/gui/src/render.cpp` into core/shell
  plus project, assets, templates, AI Ops, code, console/balance, and panels with
  `render_internal.hpp`. Updated CLI/GUI/service/vault/test source lists (including the direct
  GUI interaction test source list); new files are covered by the root format/tidy globs.
- **Compatibility:** No valid API, schema, format, replay, game-state, command, or UI behavior
  changes; outputs/checksums are unchanged. Malformed empty rotation-journal headers are now
  rejected during recovery validation (internal hardening). Preserved existing source style rather
  than reformatting legacy files with the newer local clang-format. Regression tests cover the
  shared text/hex/JSON helpers, VT/FF tag trimming, malformed `contentHex`, and hex error data.
- **Validation:** Full build plus `./verify.sh` (70/70 ctest, 758 GoogleTest cases, status/docs
  checks) and `git diff --check` green; no API/format/schema changes.
- **Status:** AUD-P2-03 fixed; no audit backlog items remain open. `AIHelper.md`, `known-issues.md`,
  `roadmap.md`, `gap-register.md`, `status.json`/`status.md`, `platforms.md`, and `AGENTS.md`
  refreshed; no active phase; platform breadth remains frozen.


## EV-150 - Clear recorded P12.3/P12.4 review follow-ups (2026-12-26)

- **Context:** `known-issues.md` recorded the P12.3/P12.4 review findings and pending checks after
  EV-145/EV-146 (match-outcome duplication, board-id validation, policy discard scoring, effect cap,
  balance deltas, whole-card MCP/service preview validation, replay v5/v6 compatibility gaps, GUI
  replay target casts, balance v1/v2 legacy reads, action-log summary, multi-target adapter tests).
- **Decision - duel/outcome:** added `duel::matchOutcome(state, project)` as the shared match-end
  classifier. Stalemate now requires empty hands/decks, an empty stack, and no active `turn_start`
  trigger in either played pile or board; the run loop, GUI viewport, Play scene, and player use
  the helper. `BoardEntity::fromJSON`, card-instance parsing, and stack-item parsing reject
  `instance_id == 0`, and `DuelState::fromJSON` rejects duplicate entity ids across both boards.
  Policy self-discard scoring uses the post-play hand count. `parseCardEffects` enforces
  `kMaxCardEffects = 64` top-level effect records and at most 64 destroy/exile effects in total
  including condition-nested ones; the shared `core::kMaxCardEffects` cap is also enforced by the
  card JSON Schema (`maxItems: 64`), core `CardDefinition::fromJSON`, DSL compilation, API, and
  MCP adapters.
- **Decision - adapters/data:** `BalanceDelta`/`compareBalance` add player/card entity-damage,
  entity-heal, destroy, exile, and discard delta maps (additive keys in balance comparison JSON).
  Service approval previews validate whole-card duel rules when `duel.json` is present; HTTP MCP
  `add_effect` (and `create_card`) validate the candidate card before forwarding/queueing, matching
  stdio MCP; `add_effect` skips the `card.get` pre-check for write-only tokens (no read scope) and
  relies on the service preview/API so write-only and read+write tokens get the same structured
  error codes. Replay action preflight now validates `target_id` type/uint32 range/play-only and
  rejects v6-only action-summary fields in v5-or-older logs for list/seek/verify/compare/viewer
  alike. GUI `ReplayViewer` validates `target_id` before casting. Headless `formatActionOutcome`
  moved to `viewport.hpp`/`viewport.cpp`.
- **Decision - tests/docs:** added 15 tests across duel, replay, balance, Play scene, player,
  GUI shell, service approval, and MCP HTTP targets (engine/Play-scene turn_start stalemate,
  multi-target adapters, malformed board ids/zero instance ids, top-level and nested effect caps,
  policy discard scoring, entity/zone deltas, legacy v1/v2 balance reads, relabeled v5 interaction
  replay readability, v5 checkpoint/stack-target/action-summary rejection, relabeled v6-vocabulary
  readability, malformed v6 target_id bounds/non-play/list/seek checks, viewer target validation,
  headless action-log summary, approval-queue mixed-target rejection, write-only and read+write
  add_effect paths). Updated `engine-design.md`, `known-issues.md`, `AIHelper.md`, `roadmap.md`,
  and `status.json`/`status.md`. Residual notes (relabeled historical replay fixtures,
  older-build `sideboard` ignore, no DeckAnalysis v2 deserializer) remain documented in
  `known-issues.md`.
- **Compatibility:** valid legacy states/checksums and replay/project format versions are
  unchanged; malformed states and over-cap cards now fail validation honestly, and balance
  comparison JSON gains additive entity/zone delta keys.
- **Validation:** Final re-run recorded after review fixes: `./verify.sh` green (70/70 ctest,
  773 GoogleTest cases, docs/CI/status checks), `./verify-determinism.sh` green (cross-build
  outputs identical), `./verify-install.sh` green, `git diff --check` clean.
- **Status:** recorded P12.3/P12.4 review follow-ups cleared; no active phase; platform breadth
  remains frozen (EV-142); G-05 interactive pickers/entity rendering remains deferred.

## EV-151 - Hosted CI confirmation for EV-148/EV-149/EV-150 (2026-12-26)

- **Context:** EV-148's hosted Windows shader-hash/project-load-budget fixes and the EV-132
  DXBC/MSL GPU shader smoke steps left hosted confirmation pending; `status.md` only recorded
  hosted evidence for the earlier 35-check cross-OS manifest. The push at `39fa580` (EV-150)
  re-ran all five hosted workflows.
- **Evidence:** all five workflows are green on `39fa580` (2026-12-26):
  - `Cross-platform builds` (run 51924710136): Windows engine 33/33, vault 34/34, service 47/47,
    full build/package 64/64 with install/package smoke; `GPU shader smoke (DXBC)` passed
    (`gpu.smoke.driver=direct3d12`, `Microsoft Basic Render Driver`,
    `gpu.smoke.shader_format=dxbc`, `gpu.smoke.ok=true`, `gpu.paper.ok=true`, hashes matching the
    local SPIR-V baseline); the Windows clang-cl+xwin cross-build passed; `Cross-OS determinism`
    printed `CROSS-OS DETERMINISM PASS: 47 outputs identical`.
  - `macOS arm64` (run 51924710118): `macos-26` 70/70 tests, install/package smoke, and
    `GPU shader smoke (MSL)` passed (`gpu.smoke.driver=metal`, `Apple Paravirtual device`,
    `gpu.smoke.shader_format=msl`, `gpu.smoke.ok=true`, same hashes).
  - `Linux quality gates` (run 51924710232): ASan+UBSan and TSan builds, cross-build determinism,
    install/package smoke, docs/CI link check, and canonical status check passed (773 GoogleTest
    cases, ctest 70).
  - `Linux SteamRT4` (run 51924710218): 70/70.
  - `Linux manylinux packaging` (run 51924710169): manylinux_2_28 70/70 + packages and all five
    distro smokes (`ubuntu-24.04`, `debian-12`, `fedora-43`, `archlinux`, `googlebook-debian-12`).
  - The earlier `79cdc99` run (EV-148/EV-149) was also green across all five workflows, including
    the same manifest comparison and DXBC/MSL smoke steps.
- **Decision:** record the hosted 47-output cross-OS manifest confirmation and the hosted Windows
  DXBC/macOS MSL shader smoke confirmation (both on virtual/software-backed devices, not hardware
  GPUs or 60 FPS evidence). Remove `hosted Cross-platform builds re-run (47-check manifest)` and
  narrow `hosted Windows DXBC/macOS MSL confirmation and hardware-GPU validation` to
  `hardware-GPU/60 FPS validation` in `status.json`/`status.md`; update `platforms.md`,
  `known-issues.md` (Q-06/Q-08/Q-13 and current-state notes), `roadmap.md`, `2d-renderer.md`,
  `engine-design.md`, `mobile.md`, `gap-register.md`, `README.md`, `llms.txt`, `AGENTS.md`, and
  `AIHelper.md`.
  Hardware-GPU/60 FPS validation remains deferred; platform breadth stays frozen (EV-142).
- **Validation:** `cmake -DVOYABON_WRITE_STATUS=ON -P cmake/verify-status.cmake`,
  `cmake -P cmake/verify-status.cmake`, `cmake -P cmake/verify-docs-links.cmake`,
  `./verify.sh` (70/70 ctest, 773 GoogleTest cases, docs/CI/status checks), and
  `git diff --check` all green; docs-only change.
- **Status:** hosted confirmation recorded; no active phase; platform breadth remains frozen.

## EV-152 - Windows D3D12 hardware-GPU renderer validation (2026-12-26)

- **Context:** EV-132/EV-151 left hardware-GPU/60 FPS validation pending; all prior GPU runs were
  on software/virtual devices (WSL llvmpipe SPIR-V, hosted Windows Microsoft Basic Render Driver
  DXBC, hosted macOS Apple Paravirtual Metal MSL). WSL Linux exposes only a faux `vgem` DRM node
  and llvmpipe software Vulkan, so a Linux-side hardware run is not possible from WSL here. The
  Windows host has an AMD Radeon(TM) 8050S Graphics GPU with MSVC/CMake/Ninja available.
- **Evidence:** built `voyabon-render2d-gpu-smoke` from a scratch copy of `8f029be` (EV-151) with
  MSVC 14.52 (VS 18 Community), Windows x64 Release, `/MT` (`windows-msvc-release` flags;
  `VOYABON_BUILD_PLAYER=ON`, tests off, `VOYABON_BUILD_RENDER2D_SDLGPU=ON`, FetchContent pointed at
  local copies of the pinned dependencies; repo working tree unmodified) and ran it on the host
  GPU on 2026-12-26:
  - `--expect-format dxbc`: `gpu.smoke.driver=direct3d12`, `gpu.smoke.device=AMD Radeon(TM) 8050S
    Graphics`, `gpu.smoke.shader_format=dxbc`, `gpu.smoke.ok=true`, `gpu.paper.ok=true`; all four
    scene hashes (`b621c2758e44e4f5`, `f8896b65925cad75`, `b962336a297a60f5`, `4051430d41dbf325`)
    and the paper hash (`1ebfb3e235f77d94`) match the local llvmpipe SPIR-V baseline.
  - `--benchmark` (1280x720 offscreen, 20 frames, draw-call budgets asserted): typical 1,000
    sprites 4 draws 0.281 ms/frame (3555.9 FPS); typical 2,000 sprites 4 draws 0.480 ms/frame
    (2084.6 FPS); worst-case 2,000 sprites 40 draws 0.416 ms/frame (2404.7 FPS);
    `gpu.bench.ok=true`. All are far below the 16.7 ms/frame 60 FPS budget on this hardware.
  - `--expect-format dxbc --swapchain`: hidden 640x360 window, 3 frames,
    `gpu.swapchain.ok=true`, exit 0 — the first hardware-GPU swapchain run.
- **Decision:** record hardware-GPU renderer validation for Windows D3D12/DXBC on AMD Radeon
  8050S and narrow the deferred `hardware-GPU/60 FPS validation` item to `Linux hardware-GPU
  Vulkan and interactive GUI/player hardware validation`. Do not claim a Linux hardware
  Vulkan/SPIR-V run, an interactive/vsync-capped GUI or player hardware run, other hardware
  GPUs/drivers, or Android/iOS device validation; the benchmark is offscreen frame timing, not a
  presented interactive 60 FPS measurement. Update `status.json`/`status.md`, `AIHelper.md`,
  `2d-renderer.md`, `platforms.md`, `known-issues.md`, `engine-design.md`, `roadmap.md`,
  `gap-register.md`, `mobile.md`, `README.md`, `AGENTS.md`, and `llms.txt`. Platform breadth stays frozen
  (EV-142); no active phase.
- **Validation:** `cmake -DVOYABON_WRITE_STATUS=ON -P cmake/verify-status.cmake`,
  `cmake -P cmake/verify-status.cmake`, `cmake -P cmake/verify-docs-links.cmake`, `./verify.sh`,
  and `git diff --check` all green; docs-only change (scratch Windows build lives outside the repo
  at `C:\temp\voyabon-hw`).
- **Status:** Windows D3D12 hardware-GPU renderer smoke/swapchain/benchmark recorded; no active
  phase; platform breadth remains frozen (EV-142).

## EV-153 - Bounded Phase 13 P13.1 G-05 play-interaction slice: interactive Play picker and selectable board entity cards (2026-12-26)

- **Decision (user):** after a local probe of the user-provided VMware Workstation VM
  (`AriaEnglishClubHost`) showed only software Vulkan (`llvmpipe`) on VMware SVGA/vmwgfx, the user
  chose a locally doable next slice and accepted a bounded Phase 13 exception for G-05 limited to
  interactive Play interaction in the GUI Play workspace and `voyabon-player`: cost-mode choice,
  explicit entity-target choice, and selectable board entity cards. Remaining G-05 runtime UI
  (menus/HUD/settings/deck select) and all other gaps remain unscheduled; platform breadth stays
  frozen (EV-142).
- **Delivered (headless `voyabon-play-scene`):**
  - New `src/play/include/voyabon/play_interaction.hpp` / `src/play/src/play_interaction.cpp`
    (added to the `voyabon-play-scene` static library; no new dependency): `PlayActionChoice`
    with stable labels (`Mana N`, `Pay N life`, `Discard N`, target `Card #id (HP cur/max)`),
    `legalPlayChoices`, `playModeChoices`, `playTargetChoices`, `visibleBoardEntityIds`,
    `hiddenPlayTargets`, `PlayPicker` (`Idle`/`ChoosingMode`/`ChoosingTarget`, pending card/mode,
    hidden-target page), `clickPlayCard`, `choosePlayMode`, `choosePlayTarget`,
    `scrollPlayTargets`, and shared `routePlaySceneHit` / `playSceneHitAt` in `play_scene`.
  - Picker semantics: a card with exactly one legal play applies immediately (preserving fast
    click-to-play); a card with multiple legal cost modes (e.g. mana plus an affordable
    alternative cost) opens `ChoosingMode`; a chosen mode with no entity target (or one target)
    resolves immediately; a mode with multiple entity targets opens `ChoosingTarget`, where legal
    visible entity cards are highlighted and routed; entities beyond the first five visible board
    cards per player are reachable through a paged hidden-target overlay anchored below the board
    row (3-column grid, 6 targets per page, Prev/Next). Illegal clicks/stale stages are ignored or
    cancel the picker; the picker resets on every applied action and restart.
  - `PlaySceneSnapshot` now captures `PlaySceneCard.playOptions` (legal choices for the acting
    player's hand) and per-player `PlaySceneBoardEntity` records (`instanceId`, `cardId`,
    `health`, `maxHealth` derived from card health when available). `PlaySceneOptions` carries an
    adapter-held `PlayPicker` copied in each frame (UI-only; the scene never mutates duel state).
    Board entities render as card faces (composed template when available; compact fallback tile
    otherwise with a full-width fitted name and no cost box/effect lines) with HP badges in one
    row of up to five cards per player side by side when any board entity exists; HP text uses
    `HP cur/max` when it fits and compact `cur/max` otherwise, scaling/truncating only for
    extreme values. Empty boards keep the original larger hand layout. Board entity hits are
    exposed only while a target picker is awaiting a target.
  - New `PlaySceneHitKind` values (`BoardEntity`, `PlayMode`, `PlayTarget`, `PlayTargetPage`,
    `PlayPickerBlock`, `PlayCancel`) and `PlaySceneHitTarget` fields (`alternativeCost`,
    `pageDelta`) keep hit targets deterministic and layered (`kLayerPicker`) above cards/buttons.
    Picker overlays draw mode buttons, a target prompt bar with Cancel, and the optional
    hidden-target page panel with Prev/Next controls and page label; each modal panel registers a
    `PlayPickerBlock` hit target before its buttons so header/padding/gap clicks are absorbed and
    cannot click through to underlying hand/board cards.
- **Adapters:**
  - GUI Play: `ViewportState` owns `play::PlayPicker`; `restart` and successful
    `applyDuelAction` reset it; `PlayView::render` receives `PlaySceneOptions.picker`; the Play
    workspace click handler routes `Card`/`BoardEntity`/`PlayTarget`/`PlayMode`/`PlayTargetPage`/
    `PlayPickerBlock`/`PlayCancel` through `routePlaySceneHit` and applies any returned action
    through `applyDuelAction` (rules API only); End Turn/Pass Priority clears the picker. Hover/
    click uses the shared topmost-first `playSceneHitAt` (GUI wrapper delegates to
    `play::playSceneHitAt`) so overlay buttons/blockers win. The Play hint mentions that
    multi-cost/multi-target cards open a picker.
  - Player: `render2d_view.cpp` owns a `PlayPicker`, resets it on R/restart and successful
    `applyPlayerAction`, passes it in `PlaySceneOptions`, and routes click/touch hits through
    `play::playSceneHitAt` and the shared `routePlaySceneHit`; stale hit geometry is cleared
    after the first activation in an event poll so queued/synthesized events cannot apply a
    second action against the old frame; Escape cancels an active picker before exiting. Still
    read-only over project documents and one mutation path (`legalActions`/`applyPlayerAction`).
- **Compatibility/boundaries:** no duel, replay, project schema, state JSON, canonical JSON,
  checksum, format version, dependency, or license changes; legacy gameplay and deterministic
  outputs are unchanged. No new mutation path: presentation only; every play still goes through
  `duel::applyAction` via the existing adapters.
- **Tests (779 GoogleTest cases; ctest still 70):** `PlayInteraction.BuildsChoiceLabelsAndPickerFlow`
  (mode/target labels, single-action immediate play, unaffordable card, wrong-stage/illegal
  target handling, mana/alternative multi-target flow, non-targeted alternative immediate
  resolution, cancel, EndTurn routing, checksum unchanged until apply); `PlayInteraction.HiddenTargetsAndPaging`
  (13 entity targets: 5 visible + 8 hidden, paging/clamping); `PlaySceneSnapshot.MultiTargetEntityCardOffersExplicitPickerTargets`
  (single-mode multi-target card opens ChoosingTarget directly, paging no-op with all targets
  visible, exact target selection/apply); `PlayScenePicker.ModeAndTargetOverlaysRouteHits`
  (snapshot board entity/options capture, HP badges, modal blocker absorbs header clicks,
  stale/wrong-card mode hit ignored, Card route, Cancel route, mode overlay hits, target
  highlight topmost routing, prompt text, deterministic batch rebuild, Greed alternative mode hit,
  no presentation mutation); `PlayScenePicker.HiddenTargetOverlayPagesAndRoutesTargets`
  (hidden-target panel below board row with no board-hit overlap, blocker owns header, visible target
  card centers stay topmost, full enemy/hidden paging, Prev/Next routes, overflow `+8`, route
  target 213, compact fallback board card name/2-digit HP text); `PlayView.RendersPickerOverlayDeterministicallyAndRoutesModeHits`
  (NullDevice GPU view determinism + mode hit routing); `PlayPickerState.ResetsOnRestartAndAppliedAction`
  (GUI viewport picker reset). Existing play-scene/play-view/player/gui tests remain green.
- **Known limits:** picker controls are mouse/touch-only (no keyboard focus/navigation);
  hidden targets use the paged overlay; low-profile mobile touch ergonomics remain unvalidated on
  device (buttons are 24-26 design px high, desktop-scaled).
- **Validation (final post-review tree):** `cmake -DVOYABON_WRITE_STATUS=ON -P cmake/verify-status.cmake`
  and `cmake -P cmake/verify-status.cmake` passed (`STATUS CHECK PASS: 779 GoogleTest cases,
  ctest 70, render2d 50, mobile 8, platform 23, fuzz 19`); `./verify.sh` passed (70/70 ctest,
  docs/CI link check 44 files / 455 relative links / 28 workflow references, status check green);
  `./verify-determinism.sh` passed (cross-build outputs identical; external architecture check
  skipped because `VOYABON_SECOND_CLI_BIN` is unset); `./verify-sanitizers.sh` passed (ASan+UBSan
  and TSan 70/70 each); `./verify-install.sh` passed (install smoke + CPack TGZ); clang-format
  21.1.8 clean for changed/new C++ files (only pre-existing `tests/player_test.cpp` drift outside
  the renamed test line remains); `git diff --check` clean.
- **Status:** Phase 13 P13.1 complete; bounded G-05 play-interaction slice delivered; remaining
  G-05 runtime UI (menus/HUD/settings/deck select) unscheduled; no active phase; platform breadth
  frozen (EV-142).

## EV-154 - Phase 14 G-05 runtime UI: custom runtime UI toolkit, menus, HUD, settings, deck select (2026-12-26)

- **Decision (user):** after the advisory review of locally doable work, the user chose the
  remaining G-05 runtime UI (main menu, in-match HUD, settings, deck select) as a bounded Phase 14
  exception, the **custom runtime UI toolkit** strategy (a game-content widget/layout layer in
  `voyabon-play-scene`/`voyabon-render2d` shared by GUI Play and `voyabon-player`, not a replacement
  for ImGui editor chrome), and all four pieces in one bounded phase. This answers gap-register §5
  question 4 for runtime game UI. Platform breadth stays frozen (EV-142); no other gaps are
  scheduled.
- **Delivered (runtime UI toolkit, headless in `voyabon-play-scene`):** new
  `src/play/include/voyabon/runtime_ui.hpp` / `src/play/src/runtime_ui.cpp` (`voyabon::ui`):
  `UiTheme` (Play-matched palette), `UiInsets`, `UiAlign`, `UiButtonState` (Normal/Selected/
  Disabled), `UiHitTarget` (virtual-pixel rect + widget id/value), `UiLayout::{inset, columns,
  rows}` deterministic design-space layout (640x360 mapped via scale/offset; invalid,
  non-finite, negative-gap, or overflowing inputs return zero-sized rects without throwing), and
  `UiCanvas::{map, panel, surface, bar, label, button}`. `label` wraps or truncates with the
  embedded bitmap font (horizontal/vertical centering; single-line mode replaces ASCII control
  bytes/newlines with spaces so project strings cannot escape their box, shared with the scene's
  single-line card/picker `truncateText`), `bar` clamps fractions
  (NaN draws no fill, +/-inf clamps 0/1), `button` draws themed Normal/Selected/Disabled states
  and emits a hit only when enabled. Non-finite scale/offset or empty/non-finite rectangles are
  ignored (no draw/hit). Presentation-only and SDL-free; deterministic draw items/hits.
- **Delivered (headless runtime UI model, `voyabon-play-scene`):** new
  `src/play/include/voyabon/play_ui.hpp` / `src/play/src/play_ui.cpp`:
  `PlayUiScreen` (`MainMenu`, `DeckSelect`, `Settings`, `Playing`; default `Playing` so existing
  scene callers keep rendering the match/HUD), `PlayUiSettings` (in-memory `render2d::QualityTier`
  default Medium + `showHudHints` default true), `PlayUiState` (screen, `playerDeckId`,
  `opponentDeckId`, `deckPage`, settings), `PlayUiControl` (StartMatch, OpenDeckSelect,
  OpenSettings, Quit, Back, DeckPlayer/DeckOpponent + page prev/next, Menu, NewMatch, MainMenu,
  QualityOption, HintsOption), `PlayUiEffect` (None/StartMatch/Quit), `PlayUiStep`, and helpers
  `initPlayUiState` (seeds/repairs valid deck ids from project+config while preserving valid
  selections, clamps page), `applyPlayUiDecks` (copies base config, applies valid selections to the
  first two deck slots, ignores unknown ids and leaves other slots unchanged), `deckSummaryLabel`/
  `deckOptionLabel` (`<id> (<N> card[s][, sb M])`; empty id renders `(unnamed)`), `deckOptionPageCount`/
  `clampDeckPage`, `routePlayUiControl` (per-screen transitions; stale/wrong-screen controls and
  paging at a bound ignored; StartMatch/NewMatch emit `PlayUiEffect::StartMatch` without changing
  the screen so adapters commit Playing only after match creation succeeds; deckless projects
  reject StartMatch/NewMatch; the model never mutates duel/project state), and `routePlayUiKey`
  (`Escape` cancels picker/returns to MainMenu/quits on MainMenu; `Restart` requests a match and
  picker cancel; screen left for adapter commit).
- **Play scene/screens (`play_scene`):** `PlaySceneSnapshot.decks` captures project deck
  card/sideboard counts in project order; `PlaySceneOptions.ui` carries `PlayUiState`;
  `PlaySceneHitKind::RuntimeUi` + `PlaySceneHitTarget::{uiControl, uiValue}` carry toolkit hits.
  `buildPlayScene`:
  - MainMenu: title/project/selected-decks summary plus Start Match (disabled when the project
    has no decks) / Deck Select / Settings / Quit toolkit buttons.
  - DeckSelect: two columns (Player 1 / Player 2 deck slots), five deck rows per page with
    selected highlight, `< Prev` / `Next >` pager (disabled at bounds), page label, Back, Start
    Match (disabled with no decks); deck labels include card and sideboard counts.
  - Settings: Quality (Low/Medium/High) and HUD hints (On/Off) option rows with selected state,
    presentation-only note, Back.
  - Playing HUD rebuilt on the toolkit: project/version title, tick + Menu button, player panels
    with HP/mana bars and wrapped counts (two-line cap; normal duel counts include all
    hand/deck/played/zone tokens inside the panel),
    turn/priority/stack/outcome status line, End Turn / Pass Priority button (EndTurn hit kind
    preserved), match-over New Match (disabled with no decks) / Main Menu buttons, optional
    control-reminder hint line (`showHudHints`). Hand/board cards/HP badges and the EV-153 picker
    overlays are unchanged; picker blockers remain above HUD hits.
  - Non-Playing screens draw only the background + toolkit screen (`cardsDrawn = 0`); no state
    mutation and deterministic vertex/index batch hashes.
- **Adapters:**
  - GUI: `ViewportState.playUi`; `restart` calls `initPlayUiState` (preserves valid selections)
    and creates the duel from `applyPlayUiDecks`; `reloadProject` follows through `restart`.
    `drawDuelPanel` passes `playUi` to `PlayView::render`, routes `RuntimeUi` hits through
    `routePlayUiControl` (StartMatch -> `restart`, committing the Playing screen only when
    `restart` succeeds; Quit -> return to Design workspace; other transitions update the
    screen; picker cancels), gates EndTurn/picker hits on the Playing screen, and hides ImGui
    End Turn/menu hint when a runtime screen is open. `PlayView::render` applies
    `settings.qualityTier` to `RenderOptions` lighting. Default screen remains Playing so opening
    the Play workspace shows the table/HUD; the HUD Menu button reaches the menu.
  - Player: `render2d_view.cpp` owns `PlayUiState` starting on MainMenu (seeded from config),
    passes it to `PlaySceneOptions` and `RenderOptions::lighting.qualityTier`, and routes
    `RuntimeUi` hits through `routePlayUiControl`. StartMatch/New Match/R create a fresh match
    with `applyPlayUiDecks` through a copied `PlayerState` + `beginMatch` (`duel::createDuel`) and
    commit `uiState.screen = Playing` only on success (failed start logs `state.error` and keeps
    the previous screen), keeping the player read-only over project documents; Quit exits. SDL key
    repeat is ignored so holding Escape cannot quit from the pause menu and holding R does not
    restart repeatedly. Escape/R route through `routePlayUiKey`; Escape cancels an active picker
    or opens MainMenu (quits on MainMenu), R requests a fresh match. Stale hit geometry is cleared
    after any activation and on Escape/R transitions; non-RuntimeUi hits are ignored while a
    non-Playing runtime screen is shown; quit clears hits and stops processing queued input and
    the final frame.
- **Compatibility/boundaries:** no duel, replay, project schema, state JSON, canonical JSON,
  checksum, format version, dependency, or license changes. Runtime UI is presentation-only;
  settings are in-memory (not persisted; G-06 save/profile remains unscheduled), deck select
  covers the first two deck slots, and every actual play/match start still goes through
  `duel::applyAction`/`duel::createDuel` via the existing adapters. ImGui remains the editor UI;
  the toolkit is game-content runtime UI rendered through render2d.
- **Tests (786 GoogleTest cases; ctest still 70):** added
  `RuntimeUiToolkit.LayoutsAndWidgetsRenderDeterministically` (inset/columns/rows including
  zero/tight/negative-gap/infinite-gap/NaN-bounds/NaN-inset/negative-inset cases, canvas mapping
  including NaN-offset rejection, panel/surface/bar clamping including +/-inf and NaN fractions,
  centered/wrapped/height-capped labels, control/newline sanitization, Normal/Selected/Disabled
  button hits, deterministic batch hash, unusable canvas, single-line card/picker newline/control
  sanitization),
  `RuntimeUi.DeckSelectionStateConfigAndLabels` (deck labels/paging/init
  fallback/preservation, apply decks first two slots/fallback/copy),
  `RuntimeUi.MainMenuDeckSelectAndSettingsFlow` (real hit routing through all screens, deck
  selection/paging/page 2 and bound paging ignored, adapter-committed Playing screen, settings
  quality/hints, stale controls ignored, base config untouched, checksum unchanged),
  `RuntimeUi.HudAndMatchOverControlsRouteWithoutMutation` (HUD text/hits, hint toggle
  determinism, wrapped populated zone counts fit/token coverage, Menu route, match-over New
  Match/Main Menu, checksum), `RuntimeUi.PlayerKeyRoutingAndDecklessGuards` (Escape/picker/
  MainMenu/DeckSelect/Settings key routes, Restart request, deckless StartMatch rejection and
  disabled MainMenu/DeckSelect/match-over NewMatch hits/no-decks text), plus
  `PlayView.RendersRuntimeUiScreensDeterministically` (NullDevice GPU frame determinism + hits
  for menu/deck select/settings, High/Low quality-tier lighting propagation) and
  `PlayUiState.RestartUsesSelectedDecksAndPreservesScreen` (GUI restart applies selected decks
  via rules API while preserving screen/settings). Updated EV-153 hit-count assertions for the
  HUD Menu and match-over buttons.
- **Known limits:** runtime UI controls are mouse/touch-only (no keyboard focus/navigation);
  player keyboard shortcuts are Escape/R only (WITHOUT repeat) and Android Back is not mapped yet.
  Settings are session-only, deck select covers two deck slots, and runtime UI screens do not add
  new modal-confirmation or animation systems. Extraction of the GUI/player window event loops for
  end-to-end adapter click/key tests remains future test work; runtime UI has headless model and
  NullDevice render coverage, not a GPU/screenshot run.
- **Validation (final post-review tree):** `cmake -DVOYABON_WRITE_STATUS=ON -P
  cmake/verify-status.cmake` and `cmake -P cmake/verify-status.cmake` passed (`STATUS CHECK PASS:
  786 GoogleTest cases, ctest 70, render2d 50, mobile 8, platform 23, fuzz 19`); `./verify.sh`
  passed (70/70 ctest, docs/CI link check, status check green); `./verify-determinism.sh` passed;
  `./verify-sanitizers.sh` passed (ASan+UBSan and TSan 70/70 each); `./verify-install.sh` passed;
  clang-format 21.1.8 clean for changed/new C++ files; `git diff --check` clean.
- **Status:** Phase 14 complete; G-05 runtime UI delivered (custom runtime UI toolkit + menus/HUD/
  settings/deck select); no active phase; platform breadth frozen (EV-142); other gaps stay
  unscheduled.

## EV-155 - Interactive GUI/player hardware validation on Windows D3D12 (2026-12-27)

- **Context:** EV-152 recorded the Windows D3D12 hardware-GPU renderer smoke/swapchain/offscreen
  benchmark on AMD Radeon(TM) 8050S and left `Linux hardware-GPU Vulkan and interactive
  GUI/player hardware validation` pending. The WSL2 VM exposes only a faux `vgem` DRM node
  (`/dev/dri/card0`/`renderD128`) and llvmpipe software Vulkan, with no native amdgpu or Dozen
  (`dzn`) ICD, so Linux hardware Vulkan cannot be exercised here. The Windows host GPU is
  reachable through WSL interop (`/dev/dxg`, interactive session 1, 2880x1800 physical / 200%
  DPI desktop), so the interactive GUI/player half was validated on the Windows host.
- **Evidence:** built current `5b06fdd` (EV-154) in a scratch copy outside the repo
  (`C:\temp\voyabon-hw-ui`) with MSVC 14.52 (VS 18 Community), Windows x64 Release, `/MT`, Ninja;
  `VOYABON_BUILD_SERVICE/VAULT/GUI/PLAYER=ON`, CLI/tests off, `VOYABON_BUILD_RENDER2D_SDLGPU=ON`,
  offline local dependency sources (including pinned ImGui `5635ee04`) and the pinned libsodium
  1.0.22 MSVC archive. Ran on 2026-12-27:
  - `voyabon-render2d-gpu-smoke.exe --expect-format dxbc`: `gpu.smoke.driver=direct3d12`,
    `gpu.smoke.device=AMD Radeon(TM) 8050S Graphics`, `gpu.smoke.shader_format=dxbc`;
    `gpu.paper.hash=1ebfb3e235f77d94` and all four scene hashes (`b621c2758e44e4f5`,
    `f8896b65925cad75`, `b962336a297a60f5`, `4051430d41dbf325`) match the llvmpipe SPIR-V
    baseline; `gpu.smoke.ok=true`.
  - `voyabon-player.exe projects/cardforge`: rendered the shared runtime UI on hardware; clicked
    MainMenu Settings (Quality High + HUD hints Off), Back, Deck Select (swapped player-1 to
    `fireball-main-2` and player-2 to `fireball-main-1`), Start Match -> Playing HUD (selected
    decks persisted, hint line hidden), played hand `Spark` (player-2 HP 20 -> 18, tick 1),
    played `Sentinel` to the board (HP 3/3), played `Flame Lash` against the explicit enemy
    entity target (Sentinel HP 3 -> 1), Escape -> MainMenu (deck line preserved), R -> restart
    into Playing tick 0 with selected decks/settings preserved, and Escape twice closed the
    window; stderr empty; loaded modules included `DXGI.DLL`, `d3d12.dll`, `D3D12Core.dll`.
  - `voyabon-gui.exe projects/cardforge --play`: opened in the Play workspace on hardware;
    clicked HUD Menu -> MainMenu, Settings, Back, Deck Select, Start Match, Playing and a hand
    `Spark` (tick 1, player-2 HP 18/20, ImGui header reported tick 1 / in progress / turn: player-2); loaded
    `DXGI.DLL`/`d3d12.dll`/`D3D12Core.dll`; closed cleanly; stderr empty.
- **Decision:** record interactive GUI/player hardware validation for the shared runtime UI and
  render2d Play path on Windows D3D12 hardware (AMD Radeon 8050S) and narrow the deferred check
  to `Linux hardware-GPU Vulkan validation`. Do not claim a Linux hardware Vulkan/SPIR-V run, a
  measured interactive/vsync-capped 60 FPS number (windowed frame timing was not captured),
  picker-overlay hardware interaction, other GPUs/drivers, or Android/iOS device validation.
  Update `status.json`/`status.md`, `AIHelper.md`, `2d-renderer.md`, `platforms.md`,
  `known-issues.md`, `engine-design.md`, `roadmap.md`, `gap-register.md`, `mobile.md`,
  `README.md`, `AGENTS.md`, and `llms.txt`. Platform breadth stays frozen (EV-142); no active
  phase.
- **Validation:** `cmake -DVOYABON_WRITE_STATUS=ON -P cmake/verify-status.cmake`,
  `cmake -P cmake/verify-status.cmake`, `cmake -P cmake/verify-docs-links.cmake`, `./verify.sh`,
  and `git diff --check` all green; docs-only change (scratch Windows build lives outside the
  repo at `C:\temp\voyabon-hw-ui`).
- **Status:** interactive GUI/player hardware validation recorded on Windows D3D12 hardware;
  Linux hardware Vulkan validation remains pending; no active phase; platform breadth frozen
  (EV-142).

## EV-156 - Gap-register activation decisions and gap dispositions (2026-12-27)

- **Context:** EV-142/EV-153/EV-154 answered part of the gap-register's activation questions
  (card depth, game UI) and delivered G-02/G-03/G-04/G-05, leaving the remaining product-scope
  questions and per-gap dispositions open. No phase was active and no gap work was scheduled; the
  user answered all remaining decision questions in one product-decision review.
- **Decision - record product decisions; no gap implementation starts without a roadmap phase
  with exit criteria and a new EV entry:**
  - **Social (G-01/G-15): out of scope for now.** Online multiplayer, cross-play, matchmaking,
    replay sharing, and spectator mode stay unscheduled; no netcode architecture is committed.
  - **Meta formats:** G-08 (best-of-3/sideboard, draft/sealed, tournament rules) is in product
    scope but unscheduled; G-14 (deck legality/formats/rotation/set metadata) stays deferred.
  - **Save/load, player profile, meta progression (G-06): next-phase candidate.** Unscheduled,
    flagged for a future roadmap phase.
  - **AI opponent depth (G-09): next-phase candidate.** Unscheduled; the deterministic greedy
    policy remains meanwhile.
  - **Localization (G-07): deferred; plan on activation.** English-only for now; localization is
    expected work when a shipping/localization phase activates.
  - **Phase 8b (runtime, scene, authoring): scheduled as the 1.1 release after v1.0.0.** Includes
    the runtime-dependent G-10 (live hot-reload/tuning loop) and G-11 (runtime profiler/frame
    debugger); implementation has not started. Phase 8a's remaining limits (tier-2
    lightmaps/shadows/post, smaller renderer limits) and the deferred external checks stay as
    recorded; none is scheduled now.
  - **Shipping/distribution:** web export is the only shipping target in scope (G-21 web;
    unscheduled; web backend still undecided because SDL_GPU has no web backend). Console export
    is deferred; G-13 (store/distribution pipeline: Steam/itch/mobile stores, signing,
    achievements, cloud saves) stays deferred; existing platform packages are unchanged.
  - **Privacy (G-20): opt-in only.** Both opt-in telemetry and opt-in crash reporting are in
    product scope; no default collection. Scheduling requires consent/design work in its own
    roadmap phase and EV entry.
  - **Extension model (G-12/G-18): out of scope for now.** Skills/MCP/code mode and the typed API
    remain the extension surface; no plugin API, mod/UGC support, or marketplace.
  - **Assets (G-24): adopt Git LFS** for binary assets (content-addressed store not chosen);
    migration is follow-up work.
  - **Polish:** G-16 (tutorial/onboarding) is in scope and prioritized (unscheduled); G-17
    (accessibility) and G-19 (editor ergonomics) remain deferred.
  - **Trigger-based/unscheduled:** G-22 (Q-08 cross-architecture determinism) and G-23 (Q-20
    code-mode hardening) stay trigger-based; G-25 (consented gameplay dataset pipeline) stays
    unscheduled as a late candidate. All deferred external validation checks stay deferred.
- **Effect:** every gap-register activation question is answered and every gap has a recorded
  disposition. Phase 8b is scheduled for the 1.1 release (not started); G-08/G-16/G-20 and web
  export (G-21) are in scope but unscheduled; G-06/G-09 are next-phase candidates; no gap
  implementation starts without a new roadmap phase with exit criteria and EV entry. No code,
  format, or behavior changes.
- **Docs updated:** `documents/gap-register.md` (decisions for all gaps and answered activation
  questions), `documents/status.json`/`status.md` (latest decision EV-156), `documents/roadmap.md`,
  `documents/known-issues.md`, `documents/2d-renderer.md`, `documents/engine-design.md`,
  `documents/platforms.md`, `documents/blueprint.md`, `documents/ai-context.md`,
  `documents/collaboration.md`, `AIHelper.md`, `AGENTS.md`, `README.md`, `CONTRIBUTING.md`, and
  `llms.txt`.
- **Validation:** `cmake -DVOYABON_WRITE_STATUS=ON -P cmake/verify-status.cmake`,
  `cmake -P cmake/verify-status.cmake`, `cmake -P cmake/verify-docs-links.cmake`, and
  `git diff --check` (docs-only change; no build/test changes).
- **Status:** all gap decisions recorded (EV-156); Phase 8b scheduled for the 1.1 release (not
  started); platform breadth frozen (EV-142) except web export in scope (EV-156); no active phase
  implementation; no gap work scheduled beyond G-10/G-11 in Phase 8b.

## EV-157 - Phase 8b deferred beyond 1.1; Phase 15 G-06 activated; game-content boundary (2026-12-27)

- **Context:** after EV-156, the user reviewed the advisory options. They decided not to move off
  the v1 line yet, deferred Phase 8b (option 1) until all scheduled gaps are done, and chose G-06
  save/load, player profile, meta progression (option 2). They also stated the engine is
  AI-first, human-second and that the bundled game/demo content inside the engine must not be
  edited by the agent; this must be documented prominently for future work.
- **Decision - scope and ordering:**
  - `v1` remains the current line; Phase 8b (runtime/scene/authoring including G-10/G-11) is
    deferred beyond the 1.1 schedule until all scheduled gaps are done (not started; EV-156 had
    scheduled it for 1.1). No 1.1 release is scheduled.
  - Activate a bounded Phase 15 for G-06: save/load, player profile, and meta progression
    (collection/unlocks/campaign) in a new roadmap phase with exit criteria, without changing
    duel rules, state/checksum/replay formats, or project content.
  - Scope: player-local profile/save store outside project documents; optional `campaign.json`
    (format 1) project document validated in `ProjectSession`/schema/package; progression/unlocks/
    collection; runtime UI profile/Continue/Campaign/Collection screens and locked-deck guards;
    player autosave/Continue and `--data-dir`; GUI Play stays profile-less/default; one UI
    autosave slot (named slots API-only); no new dependency; no second project mutation path.
  - **Hard rule - do not edit the bundled game/demo content inside the engine:** `projects/`
    (especially `projects/cardforge/`) is human-owned content; agents must not edit, add, delete,
    rename, regenerate, or reformat it unless the user explicitly requests that exact
    game-content change. Exercise engine behavior with temporary fixture projects in tests.
- **Docs updated:** `documents/roadmap.md` (Phase 8b deferral, Phase 15 activation/exit
  criteria), `documents/gap-register.md`, `documents/known-issues.md`, `documents/engine-design.md`,
  `documents/2d-renderer.md`, `documents/ai-context.md`, `documents/blueprint.md`,
  `documents/collaboration.md`, `documents/platforms.md`, `documents/mobile.md`,
  `documents/service-security.md`, `documents/mcp-conformance.md`, `documents/fuzzing.md`,
  `AGENTS.md`, `AIHelper.md`, `README.md`, `CONTRIBUTING.md`, `llms.txt`,
  `skills/project-conventions/SKILL.md`, and `documents/status.json`/`status.md`.
- **Status:** Phase 8b deferred beyond 1.1 (EV-157); Phase 15 G-06 activated and delivered by
  EV-158.

## EV-158 - Phase 15 G-06: save/load, player profile, campaign/unlocks/collection, runtime UI (2026-12-27)

- **Context:** EV-157 activated G-06 as a bounded phase. EV-156 had left save/profile/meta
  progression as a next-phase candidate; the completed runtime UI (EV-154) and card depth
  (Phase 12) made the player-side persistence/progression layer the next bounded increment.
- **Delivered (engine/project formats):**
  - Optional `campaign.json` format 1 loader/validator (`src/duel/include/voyabon/campaign.hpp`,
    `src/duel/src/campaign.cpp`): bounded/unique safe stage ids, single-line bounded names,
    existing `opponent_deck`/optional `player_deck`, `starting_unlocks` and per-stage `rewards`
    card/deck references validated against the parsed project; duplicate/unknown/malformed inputs
    return structured errors (`unsupported-format-version`, `missing-required-field`,
    `invalid-type`, `invalid-id`, `duplicate-id`, `unknown-card`, `unknown-deck`, `out-of-range`).
  - `ProjectSession` carries `hasCampaign`/`campaignValid`/`campaignErrors`/`campaign` and
    includes `campaignValid` in `valid`; `voyabon check` validate stage reports campaign errors
    and adds campaign detail/info only when present; `package` copies optional `campaign.json`
    and rejects invalid campaigns through session validation.
  - Schema export and adapters: `duel::schema::campaignFile()` added to the project bundle and
    `voyabon schema --kind campaign`/API `schema("campaign")`; CLI usage, MCP
    `get_project_schema` enum/description, service `voyabon://schema/campaign`, GUI schema
    browser, and object-view `schema_kind: "campaign"` updated; `campaign.json` added to the
    service/sealed project-document allow-list (`kSealableFiles`) so sealing/list/read/view/diff/
    history cover it (older readers reject manifests containing it). Campaign validation now
    rejects unsigned out-of-range integers without throwing, bounds unlock/reference errors,
    maps symlink reads to `symlink-not-allowed`, and checks cumulative deck playability at each
    stage (`unplayable-deck`). `ReplayEntry::fromJSON` added in duel for strict save-log validation
    (safe integer parsing). No duel rules, effects, state JSON, checksum, seed, or replay-format
    changes; projects without `campaign.json` keep byte-identical outputs.
- **Delivered (player profile, saves, progression):**
  - New `src/player/include/voyabon/player_profile.hpp` / `src/player/src/player_profile.cpp` in
    `voyabon-player-core` (no new dependency): `PlayerSettings` (format-1 `quality_tier` 0..2 +
    `show_hud_hints`), `PlayerProfile` (format 1: project, player name, settings, selected decks,
    sorted unique `completed_stages`, `matches_played`/`matches_won` with won<=played),
    `resolveUnlocks`, `isDeckPlayable` (deck + all main/sideboard cards unlocked),
    `isStageUnlocked` (completed or all earlier stages completed), `applyMatchOutcome`
    (stats; first-time winning stage completion/reward diff; no double rewards),
    `projectFingerprintHex` (FNV-1a 64 of canonical JSON over name/version/match config/sorted
    cards/sorted decks), `MatchSave` (format 1: slot, project name/version/fingerprint, optional
    `campaign_stage`, config, `DuelState`, state checksum, replay log), and `PlayerStore`
    (per-project `<slug>-<fnv64(projectName)>` key, profile path, save slot paths; missing profile
    defaults; malformed/newer/oversized/wrong-project files return structured errors; slot
    validation; canonical JSON; bounded reads 1/64 MiB; atomic bounded owner-only writes;
    delete/idempotent/no-follow reads).
  - `MatchSave::fromJSON` validates shape/version/slot/project hash syntax, config/state
    consistency, a bounded hex `state_checksum` (<=64 bytes, recomputed with `stateChecksumHex`),
    and a replay log capped at 100,000 entries numbered `1..tickCount` through
    `ReplayEntry::fromJSON` (16 MiB save cap; safe integer/sub-parser error wrapping);
    `captureMatchSave` requires an active unfinished match; `restoreMatchSave` rechecks project
    name/version/fingerprint + `validateDuelConfig`, rejects finished matches (`match-finished`),
    and returns a resumable `PlayerState`; `isMatchSaveLoadable` also validates the campaign stage
    is present and currently unlocked. Saves resume deterministically equal to uninterrupted play.
  - Store hardening: `PlayerStore::open` canonicalizes the data root; profile/save reads/writes
    reject symlinked components below it, enforce reserved-slot rejection (Windows device names),
    and `loadMatch` rejects wrong-project saves like `saveProfile`. `defaultPlayerDataRoot()`
    resolves `<user config>/voyabon/player`; `resolvePlayerDataRoot` rejects data roots equal to
    or inside the project/package tree. Profile fields accept valid core project names/versions
    (bounded raw strings); profiles are structurally validated canonical JSON with no checksum,
    while match-save checksum/fingerprint are FNV-1a 64 integrity checks, not authentication.
  - Campaign `applyMatchOutcome` only completes a currently unlocked first-time stage (stats
    saturate safely and never wrap), so out-of-order/locked/replayed wins cannot grant rewards.
- **Delivered (runtime UI + player adapter):**
  - `play_ui`/`play_scene`: `PlayUiProgress`/`PlayUiStage`/`PlayUiCollectionEntry`,
    `PlayUiScreen::{Campaign, Collection}`, controls `ContinueMatch`, `OpenCampaign`,
    `OpenCollection`, `CampaignStage`, campaign/collection paging, effects
    `{StartCampaignStage, ContinueMatch}`, `PlayUiStep.stageId`, locked-deck helpers/guards, and
    5-stage/8-card page helpers; MainMenu builds Continue/Start/Deck/Campaign/Collection/
    Settings/Quit from progress (empty default keeps the original 4-button menu), DeckSelect
    disables locked decks and labels `[locked]`, Campaign shows completed/available/locked rows
    with rewards and Play/Replay/Locked, Collection shows unlocked/locked cards, Settings notes
    profile persistence; all-locked projects disable/reject Start/NewMatch.
  - `voyabon-player`: `--data-dir PATH` (default per-user config root; roots inside the
    project/package are rejected with a visible notice); loads the project (including optional
    `campaign.json`) and opens `PlayerStore` for the profile/saves; fills progress/collection/
    stages/locked decks/Continue; prompts/notices for start failures; Campaign rows with no
    playable deck are disabled `No Deck`; match-over HUD disables New Match when no deck is
    playable and shows reward notices (also on MainMenu/Campaign); Settings copy states player
    profile persistence vs GUI session-only; persists settings/deck selections via `PlayerStore`;
    starts/saves the `autosave` slot after each action/start; match end applies
    `applyMatchOutcome`, saves profile, and deletes the autosave only after a successful profile
    save (keeps the in-progress autosave + notice on failure); MainMenu Continue is offered only
    when `isMatchSaveLoadable` passes (valid parse/project/campaign-stage unlock) and restores the
    autosave; corrupted profile load disables profile writes for the session; `--smoke` remains
    pure/deterministic; GUI Play compiles/routes the shared screens with default profile-less
    state (profile-only effects ignored).
- **Delivered (hard rule/documentation/tests):**
  - Review hardening: package output roots are canonicalized and symlinked/conflicting outputs
    (including staging/ancestor conflicts) are rejected before deletion/writes; player
    assets/templates/package-layout loading uses symlink-safe contained reads and rejects
    symlinked directories/layout escapes; `campaign.json` is in the sealed/service document set;
    MCP/service/GUI/object-view schema adapters include `campaign`.
  - Hard rule not to edit bundled game/demo content under `projects/` recorded prominently in
    `AGENTS.md`, `AIHelper.md`, `documents/ai-context.md`, `skills/project-conventions/SKILL.md`,
    `documents/engine-design.md`, `documents/known-issues.md`, `README.md`, `CONTRIBUTING.md`, and
    `llms.txt`. No files under `projects/` were changed.
  - Tests (797 GoogleTest cases; ctest 70; fuzz targets 21): new
    `Player.ProfileStorePersistsCanonicalProfileAndValidates`,
    `Player.CampaignDefinitionValidatesAndTracksProgression`,
    `Player.MatchSaveRoundTripResumesDeterministically`,
    `Player.LoaderRejectsSymlinkedProjectAndPackageDirectories`,
    `RuntimeUi.ProfileCampaignCollectionAndLockedDeckScreens`,
    `Package.CopiesCampaignDocumentAndRejectsInvalidCampaign`,
    `Package.RejectsSymlinkedOutputRootWithoutModifyingProject`,
    `SealedProjectLifecycle.CampaignDocumentIsSealedListedReadAndViewed`,
    `AgentCheck.CampaignValidationIsReported`, `Fuzz.CampaignJsonLoader`,
    `Fuzz.PlayerPersistenceJson`; plus schema/MCP/HTTP/Code-workspace/object-view adapter
    assertions. Fixture projects are temporary directories; CardForge is unchanged.
- **Compatibility/boundaries:** no changes to card/deck/duel content, rules, effects, state JSON,
  checksums, replay format/version, project format version, existing deterministic outputs, or
  dependencies/licenses; no bundled game/demo content edits; player profile/save files are local
  user data, not project documents or vault/sealed storage; no second project mutation path.
- **Known limits:** player UI uses one `autosave` slot (named slots API only); collection view is
  read-only (no acquisition/deck-building quantities); campaign is optional and has no editor
  (custom campaign.json documents must meet cumulative deck-playability validation); match-save
  checksum/fingerprint are FNV-1a 64 integrity checks (not authentication) and profiles have no
  checksum; GUI Play does not load a profile/save store; runtime controls remain mouse/touch-only;
  Android Back not mapped; windowed adapter flow is covered via player-core helpers + headless UI
  tests, not an extracted headless window loop.
- **Validation (final post-review tree):** `cmake -DVOYABON_WRITE_STATUS=ON -P
  cmake/verify-status.cmake` and `cmake -P cmake/verify-status.cmake` passed (`STATUS CHECK PASS:
  797 GoogleTest cases, ctest 70, render2d 50, mobile 8, platform 23, fuzz 21`);
  `cmake -P cmake/verify-docs-links.cmake` passed (44 files, 464 relative links, 28 workflow
  references); `python3 .../maintain-aihelper/scripts/check-links.py AIHelper.md` passed
  (174 lines / 3920 words); `./verify.sh` passed (70/70 ctest, docs/status checks green);
  `./verify-determinism.sh` passed (g++ vs clang++ cross-build outputs identical across all
  compared commands; external architecture check skipped because `VOYABON_SECOND_CLI_BIN` is
  unset); ASan+UBSan and TSan builds up to date with `ctest --test-dir build-asan` 70/70 and
  `ctest --test-dir build-tsan` 70/70 green (the `./verify-sanitizers.sh` wrapper was interrupted
  by harness restarts during the ASan test run and completed via the configured build trees);
  `./verify-install.sh` passed (installed CLI/MCP/GUI/player smoke, modern MCP discover, CPack
  TGZ); changed/new C++ lines and new files are clang-format 21.1.8 clean; `git diff --check`
  clean; `git status --short -- projects` and `git diff --name-only -- projects` are empty.
- **Status:** Phase 15 complete; G-06 delivered; Phase 8b deferred beyond the 1.1 schedule
  (EV-157; not started); `v1` remains current; platform breadth frozen (EV-142) except web export
  in scope (EV-156); no other gap scheduled.

## EV-159 - Phase 16 G-22/Q-08 activation: cross-architecture determinism manifest gate (2026-12-27)

- **Context:** EV-156 left G-22 (cross-architecture determinism proof, Q-08) trigger-based ("only
  when a second architecture is available"). The hosted `macos-26` arm64 runner (EV-110) made a
  second architecture available; the user selected Q-08/G-22 (option 2) from the advisory review.
- **Decision - scope:** activate G-22 as bounded Phase 16 with exit criteria in
  [`roadmap.md`](roadmap.md); prove byte-identical deterministic outputs across x86_64 and arm64
  (little-endian) by extending the existing cross-OS manifest gate. Out of scope: big-endian (no
  big-endian target), live service transport (EV-119 exclusion), new outputs/formats, engine/rules
  changes, dependencies, platform breadth, and all other gaps.
- **Delivered (implementation):**
  - `.github/workflows/windows-engine.yml`: new `macos-cross-os` job on `macos-26` (plain
    SHA-256-compatible clone with `core.autocrlf false`, asserts `uname -m` is `arm64`, configures
    `macos-arm64-release`, builds `voyabon-cli`/`voyabon-mcp-server`/`voyabon-gui`, verifies the
    build outputs including `src/gui/Voyabon.app/Contents/MacOS/Voyabon` since `voyabon-gui` is a
    `MACOSX_BUNDLE` on APPLE, runs `tests/cross_os_determinism.cmake` to `cross-os-macos.txt`,
    uploads `cross-os-macos`). The existing `cross-os-determinism` job keeps
    `needs: [linux-cross-os, windows-full]` (Linux x86_64 vs Windows x64); a new independent
    `cross-architecture-determinism` job needs `[linux-cross-os, macos-cross-os]` and compares
    Linux x86_64 vs macOS arm64 with `tests/compare_cross_os_manifests.cmake`. Keeping the two
    comparison jobs separate means a macOS runner failure does not skip the established
    Linux/Windows gate.
  - Comments in `.github/workflows/windows-engine.yml`, `tests/CMakeLists.txt`, and
    `tests/cross_os_determinism.cmake` document the split cross-OS and cross-architecture
    comparison (including the macOS bundle executable path).
  - Docs/status updated: `documents/roadmap.md` (Phase 16 activation/scope/exit criteria,
    gap-register/risk updates), `documents/gap-register.md` (G-22 activated as bounded Phase 16;
    G-23 remains trigger-based), `documents/known-issues.md` (Q-08 status, gate wired pending
    hosted confirmation), `documents/platforms.md` (CI matrix/job table/determinism scope),
    `documents/engine-design.md`, `documents/blueprint.md`, `documents/ai-context.md`,
    `documents/collaboration.md`, `llms.txt`, `README.md`, `CONTRIBUTING.md`, `AGENTS.md`,
    `AIHelper.md`, `documents/status.json`/`status.md` (includes the pending hosted macOS arm64
    confirmation in deferred external checks), and this log. No files under `projects/` were
    touched.
- **Compatibility/boundaries:** no engine source, rules, state/checksum/replay/project formats,
  dependencies/licenses, or bundled game/demo content changed; existing 47-output manifest surface
  is reused unchanged; status/artifact counts unchanged.
- **Validation (local tree, 2026-12-27):** `./verify.sh` passed (70/70 ctest including
  `voyabon-cross-os-manifest`, whose local manifest has 47 outputs; docs/CI link check: 44 files,
  465 relative links, 32 workflow references; canonical status check: 797 GoogleTest cases, ctest
  70, render2d 50, mobile 8, platform 23, fuzz 21); `cmake -P cmake/verify-docs-links.cmake` and
  `cmake -P cmake/verify-status.cmake` passed; `python3
  ~/.agents/skills/maintain-aihelper/scripts/check-links.py AIHelper.md` passed (181 lines / 4077
  words); `.github/workflows/windows-engine.yml` parsed with PyYAML (jobs `macos-cross-os`,
  `cross-os-determinism`, and `cross-architecture-determinism` present; `cross-os-determinism`
  needs `[linux-cross-os, windows-full]`; `cross-architecture-determinism` needs
  `[linux-cross-os, macos-cross-os]`); `git diff --check` clean. The hosted macOS arm64 manifest
  comparison has not run yet (requires pushing the workflow change).
- **Status:** Phase 16 active; the cross-architecture gate is implemented locally and hosted
  confirmation is pending. Cross-architecture identity is not claimed and Q-08 remains pending
  until a hosted `macos-cross-os`/`cross-architecture-determinism` green run is recorded in a
  follow-up EV entry; big-endian remains untested. Phase 8b stays deferred beyond 1.1 (EV-157),
  `v1` remains current, and no other gap work is scheduled.

## EV-160 - Phase 17 G-09 activation: AI opponent depth (2026-12-27)

- **Context:** after the Phase 16 advisory review, the user selected G-09 (AI opponent depth:
  difficulty, personalities, archetypes) from the EV-156 next-phase candidates, authorizing a new
  bounded phase.
- **Decision - scope:** activate G-09 as bounded Phase 17 with exit criteria in
  [`roadmap.md`](roadmap.md): deterministic configurable AI policies in `voyabon-duel`
  (difficulty/personality/archetype), integrated into GUI Play and `voyabon-player` as the seat-1
  AI opponent with runtime Settings controls and optional profile persistence; no changes to
  game rules, state/checksums, replay/project/duel-config formats, dependencies, or bundled
  `projects/` content. Out of scope: new search algorithms beyond bounded lookahead, AI policy in
  `duel.json`/MCP/API schemas, simulation/balance/CLI/MCP policy selection, GUI Play profile
  store, other gaps, and hosted Phase 16 confirmation.
- **Status:** Phase 17 activated; implementation/delivery recorded in EV-161.

## EV-161 - Phase 17 G-09 delivery: deterministic AI opponent depth (2026-12-27)

- **Delivered (implementation):**
  - `voyabon-duel` AI policy module: new `src/duel/include/voyabon/ai.hpp` and
    `src/duel/src/ai.cpp` (added to `src/duel/CMakeLists.txt`) with `AiDifficulty`
    (easy/normal/hard), `AiPersonality` (aggressive/balanced/defensive), `AiArchetype`
    (aggro/midrange/control), `AiPolicy` canonical JSON (`toJSON`/strict `fromJSON` with
    structured errors), names/parsers, and `chooseAiAction()`. `chooseAction()` delegates to
    `chooseAiAction(..., AiPolicy{})` so the default normal/balanced/midrange policy is
    byte-identical to the legacy greedy policy; `DuelRunOptions` adds optional per-seat policies
    to `runDuel()` (existing callers unchanged). Integer weights: archetype base plans (Aggro
    damage 3 + low-cost bonus 2; Control damage 1/heal 2/draw 2/discard 2; Midrange legacy),
    personality adjustments (Aggressive damage +1, self-damage/heal reductions with floors;
    Defensive damage -1, self-damage +1, heal/entity-heal/board values +1); Easy yields when
    `tickCount % 3 == 0` and prefers cheapest positive score; Hard evaluates at most 16
    immediate-score-sorted candidates through `applyAction` with a weighted position evaluation
    and one deterministic legacy-greedy opponent reply, bounded to two plies; seeded tie-break
    preserved.
  - Player/GUI integration: `voyabon-player-core` adds `kHumanSeat`/`kOpponentSeat` and
    `runOpponentAi()` (bounded 4096 actions, `ai-action-limit`, state changes only through
    `applyPlayerAction`). `render2d_view.cpp` auto-runs seat-1 AI after match start, Continue,
    and human actions, accepts Playing input only on seat 0, and persists the policy as optional
    profile `settings.opponent_ai` (profile format 1; omitted at legacy default; validated on
    load). GUI Play auto-runs seat-1 AI in `applyDuelAction()` with
    `PlayUiSettings.opponentAi` (session-only). `PlayUiSettings` adds the policy, Settings screen
    renders AI difficulty/personality/archetype option rows with
    `PlayUiControl::{DifficultyOption, PersonalityOption, ArchetypeOption}`, and
    `routePlayUiControl` validates values; existing settings/profile bytes remain unchanged at
    defaults.
  - Tests: `tests/duel_test.cpp` (policy JSON/validation, default equivalence with legacy action
    and explicit-default `runDuel` plus independent legacy-weight golden choices, personality/
    archetype choice differences, Easy tick/cheapest/response-window rules, Hard lookahead
    avoiding opponent lethal, hard candidate cap/mixed policies, deterministic hard matches);
    `tests/player_test.cpp` (profile `opponent_ai` default/round-trip/normalization/invalid
    errors with preserved subfield context, deterministic `runOpponentAi` until human
    turn/bounds/inactive and proof the supplied policy is used);
    `tests/play_scene_test.cpp` (Settings option rows/hit routing/stale guards and Playing AI
    failure notices); `tests/gui_shell_test.cpp` (GUI Play auto-runs AI, configured Easy yields on
    `tickCount % 3 == 0`, and human actions are rejected when seat 1/missing match is active);
    `tests/fuzz_test.cpp` (profile seed/tokens now include non-default `opponent_ai` policy).
    No new test binaries or fuzz targets; GoogleTest cases 797 -> 805.
  - Docs/status synced: `documents/engine-design.md` §5.4h (+ §5.4f/g/5.4d updates),
    `documents/roadmap.md` Phase 17 + gap-register section, `documents/gap-register.md` G-09
    delivered, `documents/known-issues.md` (P17 limits/status), `documents/status.json` ->
    `documents/status.md` (Phase 17 complete, latest decision EV-161), `AIHelper.md`, `AGENTS.md`,
    `documents/ai-context.md`, `llms.txt`, `README.md`, `CONTRIBUTING.md`, and this log. No files
    under `projects/` were touched.
- **Compatibility/boundaries:** no rule/state/checksum/replay/project/duel-config format,
  dependency, or bundled game/demo content changes. Legacy greedy output, `--smoke`, simulation,
  replay, balance, CLI, and MCP paths are unchanged by default; AI policy is not in match saves or
  project documents. GUI Play remains profile-less/session-only; player profile format stays 1
  with the optional field omitted at default.
- **Validation (local tree, 2026-12-27):** `./verify.sh` passed (70/70 ctest, including new
  tests; docs/CI link check: 44 files, 467 relative links, 32 workflow references; canonical
  status check: 805 GoogleTest cases, ctest 70, render2d 50, mobile 8, platform 23, fuzz 21);
  `./verify-determinism.sh` passed (g++ vs clang++ cross-build outputs identical for all checked
  commands); `./verify-sanitizers.sh` passed after fixing a test-only `EXPECT_STREQ` pointer
  comparison caught by ASan (ASan+UBSan and TSan builds + ctest 70/70 green);
  `./verify-install.sh` passed (installed CLI/MCP/GUI/player smoke, modern MCP discover, CPack
  TGZ); changed/new C++ lines and new files are clang-format 21.1.8 clean; `git diff --check`
  clean; `git status --short -- projects` and `git diff --name-only -- projects` are empty.
  Hosted macOS arm64 cross-architecture manifest confirmation (Phase 16/EV-159) remains
  pending.
- **Status:** Phase 17 complete; G-09 delivered; G-22 remains the only active gap work (Phase 16,
  EV-159; hosted confirmation pending); Phase 8b stays deferred beyond 1.1 (EV-157); `v1` remains
  current; no other gap work is scheduled. Limits: hard lookahead is bounded (top 16 candidates,
  one legacy-greedy reply, no hidden-information/Monte Carlo search); easy mistakes are
  deliberate; simulation/balance/CLI/MCP keep legacy greedy unless using `duel::chooseAiAction`/
  `DuelRunOptions`; GUI Play has no profile store; AI policy is not part of `duel.json`/match
  saves.

## EV-162 - Phase 18 G-08 activation: meta formats (2026-12-28)

- **Context:** after the advisory review of open gaps, the user selected G-08 (meta formats:
  best-of-3, sideboard, draft/sealed, tournament rules) from the in-scope unscheduled gaps,
  authorizing a new bounded phase with roadmap exit criteria and an EV entry.
- **Decision - scope:** activate G-08 as bounded Phase 18 with exit criteria in
  [`roadmap.md`](roadmap.md): deterministic format/deck legality, pre-game sideboard plans,
  best-of-N series, sealed/draft limited pools, limited deck builder, and ordered-pair
  round-robin tournaments in `voyabon-duel`, exposed through the typed API and CLI (plus service
  manifest/dispatch coverage for the new API methods); no changes to duel rules, state/checksums,
  replay/project/duel-config formats, dependencies, schema kinds, or bundled `projects/` content.
  Out of scope: player/GUI sideboard-series or draft/sealed UI, `meta.json`/format persistence,
  new MCP tools, other gaps (G-16/G-20/G-21), Phase 8b, and hosted Phase 16 confirmation.
- **Status:** Phase 18 activated; implementation/delivery recorded in EV-163.

## EV-163 - Phase 18 G-08 delivery: deterministic meta formats (2026-12-28)

- **Delivered (implementation):**
  - `voyabon-duel` meta-format module: new `src/duel/include/voyabon/formats.hpp` and
    `src/duel/src/formats.cpp` (added to `src/duel/CMakeLists.txt`): `FormatRules` canonical JSON
    and strict parser (min/max main deck, combined main+sideboard copy cap, sideboard size, swap
    cap, sorted banned cards), `FormatValidation`/`validateDeckForFormat` structured errors,
    `SideboardSwap`/`SideboardPlan` strict JSON, `applySideboard` (copy-only, order-preserving,
    rules-aware), `runSeries` (odd bestOf 1..9, per-seat per-game sideboard plans validated up
    front, game 0 base seed matching `runDuel`, later games `SplitMix64(fnv1a64("series-game|" +
    base + "|" + game)).next()`, early stop at majority, capped draws with `winnerSeat=-1`),
    `generateSealedPools`/`runDraft` (bounded per-pack sorted card sheet, Fisher-Yates
    `SplitMix64` shuffle seeded `"limited-pack|seed|packIndex"`, integer pick value with smallest
    card-id tie-break, draft pack passing `(seat+1)%seats`), `buildLimitedDeck` (same ranking,
    size/caps/rules validation, sorted entries), and `runTournament` (ordered-pair round-robin
    over 2..16 distinct decks, `"tournament-pair|base|pairIndex"` seeds, match/game standings and
    deterministic ranking/champion).
  - Typed API: new `src/api/src/formats.cpp` (added to `src/api/CMakeLists.txt`) plus
    `src/api/include/voyabon/api.hpp` methods `validateDeckFormat`, `previewSideboard`,
    `runSeries`, `sealedPools`, `draftPools`, `buildLimitedDeck`, `runTournament`, with
    `format.*`/`meta.*` entries in `Client::describe()` (`src/api/src/api.cpp`). Service manifest
    and dispatch (`src/service/src/manifest.cpp`, `src/service/src/dispatch.cpp`) add matching
    read (`format.*`, `meta.sealed`, `meta.draft`, `meta.buildLimitedDeck`) and simulate
    (`meta.series`, `meta.tournament`) handlers so the service covers every API method; no new
    MCP tools.
  - CLI: `src/cli/src/cli_project.cpp`, `cli_internal.hpp`, `cli_common.cpp`, `main.cpp`, and
    `cli_usage.cpp` add `format-check`, `series`, `sealed`, `draft`, and `tournament` commands
    with `--seed` hex/decimal parsing, strict `--format` rules files, and `--sideboards` two-seat
    plan-array files; all commands print JSON and never write project documents.
  - Tests: `tests/duel_test.cpp` adds 7 `Formats.*` cases (rules JSON/validation, sideboard
    parsing/application/rules, series best-of-3/early-stop/sideboard plans/Bo1 `runDuel`
    equivalence/draw bounds, sealed determinism/bounds, draft determinism/bounds, limited deck
    ranking/rules, tournament round-robin/standings/validation); `tests/api_test.cpp` adds
    `ApiClient.MetaFormatsAPI` and manifest assertions; `tests/service_test.cpp` extends the
    existing dispatch test with `format.validateDeck`/`format.sideboardPreview`/all five `meta.*`
    methods. GoogleTest cases 805 -> 813; ctest stays 70; fuzz targets unchanged (21).
  - Docs/status synced: `documents/engine-design.md` §5.4i (+ test list), `documents/roadmap.md`
    Phase 18 + gap-register section, `documents/gap-register.md` G-08 delivered, `documents/
    known-issues.md` P18 limits, `documents/status.json` -> `documents/status.md` (Phase 18
    complete, latest decision EV-163), `AIHelper.md`, `AGENTS.md`, `documents/ai-context.md`,
    `llms.txt`, `README.md`, `CONTRIBUTING.md`, status headers in `platforms.md`/
    `collaboration.md`/`2d-renderer.md`, `service-security.md` scope examples, and this log. No
    files under `projects/` were touched.
- **Review follow-ups:** API manifest params for `meta.series`/`meta.sealed`/`meta.draft`/
  `meta.tournament` now list the actual flat dispatch fields (parity asserted in
  `MetaFormatsAPI`); `SideboardPlan` parse errors retain the failing swap index
  (`context.swap`/`context.field`); non-integer swap quantities return `invalid-type`;
  sealed/draft JSON uses `seed_hash`; default `FormatRules` caps match core upper bounds
  (`maxCopiesPerCard = 2 * kMaxDeckQuantity`, `maxSideboardSwaps = kMaxDeckSize`) with a
  boundary test; `LimitedPool::total()` returns `uint64_t`; series sideboard-plan behavior and
  draft/sealed pack conservation are asserted.
- **Compatibility/boundaries:** no rule/state/checksum/replay/project/duel-config format,
  dependency, schema-kind, or bundled game/demo content changes. `FormatRules` defaults are
  permissive and aligned with core upper bounds (max main/sideboard size, per-zone quantity, swap
  total; default `maxCopiesPerCard` = `2 * kMaxDeckQuantity`, `maxSideboardSwaps` =
  `kMaxDeckSize`; only `minMainDeck=0` is looser than the loader's non-empty main-deck rule); a
  best-of-1 series without sideboards matches `runDuel` seed,
  result, and final checksum; all operations are integer-only deterministic and read-only.
  Limits: headless engine/API/CLI/service only; no player/GUI meta UI, no `meta.json`/format
  persistence, no new MCP tools, draft/sealed use deterministic equal-copy pack sheets rather
  than rarity weighting, tournaments are ordered-pair round-robin with deck-id tie-break.
- **Validation (local tree, 2026-12-28):** `./verify.sh` passed (70/70 ctest, 813 GoogleTest
  cases; docs/CI link check 44 files / 469 relative links / 32 workflow references; canonical
  status check 813 GoogleTest, ctest 70, render2d 50, mobile 8, platform 23, fuzz 21);
  `./verify-determinism.sh` passed (g++ vs clang++ cross-build outputs identical for all checked
  commands); `./verify-install.sh` passed (install, installed CLI/MCP/GUI/player smoke, modern
  MCP discover, CPack TGZ); `./verify-sanitizers.sh` passed (ASan+UBSan and TSan builds + ctest
  70/70); CLI smoke on a temporary `voyabon init` project returned deterministic JSON for
  `format-check`, `series`, `sealed`, `draft`, and `tournament`; new files are clang-format
  21.1.8 clean; `git diff --check` clean; `git status --short -- projects` and
  `git diff --name-only -- projects` are empty. Hosted macOS arm64 cross-architecture manifest
  confirmation (Phase 16/EV-159) remains pending.
- **Status:** Phase 18 complete; G-08 delivered; G-22 remains the only active gap work (Phase 16,
  EV-159; hosted confirmation pending); Phase 8b stays deferred beyond 1.1 (EV-157); `v1` remains
  current; no other gap work is scheduled.

## EV-164 - Fix macOS arm64 test gate: canonical temp roots (2026-12-28)

- **Context:** Phase 16 hosted confirmation was blocked because the hosted `macOS arm64`
  workflow failed at the `Test` step on every commit since EV-158 (`ca19f28`; HEAD run
  `52243066202`): `voyabon-player` (`Player.PackageDirectoryAutoDetection`) and
  `voyabon-package` (`Package.BuildsDeterministicPackageWithManifestAndCopiesAssets`) compared
  raw `/var/folders/...` temporary paths against the `/private/var/folders/...` canonical paths
  returned by `resolveProjectRoot` and `buildPackage` after EV-158 canonicalized package/player
  paths. Earlier macOS runs (EV-154..EV-157 commits) were cancelled jobs, not test failures.
- **Fix:** `tests/player_test.cpp` `freshTempDir` and `tests/package_test.cpp` `uniqueRoot` now
  return `fs::weakly_canonical(root)` with a raw-path fallback, matching the existing
  `tests/service_test_util.hpp` temp-root canonicalization; no library behavior or format
  change.
- **Validation (local tree, 2026-12-28):** reproduced the macOS condition locally via a
  symlinked `TMPDIR` (verified `temp_directory_path()` returns the symlink path);
  `voyabon-player-tests` (17) and `voyabon-package-tests` (5) pass both normally and with the
  symlinked `TMPDIR`; `./verify.sh` passed (70/70 ctest, 813 GoogleTest cases; docs/CI link
  check 44 files / 469 relative links / 32 workflow references; canonical status check 813
  GoogleTest, ctest 70, render2d 50, mobile 8, platform 23, fuzz 21); `git diff --check` clean.
- **Status:** hosted macOS arm64 confirmation still pending; it requires a pushed commit and a
  green hosted `macos-cross-os` + `cross-architecture-determinism` run before Phase 16 can
  close.

## EV-165 - Phase 16 G-22/Q-08 hosted confirmation and closure (2026-12-28)

- **Hosted confirmation:** pushed `43bb3a3` (EV-164: canonicalize macOS temp roots in the player and
  package tests). Hosted CI on `43bb3a3`: `Cross-platform builds` run `52248647259` is green;
  `macos-cross-os` job `161574476634` produced the 47-output manifest and the independent
  `cross-architecture-determinism` job `161577240151` compared Linux x86_64 vs macOS arm64 with
  `CROSS-OS DETERMINISM PASS: 47 outputs identical`. The separate `macOS arm64` run `52248647422`
  is green (full build + 70 ctest + MSL GPU smoke + install/package smoke), confirming the EV-164
  fix. The existing Linux x86_64 vs Windows x64 `cross-os-determinism` job stays independent and
  green. The red `macos-arm64.yml` full-test gate fixed in EV-164 is a separate workflow from the
  `windows-engine.yml` cross-architecture manifest jobs (which do not run ctest); restoring it
  keeps the full macOS release gate green alongside the Phase 16 manifest confirmation.
- **Closure:** bounded Phase 16 (G-22/Q-08) is complete; cross-architecture identity is now
  claimed for little-endian x86_64 vs arm64 across the 47-output deterministic manifest surface.
  Big-endian remains untested (no big-endian target) and live service transport remains excluded
  by EV-119. Phase 16 changed no engine/rules/format/dependency behavior (only the EV-164 test
  temp-root canonicalization); bundled `projects/` content was untouched.
- **Docs/status:** `documents/status.json`/`status.md` mark Phase 16 complete (latest decision
  EV-165) and remove the hosted macOS arm64 confirmation from deferred external checks;
  `AIHelper.md`, `AGENTS.md`, `documents/roadmap.md`, `documents/gap-register.md`,
  `documents/known-issues.md`, `documents/platforms.md`, `documents/engine-design.md`,
  `documents/blueprint.md`, `documents/collaboration.md`, `README.md`, `CONTRIBUTING.md`,
  `documents/ai-context.md`, `llms.txt`, and status headers are synced. No gap work is active or
  scheduled; Phase 8b stays deferred beyond 1.1 (EV-157); `v1` remains the current line.

## EV-166 - Activate bounded Phase 19: G-16 player tutorial/onboarding (2026-12-28)

- **Context:** EV-156 recorded G-16 (player tutorial/onboarding) as in scope and prioritized but
  unscheduled, requiring a roadmap phase with exit criteria and an EV entry. The user selected
  option 1 (activate and deliver G-16) from the post-Phase-18 advisory options.
- **Activation:** bounded Phase 19 `G-16 player tutorial/onboarding`. Goal: a deterministic,
  headless-testable first-match tutorial/onboarding flow in the shared runtime UI
  (`voyabon-play-scene`) used by GUI Play and `voyabon-player`, with a Tutorial screen, first-run
  onboarding hint, guided practice coach, adapter wiring, and optional player profile completion.
- **Scope guardrails:** no files under `projects/` edited; no bundled game/demo content changes;
  no new dependency; no duel rules/state/checksum/replay/project/duel-config format change; no new
  typed API/CLI/MCP command or project document/schema kind; presentation state only, with all
  match actions going through the existing rules API (`duel::createDuel`/`applyAction`); tutorial
  practice uses the selected project decks and current AI policy (no hard-coded card/deck ids).
- **Work items (roadmap Phase 19):** P19.1 tutorial model/screens/onboarding hint and guided
  coach; P19.2 GUI Play + `voyabon-player` adapter wiring and optional profile
  `progression.tutorial_completed`; P19.3 tests and docs/status sync. Exit criteria are recorded
  in `documents/roadmap.md` Phase 19.
- **Status:** Phase 19 active; delivery in EV-167.

## EV-167 - Phase 19 G-16 delivery: player tutorial/onboarding (2026-12-28)

- **Model/screens (`voyabon-play-scene`):** `play_ui.hpp/.cpp` adds `PlayUiScreen::Tutorial`,
  `PlayUiTutorial { page, completed, active, step }`, `PlayUiTutorialStep`
  (`None`/`PlayCard`/`OpponentTurn`/`Finish`), four lesson pages
  (`kTutorialPageCount = 4`, `tutorialPageTitle`/`tutorialPageBody`; copy matches rules: mana
  ceiling from duel config, main-phase card play auto-completes the turn once effects resolve,
  instants/Pass Priority/End Turn, and practice does not change profile stats/unlocks),
  `tutorialCoachText`, state helpers (`beginPlayUiTutorialPractice`,
  `exitPlayUiTutorialPractice`, `finishPlayUiTutorialPractice`, `notePlayUiTutorialCardPlayed`
  and `notePlayUiTutorialEndTurn` -> OpponentTurn, `notePlayUiTutorialHumanTurn` -> Finish),
  controls (`OpenTutorial`, `TutorialNextPage`, `TutorialPrevPage`, `StartTutorialMatch`,
  `FinishTutorial`, `TutorialExit`), and `PlayUiEffect::StartTutorialMatch`. Routing rejects
  stale/wrong-screen controls and deckless tutorial starts, clamps lesson paging, marks
  onboarding complete only on `FinishTutorial`, clears active practice on
  `TutorialExit`/`Menu`/`MainMenu`/`NewMatch`/Escape without completing it, and leaves
  `StartMatch`/`ContinueMatch` clearing active practice. `play_scene.cpp` adds the Tutorial
  screen (lesson panel, page indicator, Back/Prev/Next/Done/Start Practice), the MainMenu
  Tutorial button + compact 8-row spacing + onboarding hint while incomplete, and the Playing
  tutorial coach bar `Tutorial: <coach>` with Exit (notices such as AI failures take precedence;
  the coach bar/Exit is suppressed while a mode/target picker overlay is open so picker modal
  hits never overlap or leak clicks).
- **Adapters:** `src/gui/src/render_panels.cpp` handles `StartTutorialMatch` (restart then
  `beginPlayUiTutorialPractice` on success), `src/gui/src/viewport.cpp` advances coach steps in
  `applyDuelAction` on human PlayCard/EndTurn, moves `OpponentTurn -> Finish` when control returns
  for the human main phase (stack empty and human active; a stack-response priority window stays
  OpponentTurn), completes on match end (session-only) with a `Tutorial complete` notice, and
  `restart` resets an active step to `PlayCard`/clears stale notice while preserving completion.
  `src/player/src/render2d_view.cpp` starts tutorial practice with selected decks through the
  existing `beginMatch` path, skips autosave and `applyMatchOutcome`/stats during tutorial
  practice, completes on match end or Done (persisting `tutorialCompleted`, showing `Tutorial
  complete`, with a `progress not saved` suffix when the profile write fails on either path;
  immediate match-over tutorial start keeps that notice), exits via TutorialExit/Menu/Escape
  without completing, restarts tutorial practice with R, and clears active practice on normal
  matches/Continue. `render_panels` status labels Tutorial.
- **Profile (`voyabon-player-core`):** `PlayerProfile::tutorialCompleted` (default false)
  serializes as optional `progression.tutorial_completed` only when true; `fromJSON` accepts
  omitted/false/true and rejects non-booleans with `invalid-type` field
  `progression.tutorial_completed`; explicit false normalizes to omitted so legacy/default
  profile bytes stay unchanged and profile format stays 1. No profile checksum change.
- **Tests:** `tests/play_scene_test.cpp` adds `RuntimeUi.TutorialScreenAndOnboardingFlow`,
  `RuntimeUi.TutorialPracticeCoachTransitionsAndExit`, and
  `RuntimeUi.TutorialCoachHidesDuringPickerAndLayoutsStayDisjoint` (lesson copy/clamping including
  rules-accurate page text,
  menu button/hint, paging, StartTutorialMatch effect, FinishTutorial/Back/TutorialExit/
  Menu/NewMatch/Escape semantics, deckless guards, coach transitions, deterministic render
  hashes, disjoint MainMenu/Tutorial hit geometry, picker-overlay coach suppression, read-only
  duel checksums) and updates MainMenu hit-count expectations; `tests/player_test.cpp` adds
  `Player.ProfileTutorialCompletionDefaultsAndValidates` and extends profile-store round-trip;
  `tests/gui_shell_test.cpp` adds `PlayUiState.TutorialPracticeAdvancesCoachAndCompletes`
  (auto-turn-end round completion, response-window OpponentTurn retention, completion notice,
  restart step/notice reset); `tests/play_view_test.cpp` updates MainMenu button count and renders
  Tutorial + active practice coach through `PlayView`; `tests/fuzz_test.cpp` seeds
  `tutorialCompleted = true` and adds `tutorial_completed` to the fuzz vocabularies. GoogleTest
  cases 813 -> 818; ctest stays 70; fuzz targets unchanged (21).
- **Docs/status synced:** `documents/engine-design.md` §5.4j (plus §5.4g profile field),
  `documents/2d-renderer.md` §18, `documents/roadmap.md` Phase 19, `documents/gap-register.md`
  G-16 delivered, `documents/known-issues.md` P19 limits, `documents/status.json` ->
  `documents/status.md` (Phase 19 complete, latest decision EV-167), `AIHelper.md`, `AGENTS.md`,
  `README.md`, `llms.txt`, `documents/ai-context.md`, `documents/platforms.md`,
  `documents/collaboration.md`, `CONTRIBUTING.md`, and this log (blueprint verified unchanged).
  No files under `projects/` were touched.
- **Compatibility/boundaries:** no dependency, project/schema, duel state/checksum/rules, replay,
  or duel-config changes; no bundled content edits; tutorial state lives only in presentation
  model/profile; practice never autosaves or changes match stats. Limits: generic English copy
  (no per-project tutorial authoring/DSL/`tutorial.json`/rewards), selected decks + current AI
  policy, session-only GUI Play completion, mouse/touch-only controls; G-07/G-17 remain deferred.
- **Review follow-ups:** code, data-format, renderer/UI, and docs-sync reviews found no blocking
  issues; applied follow-ups: response-window guard so `OpponentTurn -> Finish` only on the human
  main phase (stack empty, human active, covered by `PlayUiState.TutorialPracticeAdvancesCoachAndCompletes`),
  Done-path `progress not saved` notice on profile write failure, immediate match-over tutorial
  start notice preservation, GUI completion notice + `restart` notice clearing, `NewMatch`
  clears active practice, coach bar/Exit suppressed while a picker overlay is open (covered by
  `RuntimeUi.TutorialCoachHidesDuringPickerAndLayoutsStayDisjoint`), lesson copy aligned with
  actual rules (mana ceiling from config, main-phase card play auto-completes turn, practice does
  not change profile stats/unlocks), explicit test counts/step names, and fuzz vocab coverage for
  `tutorial_completed`.
- **Validation (local tree, 2026-12-28):** targeted `ctest -R` play-scene/player/gui-shell/
  gui-play-view/fuzz passed; `./verify.sh` passed (70/70 ctest, 818 GoogleTest cases;
  docs/CI link check 44 files / 471 relative links / 32 workflow references; canonical status
  check 818 GoogleTest, ctest 70, render2d 50, mobile 8, platform 23, fuzz 21); changed C++
  files formatted with clang-format 21.1.8; `git diff --check` clean; no files under `projects/`
  changed (future hosted runs not run for this local change).
- **Status:** Phase 19 complete; G-16 delivered; no gap work is active or scheduled; Phase 8b
  remains deferred beyond 1.1 (EV-157); `v1` remains current.

## EV-168 - Phase 20 G-24 activation: Git LFS asset storage migration (2026-12-28)

- **Context:** EV-156 decided G-24 (adopt Git LFS for binary assets; content-addressed store not
  chosen) and recorded migration as follow-up work. The user selected option 2 (G-24 Git LFS
  migration) from the post-Phase-19 advisory options.
- **Activation:** bounded Phase 20 `G-24 asset storage: Git LFS migration`. Goal: track binary
  media assets (images/audio/fonts) in Git LFS with forward-only conversion of current tracked
  binaries, CI/local fetch support, and a portable pointer/rule gate, without rewriting published
  history or touching bundled game/demo content.
- **Scope guardrails:** no full history rewrite (no force push; historical blobs stay in Git
  history), no linked dependency/library or project/schema/replay/duel format or API changes, no
  files under `projects/` edited; compiled render2d shader artifacts stay in plain Git because
  they are tiny generated hash-pinned build inputs; no content-addressed store.
- **Work items (roadmap Phase 20):** P20.1 `.gitattributes` LFS rules and forward conversion of
  the nine tracked PNGs; P20.2 CI checkout LFS fetch and portable `cmake/verify-lfs.cmake`
  ctest/gate; P20.3 docs/status sync and validation. Exit criteria are recorded in
  `documents/roadmap.md` Phase 20.
- **Status:** Phase 20 active; delivery in EV-169.

## EV-169 - Phase 20 G-24 delivery: Git LFS asset storage migration (2026-12-28)

- **Attributes/migration:** `.gitattributes` adds `filter=lfs diff=lfs merge=lfs -text` rules
  for binary media extensions (`png`, `jpg`, `jpeg`, `gif`, `webp`, `bmp`, `tga`, `psd`, audio
  `wav`/`ogg`/`mp3`/`flac`, fonts `ttf`/`otf`/`woff`/`woff2`); SVG stays plain text and compiled
  shader artifacts (`src/render2d/shaders/compiled/**`) stay plain Git (tiny generated
  hash-pinned build inputs that must check out byte-for-byte without Git LFS; if LFS-tracked,
  source archives would return pointers that break the shader hash check). Git LFS 3.8.1 (official Linux release, SHA256 e72cf723... verified against the
  release `sha256sums.asc`) was installed locally in `~/.local/bin`; `git lfs install --local`
  configured the clone. The nine tracked PNGs (`documents/images/*.png` and
  `packaging/linux/org.voyabon.Voyabon.png`) were converted in the index with
  `git add --renormalize` (LFS pointer entries with `oid sha256`/`size`; `.git/lfs/objects`
  stores the content; working-tree files remain real PNGs via smudge). Forward-only: no history
  rewrite/force push; 34 historical binary blobs (~265 KB, includes logo/shaders) remain in Git
  history. `git lfs ls-files` lists the nine PNGs; `git check-attr` shows `filter: lfs` for PNGs
  and `unspecified` for compiled shaders/SVG. No content-addressed store, no `THIRD_PARTY_NOTICES`
  /license change (Git LFS is a contributor/CI tool, not linked or redistributed).
- **CI/gate:** All five workflows (14 checkout steps across `linux-manylinux.yml` (2),
  `linux-quality.yml`, `linux-steamrt4.yml`, `macos-arm64.yml`, `windows-engine.yml` (9)) run
  `git lfs version`, `git lfs install --local`, and `git lfs pull` after the plain clone/checkout
  (bash and pwsh variants). Git LFS 2.12+ is required for this SHA-256 repository (local tool
  verified: 3.8.1; SHA-256 repository support entered Git LFS 2.12.0). New portable
  `cmake/verify-lfs.cmake` needs no git/git-lfs inside containers/source copies (Git archives
  with unresolved pointers fail the pointer check by design) and parses non-comment
  `.gitattributes` rules in an order/whitespace-insensitive way; it requires the 16 approved
  media LFS rules (`filter=lfs diff=lfs merge=lfs -text`), rejects any other filter/LFS rule
  (including global/compiled-shader patterns), filter overrides, nested media/filter
  `.gitattributes` overrides, and requires the compiled-shader
  `src/render2d/shaders/compiled/** -text` rule; it scans root files, hidden/regular top-level
  directories (excluding build/VCS output) for media files vs
  `version https://git-lfs.github.com/spec/v1` pointer files, rejects compiled-shader pointer
  artifacts, checks all nine required PNGs exist, and when a Git worktree/git are present also
  rejects tracked media stored as plain Git index blobs. `.gitattributes` itself is pinned LF.
  Registered as ctest `voyabon-lfs-assets` in `tests/CMakeLists.txt` (ctest 70 -> 71; GoogleTest
  stays 818; fuzz targets stay 21); `cmake/verify-status.cmake` comment updated to 71 tests.
- **Docs/status synced:** `.gitattributes`, `README.md` quick start (`git-lfs` package, Git LFS
  2.12+ requirement, `git lfs install`/`--local`/`pull`, `verify-lfs` command),
  `CONTRIBUTING.md`, `documents/platforms.md`, `documents/engine-design.md` §10.3,
  `documents/roadmap.md` Phase 20, `documents/gap-register.md` G-24 delivered,
  `documents/known-issues.md` P20 limits, `documents/status.json` -> `documents/status.md`
  (Phase 20 complete, latest decision EV-169, ctest 71), `AIHelper.md`, `AGENTS.md`, `llms.txt`,
  `documents/ai-context.md`, `documents/collaboration.md`, `skills/project-conventions/SKILL.md`,
  `skills/project-conventions/references/gates.md`, and this log. No files under `projects/`
  were touched.
- **Review follow-ups:** code review, docs-sync audit, and platform-release review found no
  blocker; applied: explicit `git lfs version` in every CI checkout plus documented/cited Git
  LFS 2.12+ SHA-256 minimum (Git LFS 2.12.0 added SHA-256 repositories, changelog #4186) and
  reconciled the 3.x wording; hardened `verify-lfs.cmake` parsing/allowlist, now requires the
  compiled-shader `src/render2d/shaders/compiled/** -text` rule to be present, rejects nested
  media/filter overrides, scans hidden/root top-level directories, checks all nine assets, and
  (when `.git`/git are available) rejects tracked media stored as plain Git index blobs while
  still working without git; added `.gitattributes text eol=lf`; staged the new script;
  standardized setup wording (`git lfs install` once per machine or `--local` per clone, then
  `git lfs pull`); corrected the stale 70-test comment in `verify-status.cmake`; updated
  engine-design/2d-renderer/AIHelper/gap-register/skills/project-conventions/collaboration docs
  and the roadmap/source-archive wording; `verify-install.sh`, `verify-steamrt4.sh`, and
  `verify-manylinux.sh` now run `cmake -P cmake/verify-lfs.cmake`, and manylinux package
  checks require the doc PNG and app icon. Negative fixtures (unresolved pointer, global LFS
  rule, media filter override, nested media/filter `.gitattributes`, missing compiled-shader
  rule, hidden-dir pointer, plain-Git index media) all failed as expected; healthy tree and
  `.git`-less source copy passed.
- **Validation (local tree, 2026-12-28):** `git lfs ls-files` lists 9 PNGs; working-tree PNGs
  remain valid PNG data; `git check-attr` confirms LFS attributes on PNGs and plain-Git on
  compiled shaders/SVG; `cmake -P cmake/verify-lfs.cmake` passed (9 real media assets, 0 pointer
  files, 16 extension rules and plain-Git compiled shaders); `git lfs fsck` clean; `./verify.sh`
  passed (71/71 ctest including `voyabon-lfs-assets`, 818 GoogleTest cases; docs/CI link check
  44 files / 471 relative links / 32 workflow references; canonical status check 818 GoogleTest,
  ctest 71, render2d 50, mobile 8, platform 23, fuzz 21); `./verify-install.sh` passed (installed
  doc PNG/icon and CPack TGZ smoke green, including the added `cmake -P cmake/verify-lfs.cmake`
  step); a `.git`-less source copy passed `cmake -DVOYABON_SOURCE_DIR=<copy> -P
  cmake/verify-lfs.cmake`; negative fixtures (unresolved pointer, global LFS rule, media filter
  override, nested media/filter `.gitattributes`, missing compiled-shader rule, hidden-dir
  pointer, plain-Git index media) failed as expected; `git diff --check` and `git diff
  --cached --check` clean; no files under `projects/` changed; `verify-manylinux.sh`/
  `verify-steamrt4.sh` gained the check but container gates were not rerun; hosted workflows and
  fork-PR LFS fetch were not validated for this local change.
- **Status:** Phase 20 complete; G-24 delivered; no gap work is active or scheduled; Phase 8b
  remains deferred beyond 1.1 (EV-157); `v1` remains current.

## EV-170 - Phase 8b activation: runtime, scene, and authoring (2026-12-31)

- **Context:** after all scheduled gaps through Phase 20 were delivered (EV-157 had deferred
  Phase 8b until then), the advisory review listed Phase 8b as the remaining major unbuilt engine
  layer. The user selected option 1 (activate Phase 8b) from that review.
- **Decision - scope:** activate Phase 8b "runtime, scene, and authoring" (including the
  runtime-dependent gaps G-10 live hot-reload/tuning loop and G-11 runtime profiler/frame
  debugger) with fixed exit criteria and milestones M8b.0-M8b.5 in [`roadmap.md`](roadmap.md).
  Goal: a deterministic, headless-first 2D scene/runtime/authoring tier on Phase 8a: entity/
  component scenes, transform hierarchy, prefabs, fixed-step runtime, input actions, fixed-point
  2D collision/physics, audio, animation, particles, tilemaps, typed scene/prefab/2D-asset
  documents, GUI authoring/play-in-editor, a standalone runtime player, and G-10/G-11.
- **Locked decisions:** a new SDL-free headless `voyabon-runtime` library owns deterministic
  runtime state; `voyabon-render2d` stays presentation-only (read-only snapshots/`DrawList`); Dear
  ImGui stays the editor UI and the Phase 14 runtime UI toolkit stays game-content UI. No floats
  in scene/runtime gameplay state (integer/fixed-point, seeded SplitMix64 RNG, fixed-step ticks;
  floats only in presentation/interpolation/editor/timing); identical content/seed/inputs yield
  identical state checksums and tick-batching invariance. One typed-API mutation path for new
  canonical plaintext JSON format-1 documents under `scenes/`, `prefabs/`, `sprites/`, `atlases/`,
  and `animations/` (schema, ETags, atomic writes, reference guards, package/sealed support,
  CLI/MCP/service/GUI adapters); existing project/card/deck/template/asset/campaign/replay/duel
  formats and deterministic outputs stay unchanged. No new dependency is scheduled (reuse pinned
  SDL3 3.4.22 input/GPU/audio behind engine boundaries; deterministic 2D physics and audio command
  boundary in-project); any new dependency still needs pinned URL + SHA256 and license/notice
  updates. No bundled `projects/` edits (EV-157 hard rule); platform breadth stays frozen
  (EV-142), no web/console target, and EV-139 mobile validation stays deferred.
- **Work items:** M8b.0 headless scene model + fixed-step runtime; M8b.1 runtime systems + 2D
  asset documents; M8b.2 typed API + authoring/editor + play-in-editor; M8b.3 standalone runtime
  player + packaging; M8b.4 G-10/G-11; M8b.5 validation/docs. Out of scope: changes to existing
  formats, a plugin/scripting runtime, multiplayer/networking, stores, web/console,
  localization, accessibility, telemetry, dataset pipeline, tier-2 renderer work, remaining
  mobile validation, 3D, real-time collaboration, and new platform scope.
- **Docs updated:** `documents/roadmap.md` (Phase 8 heading/status, Phase 8b active section with
  locked decisions, milestones M8b.0-M8b.5, non-scope, fixed exit criteria, gap/risk rows),
  `documents/2d-renderer.md` (status, sections 1/4.2/5.4/10/11/14, new section 19),
  `documents/gap-register.md` (Phase 8b active; G-10/G-11 active under Phase 8b; other gaps
  remain unscheduled), `documents/status.json` -> `documents/status.md` (Phase 8b active, latest
  decision EV-170), `AIHelper.md`, `AGENTS.md`, `README.md`, `CONTRIBUTING.md`, `llms.txt`,
  `documents/ai-context.md`, `documents/blueprint.md`, `documents/collaboration.md`,
  `documents/platforms.md`, `documents/engine-design.md`, `documents/known-issues.md`, and this
  log. No files under `projects/` were touched.
- **Validation:** `cmake -DVOYABON_WRITE_STATUS=ON -P cmake/verify-status.cmake`,
  `cmake -P cmake/verify-status.cmake`, `cmake -P cmake/verify-docs-links.cmake`,
  `cmake -P cmake/verify-lfs.cmake`, targeted grep for stale "deferred" Phase 8b claims,
  `git diff --check`, and `./verify.sh` (71/71 ctest including `voyabon-lfs-assets`, 818
  GoogleTest cases; docs/CI link check 44 files / 452 relative links / 32 workflow references;
  canonical status check 818 GoogleTest, ctest 71, render2d 50, mobile 8, platform 23, fuzz 21;
  docs/status-only change; no code, build, or test changes; no `projects/` files changed).
- **Status:** Phase 8b active (EV-170); implementation not started, M8b.0 next; G-10/G-11 active
  as Phase 8b work items; no other gap work is active or scheduled; `v1` remains current.

## EV-171 - Phase 8b/M8b.0 research phase (2026-12-31)

- **Context:** the user asked for a thorough research phase before developing M8b.0, then
  expanded the request to cover the whole Phase 8b scope (including physics), papers on game
  engines/mechanisms and new methods not commonly implemented by major engines, relevant GitHub
  projects with license study, AI-first bidirectional creator/AI/engine communication, and token
  consumption optimization. SearXNG and the built-in search tool were both used.
- **Decision - research only, no implementation:** record the research findings, designs,
  recommendations, open decisions, licenses, and sources in two new documents and keep Phase 8b
  implementation not started:
  - [`2d-runtime.md`](2d-runtime.md) - Phase 8b plan/research: in-tree anchors; external project
    and license survey (deterministic physics/fixed-point, ECS/scenes, tilemaps, atlas/audio/
    profiler tools); M8b.0 recommendations (core `Fixed` Q16.16 + decimal-string canonical JSON,
    turns rotation + deterministic trig, sparse-set typed components with ascending-EntityId
    iteration and non-recycled IDs, scene/prefab format 1 with single-root non-nested prefabs and
    overriding existing fields via stable prefab entity id + JSON-Pointer-like path, 60 Hz tick +
    integer rational adapter accumulator, programmatic input ActionMap in M8b.0, read-only
    SceneSnapshot + separate render2d bridge, headless tests); later M8b.1-M8b.5 research
    (deterministic 2D collision/physics, sprite/atlas/animation + deterministic packing, Tiled/
    LDtk tilemap format insights, CPU deterministic particles, SDL3 audio boundary/decoders,
    authoring/play-in-editor, standalone runtime, G-10 validate-at-tick-boundary reload,
    G-11 profiler/frame debugger); papers and novel/differentiating method candidates.
  - [`ai-first-research.md`](ai-first-research.md) - current teaching-surface audit with measured
    byte/token estimates; research on intent/mixed-initiative/clarification/back-briefing and
    game AI/PCG/mechanics papers; proposed creator-AI-engine bidirectional protocol (Intent
    Brief/Back-Briefing/clarification policy/change proposal, session-local vs persisted);
    token-efficiency design (measure in evals, lazy tools/schemas, projection/pagination,
    summary-first + patch APIs, compact agent-facing JSON, skill/doc budgets, code mode,
    caching/context practices, compact actionable errors) and proposed M8b.2 API implications;
    novel AI-first method candidates and open decisions.
- **Licenses/reuse stance:** license facts were checked for surveyed repositories and recorded in
  `2d-runtime.md` §3. All external projects are reference-only for design study; no code is copied
  and no dependency is added. Restrictive/no-standard/no-license sources (e.g., ALICE-Physics
  proprietary, Spine Runtimes custom license, Tiled GPL app vs BSD-2 libtiled, no-license
  input_lib, unspecified-license repos) are not reusable; any future adoption requires the pinned
  URL + SHA256 `URL_HASH` + license/notice process and an EV.
- **Novel/differentiating candidates recorded:** deterministic fixed-point runtime with
  verifiable state hashes and deterministic simulation testing; verifier-in-the-loop mechanic/
  scene synthesis (CEGIS-style with closed DSL + deterministic checker); Intent Brief +
  Back-Briefing + clarification policy as an engine protocol; token-efficient semantic authoring
  APIs; trace-to-test synthesis/time-travel debugging; persona-based playtesting + deterministic
  surrogate balance search; deterministic constraint-based scene/tilemap generation; fixed-point
  XPBD exploration. All are candidates requiring approval/EV scope, not scheduled work.
- **Open decisions for approval:** Q16.16 vs other fixed-point precision/decimal-string JSON;
  turns rotation/trig; sparse-set vs archetype ECS; scene/prefab format 1 (non-nested prefabs v1,
  override paths); minimal `quad` + snapshot bridge split; programmatic-only input map in M8b.0;
  tilemap/tileset document paths; audio decoder dependency; standalone runtime executable naming;
  running-match tuning semantics for G-10; AI communication/token-efficiency priorities and
  whether any intent artifact persists in a project.
- **EV-170 docs-sync audit follow-ups applied:** known-issues stale "no gap work active" wording
  and update list; blueprint timestamp; 2d-renderer section 19 cross-reference; engine-design
  milestone range and object-editor note; roadmap missing EV-170; known-issues verification-date
  clarification; AIHelper wording; gap-register general-physics exclusion qualification.
- **Docs added/updated:** new `documents/2d-runtime.md` and `documents/ai-first-research.md`;
  updated `documents/roadmap.md`, `documents/2d-renderer.md`, `documents/engine-design.md`,
  `documents/gap-register.md`, `documents/known-issues.md`, `documents/ai-context.md`,
  `documents/status.json` -> `documents/status.md` (latest decision EV-171, M8b.0 research
  recorded, implementation not started), `AIHelper.md`, `AGENTS.md`, `README.md`, `llms.txt`,
  `documents/blueprint.md` (execution-note timestamp), and this log. No files under `projects/`
  were touched.
- **Validation:** `cmake -DVOYABON_WRITE_STATUS=ON -P cmake/verify-status.cmake`,
  `cmake -P cmake/verify-status.cmake` (818 GoogleTest cases, ctest 71, render2d 50, mobile 8,
  platform 23, fuzz 21), `cmake -P cmake/verify-docs-links.cmake` (46 files, 496 relative links,
  32 workflow references), `cmake -P cmake/verify-lfs.cmake`, `git diff --check`, and
  `./verify.sh` (71/71 ctest, 818 GoogleTest cases; docs/status-only change; no code, build, or
  test changes; no `projects/` changes).
- **Status:** Phase 8b active (EV-170); M8b.0/Phase 8b research complete (EV-171), not
  implemented; recommendations await user approval before M8b.0 coding; no other gap work is
  active or scheduled; `v1` remains current.

## EV-172 - M8b.0 approval and delivery: headless runtime/scene core (2026-12-31, Phase 8b)

- **Decision/approval:** the user instructed "lets do m8b.0", approving the six M8b.0
  recommendations recorded in EV-171/`2d-runtime.md` §4.10: Q16.16 `core::Fixed` runtime state
  with decimal-string canonical JSON; turns rotation with deterministic integer trig; sparse-set
  typed component pools with ascending-`EntityId` queries and non-recycled IDs; scene/prefab
  format 1 with single-root non-nested prefabs and JSON-Pointer-like overrides into existing
  fields; minimal `quad` component + separate snapshot bridge target split; programmatic-only
  input action maps in M8b.0. No new dependency, platform scope, or gap was added.
- **Delivered code:** new `src/runtime/` with SDL-free `voyabon-runtime` (links `voyabon-core`
  only: `entity.cpp`, `fixed_math.cpp`, `input.cpp`, `runtime.cpp`, `scene_document.cpp`,
  `transform.cpp`) and separate SDL-free `voyabon-runtime-render2d` (`render2d_bridge.cpp`);
  public headers under `src/runtime/include/voyabon/runtime/`
  (`fixed_math.hpp`, `transform.hpp`, `entity.hpp`, `input.hpp`, `scene_document.hpp`,
  `snapshot.hpp`, `runtime.hpp`, `render2d_bridge.hpp`). `core::SplitMix64` gained a read-only
  `state()` accessor for checksums. Root `CMakeLists.txt` adds `src/runtime`; tests add
  `voyabon-runtime-tests`/ctest `voyabon-runtime` (31 GoogleTest cases) and link
  `voyabon-runtime` into `voyabon-fuzz-tests` for a new deterministic
  `Fuzz.RuntimeSceneAndPrefabDocuments` target (fuzz targets 21 -> 22). `tests/fixed_point_test.cpp`
  gained a rounding/round-trip test. Budgets updated: ctest 71 -> 72, GoogleTest 818 -> 851,
  fuzz 21 -> 22; render2d/mobile/platform unchanged.
- **Implemented behavior:**
  - **Numeric/trig:** Q16.16 `core::Fixed` decimal-string JSON fields (JSON floats rejected);
    `core::Fixed::toString` now rounds 4 fractional digits half away from zero (canonical decimals
    round-trip without drift; unique max backing stays parseable) rather than truncating; rotation
    in normalized `[0,1)` turns; committed 257-entry quarter-wave sine table with integer
    interpolation (exact quarter/period values; 45°/30°/60° pinned); checked arithmetic returns
    structured `runtime-overflow`; authored/runtime coordinates bound ±1024 (sizes `(0,1024]`).
  - **World/hierarchy:** monotonic non-recycled `EntityId` (first ID 1, 4,096 alive cap, 65,536
    ID ceiling), stable entity keys (max 129 bytes covering `instanceId/entityId`), typed
    sparse-set `transform`/`quad` pools, ascending-ID query contract, single-parent hierarchy
    (max depth 64) with cycle/self/missing-parent rejection, sorted children, despawn clearing
    children's parent links, rotation normalized on set, `Mat2x3Fixed` parent×local composition
    (no shear) resolved by deterministic iterative root/child DFS with dirty-cache invalidation.
  - **Scene/prefab format 1:** canonical JSON dump sorts entities/instances by id and overrides
    by `(entity, path)`, 2-space indent + trailing newline, omits default quad fields and
    optional/name-equal-to-id fields (empty entity name canonicalizes as omitted/id), always emits
    transform position/rotation/scale, canonicalizes override values to their typed canonical form,
    and classifies huge unsigned integers as `out-of-range`; strict
    unknown top-level/entity/component/field rejection; closed components `transform`/`quad`;
    structured validation codes (`missing-required-field`, `invalid-type`,
    `unsupported-format-version`, `invalid-id`, `duplicate-id`, `unknown-prefab`,
    `unknown-component`, `unknown-override-target`, `invalid-override-path`,
    `duplicate-override`, `parent-cycle`, `unsupported-nested-prefab`, `out-of-range`,
    `invalid-value`, plus `unknown-field`, `unknown-parent`, `unknown-entity`). Bounds: 4,096
    entities/doc, 1,024 instances/scene, 4,096 overrides/instance, depth 64, 64-char safe ids,
    256-byte UTF-8 single-line names, 4,096 expanded entities, expanded depth 64; scene
    entity/instance ids share a namespace. Prefabs are single-root/non-nested
    (`prefab_instances` rejected with `unsupported-nested-prefab`). Prefab lookup is a callback:
    each referenced prefab is resolved once per call, validated as a prefab model once, and
    cached for reference checks + expansion; reference validation covers unknown prefab/target
    and missing-component override paths with stable numeric document-path error context. The
    expanded entity cap is checked cumulatively before materializing entities/overrides so many
    instances of a large prefab reject early. Parse-phase type/structure errors short-circuit
    model-level cross-field validation for that parse (documented; deterministic batch).
    Expansion order is scene entities sorted by id, then instances sorted by id with each
    prefab's entities sorted by id; keys are document id or `instanceId/entityId`; overrides
    apply only to existing component fields in canonical `(entity, path)` order without mutating
    the prefab document.
  - **Input:** programmatic `ActionMap`/`InputFrame`/`ActionState` only (no project document);
    device kind/index/code controls; 0/1 buttons and normalized `[-1,1]` axes; safe-id action
    names; 64 actions, 16 bindings/action; deadzone `[0,1)`; signed binding scale non-zero in
    `[-8,8]`; optional per-binding deadzone override; canonically sorted bindings; digital =
    any scaled binding positive; axis = per-binding deadzone/rescale × signed scale, summed and
    clamped to `[-1,1]`; previous/current values with `pressed`/`released`/`held` edges.
  - **Runtime/step/checksum:** 60 Hz tick; order input/action state -> tick advance -> transform
    resolve if dirty; failed ticks (tick/transform overflow) roll back action/tick state
    atomically; `step`/`advance` batching invariance; seeded SplitMix64 with explicit
    `nextRandomU64/U32`; FNV-1a 64 `stateChecksum()` over logic/schema version, initial seed,
    current RNG state, tick count, entity-ID allocator (`nextEntityId`), canonical action-map
    definitions, alive entities/keys/parents/components, and action state (transform
    cache/presentation alpha excluded); `FixedStepAccumulator` integer rational adapter
    (`elapsedNs * 60`, 1e9 units/tick), default 4 steps/frame clamp dropping excess backlog while
    keeping fractional Q16.16 alpha.
  - **Snapshot/bridge:** read-only `SceneSnapshot` (tick, presentation alpha, ascending-ID
    drawable items with fixed-point world matrix, local rotation turns, key, quad data) never
    changes state/checksum; `voyabon-runtime-render2d::buildDrawList` clears/sets camera,
    converts fixed->float only there, maps unrotated quads to `render2d::QuadDraw` (negative
    scale normalized, zero scale skipped), and documents/skips rotated world transforms in
    M8b.0 (locked limitation test; rotation stays in the snapshot).
- **Tests:** 31 cases in `tests/runtime_test.cpp` cover fixed trig/rounding/overflow, stable
  IDs/despawn/queries/caps/keys, parent validation/depth, transform golden composition/negative
  scale/deep chains/cache invalidation/overflow + failed-tick rollback, canonical scene/prefab
  golden byte round-trips/defaults/decimal+override canonicalization/empty-name canonicalization,
  structured validation code matrix + deterministic error order + bounds/huge-integer edges,
  prefab reference/override validation + lookup-once/malformed-prefab rejection, expansion
  order/overrides/runtime build, expansion depth/cap errors + early amplification rejection,
  input frame/action-map validation, digital edges, axis deadzone/scaling/combination/
  binding-order independence, step/advance batching invariance, seed/RNG/checksum sensitivity
  incl. entity-ID allocator/action-map definitions, pinned golden checksum + `NullDevice`
  vertex/index hashes, accumulator rational/clamp/saturation, snapshot immutability/order/
  zero-scale skip + `Renderer2D` hashes, programmatic mutators/fromScene errors, 2,000-entity
  iteration/snapshot guardrail, and a 300-iteration malformed-document mutation loop. The
  `Fuzz` target mutates scene/prefab JSON with the env-controlled seed/iteration budget, asserts
  dump/reparse validity, and exercises reference validation/expansion/fromScene with an
  in-memory prefab lookup on accepted documents. `tests/fixed_point_test.cpp` adds a rounding/
  round-trip test (core cases 41 -> 42).
- **Docs:** updated `documents/2d-runtime.md` (status/§4.11 implementation record, test counts),
  `documents/roadmap.md` (M8b.0 complete EV-172, M8b.1 next), `documents/status.json` ->
  `documents/status.md` (latest decision EV-172, M8b.0 complete, ctest 72 / GoogleTest 851 /
  fuzz 22), `AIHelper.md`, `AGENTS.md`, `README.md`, `llms.txt`, `documents/2d-renderer.md`,
  `documents/engine-design.md`, `documents/gap-register.md`, `documents/known-issues.md`,
  `documents/ai-context.md`, `documents/blueprint.md`, `documents/collaboration.md`,
  `documents/platforms.md`, `cmake/verify-status.cmake` comment, and this log. No `projects/`
  edits.
- **Review follow-ups applied (code-reviewer/data-format-reviewer/docs-sync-auditor):**
  fixed canonical decimal drift by rounding `core::Fixed::toString` (4 digits half away from zero;
  unique max backing stays parseable) and canonicalizing override values; added early cumulative
  expanded-entity cap checks before materialization, per-call prefab lookup cache + prefab model
  validation + stable numeric error paths; made failed `step()` atomic (rollback action/tick
  state); added entity-ID allocator (`nextEntityId`) and action-map definitions to the state
  checksum; fixed huge-unsigned JSON integer classification and `format_version` range errors;
  canonicalized empty entity names as omitted/id and documented parse-error short-circuit; added
  pinned golden checksum + `NullDevice` vertex/index hashes, zero-scale bridge skip, decimal/
  override/empty-name/prefab-header/bounds tests, early-cap amplification test, failed-tick
  rollback/allocator/action-map checksum tests, and fuzz coverage for expansion/fromScene; synced
  `engine-design.md`, `known-issues.md`, `fuzzing.md`, `README.md`, `2d-runtime.md`,
  `ai-first-research.md`, `CONTRIBUTING.md`, `gap-register.md`, `ai-context.md`, `collaboration.md`,
  `platforms.md`, and `fixed_point.hpp` comments.
- **Validation:** clang-format applied to new/modified C++ files; `git diff --check` clean;
  `cmake -DVOYABON_WRITE_STATUS=ON -P cmake/verify-status.cmake`; `cmake -P cmake/verify-lfs.cmake`;
  `./verify.sh` after the review-fix pass (build + 72/72 ctest including `voyabon-runtime`; docs/CI
  link check 46 files / 492 relative links / 32 workflow references; canonical status check
  851 GoogleTest cases, ctest 72, render2d 50, mobile 8, platform 23, fuzz 22; green).
  Sanitizer/determinism/install gates remain M8b.5 work and were not re-run for this slice.
- **Status:** Phase 8b active (EV-170); M8b.0 complete (EV-172); M8b.1 next, M8b.1-M8b.5 not
  started; no other gap work active or scheduled; `v1` remains current.

- **EV-173** - 2026-12-31 - M8b.1 approved and delivered: runtime systems and 2D asset documents
  (user instruction "lets do m8b.1"; Phase 8b remains active by EV-170).
  - **Scope/decisions:** Q16.16 `core::Fixed` retained for all new state (no numeric migration
    needed for the delivered bounds); sequential-impulse rigid-body solver chosen over XPBD per
    the EV-171 research recommendation (no XPBD spike needed for M8b.1 acceptance scenarios);
    physics bodies/colliders are root-entity/local-transform only in M8b.1 (parent transform
    integration deferred) and collider shapes ignore transform scale; dynamic body computed
    mass is bounded to `(0, 4096]` and inertia to `(0, 8192]` with structured `out-of-range`
    errors; tilemaps stay embedded scene/prefab components (the EV-170 locked document list is
    unchanged; no `tilemaps/`/`tilesets/` documents); atlas packing is pure deterministic
    first-fit decreasing-height shelf packing with padding/extrusion and content hash;
    `atlasCachePath()` derives `assets/.cache/atlases/<atlas-id>/<hash>.json` and
    `PackedAtlas::dump()` is the canonical cache payload (cache file/page materialization and
    project IO remain M8b.2 typed-API work); audio is an ordered command boundary outside
    deterministic state/checksums with `NullAudioBackend` plus an optional SDL3 adapter target
    (`voyabon-runtime-audio-sdl`, built only when SDL3 is fetched, WAV via `SDL_LoadWAV`, no new
    dependency; Ogg/mixing later); tile flip bits are validated/decoded and carried in the
    snapshot (render2d `SpriteDraw` has no flip field; negative-scale sprites are not mirrored
    either); discrete-with-substeps physics only (no CCD, joints, sleep, or multithreading;
    broadphase pairs capped at 32768, contacts at 16384, snapshot items at 65536). Tilemap cells
    are anchored top-left (pivot zero for tile snapshot items).
  - **Components/scene format:** additive format 1 components `collider`, `body`, `sprite`,
    `animation`, `tilemap`, `particles`, `audio_source` with strict unknown-field/type/bounds
    validation, canonical dump omission of defaults, and prefab expansion copy (overrides still
    target transform/quad fields). Existing transform/quad documents and byte output are
    unchanged. `Collider2D`/`RigidBody2D`/`Sprite2D`/`AnimationPlayer2D`/`Tilemap2D`/
    `ParticleEmitter2D`/`AudioSource2D` are stored in the World sparse sets with sorted
    queries/despawn cleanup.
  - **Systems:** `SceneRuntime::step` order input/action state + sorted `ActionEvent`s
    (digital pressed/released, axis changed) -> physics (integration, sweep-and-prune
    broadphase sorted pairs, box/OBB SAT + circle-circle/circle-box narrowphase, layer/mask
    filter, sequential impulses with fixed iterations/substeps and warm-start cache, bounded
    positional correction, transform write-back) -> transform resolution -> animation playback
    (`once`/`loop`/`ping_pong`, frame-entry events, `animationEvents()`) -> CPU particles
    (per-emitter SplitMix64 seeded from `(initialSeed, EntityId)`, fixed caps, rate
    accumulator, burst/one-shot, lifetime/size/color ramps) -> audio command emission (Play on
    autoplay first tick, Stop/Play on clip change, Stop on removal/despawn). Failed ticks roll
    back all deterministic/event/physics/emitter state atomically. Checksum logic version bumped
    to 2 and includes colliders/bodies/sprites/animations/tilemaps/particle emitter configs and
    state, physics config/contacts/warm cache, action/animation events, and asset doc hashes;
    audio source/commands excluded. Overlap point/circle queries sorted by EntityId; raycasts
    sorted by (distance, EntityId); raycast circle math uses int64 backing (avoids squared
    overflow on distant/large circles) and box slab division uses int64; dynamic/kinematic body
    velocity and angular velocity persist across ticks; circle-box normals rotate back to world
    space; warm-started contacts re-solve separating velocities; `PhysicsWorld::step` stages
    writebacks transactionally; particle emitter state resets on replace/remove.
  - **Asset documents/reference guards:** `voyabon::runtime::SpriteDocument`,
    `AtlasDocument`, `AnimationDocument` (format version 1, canonical JSON, 2-space+newline,
    decimal-string fixed-point fields, JSON floats rejected, bounds and structured errors;
    over-cap arrays reject early). `packAtlas()` resolves each sprite lookup once (null/mis-keyed
    lookups rejected), is independent of sprite input order, and hashes atlas id/page size/
    padding/extrusion/packed pages; `atlasCachePath()` returns empty for unsafe ids;
    `PackedAtlas` is writer-only in M8b.1 (cache reader deferred to M8b.2).
    `validateAtlasReferences`, `validateAnimationReferences`,
    `validateSceneAssetReferences(scene, sprites, animations, optional PrefabLookup)` (validates
    expanded prefab entities), `validateSceneReferences` (shares full expansion validation), and
    `SceneRuntime::fromScene(..., RuntimeAssets*)` check expanded entity references;
    `setSpriteDocuments`/`setAnimationDocuments` validate and store canonical parsed documents.
  - **Snapshot/bridge:** `SceneSnapshot` items carry `SnapshotItemKind` (Quad/Sprite), sprite
    source/pivot/ppu/flip metadata and presentation fields; per-entity order is quad,
    sprite/animation frame, tilemap tiles (row-major), particle quads. Legacy 3-arg
    `buildDrawList` still draws only quads with unchanged pinned NullDevice hashes; new
    resolver overload emits `render2d::SpriteDraw` with float conversion/rotation at the
    presentation boundary only. Runtime remains SDL-free and links `voyabon-core` only;
    `voyabon-runtime-audio-sdl` is a separate conditional target. No API/package/seal/editor/
    GUI/player changes and no `projects/` edits.
  - **Tests/fuzz:** `tests/runtime_test.cpp` 31 -> 49 cases (new M8b.1 fixed math, asset docs,
    atlas packing, component/ref validation, physics manifolds/layers/dynamics/floor/queries/
    raycast/bounds rollback, animation loops/events/rollback, tilemap snapshot/bridge, particle
    determinism/caps/isolation/rollback, audio commands/diagnostics/state exclusion, sprite
    bridge/color/rotation/NullDevice determinism, action events). `tests/fuzz_test.cpp` adds
    `Fuzz.RuntimeM8b1DocumentsSystemsAndAudio` (fuzz targets 22 -> 23; GoogleTest 851 -> 870).
    `voyabon-runtime-audio-sdl` compiles with SDL3.
  - **Docs/status:** updated `documents/2d-runtime.md` (status, §4.12 record, §5 note),
    `documents/roadmap.md` (M8b.1 complete EV-173, M8b.2 next), `documents/status.json` ->
    `documents/status.md` (latest decision EV-173; ctest 72, GoogleTest 870, fuzz 23),
    `AIHelper.md`, `AGENTS.md`, `README.md`, `llms.txt`, `documents/2d-renderer.md`,
    `documents/engine-design.md`, `documents/gap-register.md`, `documents/known-issues.md`,
    `documents/ai-context.md`, `documents/blueprint.md`, `documents/collaboration.md`,
    `documents/platforms.md`, `documents/ai-first-research.md`, `CONTRIBUTING.md`, and this log.
  - **Review follow-ups applied (code-reviewer/data-format-reviewer/docs-sync-auditor):**
    persisted dynamic/kinematic body velocity/angular velocity through `world.setBody`; fixed
    rotated circle-box normal world-space transform; fixed `fixedRatio` int32 overflow for
    friction mixing (int64); fixed raycast overflow with int64 circle/box slab math; made
    `PhysicsWorld::step` stage contact/warm-start/body/transform writes transactionally; fixed
    warm-start impulse reduction for separating contacts; reset emitter state on
    replace/remove; added pair/contact/snapshot item caps; anchored tilemap cells top-left;
    made `validateSceneReferences` share expansion validation; added prefab-aware
    `validateSceneAssetReferences`; added lookup-once/identity/null guards and over-cap early
    rejection; canonical document storage in asset setters; removed duplicate component
    validation errors and collider irrelevant-field loss; added 3 regression tests (49 total,
    GoogleTest 870); fixed docs count/limits/audio/tile/negative-scale/fuzz notes.
  - **Validation:** clang-format applied to new/modified C++ files; `voyabon-runtime-tests`
    49/49 and `voyabon-runtime-audio-sdl` compile; targeted ASan+UBSan build-asan runtime tests
    49/49; runtime/M8b.1 fuzz tests green; `git diff --check` clean; `./verify.sh` green (build +
    72/72 ctest including `voyabon-runtime`; docs/CI link check 46 files / 493 relative links / 32
    workflow references; canonical status check 870 GoogleTest cases, ctest 72, render2d 50,
    mobile 8, platform 23, fuzz 23). Full sanitizer/determinism/install gates remain M8b.5 work
    and were not re-run for this slice.
  - **Status:** Phase 8b active (EV-170); M8b.0 complete (EV-172), M8b.1 complete (EV-173);
    M8b.2 next and M8b.2-M8b.5 not started; no other gap work active or scheduled; `v1` remains
    current.

## Historical open-item resolutions (EV-06..EV-09, EV-32, EV-33; all resolved/ratified)

EV-12 was never assigned; there is no EV-12 entry.

- **EV-06** - MSVC toolchain install: RESOLVED 2026-12-03 (VS Community 2026 + MSVC 14.52 + Windows SDK 10.0.26100 verified working; see EV-18); SUPERSEDED 2026-12-04 (EV-29/EV-30: native WSL Linux toolchain - g++ 13.3.0 + CMake 3.28.3 + Ninja 1.11.1; see EV-30). Phase 9/EV-97 re-introduces Windows as a supported build/release target (MSVC 14.51+/VS 2026) while keeping WSL primary; EV-100 exercises MSVC 14.52 natively for the engine/MCP subset.
- **EV-07** - Fixed-point backend: RESOLVED as hand-rolled in-core Q16.16 (no external dependency needed for this, fully deterministic by construction). See EV-17.
- **EV-08** - Duel game specifics (turn model, HP counts, effect shapes) - IMPLEMENTED 2026-12-04 (EV-24); specific numbers RATIFIED by the user 2026-12-04 (EV-25).
- **EV-09** - Git remote: host/visibility decided (EV-13: GitHub, public; EV-16: repo name `voyabon`, superseding EV-13's `cardforge`). As of 2026-12-03 the `origin` remote exists and is reachable (`git@github.com:Parsa-Mah/Voyabon.git`, `main` at a737cb); the user gave the go-ahead to push 2026-12-03 (see EV-23).
- **EV-32** - M6b DSL implementation defaults: optional `name` directive, `.dsl` location/extension under `cards/`, all-or-nothing writes, and the `voyabon compile <project>` CLI shape. Implemented 2026-12-05; **RATIFIED by the user 2026-12-05** (see EV-33).
- **EV-33** - M6c agent-loop implementation defaults: the `CheckReport` shape (per-stage statuses + diagnostics + summary), `voyabon check` defaulting to compile+simulate with `--no-compile`/`--no-simulate`, missing-duel-config = error when simulating, and undecided-match = warning. Implemented 2026-12-05; **RATIFIED by the user 2026-12-05** (see EV-34).

## Maintenance rule

Append an `EV-NN` entry when a decision is made, a task changes, or a blocker is found - including in later
milestones (M1-M6). Every future decision starts with an event here.

**Hard rule (added EV-17):** If web search fails, do not fabricate findings from memory or continue by assumption; say so and stop. Do not present recalled details as verified research findings. Also: study Unreal Engine's workflow/layout/component connections/rendering approach only - never copy code, branded identifiers (UObject, AActor, etc.), or style conventions into Voyabon.
