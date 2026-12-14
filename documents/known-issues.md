# Known Issues & Recorded Reality

This document records the **actual** state of the project, separated from what the milestone names
suggest. It exists so the gap between "named" and "done" is visible, and so defects can be fixed one
by one.

Last verified: 2026-12-14 (**v1.0.0 shipped as the engine milestone, with the product 1.0 boundary
at Phase 10 (EV-111); post-v1.0 Phases 1-4 complete; Phase 5
P5.1-P5.6 complete; Phase 6 complete with 2-of-3 Shamir recovery, isolated-service guidance, and
the metadata policy; Phase 7 (asynchronous collaboration) is complete with 7.1 JSON merge preview,
7.2 asset reservations, 7.3 document history, 7.4 role handoffs, and the Git-plus-API review
guide; Phase 8a is activated (EV-95) and M8.0/M8.1 are delivered (SDL_GPU/ImGui spike on WSL
software Vulkan; hardware-GPU run pending; `voyabon-render2d` headless library with draw list,
camera, atlas metadata, CPU batcher, and `NullDevice`), while the pixel renderer and later
milestones are not started;
Phase 9 cross-platform builds and distribution is the active major phase (EV-97); P9.0 is
delivered (EV-98), P9.1 is complete (EV-99/EV-100/EV-101: native and hosted Windows engine/MCP
gates), P9.2 is complete (EV-102/EV-103: Windows vault and service with pinned libsodium, owner-only
ACLs, and AF_UNIX/TCP), and P9.3 is complete (EV-104/EV-105: full Windows CLI/GUI build, 54/54 native
and 55/55 hosted tests, release PDBs, ZIP+NSIS, green in hosted run 49247597561); P9.5 is complete
(EV-110: macOS 26 arm64 builds `Voyabon.app` + CLI, passes 59/59 tests, signs ad-hoc, and verifies
TGZ + DMG in run 49271131063); P9.4's pinned SteamRT4 SDK container gate is green in hosted run
49176511654 (58/58) with SteamOS Deck/Machine verification pending; P9.8's CLI/MCP cross-OS manifest
gate is green in hosted run 49247597561 at `81c4eec` (33/33 identical); Phase 10 (1.0 completion
and release, EV-111) is next and blocked on Phase 9; Phase 11 documentation/onboarding is queued
(EV-93); 2026 research review applied**). The
v1.0 card engine, MCP, DSL, agent loop, GUI editor,
and release hardening are complete and verified. Post-v1.0 Phase 1 added the typed `voyabon-api`
service layer and the headless `voyabon-editor` document/command foundation; MCP and CLI are
adapters. Phase 2 added the dockable role-workspace shell. Phase 3 added the asset pipeline, Art
browser/inspector, and card visual templates. Phase 4 added balance/replay analysis and the Design
workspace. Phase 5 P5.1 added `voyabon-service` (authenticated local JSON-RPC, scoped tokens, audit,
path/cap policy); P5.2 added the persistent approval queue with structured previews, stale re-review,
and exactly-once decisions.

P5.3 adds a **local dual-era MCP** surface: legacy stdio remains, and
`voyabon-service --mcp-http` hosts modern `2026-07-28` discovery, tools, resources, and
prompts over loopback HTTP with Bearer→scope/approval/audit mapping. External remote MCP
with OAuth 2.1/CIMD is still P5.7 (deferred). P5.4 adds the Code workspace (external
editors, project tree, DSL diagnostics, schema/API explorer, simulation controls, logs,
gate shortcuts) and `voyabon lsp` over stdio for DSL diagnostics/hover/completion. P5.5 adds the
five shipped Agent Skills, MCP `list_skills`/`get_skill`, `voyabon://skills/...` resources, the
`voyabon skills` CLI, the transcript-based `voyabon eval` harness with a held-out gate, and the AI
Ops control-plane panel. P5.6 adds server-side code mode (`code.search`/`code.execute`, generated
SDK, capability-bound QuickJS-ng, nested scope/audit/approval handling). Q-18 adds Wilson win-rate
intervals, low-sample warnings, and leave-one-card-out sensitivity to balance analysis; Q-19 adds a
tolerant project-wide ID index with duplicate/broken-reference findings and rename coverage. Phase 6
has started: the pinned-libsodium `voyabon-vault` library implements Argon2id master keys,
project-KEK wrapping, per-object DEKs, secretstream object encryption, versioned context-bound
headers, and crypto-shredding (EV-79); EV-80 adds canonical key-envelope JSON with passphrase
unlock and atomic `0600`/`0700` sealed-object file I/O. EV-82 adds the service-held key and
`vault.*`/`object.*` APIs; EV-83 adds bounded sealed history, text/JSON diff, delete-shredding, and
master-key rotation; EV-84 adds one-time project-bound recovery codes; EV-85 adds page-level key
`mlock`, core-dump suppression, and idle auto-lock; EV-86 adds opt-in sealed projects with
Git-visible ciphertext, a service-owned working tree while unlocked, and `project.sealStatus|seal|unseal`;
EV-87 adds project-KEK rotation, the code-like object/project view, service-mediated
`project.list|read|diff`, and `voyabon diff`/`export --plaintext`. EV-88 completes Phase 6 with
optional 2-of-3 Shamir recovery shares, isolated-service deployment guidance, and the explicit
metadata-leakage policy; same-UID access and plaintext manifest metadata are documented limits, not
open Phase 6 work. WSL has no TPM/Secret Service,
so passphrase + service-held key is the default. Phase 7 (asynchronous collaboration) is
complete: 7.1 JSON merge preview, 7.2 asset reservations, 7.3 document history, 7.4 role
handoffs, and the Git-plus-API review guide
([`collaboration.md`](collaboration.md)). Phase 8a is activated (EV-95): M8.0's SDL_GPU/ImGui
spike and M8.1's headless `voyabon-render2d` library are delivered; the pixel renderer and later
milestones are not started, and M8.2-M8.5 are paused while Phase 9 and Phase 10 run; M8.2/M8.3
are the 1.1 viewport. Phase 9 cross-platform
builds and distribution has delivered P9.0 (EV-98) and completed P9.1 (EV-101), and P9.2 is
complete (EV-102/EV-103); Phase 10 (1.0 completion and release, EV-111) is next and blocked on
Phase 9; Phase 11 documentation/onboarding is queued (EV-93).
EV-70 corrected SDL/ImGui/shader/Android assumptions and recorded
the WSL GPU probe. The direction (EV-55/EV-56/EV-57) is unchanged: card-first, typed API, MCP curated
compatibility, multi-workspace editor, asset/card-visual pipeline, secure object store, general 2D
deferred.

