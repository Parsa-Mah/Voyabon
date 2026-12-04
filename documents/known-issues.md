# Known Issues & Recorded Reality

This document records the **actual** state of the project, separated from what the milestone names
suggest. It exists so the gap between "named" and "done" is visible, and so defects can be fixed one
by one.

Last verified: 2026-12-05. `ctest` = 11/11 green (102 GoogleTest cases + gates), ~3s.

---

## 1. What is actually implemented (verified against source)

| Area | Reality |
|---|---|
| `src/core/` | Fixed-point Q16.16, FNV-1a + SplitMix64 RNG, flat state structs with JSON round-trip, project loader/validator, a rules API whose only core action is `advance`. |
| `src/duel/` | The **real** current game engine: 2-player duel, strict alternation, HP, hand/deck/played, `damage` effect, greedy deterministic policy, run loop. |
| `src/replay/` | JSONL archive writer/reader, checkpoint + tail seek, `std::thread` mass-simulation. |
| `src/mcp/` | Hand-rolled JSON-RPC 2025-06-18 server, `tools/list` + `tools/call`, allowlist, write gating, audit log, three tools. |
| `src/dsl/` | Damage-only card DSL compiler, all-or-nothing writes, deterministic re-compile. |
| `src/agent/` | `checkProject()` build-play-read-fix loop: compile -> load -> validate -> one match -> diagnostics. |
| `src/cli/` | `validate`, `compile`, `check`, `run`, `archive`, `replay`, `simulate`. |
| `src/gui/` | Viewport: render match, play via rules API, diagnostics pane. |

## 2. Where the documentation overstates the reality

- **"M6 - IDE shell"**: there is no IDE shell. M6 delivered a viewport, a DSL, and a check loop.
  There is no project tree, no in-viewport card editor, no scene/asset model, no save/load UI.
- **"core is the single source of truth for state"**: `core::getLegalActions()` only returns
  `advance`. The duel layer reimplements the rules-engine pattern; the duel layer is the current
  engine, and `core` is a deterministic library (fixed-point, RNG, JSON, tick clock).
- **"cost"**: parsed, validated, and used only as a policy tie-break. There is **no mana/energy
  resource**, and `getLegalActions()` marks every hand card legal. Cost does not gate playability.
- **"security harness"**: covers authorization and input validation, but not resource limits
  (see D-04).

## 3. Known defects (code)

Ordered by severity. File:line is against the current tree.

| ID | Defect | Location | Impact |
|---|---|---|---|
| D-01 | **Data race in mass-simulation**: workers write `result.allOk` and `result.totalActions` on a shared object with no lock/atomic. | `src/replay/src/replay.cpp:423-437` | UB under TSan; output happens to be stable because writes are commutative, but it is still undefined behavior. |
| D-02 | **Signed integer overflow in damage resolution**: `totalDamage += static_cast<int32_t>(amount)` sums arbitrary effect amounts; then `hp - totalDamage`. | `src/duel/src/duel_state.cpp:421,426` (also `:344-350`) | UB; breaks determinism across optimization levels. Reachable via MCP `create_card` / `add_effect`. |
| D-03 | **`hp` truncation**: parsed as `int64 >= 1` with no upper bound, then cast to `uint32` and `int32`. | `src/duel/src/duel_config.cpp:93`, `src/duel/src/duel_state.cpp:282` | `hp > INT32_MAX` wraps negative. |
| D-04 | **MCP has no resource limits**: `run_simulation` accepts unbounded `matches`/`jobs`; `create_card` accepts unbounded effects. | `src/mcp/src/tools.cpp:272-311`, `:140-215` | Denial-of-service by a connected client. |
| D-05 | **No project/replay format versioning**: JSON project files and JSONL logs carry no version field. | `src/core`, `src/replay` | Any format change silently breaks old projects/logs. |
| D-06 | **Parallel JSONL interleaving comment is wrong**: says per-match lines are contiguous; workers actually interleave lines (content still correct, `seekTo` filters by `match_id`). | `src/replay/src/replay.cpp:408-411` | Misleading invariant; a future line-contiguity assumption would break. |
| D-07 | **`loadAndValidate` triplicated** across CLI, MCP, and agent. | `src/cli/src/main.cpp:48-65`, `src/mcp/src/tools.cpp:35-58`, `src/agent/src/agent.cpp:149-203` | Drift risk. |
| D-08 | **GUI is one 600-line `main.cpp`** mixing UI state and rendering. | `src/gui/src/main.cpp` | Will rot first if the IDE shell grows. |
| D-09 | **`FetchContent` pins tags but not content hashes** (no `URL_HASH`). | `CMakeLists.txt:37-72` | Supply-chain / reproducibility gap. |

## 4. Quality gaps (verification)

| ID | Gap | Why it matters |
|---|---|---|
| Q-01 | No sanitizer configuration (ASan/UBSan/TSan) in the gate. | Would catch D-01 and D-02 immediately. Highest-leverage gap. |
| Q-02 | No fuzzing for JSON loaders, DSL parser, or JSON-RPC framing. | These are the adversarial surfaces (especially MCP). |
| Q-03 | Cross-platform determinism is untested. | The stated goal is bitwise-identical across machines; only one compiler/arch is exercised. No `-O0` vs `-O2` test, no big-endian check. |
| Q-04 | No `.clang-format` / `.clang-tidy` / `.editorconfig`. | Style is consistent by hand but unenforced. |
| Q-05 | No `install()` / packaging / third-party license aggregation. | Not distributable. |
| Q-06 | No CI by design (local gate only). | A red commit is possible; acceptable only while the discipline holds. |
| Q-07 | README/roadmap/AIHelper duplicated status prose. | Drift; mitigated by this restructure (single source per topic). |

## 5. Recommended fix order

1. **Q-01** - add ASan/UBSan/TSan build option and run the suite under them. Confirms D-01/D-02.
2. **D-01** - make the simulation aggregate counters thread-safe (per-worker partials, reduced after join).
3. **D-02 / D-03** - use checked `int64` accumulation and bound `hp`/effect amounts at validation.
4. **D-04** - add explicit caps on `matches`, `jobs`, effects, and deck size in MCP.
5. **D-05** - add a `format_version` to project files and replay logs.
6. **D-06 / D-07** - fix the comment; extract a shared `ProjectSession` helper.
7. **Q-02 / Q-03** - fuzz the loaders; add an optimization-level determinism test.
8. **D-08 / D-09 / Q-04 / Q-05** - GUI split, `URL_HASH`, formatter config, packaging.

Each item should land with a test where practical, and a decision entry in
[`AIWorkflow.md`](AIWorkflow.md) where it changes project knowledge.
