# Migration to WSL-Native Linux - Final State

**Status:** COMPLETE (2026-12-04, EV-30) - migration performed; MCP tests, gate, and end-to-end
verification landed in the same session. The post-v1.0 plan keeps WSL/Linux as the primary
development environment and toolchain.

**Addendum (2026-12-12, EV-97; updated 2026-12-13, EV-99/EV-100/EV-101/EV-102):** this document
remains the historical record of the Windows -> native-Linux migration. Windows is **not** being
removed again: Phase 9 schedules Windows x64 as a supported release target (MSVC 14.51+/VS 2026
authoritative, clang-cl 19+ (20 tested) + xwin from WSL for local builds) alongside SteamOS/SLR4,
macOS arm64, major Linux, and Googlebook OS (Terminal app Debian Linux VM; ChromeOS/Crostini dropped
in EV-118). Phase 9 is complete (EV-122) with SteamOS hardware/display and actual Googlebook OS
Terminal VM/device validation deferred as best-effort external checks. P9.1 is complete: the engine/MCP subset builds and
passes 29/29 tests with native MSVC 14.52 and in the promoted hosted `windows-2025` workflow. P9.2
adds the Windows vault and service gates with pinned libsodium, owner-only ACLs, and the AF_UNIX/TCP
transport (30/30 and 44/44 native and hosted). WSL
stays the
day-to-day development environment; the "cut Windows out" rationale below applies to the old
MSVC-on-`/mnt/d` build loop, not to the Phase 9 build/packaging targets. See
[`platforms.md`](platforms.md) and [`roadmap.md`](roadmap.md) Phase 9.

**Why:** The project runs from WSL permanently (EV-20), but the build toolchain was the Windows-hosted
Visual Studio generator + MSVC, producing Windows-native `.exe` files that ran under WSL via binfmt_misc.
This created path-interop pain (WSL `/mnt/d/...` paths failing inside the MSVC binaries), flaky
file-change events across the boundary, and occasional AV interference. The user decided to cut Windows
out of the equation except as a file repository: everything except saving files happens in native Linux.

**Sources of truth for this document:** `../AIHelper.md`, `AIWorkflow.md` (EV-29/EV-30), `roadmap.md`.

---

## What happened (2026-12-04)

### Native toolchain installed (user-run sudo; verified 2026-12-04)
- `build-essential` (g++ 13.3.0, make), `cmake` 3.28.3 (provides `ctest`), `ninja-build` 1.11.1, `git` (native, `/usr/bin/git`).
- All commands resolve natively: `command -v cmake ctest ninja g++ make git` -> `/usr/bin/...`. No Windows
  tool resolves by bare name (the `/mnt/c/...` entries stay on PATH last; native dirs win).
- Project requires only C++23 (std::expected - g++ 13 is sufficient) + FetchContent deps (nlohmann/json
  v3.11.3, googletest v1.15.2, network-reachable - both return 302, the normal GitHub archive redirect).

### Migration performed
- `verify.sh` rewritten: native-only toolchain (`cmake`/`ctest` on PATH, no `/mnt/c/...` fallback),
  configures with `cmake -B build -G Ninja`, builds single-config (no `--config`), runs `ctest --test-dir build --output-on-failure`.
  Removed the Windows-hosted VS generator fallback (dead code under native Linux).
- Stale Windows-built `build/` deleted (gitignored, untracked, 248 MB of VS artifacts).
- Native configure + build + ctest green at migration time: 6/6 (core 28, duel 16, replay 8, MCP 21,
  CLI gate, MCP gate). The current gate is 16/16 - see the Phase 3 update below.
- `voyabon` CLI + `voyabon-mcp` verified natively against `projects/cardforge` (read-only) and a temp
  synthetic project (writes) - see "End-to-end verification" below.

### MCP hardening (same session)
- Audit log open mode fixed: `ios::app | ios::trunc` made `open()` fail on Linux (verified); now opens
  `ios::out | ios::trunc | ios::binary` - truncate-then-write per server launch. This was a latent
  Linux-correctness bug (the Windows-built binaries masked it or failed the same way on path issues).
- `tools/call` error results no longer leak `e.what()` into the client-facing result; they report a
  generic "internal error" (audit log keeps the same reason; internal exception details never leave the server).

---

## MCP server (M5) - final state

**Code:** `src/mcp/` static library `voyabon-mcp` (protocol-agnostic, testable in-process) + `voyabon-mcp`
stdio executable. Toolchain: Ninja, single-config, GNU 13.3.0, CMake 3.28.3.

**Tests (new, 2026-12-04; expanded in Phase 3):**
- `tests/mcp_test.cpp` (GoogleTest, 21 cases at migration time; 41 now): initialize handshake shape; ping before initialize;
  request-before-initialize rejected (-32600); unknown method after initialize (-32601); notifications
  get no response; missing method rejected; tools/list hides write tools by default / shows all with
  `--allow-write` / respects `--allowed-tools`; unknown tool rejected + logged; write-without-permission
  rejected + logged; allowlist refusal + logged; create_card happy path + duplicate refusal + unsafe-id
  refusal + missing project refusal + success without duel.json; add_effect happy path + unknown-card
  refusal + unsupported-effect refusal; run_simulation happy path (byte-identical repeat calls) +
  duel.json-required refusal + matches>=1 validation. All tests build self-contained synthetic projects
  under temp dirs (projects/cardforge/ is used read-only only).
