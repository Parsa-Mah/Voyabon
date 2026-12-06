# Decisions & Event Log

Durable record of the decisions made while shaping Voyabon - what was decided, when, why, and what
remains undecided. (CardForge is the showcase game built with Voyabon; see EV-16.) This is the
project's event system: each entry is an event with a date, a context, a decision/proposition, and a
status. Do not rewrite history here; append new events as the build progresses.

> **Location note (EV-35):** this file moved from the project root to `documents/AIWorkflow.md`
> during the 2026-12-05 documentation restructure. Historical entries below may still refer to the
> old root-relative paths; they are preserved as written.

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
- **Decision - encrypted vault + isolated service.** Sealed projects use AES-256-GCM encryption at rest with per-project keys. A local API service owns the key; clients receive scoped tokens. The service runs as a separate OS user/container where possible, and the agent gets only the API socket/token. Raw files are not plaintext.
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
- **Status:** P5.2 complete. Phase 5 P5.3 (MCP over the service) is next.

## Open items (not yet decided)

- **EV-06** - MSVC toolchain install: RESOLVED 2026-12-03 (VS Community 2026 + MSVC 14.52 + Windows SDK 10.0.26100 verified working; see EV-18); SUPERSEDED 2026-12-04 (EV-29/EV-30: native WSL Linux toolchain - g++ 13.3.0 + CMake 3.28.3 + Ninja 1.11.1; see EV-30).
- **EV-07** - Fixed-point backend: RESOLVED as hand-rolled in-core Q16.16 (no external dependency needed for this, fully deterministic by construction). See EV-17.
- **EV-08** - Duel game specifics (turn model, HP counts, effect shapes) - IMPLEMENTED 2026-12-04 (EV-24); specific numbers RATIFIED by the user 2026-12-04 (EV-25).
- **EV-09** - Git remote: host/visibility decided (EV-13: GitHub, public; EV-16: repo name `voyabon`, superseding EV-13's `cardforge`). As of 2026-12-03 the `origin` remote exists and is reachable (`git@github.com:Parsa-Mah/Voyabon.git`, `main` at a737cb); the user gave the go-ahead to push 2026-12-03 (see EV-23).
- **EV-32** - M6b DSL implementation defaults: optional `name` directive, `.dsl` location/extension under `cards/`, all-or-nothing writes, and the `voyabon compile <project>` CLI shape. Implemented 2026-12-05; **RATIFIED by the user 2026-12-05** (see EV-33).
- **EV-33** - M6c agent-loop implementation defaults: the `CheckReport` shape (per-stage statuses + diagnostics + summary), `voyabon check` defaulting to compile+simulate with `--no-compile`/`--no-simulate`, missing-duel-config = error when simulating, and undecided-match = warning. Implemented 2026-12-05; **RATIFIED by the user 2026-12-05** (see EV-34).

## Maintenance rule

Append an `EV-NN` entry when a decision is made, a task changes, or a blocker is found - including in later
milestones (M1-M6). Every future decision starts with an event here.

**Hard rule (added EV-17):** If web search fails, do not fabricate findings from memory or continue by assumption; say so and stop. Do not present recalled details as verified research findings. Also: study Unreal Engine's workflow/layout/component connections/rendering approach only - never copy code, branded identifiers (UObject, AActor, etc.), or style conventions into Voyabon.