Manual windowed pass: card -> deck -> play (2026-12-06); Art/Play and Design/Play layouts were
launch-smoked under WSLg. The automated `voyabon-gui-interaction` gate covers the card override/save
workflow, the Code workspace refresh path, and AI Ops panel initialization; Balance/Replay controls
are covered by headless model tests. `ctest` = 59/59 green on Linux and 55/55 on Windows hosted (554
GoogleTest cases + gates; the Windows skip list is the four POSIX-only CLI shell gates);
`verify-determinism.sh` green (`-O0` vs `-O2` byte-identical, including `schema`, `balance`,
`matchup`, `merge`, `history`, `code sdk`, `code search`, `replay-verify`, and `replay-diff`);
ASan+UBSan and
TSan suites green;
`verify-install.sh` includes the installed modern MCP discover and docs/skill-resource checks.
clang-format is not installed in the current environment, so Phase 4/5/P5.5 files were checked
manually against the 100-column/4-space rules.

---

## 1. What is actually implemented (verified against source)

| Area | Reality |
|---|---|
| `src/core/` | Fixed-point Q16.16, FNV-1a + SplitMix64 RNG, flat state structs with JSON round-trip, project loader/validator, card `visual` bindings (template/art ids + overrides), exported JSON Schema 2020-12 for project files, a rules API whose only core action is `advance`. |
| `src/duel/` | The **real** current game engine: 2-player duel, strict alternation, HP, per-turn mana ramp with a cap, hand/deck/played, `damage`/`heal`/`draw` effects with self/enemy targets, a shared effect parser/resolver, cost-gated legal actions, effect-aware greedy deterministic policy, run loop, exported `duel.json`/effect schemas. |
| `src/replay/` | JSONL archive writer/reader (format v3 with per-tick state checksums), checkpoint + tail seek with checksum verification, deterministic match listing (`listMatches` with old/new format rejection), replay verification/divergence reports, `std::thread` mass-simulation. |
| `src/balance/` | Headless deck analysis (quantity-weighted mana curve, average cost, declared effect totals, missing cards), deterministic balance reports with Wilson win-rate intervals and low-sample warnings, signed run deltas, one-card leave-out sensitivity, seat-balanced matchup matrix with optional mirrors, atomic JSON report writers. |
| `src/vault/` | Phase 6 crypto and persistence primitives: Argon2id master keys with derived key IDs, project-KEK wrap/unwrap bound to project context, per-object DEKs, XChaCha20-Poly1305 secretstream in 64 KiB chunks, versioned header binding project/path/version/key ID/stream/size, move-only zeroized keys and crypto-shredding, canonical key-envelope JSON with passphrase unlock and optional recovery wraps, one-time project-bound recovery codes (Crockford base32 + checksum) and 2-of-3 Shamir recovery shares (project-bound `VYS1-...` shares with threshold/index metadata), atomic 0600/0700 sealed-object file I/O, master-key rotation (`rewrapKeyEnvelope`), and project-KEK header rewrap (`rewrapObject`) with sealed-object header/key-id introspection. The service owns the runtime key and object APIs. EV-86 adds opt-in sealed projects on top; EV-87 adds journal-backed project-KEK rotation; EV-88 adds Shamir shares. An isolated key service remains guidance, not a separate process. |
| `src/mcp/` | Hand-rolled dual-era server: legacy `2025-06-18` stdio (`initialize`, `ping`, `tools/*`) plus modern `2026-07-28` `server/discover`, `_meta`, `resultType`, resources, and prompts. Nineteen tools cover cards, build/check/simulation, schema, assets, templates, replay diagnosis, and skills. Allowlist, write gating, audit log, 1 MiB line cap. The service hosts the modern HTTP transport (P5.3); external remote MCP is P5.7. |
| `src/dsl/` | Card DSL compiler (`damage`/`heal`/`draw`, self/enemy targets), all-or-nothing writes, deterministic re-compile, and read-only in-memory project compiles with unsaved-buffer overrides for the LSP/GUI. |
| `src/lsp/` | Card DSL language server: Content-Length JSON-RPC over stdio, initialize/shutdown/exit, full-sync document lifecycle, compiler-backed publishDiagnostics, hover, and context-aware completion; project resolution from `--project`, initialization options, rootUri/workspaceFolders, or cwd. |
| `src/skills/` | Agent Skills parser/discovery: validated `skills/<name>/SKILL.md` frontmatter, `references/*.md` with containment/size caps, project > docs > cwd > install precedence, metadata JSON. Five shipped skills. |
| `src/eval/` | Transcript-based eval harness: focused JSON Schema validation, tool selection/required tools, check pass, turn/token budgets, skill presence, held-out aggregate; `evals/` suite + fixtures. |
| `src/code/` | Generated SDK/TypeScript from `describe()`, deterministic manifest/schema/docs search, `CodeRuntime` boundary, capability-bound QuickJS-ng runtime with script/output/call/time/memory caps, no ambient FS/network/process/std/os/timers. |
| `src/agent/` | `checkProject()` build-play-read-fix loop: compile -> load -> validate -> one match -> diagnostics. |
| `src/api/` | Typed `voyabon-api` client: project/card/deck/asset/template/simulation/authoring/check services, content-hash ETags, atomic writes, structured errors, schema manifest; MCP and CLI adapters. Asset services import images/fonts into `assets/` with authoritative `.meta.json` sidecars, FNV content hashes, tags/license/source, deterministic image probing, cached PNG thumbnails (pinned stb), reimport/delete reference guards, and schema export. Template services persist `templates/*.json` (canvas/layers/fonts/colors/nine-slice), validate asset references, guard card references, and export schema. Phase 4 adds `balance`, `matchup`, and `replayMatches` over the balance/replay libraries; Q-18 adds `sensitivity`, and Q-19 adds the tolerant `projectIndex` scan (duplicate ids, unresolved references, renamed files); Phase 7.1 adds the `mergeJsonDocuments` three-way merge/conflict helper. |
| `src/editor/` | Headless document tabs/selection/dirty state and bounded apply/undo/redo command stack; consumed by the Phase 2 editor shell. |
| `src/cli/` | `validate`, `schema`, `compile`, `lsp`, `check`, `run`, `archive`, `replay`, `simulate`, `balance`, `matchup`, `index`, `asset list|get|import|update|reimport|delete|references|thumbnail`, `template list|get|create|update|delete|references`, `skills list|get|validate`, `eval list|run`, `merge`, `history`, `handoff list|get|create|accept|decline|complete|cancel`, `diff`, `export --plaintext`, `approval list|get|approve|reject`, `code search|sdk|run`, and `token`/`service` commands; project operations go over the typed API, service-backed commands use `voyabon-service`. |
| `src/service/` | Authenticated local JSON-RPC service: `0600` UDS or loopback TCP, `service.hello` token handshake, `read`/`write`/`simulate`/`admin` scopes, role presets, immediate revocation, append-only deterministic audit, project-confined import/replay/report paths, request/response/simulation/job/connection caps, synchronous client, and a persistent approval queue with read-only structured previews, stale re-review, exactly-once decisions, owner-revocation handling, and restart-safe `executing -> failed` recovery. P5.6 adds `code.search`/`code.execute` with nested scope/write checks, audit, and approval queuing. EV-82/EV-83/EV-84/EV-85 add the service-held vault key, sealed `object.*` APIs with history/diff, master-key rotation, recovery codes, key hardening, and idle lock; EV-86 adds `project.sealStatus|seal|unseal`, the Git-visible `sealed/` store, and the service-owned working tree; EV-87 adds `vault.rotateProject`, `object.view`, `project.list|read|view|diff`, and the CLI diff/export adapters; EV-88 adds `vault.recoveryShamir`, share-based `vault.recover`, `recoveryMode: "shares"` creation, and rotation-preserved share sets; Phase 7 adds the read-only `project.mergePreview`, advisory `asset.lock|unlock|lockStatus` reservations enforced on asset writes (EV-90), the content-free audit-backed `project.history` view with actor/role, action, target, etag chain, and approval links (EV-91), and the service-only advisory `handoff.*` role queue with `handoff_id` history links (EV-92). |
| `src/gui/` | Dockable editor shell on the ImGui docking branch (pinned `5635ee04`): Home/Art/Design/Code/AI Ops/Play workspaces, document tabs, project/preview/inspector/diagnostics/console/balance/replay panels, draw-list hand cards, structured card/deck editors, undo/redo, API-backed atomic saves, post-save diagnostics, Art asset browser/inspector (catalog/filter/import, thumbnails/art preview, metadata editing, reimport, reference-guarded delete, missing-asset/template diagnostics), card visual template documents with canvas/layer editing, card visual bindings, runtime fonts, nine-slice, composed editor/duel-hand previews, a full per-card override editor, a deck builder with search/mana curve, a background balance dashboard with report/delta export, a matchup matrix table, a replay viewer with tick stepping/two-run comparison, a Code workspace (external-editor launch, project tree, DSL diagnostics, schema/API explorer, deterministic simulation controls, activity log, clipboard gate shortcuts), and an AI Ops control plane (service/token status, approvals with structured diffs and stale re-review, audit tail, Agent Skills/references, transcript evals). There is no embedded code editor, code-mode runtime, or artist scene editor yet. |
| `tests/` | GoogleTest suites plus the deterministic gates: asset import/sidecar/reference/thumbnail tests, asset browser/texture tests, template model/editor/composer tests, deck analysis/balance report/matchup tests, balance dashboard model tests, replay viewer navigation tests, LSP document/server/framing tests and the `voyabon-lsp-stdio` CLI gate, Code workspace and AI Ops model tests, skills/eval tests and the `voyabon-skills-eval` CLI gate, asset/template/skill MCP tests, a CLI template gate, JSON merge/service merge/asset-lock/document-history/handoff tests plus the local/service `voyabon-merge-cli`, `voyabon-history-cli`, and `voyabon-handoff-cli` gates, and a headless ImGui interaction test; fuzz (`voyabon-fuzz`) over the JSON loaders, DSL parser, MCP framing, and project loader; CLI/MCP/DSL/check/MCP-transport determinism gates (now including `balance`/`matchup`/`history`); performance budgets (`voyabon-performance`); GUI smoke. All run under the sanitizer builds. |