- `tests/mcp_determinism.cmake` + CTest registration (`voyabon-mcp-determinism`): runs the built
  `voyabon-mcp` twice over a fixed stdin script (initialize -> notifications/initialized -> tools/list ->
  tools/call run_simulation, jobs=1) against `projects/cardforge`; asserts exit 0 both times,
  byte-identical stdout, byte-identical audit logs, and that stdout carries only JSON-RPC lines.

**End-to-end verification (native, 2026-12-04):** full `--allow-write` stdio session - create_card
(spark-dart written to temp project, re-validated from disk), add_effect (fireball gains a 2nd effect,
file rewritten), run_simulation (6 matches, all checksums equal); audit log carries exactly the 3
allowed tool calls (seq/tool/permission/decision/result_ok); write tool refused without `--allow-write`
with "write permission denied" and a denied audit record; read-only session against the CardForge
showcase reports valid=true, 8 matches; stdout carries no non-message bytes; stderr empty.

**Resource limits (Phase 1, EV-37):** MCP is a trust boundary, so every tool rejects over-limit
input with a structured `ToolExecutionError` before doing work:

- `run_simulation`: `matches <= 1'000'000`; `jobs <= 4 * hardware_concurrency` (`0` still means
  hardware concurrency).
- `create_card` / `add_effect`: at most 64 effects per card; card `cost <= 1'000'000`.
- Independently, the core loader caps deck quantity (`100'000`) and deck size (`1'000'000` cards)
  so a hand-authored project cannot force unbounded expansion.

`seedHashOverride` is a deterministic seed, not a resource lever. Writes remain gated by
`--allow-write` and the allowlist; the limits bound work, they do not grant authority.

**Defaults recorded 2026-12-04 (no later ratification event):**
- Audit log default path: `mcp-audit.jsonl` in cwd (append-only JSONL, truncated per server launch, no timestamps, no wall clock).
- Write semantics: `create_card` refuses to overwrite an existing card id; `add_effect` appends to the
  card's effect list and rewrites the file (existing effects kept).
- Protocol version: 2025-06-18 (hand-rolled JSON-RPC, no MCP SDK dependency).
- `run_simulation` signature: `matches` required (>= 1), `jobs` optional (0 = hardware), `seedHashOverride`
  optional. Read-only; no log written.
- Lifecycle strictness: requests other than `initialize`/`ping` before `initialize` are rejected (-32600).

**Phase 3 update (2026-12-05, EV-44/EV-45/EV-46):**
- Tool set is now six: `create_card`, `add_effect`, `compile_project` (write; hidden without
  `--allow-write`), `run_simulation`, `check_project` (read; never compiles), and
  `get_project_schema` (read; JSON Schema 2020-12). `compile_project` returns the DSL compile result;
  `check_project` returns the same `CheckReport` as `voyabon check --no-compile`.
- Transport framing is centralized in `McpServer::handleLine()` with a 1 MiB default line cap
  (`--max-message-bytes N`). Oversized lines are rejected with `-32700` and the server keeps serving.
- Post-v1.0 Phase 3 (EV-64) adds ten asset/template tools: `list_assets`, `get_asset`, `import_asset`,
  `update_asset`, `delete_asset`, `list_templates`, `get_template`, `create_template`,
  `update_template`, `delete_template`. The six v1.0 names remain stable; list tools cap at 1000 rows.
- The supported 2025-06-18 subset, tool limits, and trust boundary are documented in
  [`mcp-conformance.md`](mcp-conformance.md). That document also records the accepted absence of a
  wall-clock rate limiter and the exact `seedHashOverride` semantics.
- Conformance was first run against `@modelcontextprotocol/sdk` 1.32.2 (2026-12-05, EV-46) and
  re-run on 2026-12-17 (EV-125) against TypeScript SDK 2.x (`@modelcontextprotocol/client` 2.5.0 +
  `@modelcontextprotocol/core` 2.5.0, Node 22.24.0) covering all 19 tools and nine schema defs with
  `ok: true`. The harness is `tests/mcp_conformance.mjs`; it is optional because it needs the SDK
  and is not part of `ctest`.
- `tests/mcp_test.cpp` is now 41 cases; `tests/mcp_transport.cmake` adds the framing gate; the MCP
  determinism script also exercises `get_project_schema`. The Q-02 fuzz gate (EV-47) adds
  `tests/fuzz_test.cpp` and ctest `voyabon-fuzz` over the loaders, DSL, MCP framing, and project
  loader. Full `ctest` is 16/16 (194 GoogleTest cases); ASan+UBSan and TSan are 16/16 each, and
  cross-build determinism includes `schema`. See [`fuzzing.md`](fuzzing.md).

---

## Historical guardrails (EV-17; superseded in part by the addendum above)
- No floats in game state; determinism everywhere; ctest is the single gate.
- AI-first: machine-readable output; no human formatting.
- No hosted CI (superseded: Phase 9 adds hosted GitHub Actions workflows; see `platforms.md`).
  No PowerShell/cmd for project work (none at all).
- Unreal Engine study constraint (unchanged): study workflow/proportions only, never copy code/branding.

## Execution environment (final)
- WSL Ubuntu 24.04 (Linux-native) is the permanent execution environment (EV-20/EV-29).
- Windows is a file repository only (superseded: Phase 9 adds Windows x64 as a supported release
  target; see `platforms.md`): source + docs + projects live in `/mnt/d/Projects/MyOwnGameEngine`
  (the repo root). Toolchain, cmake, ninja, compilers, ctest, builds, tests, git - all native Linux.
- Git is native (`/usr/bin/git`), invoked with `-C /mnt/d/Projects/MyOwnGameEngine` (branch `main`).
- LM Studio still runs on the Windows host, reached from WSL over localhost.
- LM Studio is the only Windows component still in use.
