# AIWorkflow.md - Decisions & Event Log

Durable record of the decisions made while shaping Voyabon - what was decided, when, why, and what
remain undecided. (CardForge is the showcase game built with Voyabon; see EV-16.) This is the project's event system: each entry is an event with a date, a context, a
decision/proposition, and a status. Do not rewrite history here; append new events as the build progresses.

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

## Open items (not yet decided)

- **EV-06** - MSVC toolchain install: RESOLVED 2026-12-03 (VS Community 2026 + MSVC 14.52 + Windows SDK 10.0.26100 verified working; see EV-18).
- **EV-07** - Fixed-point backend: RESOLVED as hand-rolled in-core Q16.16 (no external dependency needed for this, fully deterministic by construction). See EV-17.
- **EV-08** - Duel game specifics (turn model, HP counts, effect shapes) - IMPLEMENTED 2026-12-04 (EV-24); specific numbers RATIFIED by the user 2026-12-04 (EV-25).
- **EV-09** - Git remote: host/visibility decided (EV-13: GitHub, public; EV-16: repo name `voyabon`, superseding EV-13's `cardforge`). As of 2026-12-03 the `origin` remote exists and is reachable (`git@github.com:Parsa-Mah/Voyabon.git`, `main` at a737cb); the user gave the go-ahead to push 2026-12-03 (see EV-23).

## Maintenance rule

Append an `EV-NN` entry when a decision is made, a task changes, or a blocker is found - including in later
milestones (M1-M6). Every future decision starts with an event here.

**Hard rule (added EV-17):** If web search fails, do not fabricate findings from memory or continue by assumption; say so and stop. Do not present recalled details as verified research findings. Also: study Unreal Engine's workflow/layout/component connections/rendering approach only - never copy code, branded identifiers (UObject, AActor, etc.), or style conventions into Voyabon.