## 2. Where the documentation overstates the reality

- **"M6 - IDE shell"**: M6 itself did not deliver an IDE shell (it delivered a viewport, a DSL, and
  a check loop). The v1.0 Phase 4 added a basic IDE shell, and post-v1.0 Phase 3 added the card
  asset model, Art browser/inspector, and template editor. There is still no general scene/actor
  editor (Phase 8);
  windowed interaction is now covered by the headless ImGui gate for the override/save path (Q-09),
  with the remaining dialogs covered by model tests and smoke runs.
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
- **"security harness"**: MCP covers authorization, input validation, resource limits (EV-37), a
  1 MiB transport line cap, a recorded conformance run against the TypeScript MCP SDK (EV-46), and a
  deterministic fuzz gate over framing, loaders, the HTTP parser, and the DSL (EV-47/EV-73). P5.1
  adds a separate service boundary with token scopes, path policy, audit, and caps; P5.3 adds the
  opt-in loopback modern MCP HTTP endpoint with `_meta`/header/Origin/Bearer checks and service
  scopes/approvals. Neither is an OS sandbox (same-user token theft remains out of scope). The fuzz
  gate is mutation-based
  with a fixed seed/budget, not a coverage-guided campaign; see [`fuzzing.md`](fuzzing.md). There is
  no wall-clock rate limiter: the server is single-threaded and every request is bounded, but a
  client can issue many bounded requests; this is documented in
  [`mcp-conformance.md`](mcp-conformance.md), not hidden.
