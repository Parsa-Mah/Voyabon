# Known Issues & Recorded Reality

This document records the **actual** state of the project, separated from what the milestone names
suggest. It exists so the gap between "named" and "done" is visible, and so defects can be fixed one
by one.

Last verified: 2026-12-06 (**v1.0.0 release-ready**, Phases 1-5 complete). Phase 4 IDE shell and
deck membership editing (EV-49/EV-51); Phase 5 supply-chain hashes (EV-50), formatter configs and
whole-tree format (EV-52), install/CPack/license aggregation (EV-53), and performance budgets plus
v1.0.0 metadata (EV-54). Manual windowed pass: card -> deck -> play (2026-12-06). `ctest` = 16/16
green (194 GoogleTest cases + gates); `verify-determinism.sh` green (`-O0` vs `-O2` output
byte-identical, including `schema`). ASan+UBSan (`build-asan`) and TSan (`build-tsan`) suites are
green; 16/16 each. `format-check` and `verify-install.sh` are green.

---

## 1. What is actually implemented (verified against source)

| Area | Reality |
|---|---|
| `src/core/` | Fixed-point Q16.16, FNV-1a + SplitMix64 RNG, flat state structs with JSON round-trip, project loader/validator, exported JSON Schema 2020-12 for project files, a rules API whose only core action is `advance`. |
| `src/duel/` | The **real** current game engine: 2-player duel, strict alternation, HP, per-turn mana ramp with a cap, hand/deck/played, `damage`/`heal`/`draw` effects with self/enemy targets, a shared effect parser/resolver, cost-gated legal actions, effect-aware greedy deterministic policy, run loop, exported `duel.json`/effect schemas. |
| `src/replay/` | JSONL archive writer/reader, checkpoint + tail seek, `std::thread` mass-simulation. |
| `src/mcp/` | Hand-rolled JSON-RPC 2025-06-18 server, `tools/list` + `tools/call`, allowlist, write gating, audit log, six tools (`create_card`, `add_effect`, `compile_project`, `run_simulation`, `check_project`, `get_project_schema`), 1 MiB line cap. |
| `src/dsl/` | Card DSL compiler (`damage`/`heal`/`draw`, self/enemy targets), all-or-nothing writes, deterministic re-compile. |
| `src/agent/` | `checkProject()` build-play-read-fix loop: compile -> load -> validate -> one match -> diagnostics. |
| `src/cli/` | `validate`, `schema`, `compile`, `check`, `run`, `archive`, `replay`, `simulate`. |
| `src/gui/` | Viewport + IDE shell split by responsibility (project_io / viewport / render / card_view / editor_model / smoke / window): draw-list hand cards, project sidebar, structured card editor with new-card flow, deck membership editor, atomic JSON save/reload, undo/redo, post-save diagnostics. No artist scene editor or automated GUI interaction test yet. |
| `tests/` | GoogleTest suites plus the deterministic gates: fuzz (`voyabon-fuzz`) over the JSON loaders, DSL parser, MCP framing, and project loader; CLI/MCP/DSL/check/MCP-transport determinism gates; performance budgets (`voyabon-performance`); GUI smoke. All run under the sanitizer builds. |

## 2. Where the documentation overstates the reality

- **"M6 - IDE shell"**: M6 itself did not deliver an IDE shell (it delivered a viewport, a DSL, and
  a check loop). Phase 4 added a basic IDE shell - project sidebar, structured card editor,
  new-card flow, deck editor, JSON save/reload, undo/redo, and post-save diagnostics - but there is
  still no scene/asset model or artist editor, and the windowed interaction is manually verified
  (Q-09).
- **"core is the rules engine"**: resolved by EV-43. `voyabon-duel` is the current game engine;
  `core` is the deterministic library (fixed-point, RNG, JSON, tick clock, flat state).
  `core::getLegalActions()` intentionally exposes only `advance`; the duel layer implements the
  real rules API used by every caller.
- **"cost"**: resolved in EV-38. Mana now ramps per turn (`starting_mana` + `mana_per_turn`, capped
  by `mana_cap`); `getLegalActions(state, project)` returns only affordable plays, and `applyAction`
  rejects unaffordable plays with `insufficient-mana`.
- **"targeting"**: resolved for player targets in EV-40 (`damage`/`heal`/`draw`, each to `self` or
  `enemy`). A `card` target is still unmodelled: there is no board or card-entity state to point at,
  so card targeting is deliberately deferred rather than faked over hand piles.
- **"security harness"**: covers authorization, input validation, resource limits (EV-37), a 1 MiB
  transport line cap, a recorded conformance run against the TypeScript MCP SDK (EV-46), and a
  deterministic fuzz gate over framing, loaders, and the DSL (EV-47). The fuzz gate is mutation-based
  with a fixed seed/budget, not a coverage-guided campaign; see [`fuzzing.md`](fuzzing.md). There is
  no wall-clock rate limiter: the server is single-threaded and every request is bounded, but a
  client can issue many bounded requests; this is documented in
  [`mcp-conformance.md`](mcp-conformance.md), not hidden.