- **"MCP 2026-07-28"**: the modern subset is implemented locally (P5.3): stdio supports the
  `server/discover` probe and modern `_meta` requests, and `voyabon-service --mcp-http` serves
  stateless `server/discover`/tools/resources/prompts over loopback HTTP with JSON responses.
  Sessions, GET streams, SSE/subscriptions, MRTR, and tasks are not implemented. P5.7 external
  remote MCP/OAuth is deferred. Do not claim remote MCP.
- **"AI teaching layer"**: the P5.3 resources/prompts surface exists (`voyabon://manifest`, schema,
  docs, examples, project objects, reports; six prompts). P5.4 ships `voyabon lsp` and the Code
  workspace. P5.5 ships five `SKILL.md` skills with references, MCP `list_skills`/`get_skill`,
  `voyabon://skills/...` resources, the transcript-based `voyabon eval` harness, and the AI Ops
  control-plane panel. No fine-tuning is planned. `AGENTS.md`/`llms.txt` are documentation-only.
- **"General 2D engine"**: Phase 8a is activated (EV-95), the M8.0 SDL_GPU/ImGui spike exists, and
  M8.1 delivers the headless `voyabon-render2d` library. The pixel/paper renderers, shader
  toolchain, editor SDL_GPU migration, mobile path, and the Phase 8b runtime/scene systems do not
  exist. No `src/runtime/`, `src/physics2d/`, `src/audio/`, or `src/player/` code exists. Do not
  claim the renderer is implemented beyond the headless core.

## 3. Known defects (code)

Ordered by severity. Paths identify the affected area; line numbers are historical and may drift
after formatting.

| ID | Defect | Location | Impact | Status |
|---|---|---|---|---|
| D-01 | **Data race in mass-simulation**: workers write `result.allOk` and `result.totalActions` on a shared object with no lock/atomic. | `src/replay/src/replay.cpp:423-437` | UB under TSan; output happens to be stable because writes are commutative, but it is still undefined behavior. | **Closed** (EV-37) - per-worker partials reduced after join; TSan clean; `ReplaySim.ParallelAggregateMatchesSequentialWithUnevenDistribution`. |
| D-02 | **Signed integer overflow in damage resolution**: `totalDamage += static_cast<int32_t>(amount)` sums arbitrary effect amounts; then `hp - totalDamage`. | `src/duel/src/duel_state.cpp:421,426` (also `:344-350`) | UB; breaks determinism across optimization levels. Reachable via MCP `create_card` / `add_effect`. | **Closed** (EV-37) - `int64` accumulation + `[1, kMaxDamage]` validation; `DuelConfigLoader.RejectsSingleDamageAboveBound`, `RejectsDamageSumAboveBound`, `DuelRules.ApplyActionRejectsDamageSumAboveBound`. |
| D-03 | **`hp` truncation**: parsed as `int64 >= 1` with no upper bound, then cast to `uint32` and `int32`. | `src/duel/src/duel_config.cpp:93`, `src/duel/src/duel_state.cpp:282` | `hp > INT32_MAX` wraps negative. | **Closed** (EV-37) - `hp`/`starting_hand`/`draw_per_turn` bounded; `DuelConfigLoader.RejectsHpAboveBound`, `DuelState.CreateDuelRejectsOutOfRangeConfig`. |
| D-04 | **MCP has no resource limits**: `run_simulation` accepts unbounded `matches`/`jobs`; `create_card` accepts unbounded effects. | `src/mcp/src/tools.cpp:272-311`, `:140-215` | Denial-of-service by a connected client. | **Closed** (EV-37) - caps on `matches`, `jobs`, effects, and cost; `McpServer.RunSimulationRejectsOverLimitMatches`, `...OverLimitJobs`, `...AcceptsBoundaryJobs`, `CreateCardRejectsTooManyEffects`, `AddEffectRejectsWhenAtLimit`. |
| D-05 | **No project/replay format versioning**: JSON project files and JSONL logs carry no version field. | `src/core`, `src/replay` | Any format change silently breaks old projects/logs. | **Closed** (EV-37) - `format_version` in `project.json` and replay `match_start` (missing = 1, newer rejected); `ProjectLoader.MissingFormatVersionDefaultsToOne`, `ProjectLoader.FutureFormatVersionRejected`, `ReplaySeek.MissingFormatVersionRejectedAsPreMana`, `ReplaySeek.FutureFormatVersionRejected`. Replay is now v3 (EV-38/EV-73): v2 is readable (no checksums); v1 predates mana and is rejected rather than reinterpreted. |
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
| Q-04 | No `.clang-format` / `.clang-tidy` / `.editorconfig`. | Style is consistent by hand but unenforced. | **Closed** (EV-52) - configs added, whole C++ tree formatted, `format-check` target green; clang-tidy is opt-in. Phase 4 files were checked manually because clang-format is not installed in the current environment. |
| Q-05 | No `install()` / packaging / third-party license aggregation. | Not distributable. | **Closed** (EV-53) - runtime install rules, CPack TGZ + SHA256, and `LICENSES/` + `THIRD_PARTY_NOTICES.md`; `verify-install.sh` green. |
| Q-06 | No full CI matrix yet (Windows, macOS, and CLI/MCP cross-OS gates only). | A red commit is possible outside the covered subset; acceptable only while the discipline holds. | **Closed for the Windows engine/MCP gate** (EV-101) - the promoted `windows-engine.yml` runs on `main` pushes and pull requests and passed 29/29 on `windows-2025-vs2026` (commit `2898a7b`). The first run exposed an `actions/checkout` SHA-256 incompatibility, worked around with a plain clone. P9.8 adds `linux-cross-os` (full CLI/MCP release build, GUI off) and `cross-os-determinism` to the same workflow, green in run 49247597561. P9.5 adds `.github/workflows/macos-arm64.yml`, green in run 49271131063 (59/59, signed `.app` + DMG). The full Linux sanitizer/determinism/install matrix, SteamOS hardware/container jobs, and remaining packaging jobs are still planned, so the local `./verify.sh` gate remains authoritative for those. |
| Q-07 | README/roadmap/AIHelper duplicated status prose. | Drift; mitigated by this restructure (single source per topic). | Mitigated. |
| Q-08 | Cross-architecture / big-endian determinism is untested. | The stated goal is bitwise-identical across machines; only x86-64 is exercised. | Open - Phase 9's same-architecture cross-OS gate (Windows x64 vs Linux x86_64; macOS arm64 separately) is automated for 33 CLI/MCP outputs by `tests/cross_os_determinism.cmake` + `tests/compare_cross_os_manifests.cmake` and the `linux-cross-os`/`cross-os-determinism` jobs, green in hosted run 49247597561 at `81c4eec` (33/33 identical). The MCP `jobs.maximum` follows hardware concurrency, so runner-size parity is required until Phase 10 fixes it. Cross-architecture remains open; macOS arm64 is now available, so run `verify-determinism.sh` with `VOYABON_SECOND_CLI_BIN` against it when the gate is scheduled. |
| Q-09 | No automated GUI interaction test. | Editor model, persistence, and save/reload are headless-tested, but the windowed sidebar/editor/dialogs were exercised only by launch smoke and manual click-through. The first manual pass found that new cards could not be played because decks were read-only; fixed by the EV-51 deck editor. | **Closed** (EV-64/EV-74) - `voyabon-gui-interaction` draws the real panels in a backend-free ImGui context and drives pointer events against instrumented widgets through the per-card override/save workflow and the Code workspace refresh callback. Dialogs outside those paths are still covered by smoke/headless model tests. |
| Q-10 | No typed API; card/deck/simulation mutation logic is repeated across MCP handlers, CLI commands, and the GUI editor models. | Duplicate logic can drift, and every new client adds another mutation path. | **Closed** (EV-59/EV-60) - `voyabon-api` services, typed results, ETags, schema, headless tests; MCP, CLI, and GUI card/deck saves use the API. |
| Q-11 | The GUI lacked a document model, docking, role workspaces, asset pipeline, and card visual templates. | Artists/designers/coders could not work in role-specific workflows. | **Closed** (EV-60/EV-61/EV-62/EV-63/EV-64) - dockable shell, workspaces, asset pipeline/browser, card visual template model/API/editor, runtime fonts, composed previews, full per-card overrides, MCP/CLI asset/template adapters, and automated interaction coverage. |
| Q-12 | Sealed-project storage exists but is opt-in and service-only; plaintext projects remain readable by any process with filesystem access, and the unlocked sealed working tree is same-UID plaintext. | The desired "API-only object access" model is only enforceable for a sealed project while the working tree is absent (locked); same-UID access remains outside the boundary. | **Closed** (EV-88) - Phase 6 delivered the authenticated service, vault crypto, service-held key, scoped `object.*`/`vault.*`, master-key/project-KEK rotation, recovery codes and Shamir shares, key hardening, sealed-project migration, code-like views, and diff/export. Same-UID access to an unlocked service/working tree and plaintext metadata are documented limits ([`service-security.md`](service-security.md) sections 13-14), not open Phase 6 work. Card JSON stays plaintext by default. |
| Q-13 | No general 2D runtime, scene/actor editor, physics, or audio; the GUI still renders game content through ImGui draw lists and SDL_Renderer. | Voyabon cannot render general 2D scenes or run a 2D game outside the card-specific UI. | Phase 8a activated (EV-95), M8.0 spike and M8.1 headless `voyabon-render2d` library delivered (EV-96): draw list, camera, atlas metadata, stable sort/cull, CPU quad batcher, `NullDevice`, 26 tests. Hardware-GPU verification, the pixel/paper renderers (M8.2/M8.4), editor SDL_GPU migration (M8.3), mobile path (M8.5), and all runtime/scene systems remain; M8.2-M8.5 are paused while Phase 9 and Phase 10 run, and M8.2/M8.3 are the 1.1 viewport. |
| Q-14 | No per-tick simulation state checksum or replay divergence report. | Desync/regression diagnosis relies on checkpoints and logs; the first divergent tick is not identified automatically. | **Closed** - replay format v3 records initial/action/checkpoint/final checksums; `verifyReplayChecksums`/`compareReplays`, `voyabon replay-verify|replay-diff`, and MCP `diagnose_replay` report the first divergent tick. |
| Q-15 | AI Ops control-plane workflows and UI are missing. | The teaching surface has resources/prompts, a working LSP, five skills, and an eval harness, but sessions/tokens/audit/approvals/skills would not be surfaced in one AI Ops panel. | **Closed** (EV-76) - the AI Ops workspace adds a headless `AiOpsConsole` and panel over service/token status, approvals/diffs with stale re-review, audit tail, Agent Skills/references, and transcript evals. Token creation/revocation remains in `voyabon token`; code mode is delivered separately (Q-20). |
| Q-16 | External remote MCP `2026-07-28` (OAuth/CIMD/TLS) is not implemented. | Internet-facing MCP/auth is unavailable; local clients use stdio or loopback HTTP. | Partially closed - local modern dual-era MCP is implemented (stdio probe + `voyabon-service --mcp-http`); P5.7 external OAuth/CIMD remains deferred. |
| Q-17 | Sealed-project opt-in and project-KEK rotation exist; whole-project storage is the service working tree plus `sealed/` ciphertext. | Project files are ciphertext at rest for sealed projects and the project KEK can be rotated, but same-UID readers can access the unlocked working tree and the manifest metadata remains plaintext. | **Closed** (EV-88) - `voyabon-vault` delivers Argon2id master keys, KEK/DEK envelope encryption, XChaCha20-Poly1305 secretstream, context-bound headers, crypto-shredding, envelope persistence/passphrase unlock, one-time recovery codes and 2-of-3 Shamir shares, atomic `0600`/`0700` sealed-object I/O, master-key and project-KEK rotation, and page-level key `mlock`; the service holds the key, disables core dumps, idle-locks, and exposes admin `vault.*` plus scoped `object.*`, sealed projects, views, and diff/export. The unlocked working tree is same-UID plaintext and the manifest is plaintext by design; both are documented limits ([`service-security.md`](service-security.md) sections 13-14). |
| Q-18 | Balance reports lack confidence intervals, sample-size warnings, and sensitivity analysis. | Deterministic point estimates can overstate confidence; small runs may mislead. | **Closed** (EV-78) - integer Wilson 95% intervals per player, `low_sample_size` warnings below 400 matches, and `voyabon sensitivity`/`api::Client::sensitivity` leave-one-card-out variants. Sensitivity is a deterministic paired experiment, not causal proof. |
| Q-19 | Asset/template ID robustness is incomplete: no duplicate-ID detection, move/rename reference tests, or project-wide ID index. | Copy/move mistakes can break references, the classic Unity/Godot failure mode. | **Closed** (EV-78) - `api::Client::projectIndex`/`voyabon index` scan cards/decks/assets/templates, report duplicate ids and unresolved card/asset/template/deck/duel references, and tolerate malformed files; tests cover card/deck/template/asset-sidecar renames and duplicate ids. |
| Q-20 | Code mode is a QuickJS-ng prototype, not a sandbox; there is no hardened WASM/Deno runtime, and the legacy stdio MCP server does not expose `execute`. | A language-runtime escape would be a real vulnerability; the current boundary is the exposed host function list plus service scopes/approvals/audit, not process isolation. | Accepted for P5.6 (EV-77): no ambient FS/network/process/std/os/timers, per-call scopes/audit, caps, queue-mode writes previewed/enqueued. QuickJS-in-WASM/Wasmtime or a Deno subprocess remains the hardening path. Code-mode MCP tools are service-only, so the stdio eval catalog has no code-mode task; `voyabon-service-code`/`voyabon-mcp-http` cover it until a recorded transcript exists. |
| Q-21 | Cross-platform builds are not complete: SteamOS, Linux packaging, and ChromeOS targets are missing. | The project cannot produce SteamOS binaries today; macOS, Windows, and WSL Linux are verified. | **In progress** (Phase 9, EV-97/EV-98/EV-99/EV-100/EV-101/EV-102/EV-103/EV-104/EV-109/EV-110): `voyabon-platform` exists with tested POSIX and Windows file/lock/random/process/argv/spawn/socket/directory primitives; vault storage and the service file stores/locks use it; CMake presets, the pinned libsodium MSVC archive, portable CMake gates, engine-only component options, and a portable Wilson interval exist. The native MSVC 14.52 + Ninja engine/MCP subset and the promoted hosted `windows-2025` engine/MCP workflow both pass 29/29 tests, the fixed-seed MCP output matches Linux x86_64, and the clang-cl 20 + xwin cross-build is green. P9.2 adds the Windows vault and the full service transport (AF_UNIX/TCP, MCP HTTP, owner-only ACLs, audit appender, reparse containment): `windows-vault-msvc-release` passes 30/30 and `windows-service-msvc-release` passes 44/44 natively, and both hosted jobs are green. P9.3 adds the full Windows CLI/GUI build (GUI-subsystem SDL_main, shared DPI/long-path/UTF-8 manifest, release PDBs, ZIP+NSIS package gate): `windows-msvc-release` passes 54/54 natively (four POSIX-only CLI shell gates skipped) and 55/55 in hosted run 49247597561 at `81c4eec`; the hosted `windows-full` job was first green in run 49165253187 at `f5d968b` (EV-105). P9.4 adds a pinned SteamRT4 SDK container gate (`verify-steamrt4.sh`, `linux-steamrt4.yml`); it is green in hosted run 49176511654 (58/58) with SDL Wayland/X11/Vulkan asserted, while SteamOS Deck/Machine verification remains pending. P9.5 adds the hosted `macos-26` arm64 gate: 59/59 tests, `Voyabon.app` + CLI, ad-hoc signed TGZ + DragNDrop DMG, green in run 49271131063 at `f8daf1d` (EV-110); notarization remains a follow-up. P9.8 adds the CLI/MCP cross-OS manifest gate: 33 fixed-seed outputs are hashed by `tests/cross_os_determinism.cmake`, `windows-full` and the new `linux-cross-os` job upload manifests, and `cross-os-determinism` compares them; the gate is green in hosted run 49247597561 at `81c4eec` (33/33 identical). Still open: the hosted Linux sanitizer/package matrix, the P9.4 hardware check, P9.6-P9.7 platform builds/packages, and the remaining P9.8 verification scope. |
| Q-22 | Platform-specific limits: Windows AF_UNIX paths are short and core-dump suppression is best-effort, macOS notarization is pending, SteamOS is immutable, and ChromeOS Crostini has variable GPU acceleration. | A naive port would overstate security or break distribution. | Phase 9 must implement/record these limits in [`platforms.md`](platforms.md) and [`service-security.md`](service-security.md); do not claim parity until the tests land. P9.0 provides the platform boundary; P9.2 adds protected owner-only DACLs (files, directories, lock files, sockets), the AF_UNIX/TCP service and MCP HTTP transport, case-insensitive reparse-safe containment, `LockFileEx`/`MoveFileEx`, and WER no-UI best-effort hardening, with the service-backed suites green on Windows (EV-102/EV-103). Windows core dumps remain system policy (`dump_policy_best_effort`). P9.5 implements the macOS `SO_NOSIGPIPE`/`sun_len`/`_NSGetExecutablePath` fixes and the ad-hoc signed app/DMG package smoke, while macOS notarization, SteamOS, and ChromeOS limits remain open. P9.4's pinned SteamRT4 SDK build gate is green natively and hosted, but SteamOS Deck/Machine and display/gamescope/Vulkan runtime verification remain pending. |
| Q-23 | No player/build-deploy path: AI can design, make, test, and compile project content, but the GUI Play view is editor-only and no packaged runnable game exists. | The 1.0 definition requires AI to design, make, test, build, and deploy; without a player/export path the loop stops before deploy. | Open - scheduled for Phase 10 (EV-111): add `voyabon-player`, `voyabon init`, a deterministic `build/<project>/` package with a manifest, and a recorded real-agent acceptance run. |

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
was later closed by EV-64's headless ImGui pointer-interaction gate.