## 3. Known defects (code)

Ordered by severity. Paths identify the affected area; line numbers are historical and may drift
after formatting.

| ID | Defect | Location | Impact | Status |
|---|---|---|---|---|
| D-01 | **Data race in mass-simulation**: workers write `result.allOk` and `result.totalActions` on a shared object with no lock/atomic. | `src/replay/src/replay.cpp:423-437` | UB under TSan; output happens to be stable because writes are commutative, but it is still undefined behavior. | **Closed** (EV-37) - per-worker partials reduced after join; TSan clean; `ReplaySim.ParallelAggregateMatchesSequentialWithUnevenDistribution`. |
| D-02 | **Signed integer overflow in damage resolution**: `totalDamage += static_cast<int32_t>(amount)` sums arbitrary effect amounts; then `hp - totalDamage`. | `src/duel/src/duel_state.cpp:421,426` (also `:344-350`) | UB; breaks determinism across optimization levels. Reachable via MCP `create_card` / `add_effect`. | **Closed** (EV-37) - `int64` accumulation + `[1, kMaxDamage]` validation; `DuelConfigLoader.RejectsSingleDamageAboveBound`, `RejectsDamageSumAboveBound`, `DuelRules.ApplyActionRejectsDamageSumAboveBound`. |
| D-03 | **`hp` truncation**: parsed as `int64 >= 1` with no upper bound, then cast to `uint32` and `int32`. | `src/duel/src/duel_config.cpp:93`, `src/duel/src/duel_state.cpp:282` | `hp > INT32_MAX` wraps negative. | **Closed** (EV-37) - `hp`/`starting_hand`/`draw_per_turn` bounded; `DuelConfigLoader.RejectsHpAboveBound`, `DuelState.CreateDuelRejectsOutOfRangeConfig`. |
| D-04 | **MCP has no resource limits**: `run_simulation` accepts unbounded `matches`/`jobs`; `create_card` accepts unbounded effects. | `src/mcp/src/tools.cpp:272-311`, `:140-215` | Denial-of-service by a connected client. | **Closed** (EV-37) - caps on `matches`, `jobs`, effects, and cost; `McpServer.RunSimulationRejectsOverLimitMatches`, `...OverLimitJobs`, `...AcceptsBoundaryJobs`, `CreateCardRejectsTooManyEffects`, `AddEffectRejectsWhenAtLimit`. |
| D-05 | **No project/replay format versioning**: JSON project files and JSONL logs carry no version field. | `src/core`, `src/replay` | Any format change silently breaks old projects/logs. | **Closed** (EV-37) - `format_version` in `project.json` and replay `match_start` (missing = 1, newer rejected); `ProjectLoader.MissingFormatVersionDefaultsToOne`, `ProjectLoader.FutureFormatVersionRejected`, `ReplaySeek.MissingFormatVersionRejectedAsPreMana`, `ReplaySeek.FutureFormatVersionRejected`. Replay is now v2 (EV-38): v1 predates mana and is rejected rather than reinterpreted. |
| D-06 | **Parallel JSONL interleaving comment is wrong**: says per-match lines are contiguous; workers actually interleave lines (content still correct, `seekTo` filters by `match_id`). | `src/replay/src/replay.cpp:408-411` | Misleading invariant; a future line-contiguity assumption would break. | **Closed** (EV-37) - comment corrected to document interleaving. |
| D-07 | **`loadAndValidate` triplicated** across CLI, MCP, and agent. | `src/cli/src/main.cpp:48-65`, `src/mcp/src/tools.cpp:35-58`, `src/agent/src/agent.cpp:149-203` | Drift risk. | **Closed** (EV-37) - one `duel::loadProjectSession` used by CLI, MCP, agent, and viewport. |
| D-08 | **GUI is one 600-line `main.cpp`** mixing UI state and rendering. | `src/gui/src/main.cpp` | Will rot first if the IDE shell grows. | **Closed** (EV-42) - split into project_io/viewport/render/smoke/window; behavior unchanged, `voyabon-gui-smoke` green. |
| D-09 | **`FetchContent` pins tags but not content hashes** (no `URL_HASH`). | `CMakeLists.txt:37-78` | Supply-chain / reproducibility gap. | **Closed** (EV-50) - every dependency URL carries a SHA256 `URL_HASH`; a fresh configure verifies all four archives. |

## 4. Quality gaps (verification)