Post-v1.0 direction is recorded in EV-55/EV-56/EV-57: the card-game engine remains primary; the
typed API, multi-workspace editor, asset/card-visual pipeline, permissions/AI Ops, secure object
store, and async collaboration are planned in `roadmap.md`. P5.1 delivered the service/token/audit
foundation; P5.2 added the approval queue and structured diffs; P5.3 added local dual-era MCP; P5.4
added the Code workspace and `voyabon lsp`; P5.5 added Agent Skills, evals, and the AI Ops control
plane. The general 2D engine is deferred, not cancelled.

Phase 3 foundation (EV-61) adds the headless asset pipeline: deterministic image/font import into
`assets/` with authoritative `.meta.json` sidecars, FNV content hashes, tags/license/source,
image probing via pinned stb, cached nearest-neighbor PNG thumbnails under `assets/.cache/`, ETag
metadata updates, reimport, card/template reference guards, JSON Schema, CLI commands, and optional
card `visual.template`/`visual.art` ids. EV-62 adds the Art workspace asset browser/inspector over a
headless `AssetBrowser` model: filter, import, thumbnail/art preview with an SDL texture cache,
metadata editing, reimport, reference-guarded delete, and missing-asset/template diagnostics. EV-63
adds the card visual template model/API, template documents/editor, card visual bindings, runtime
font loading, nine-slice, composed editor/duel-hand previews, and text-overflow diagnostics. EV-64
completes Phase 3 with the full per-card override editor/validation, asset/template MCP tools, CLI
template commands, and the headless ImGui interaction gate. Asset binaries are stored in Git
unchanged; LFS or a content-addressed store remains a future decision.

Post-v1.0 Phase 4 is complete (EV-65/EV-66): `voyabon-balance` deck analysis, deterministic balance
reports/deltas, the Design workspace deck builder and background balance dashboard, the seat-balanced
matchup matrix, the replay viewer with two-run comparison, `voyabon balance`/`voyabon matchup`, and
headless/API/CLI coverage. Reports are derived artifacts under Git-ignored `reports/`; matrix runs are
sequential per deck pair with deterministic jobs inside each pair and have no cancellation.

Post-v1.0 Phase 5 P5.1/P5.2/P5.3/P5.4/P5.5 is implemented: `voyabon-service` with UDS/loopback TCP
JSON-RPC, per-project tokens and `read`/`write`/`simulate`/`admin` scopes, role presets,
deterministic audit, path policy, caps, and the persistent approval queue. P5.3 adds the
opt-in modern MCP `2026-07-28` loopback HTTP surface with Bearer→scope/approval mapping,
teaching resources/prompts, and Q-14 replay checksums/divergence. P5.4 adds the Code
workspace (external-editor launch, project tree, DSL diagnostics, schema/API explorer,
deterministic simulation controls, activity log, clipboard gate shortcuts) and
`voyabon lsp` over stdio (compiler-backed diagnostics, hover, completion). P5.5 adds the
Agent Skills/eval harness and the AI Ops control plane (token scopes, approvals/diffs,
audit, skills, evals). The service is
a policy/audit boundary, not an OS sandbox; see [`service-security.md`](service-security.md).
Queued-agent writes are previewed, persisted, and decided exactly once by an admin; stale
previews require re-review. Code mode is delivered (P5.6); external remote MCP remains deferred;
Phase 6 is complete (EV-88) and Phase 7 is complete (EV-89/EV-90/EV-91/EV-92/EV-94).

Post-Phase 5 quality items are complete (EV-78): balance reports expose per-player Wilson 95%
win-rate intervals and a `low_sample_size` warning below 400 matches; `voyabon sensitivity` runs
one leave-one-card-out variant per (card, deck) pair with integer-only deltas; and `voyabon index`
scans the whole project for duplicate ids, unresolved card/asset/template/deck/duel references,
and malformed files while remaining tolerant of invalid projects.

Phase 6 is complete (EV-79/EV-80/EV-82/EV-83/EV-84/EV-85/EV-86/EV-87/EV-88). The `voyabon-vault`
static library (pinned
libsodium 1.0.22 via an autotools `ExternalProject`) implements Argon2id passphrase master keys with
derived key IDs, project-KEK wrap/unwrap bound to project context, per-object DEKs,
XChaCha20-Poly1305 secretstream in 64 KiB chunks, versioned object headers bound to
project/path/version/key ID/stream/size, and move-only zeroized keys with crypto-shredding. EV-80
adds canonical key-envelope JSON (salt/KDF params, master key id, wrapped project KEK),
`createKeyEnvelope`/`unlockProjectKey`, private atomic file writes (`mkstemp` 0600, fsync, rename;
missing directories 0700), and `writeSealedObject`/`readSealedObject` with bounded reads and
file-context errors. EV-82 adds the service-held `VaultKeyHolder` and admin `vault.*` lifecycle plus
scoped `object.list|read|write|delete`; EV-83 adds bounded sealed-history, read-by-etag,
text/JSON diff, delete-shredding, forced re-key cleanup, and `vault.rotate` (rewrap the project KEK
under a new passphrase); EV-84 adds one-time project-bound recovery codes (create/recover/re-mint);
EV-85 adds page-level key `mlock`, core-dump suppression, and idle auto-lock; EV-86 adds sealed
projects; EV-87 adds project-KEK rotation, the code-like object/project view, and CLI diff/export;
EV-88 adds 2-of-3 Shamir recovery shares (`vault.create` `recoveryMode:"shares"`,
`vault.recoveryShamir`, share-based `vault.recover`, rotation preservation), isolated-service
deployment guidance, and the metadata-leakage policy. The 22 `voyabon-vault`, 20
`voyabon-vault-service`, and 9 `voyabon-project-seal` tests cover the
crypto boundary, persistence, recovery codes and Shamir shares/checksum/project binding, history/diff,
master-key and project-KEK rotation (including journal recovery), key locking, scope gating, audit
redaction, object/project view diagnostics, sealed-project migration/reseal/tamper/idle cleanup, and
unseal. The deterministic fuzz gate adds envelope-parser (with recovery), recovery-code,
recovery-share, sealed-object, and sealed-project manifest mutation targets.