| ID | Gap | Why it matters | Status |
|---|---|---|---|
| Q-01 | No sanitizer configuration (ASan/UBSan/TSan) in the gate. | Would catch D-01 and D-02 immediately. Highest-leverage gap. | **Closed** (EV-37) - `VOYABON_SANITIZE` + `verify-sanitizers.sh`; both builds green. |
| Q-02 | No fuzzing for JSON loaders, DSL parser, or JSON-RPC framing. | These are the adversarial surfaces (especially MCP). | **Closed** (EV-47) - deterministic mutation gate `voyabon-fuzz` (fixed seed/budget, runs under sanitizers). Found and fixed the DSL invalid-UTF-8 error path; scope/limits in `fuzzing.md`. |
| Q-03 | Cross-platform determinism is untested. | The stated goal is bitwise-identical across machines; only one compiler/arch is exercised. No `-O0` vs `-O2` test, no big-endian check. | **Closed for cross-optimization + second compiler** (EV-41) - `verify-determinism.sh` compares `-O0` vs `-O2` and g++ vs clang++ when available. Cross-architecture remains Q-08. |
| Q-04 | No `.clang-format` / `.clang-tidy` / `.editorconfig`. | Style is consistent by hand but unenforced. | **Closed** (EV-52) - configs added, whole C++ tree formatted, `format-check` target green; clang-tidy is opt-in. |
| Q-05 | No `install()` / packaging / third-party license aggregation. | Not distributable. | **Closed** (EV-53) - runtime install rules, CPack TGZ + SHA256, and `LICENSES/` + `THIRD_PARTY_NOTICES.md`; `verify-install.sh` green. |
| Q-06 | No CI by design (local gate only). | A red commit is possible; acceptable only while the discipline holds. | Accepted for v1.0 (local gate only). |
| Q-07 | README/roadmap/AIHelper duplicated status prose. | Drift; mitigated by this restructure (single source per topic). | Mitigated. |
| Q-08 | Cross-architecture / big-endian determinism is untested. | The stated goal is bitwise-identical across machines; only x86-64 is exercised. | Open - run `verify-determinism.sh` with `VOYABON_SECOND_CLI_BIN` on a second architecture when available. |
| Q-09 | No automated GUI interaction test. | Editor model, persistence, and save/reload are headless-tested, but the windowed sidebar/editor/dialogs are exercised only by launch smoke and manual click-through. The first manual pass found that new cards could not be played because decks were read-only; fixed by the EV-51 deck editor. | **Manual pass complete** (2026-12-06): created a card, added it to a deck, saved, and played it. No automated GUI interaction test; accepted for v1.0, revisit if the GUI grows. |

## 5. Release history and remaining open items

Phase 1 (hardening) is complete (EV-37): Q-01 and D-01..D-07 are closed with regression tests, and
the normal + sanitizer gates are green. See [`AIWorkflow.md`](AIWorkflow.md) EV-36/EV-37 for the
decisions and bounds.

Phase 2 (engine depth) is complete: the mana economy landed in EV-38 (cost gates playability,
per-turn ramp with a cap, replay format v2), the effect system landed in EV-40 (damage/heal/draw
with self/enemy targets, shared resolver, Mend/Insight/Siphon, control deck), and the core-vs-duel
ownership decision landed in EV-43 (the duel layer is the engine; `core` is a deterministic
library). Card/board targeting remains deferred until a card-entity/board model exists.

Phase 1 follow-up Q-03 landed in EV-41: `verify-determinism.sh` proves `-O0` vs `-O2` byte
identity and supports a second compiler/external binary. D-08 landed in EV-42 (GUI split).

Phase 3 is complete: EV-44 exports JSON Schema for project files, EV-45 adds the MCP
compile/check/schema tools, EV-46 records the TypeScript SDK conformance run plus the trust
boundary and 1 MiB transport cap, and EV-47 closes Q-02 with the deterministic fuzz gate. See
[`fuzzing.md`](fuzzing.md) for the gate's scope and limits.

Phase 4a added the CardView widget (EV-48). Phase 4 is complete (EV-49/EV-51): project sidebar,
structured card editor, new-card flow, deck editor, atomic JSON save/reload, bounded undo/redo, and
post-save diagnostics. The first manual pass found the deck-membership gap; EV-51 added deck editing
so a new card can be added to a deck and played, and the manual pass completed on 2026-12-06. Q-09
records that the windowed interaction still has no automated test.

Remaining, in order:

1. **Q-08** - cross-architecture/big-endian determinism: run the gate on a second architecture
   (when available) via `VOYABON_SECOND_CLI_BIN`. This is the only open technical proof item.
2. **Q-06** - no hosted CI (accepted by user); the local `./verify.sh` gate remains the guard.
3. **Q-09** - no automated GUI interaction test (accepted for v1.0); the manual pass is complete,
   and the headless editor tests remain the regression gate.

There are no open P0/P1 defects, D-09/Q-04/Q-05 are closed, and Phase 5 is complete.

Each item should land with a test where practical, and a decision entry in
[`AIWorkflow.md`](AIWorkflow.md) where it changes project knowledge.