Phase 7 is complete (EV-90/EV-91/EV-92/EV-94). 7.1 adds a deterministic three-way JSON merge
(`mergeJsonDocuments`), a read-only `project.mergePreview` service method with JSON Pointer
conflicts, and local/service `voyabon merge` adapters; applying a merged document still goes
through the typed API with `expectedEtag`. 7.2 adds persistent advisory asset reservations
(`asset.lock|unlock|lockStatus`) under `.voyabon/asset-locks.json` (0600, flock-guarded,
stale-owner takeover, admin force-unlock), enforced before queued previews and again at dispatch;
lock operations themselves are not queued. 7.3 adds an audit-backed, content-free document history
view: change metadata (actor/role, action, document or asset, etag chain, approval link) is written
to the existing append-only audit log, `project.history` returns a bounded newest-first timeline,
and `voyabon history` exposes local and service modes. It works for sealed projects and while the
vault is locked because it never stores or returns document content. 7.4 adds durable role
handoffs (`handoff.create|list|get|accept|decline|complete|cancel`) under
`.voyabon/handoffs.json` (0600, flock-guarded, 4096-entry cap): a card/deck/template/asset is
targeted at a role, accepted by a matching-role token, and completed or closed with admin force;
handoffs are advisory and never lock assets, grant scopes, or bypass approvals. Events are linked
into `project.history` with `handoff_id`. It works sealed/locked. EV-94 closes Phase 7 with the
Git-plus-API review guide in [`collaboration.md`](collaboration.md), covering ETag write
discipline, merge previews and applying clean results, asset reservations, history/diffs,
approvals, role handoffs, sealed-project review, and the advisory limits.

Remaining, in order:

1. **Phase 9** - cross-platform builds and distribution (EV-97): P9.0 delivered (EV-98), P9.1
   complete (EV-101: native + hosted engine/MCP gate), P9.2 complete (EV-102/EV-103:
   Windows vault and service), P9.3 complete (EV-104/EV-105: full Windows CLI/GUI build, 54/54
   native and 55/55 hosted tests, PDBs, ZIP+NSIS; hosted full job green), and P9.5 complete
   (EV-110: macOS 26 arm64, 59/59 tests, ad-hoc signed `Voyabon.app` + TGZ/DMG, run 49271131063).
   P9.4's pinned SteamRT4 SDK container gate is green in hosted run 49176511654 (58/58, SDL
   Wayland/X11/Vulkan asserted); Deck/Machine verification is pending. Remaining: P9.4
   hardware/display verification, P9.6 major Linux via manylinux_2_28, P9.7 ChromeOS Crostini, and
   the remaining P9.8 cross-OS verification. The hosted Windows engine/MCP, vault, service, full,
   macOS, and CLI/MCP cross-OS gate workflows are green; the wider public-repo CI matrix,
   full-product fixed-seed evidence, and the remaining P9.8 verification scope remain. Phase 9 is
   frozen and is not reordered. Target matrix and recipes are in [`platforms.md`](platforms.md).
2. **Phase 10** - 1.0 completion and release (EV-111): blocked on Phase 9 exit. Adds the missing
   player/build-deploy path (`voyabon-player`, `voyabon-gui --play`, deterministic
   `build/<project>/` packaging), `voyabon init`, a recorded real-agent design -> deploy acceptance
   run, the MCP `jobs.maximum` fix, and a minimal tagged release. Q-23 closes with this phase. The
   viewport (M8.2/M8.3) is 1.1, not 1.0.
3. **Phase 8a M8.2/M8.3** - the 1.1 viewport: pixel renderer, editor SDL_GPU migration, Play
   viewport, hardware-GPU validation. M8.2-M8.5 stay paused through Phase 10. M8.4/M8.5 and every
   Phase 8b runtime/scene system follow later.
4. **Phase 11** - documentation, onboarding, and project presentation: queued after Phase 10 and
   Phase 8a M8.2/M8.3 with a presentable GUI/viewport (EV-93); the README rewrite uses real
   renderer-era screenshots, a Godot-style quick start/visual layer, and Unreal-style
   source-build/platform/branch/licensing detail, with contribution/security/support docs.

Open quality items, not phase gates: **Q-08** cross-architecture/big-endian determinism is now
testable with the macOS arm64 gate and `VOYABON_SECOND_CLI_BIN` when a second architecture is
available; **Q-20** code-mode hardening (WASM/Wasmtime or Deno) applies only if the threat model
requires process isolation.

Unplanned, non-defect gaps (multiplayer/cross-play, full card-game interaction depth, runtime game
UI, save/meta progression, localization, meta formats, plugin/store ecosystem, and consented
datasets) are recorded in [`gap-register.md`](gap-register.md). They are **not scheduled**, do not
change the order above, and must not be started before Phase 8 is activated.

There are no open P0/P1 defects, D-09/Q-04/Q-05 are closed, and the v1.0 milestone phases are
complete. v1.0.0 is shipped; post-v1.0 Phases 1-4 and Phase 5 P5.1-P5.6 are complete; Phase 6 and
Phase 7 (asynchronous collaboration, including the Git-plus-API review guide) are complete.
Phase 8a is activated (EV-95) with M8.0/M8.1 delivered; hardware-GPU verification and M8.2-M8.5
remain (paused through Phase 9 and Phase 10). Phase 9 cross-platform builds and distribution has
delivered P9.0 (EV-98), completed P9.1 (EV-101), completed P9.2's vault and service gates (EV-103),
completed P9.3 (EV-104/EV-105: full Windows CLI/GUI, 54/54 native and 55/55 hosted, PDBs, ZIP+NSIS,
hosted full job green), and completed P9.5 (EV-110: macOS arm64 `.app`/DMG). Phase 10 (1.0
completion and release, EV-111) is next; Phase 8a M8.2/M8.3 is the 1.1 viewport; Phase 11
documentation/onboarding is queued (EV-93).
Q-12/Q-14/
Q-15/Q-17/Q-18/Q-19 are closed; Q-16 is partially addressed (local modern MCP
exists; external OAuth is deferred), and Q-13/Q-20/Q-21/Q-22/Q-23 record the remaining open work.

Each item should land with a test where practical, and a decision entry in
[`AIWorkflow.md`](AIWorkflow.md) where it changes project knowledge.
