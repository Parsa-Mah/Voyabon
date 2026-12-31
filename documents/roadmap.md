# Voyabon Roadmap

Forward-looking plan only. Completed work is recorded in
[`AIWorkflow.md`](AIWorkflow.md); the verified current state and defects live in
[`known-issues.md`](known-issues.md). Completed phases are removed from the active plan and may
remain only as compact exit-criteria records; update `AIHelper.md` and the relevant design docs
when a phase closes.

- **Vision source of truth:** [`blueprint.md`](blueprint.md)
- **Canonical status:** [`status.md`](status.md) owns current phase state, test/artifact counts,
  open audit items, and deferred external checks. [`known-issues.md`](known-issues.md) section 6
  holds the audit backlog; [`AIWorkflow.md`](AIWorkflow.md) holds the append-only evidence log.
- **Last updated:** 2026-12-31 (EV-173 completed M8b.1: action-event dispatch, deterministic
  fixed-point 2D collision/physics, typed sprite/atlas/animation format 1 documents with
  deterministic atlas packing/cache-path derivation, animation playback/events, tilemaps,
  particles, audio command boundary (`NullAudioBackend` + optional SDL3 adapter), reference
  guards, 49 runtime tests, and a second runtime fuzz target; M8b.0 was completed in EV-172 with
  `voyabon-runtime` + `voyabon-runtime-render2d`, 31 runtime tests, and a runtime fuzz target;
  M8b.2 is next and M8b.2-M8b.5 are not started. EV-171 recorded the Phase 8b research in
  `documents/2d-runtime.md` and `documents/ai-first-research.md`. EV-170 activated Phase 8b
  runtime/scene/authoring with milestones M8b.0-M8b.5 and fixed exit criteria, including G-10
  live hot-reload/tuning and G-11 runtime profiler/frame debugger. Previously EV-168/EV-169
  activated and delivered Phase 20 G-24 asset storage: binary media assets use Git LFS via
  `.gitattributes`, the nine current PNG assets were converted forward-only without rewriting
  history, all CI checkouts fetch LFS objects, and a portable `voyabon-lfs-assets` ctest gate
  checks rules/pointers; compiled render2d shader artifacts stay in plain Git and no bundled
  content, dependency, or format changed. EV-166/EV-167 delivered Phase 19 G-16 player
  tutorial/onboarding; EV-165 closed Phase 16 G-22/Q-08 hosted confirmation; EV-162/EV-163
  delivered Phase 18 G-08 meta formats; EV-160/EV-161 delivered Phase 17 G-09 AI opponent depth;
  EV-156 recorded the remaining product decisions: web export (G-21) and opt-in
  telemetry/crash reporting (G-20) remain in scope but unscheduled.)
- **Starting point:** `v1.0.0` is released (Phase 10 complete, EV-127; development-environment/
  toolchain framing confirmed by EV-142). Phases 1-7, 9, 10, 11 (EV-147), 12 (EV-146), the bounded
  Phase 13 G-05 play-interaction slice (EV-153), Phase 14 G-05 runtime UI (EV-154), Phase 15
  G-06 save/load/player profile/meta progression (EV-157/EV-158), bounded Phase 16 G-22/Q-08
  cross-architecture determinism (EV-159; EV-165 hosted confirmation), Phase 17 G-09 AI opponent
  depth (EV-160/EV-161), Phase 18 G-08 meta formats (EV-162/EV-163), Phase 19 G-16 player
  tutorial/onboarding (EV-166/EV-167), and Phase 20 G-24 asset storage Git LFS migration
  (EV-168/EV-169) are complete. Phase 8a renderer/editor slices are delivered
  locally with hosted Windows DXBC/macOS MSL shader smoke confirmed (EV-151), Windows D3D12
  hardware-GPU renderer validation recorded (EV-152), and interactive GUI/player hardware
  validation recorded on Windows D3D12 hardware (EV-155; Linux hardware Vulkan validation
  pending); Phase 8b (runtime, scene, authoring, including G-10/G-11) is active (EV-170;
  milestones M8b.0-M8b.5; previously deferred by EV-157): M8b.0 is complete (EV-172), M8b.1 is
  complete (EV-173), and M8b.2-M8b.5 are not started; Phase 8b system research is recorded in
  EV-171 (`documents/2d-runtime.md`, `documents/ai-first-research.md`) and M8b.0/M8b.1
  implementation details in §4.11/§4.12 and EV-172/EV-173; `v1` remains the current line;
  remaining mobile on-device/iOS validation is deferred (EV-139).
  Platform breadth is frozen (EV-142) except web export (G-21) in scope (EV-156; unscheduled,
  console deferred).
- **Product direction:** card-game-first. Phase 15 G-06 player persistence/meta progression is
  delivered (EV-157/EV-158); Phase 16 G-22/Q-08 cross-architecture determinism is delivered
  (EV-159; EV-165 hosted confirmation); Phase 17 G-09 AI opponent depth is delivered
  (EV-160/EV-161); Phase 18 G-08 meta formats is delivered (EV-162/EV-163); Phase 19 G-16 player
  tutorial/onboarding is delivered (EV-166/EV-167); Phase 20 G-24 Git LFS asset storage migration
  is delivered (EV-168/EV-169); Phase 8b (general 2D runtime/scene/authoring, including G-10/G-11)
  is active (EV-170; milestones M8b.0-M8b.5), with M8b.0 complete (EV-172), M8b.1 complete
  (EV-173), and M8b.2-M8b.5 not started; Phase 8b research is recorded in EV-171
  ([`2d-runtime.md`](2d-runtime.md),
  [`ai-first-research.md`](ai-first-research.md)); the renderer foundation is described in
  [`2d-renderer.md`](2d-renderer.md). Other unplanned gaps and the EV-156 decisions plus
  EV-157/EV-158/EV-159/EV-160/EV-161/EV-162/EV-163/EV-165/EV-166/EV-167/EV-168/EV-169/EV-170/EV-171/EV-172/EV-173/
  EV-171/EV-172/EV-173 updates are recorded in [`gap-register.md`](gap-register.md); only Phase 8b (with
  G-10/G-11) is active, and no other gap work is scheduled.

---

## Scope and quality bar

The post-v1.0 product is an AI-native card-game development environment used by artists, designers,
coders, and AI agents. The engine stays deterministic and headless-first; the editor is a client of
the same typed API.

Every phase must preserve:

1. Deterministic simulation and byte-identical machine-readable output.
2. Headless testability: no feature requires a display to validate its models.
3. Plain-text JSON as the card project format until a project explicitly opts into sealed storage.
4. One mutation path through the typed API; MCP is a compatibility adapter.
5. Structured errors, schema export, and documented format versions.
6. `ctest`, sanitizer, determinism, formatting, and install gates green.
7. Cross-platform builds stay deterministic per architecture: Windows x64 and Linux x86_64 produce
   identical game-state checksums; macOS arm64 is verified separately (EV-97; bounded Phase 16/EV-159
   adds the x86_64-vs-arm64 manifest comparison, hosted-green EV-165 with 47 outputs identical;
   big-endian remains untested).

Not in scope for this roadmap: product networking, real-time collaborative editing, 3D, and a full
general-purpose 2D engine before Phase 8. Hosted CI for public-repository build/test gates is now in
scope (EV-97); local MCP transports and the opt-in loopback service remain in scope, and
internet-facing remote MCP is a deferred decision (P5.7).

---

## Target architecture

```
CLI / GUI / external agent / AI
        |
        +--> Typed Voyabon API
        |      |- project, card, deck, simulation, balance, matchup, replay, authoring, check services
        |      |- typed requests/responses, stable errors, versions/ETags
        |      |- document/command layer for editor clients
        |      |- auth, scopes, audit, approvals (P5.1/P5.2)
        |      |- object store (plaintext cards now; encrypted vault later)
        |
        +--> MCP adapter (curated workflow tools -> typed API)
        |      |- legacy stdio 2025-06-18 (compatibility)
        |      |- modern 2026-07-28 local HTTP (P5.3)
        |      |- resources/prompts for docs, schema, examples, skills (P5.3)
        |
        +--> Code Mode (optional; generated SDK -> typed API; P5.6)
        |
        +--> AI context/teaching layer
               |- describe() manifest with examples/invariants/errors
               |- AGENTS.md, llms.txt, AIHelper.md, documents/ai-context.md
               |- Agent Skills (SKILL.md) + evals
```

Two operating modes:

- **Embedded card mode (default):** CLI, GUI, and MCP link the typed API in-process. Card JSON stays
  plaintext and git-friendly.
- **Service mode (sealed projects):** a local API service holds the vault key; clients connect
  through authenticated calls. Raw object files are ciphertext.

Phase 9 adds an internal **`voyabon-platform`** layer for file I/O, locks, permissions/ACLs,
sockets, UTF-8 paths, random bytes, console/argv handling, and process spawn. It is shared by the
vault, service, CLI, GUI, and MCP; it is not a mutation path and does not change the typed API. The
target matrix and recipes are in [`platforms.md`](platforms.md).

---

## Phase 5 - AI Ops, Code workspace, and permissions

**Status:** P5.1/P5.2/P5.3/P5.4/P5.5/P5.6 complete
(EV-67/EV-69/EV-73/EV-74/EV-75/EV-76/EV-77). P5.7 is a deferred follow-on.

**Goal:** make coding and AI collaboration a first-class, auditable workflow, and teach agents the
project through the API/MCP instead of fine-tuning a model.

**Research baseline (2026-12-07, EV-70/EV-71):** the current MCP revision is `2026-07-28` (stateless
core, `server/discover`, per-request `_meta`, `resultType`, header-routed Streamable HTTP, resources
and prompts). Agents need progressive disclosure and workflow tools, not a one-to-one REST wrapper;
code mode reduces context but is not a sandbox; and architecture/design knowledge is best delivered
through resources, prompts, skills, diagnostics, and evals. See
[`ai-context.md`](ai-context.md) and [`mcp-conformance.md`](mcp-conformance.md).

### P5.3 - MCP adapter modernization (complete)

Delivered: legacy stdio remains (`2025-06-18`; 17 tools at P5.3, now 19 with the P5.5 skills
tools); the stdio server also answers the modern `server/discover` probe;
`voyabon-service --mcp-http` hosts the local modern
`2026-07-28` surface (`server/discover`, `_meta`, `resultType`, header/Origin validation,
deterministic tools/resources/prompts, caching hints, JSON responses) with Bearer→token
scope/approval/audit mapping. Resources and six prompts are read-only; no SSE/sessions/
subscriptions. External remote MCP/OAuth remains P5.7. See
[`mcp-conformance.md`](mcp-conformance.md), [`service-security.md`](service-security.md), and
EV-73 in [`AIWorkflow.md`](AIWorkflow.md).

### P5.5 - AI Ops and Skills

**Status:** complete (EV-75 skills/evals; EV-76 AI Ops panel; P5.6 adds code mode).

- **Delivered - Agent Skills:** `src/skills` parses `skills/<name>/SKILL.md` frontmatter, validates
  names/descriptions, loads `references/*.md` with containment/size caps, and applies project > docs >
  cwd > install precedence (first root wins). Five shipped skills: card-design, deck-tuning,
  replay-debugging, project-conventions, architecture-review.
- **Delivered - MCP/CLI:** `list_skills`/`get_skill` tools on legacy and modern surfaces;
  `voyabon://skills/<name>` and `voyabon://skills/<name>/references/<file>` resources; the
  `voyabon skills list|get|validate` CLI. `allowed-tools` remains a hint; scopes/approvals enforce.
- **Delivered - evals:** `src/eval` validates transcripts against the MCP input schemas, checks tool
  selection/required tools, check pass, turn/token budgets, and skill presence; held-out tasks are
  reported separately. `evals/` ships the baseline suite and fixture transcripts; the
  `voyabon eval list|run` CLI is the adapter. The fixture transcripts validate the harness, not
  model quality; replace them with recorded model transcripts as they become available.
- **Delivered - AI Ops panel:** a headless `AiOpsConsole` model and the AI Ops workspace panel
  provide a read-only control plane over the authenticated service: connection/token scopes,
  service/client counters, the approval queue with structured diffs and approve/reject (including
  stale re-review), the audit tail, Agent Skills with references, and the transcript eval suite
  with the held-out gate. The panel never runs agent code, embeds a model, displays secrets, or
  creates a second mutation path; token creation/revocation stays in `voyabon token`, and code mode
  is delivered separately in P5.6.

**Exit:** agents can discover and use skills/docs/schema; the eval suite runs with a held-out gate;
no skill/resource can bypass the service or approvals; the AI Ops panel exposes the control plane.

### P5.6 - Code mode (complete)

**Status:** complete (EV-77). Delivered: `voyabon-code` (generated JavaScript SDK and TypeScript
declarations from `describe()`, deterministic manifest/schema/docs search, `CodeRuntime` boundary,
capability-bound QuickJS-ng runtime), service methods `code.search`/`code.execute`, modern MCP
tools `search`/`execute` on the service surface, and the `voyabon code search|sdk|run` CLI. Every
host call is scoped by the token, dynamically write-checked, audited as a nested record, and queued
through the existing approval preview/decision path for queue-mode tokens. Limits: 64 KiB script,
32 calls (max 256), 1 s default timeout (max 5 s), 16 MiB memory, 128 KiB output (max 1 MiB). No
ambient filesystem, network, process, module loader, `std`/`os`, or timers. The interpreter remains
a prototype, not a sandbox; QuickJS-in-WASM/Wasmtime or a Deno subprocess remains the hardening
path. `voyabon code run` is the CLI execution adapter; MCP remains the compatibility surface.

### P5.7 - External remote MCP (deferred)

- Internet-facing MCP requires OAuth 2.1 as a resource server: Protected Resource Metadata,
  authorization-server discovery, PKCE, resource/audience validation, `iss` validation, and CIMD
  (DCR fallback only where needed). Add TLS, `Origin` validation, and explicit scopes per tool.
- Track client/IdP adoption; CIMD is preferred but DCR remains common in deployed servers. This is
  not part of the Phase 5 exit and should not be claimed until implemented and tested.

### Cross-cutting quality items

- Per-document undo/redo and compound commands; agent writes become reviewable change sets with
  preconditions, diffs, and rollback.
- Keep the closed DSL and add effect kinds explicitly instead of an unrestricted scripting
  runtime. (The effect queue/ordering contract was delivered in Phase 12 P12.2, EV-144:
  `engine-design.md` §5.4c; board entities, targeting, and scoped zones were delivered in
  P12.3, EV-145: §5.4d.)

**Exit criteria (Phase 5):**

- Coders can edit DSL, read diagnostics, inspect schema/API, and run checks in the editor/LSP.
- AI agents use scoped API/MCP access; every write is auditable and approvable.
- Modern local MCP works alongside the legacy stdio path; permissions are enforced by the service.
- Skills/resources/prompts teach the project without a fine-tuned model; evals cover the surface.
- Code-mode prototype is scoped, capped, and unable to bypass the service (delivered P5.6, EV-77).
- MCP remains compatible and bounded; one typed API mutation path remains.

**Depends on:** completed typed API/editor shell; Phase 3/4 workspaces.

---

## Phase 6 - Secure object store and sealed projects

**Goal:** deliver the API-mediated object store for future 2D objects and opt-in sealed card
projects.

**Status:** complete (EV-79/EV-80/EV-82/EV-83/EV-84/EV-85/EV-86/EV-87/EV-88). `voyabon-vault` delivers the
key hierarchy, secretstream object encryption, context-bound headers, crypto-shredding, canonical
key-envelope JSON with passphrase unlock and optional recovery wraps (code or Shamir shares), atomic
0600/0700 sealed-object file I/O, master-key rotation, project-KEK rotation, one-time recovery codes,
2-of-3 Shamir recovery shares, and page-level key `mlock` (22 tests plus five fuzz targets). The
service holds the unlocked project key and exposes admin
`vault.create|unlock|recover|recovery|recoveryShamir|rotate|rotateProject|lock|status` plus scoped
`object.list|read|view|write|delete|history|diff`; writes keep a bounded 20-revision sealed
history, diff supports text lines and JSON Pointer changes, delete shreds all revisions,
`vault.rotate` rewraps the project KEK under a new passphrase, `vault.rotateProject` generates a new
project KEK and rewraps every object header (with a journal for crash recovery and a fresh recovery
code or share set), recovery codes and shares can be created, consumed, or re-minted, core dumps are
disabled at service start, and an idle watchdog zeroizes the key after a configurable timeout. EV-86
adds opt-in sealed projects: `project.seal` migrates the project documents into `sealed/objects` with
a canonical manifest, `project.unseal` restores them, `project.sealStatus` reports state, and while
the vault is unlocked the service serves the typed API from an owner-only `.voyabon/worktree`,
resealing changed files after every successful write; lock, idle, shutdown, and startup remove the
working tree. EV-87 adds the code-like text/schema view (`object.view`, `project.view`),
service-mediated `project.list|read|diff`, and the `voyabon diff` / `voyabon export --plaintext` CLI
adapters. EV-88 completes Phase 6 with optional 2-of-3 Shamir recovery shares, explicit
isolated-service deployment guidance, and the metadata-leakage policy.

**Cryptography baseline (2026-12-07, EV-72):** envelope encryption with a master key, a per-project
KEK, and per-object DEKs; **XChaCha20-Poly1305** streaming encryption via libsodium
(`crypto_secretstream_xchacha20poly1305`) by default, or **XAES-256-GCM** if AES is required. Plain
AES-256-GCM with random 96-bit nonces is not the default for long-lived project keys. Passphrases
use Argon2id (`m=64 MiB, t=2, p=1` interactive baseline; tune on target hardware); AAD binds project
id, canonical object path, version/ETag, header version, and key id. Per-object DEKs make
crypto-shredding possible.

**Work items:**

- Vault library (**crypto core delivered EV-79; storage primitives EV-80**): versioned object
  header, wrapped DEK, 64 KiB secretstream chunks, key IDs, context-bound AAD, zeroized move-only
  keys, atomic encrypted-object file writes, `0600` files, `0700` directories, bounded reads, and
  vault fuzz targets.
- Key hierarchy (**primitive delivered EV-79; envelope format EV-80; recovery EV-84; hardening
  EV-85; project-KEK rotation EV-87; Shamir recovery EV-88**): master key (passphrase-derived or
  random) -> project KEK ->
  per-object DEK. Master-key rotation (rewrap the project KEK under a new passphrase) is delivered
  (EV-83); recovery wraps (a second project-KEK wrap under a random 256-bit code or 2-of-3 share set)
  are delivered (EV-84/EV-88); held keys are page-locked with `mlock` (EV-85); project-KEK rotation
  (rewrap every object DEK/header, journal-backed crash recovery, and a fresh recovery code/share
  set) is delivered (EV-87); deletion shreds every revision (EV-83).
- Passphrase unlock with Argon2id; recovery codes and Shamir shares bypass Argon2id because they are
  high entropy. On WSL, passphrase + service-held key is the default (no
  TPM/Secret Service in the current image). `mlock`, zeroize, core-dump suppression, and idle lock
  are delivered (EV-85/EV-88); an optional OS keyring/TPM is not implemented (optional, not a
  Phase 6 exit criterion).
- Recovery: one-time project-bound recovery code at project creation (delivered EV-84; opt-out via
  `recovery:false`; `recoveryMode:"shares"` for Shamir), one-shot consumption through `vault.recover`
  (code or `recoveryShares`), re-minting through `vault.recovery`/`vault.recoveryShamir`, and
  preservation across `vault.rotate`; optional Shamir 2-of-3 for teams is delivered (EV-88).
  Losing all recovery material is permanent data loss.
- Isolated local service owns the unlocked key (EV-82); agents receive only scoped API access.
  Concrete separate-user/container deployment guidance, socket/transport rules, and honest same-UID
  limits are documented in [`service-security.md`](service-security.md) section 13 (EV-88).
- Virtual object paths and object APIs: list/read/view/write/delete/diff/history are delivered
  (EV-82/EV-83/EV-87) over `.voyabon/objects` and `.voyabon/history`; `object.view` returns a
  deterministic code-like text projection, canonical JSON, the inferred project-file schema, and
  parse/schema diagnostics with line/column locations. `project.list|read|view|diff` provide the
  same view over sealed or plaintext project documents.
- Opt-in sealed mode for card projects delivered (EV-86): `project.sealStatus|seal|unseal` are
  service-only admin methods; sealing covers `project.json`, `match_config.json`, `duel.json`,
  `cards/**`, `decks/**`, `templates/**`, and `assets/**` (not the derived `assets/.cache`), caps at
  4096 files / 64 MiB per file / 512 MiB total, rejects symlinks, and stores ciphertext under
  `sealed/objects` with `sealed/manifest.json`. While unlocked, the service serves the typed API from
  `.voyabon/worktree` and reseals changed files after writes; lock/idle/shutdown/start remove the
  tree. Future actor/prefab/node objects still default to sealed storage.
- Ciphertext in Git delivered for sealed projects (EV-86): `sealed/` is not Git-ignored, so the
  manifest and object ciphertext can be committed. EV-87 adds `voyabon diff` (object revision
  history or two project documents) and `voyabon export --plaintext` (project documents or the
  object store) through authorized service calls.
- Metadata leakage: sealed-project manifest paths/sizes/hashes and `.voyabon` history paths leak by
  design; Phase 6 accepts this explicitly and documents the policy (keep the plaintext manifest for
  Git review, section 14 of [`service-security.md`](service-security.md), EV-88). An encrypted
  manifest/opaque-id scheme is not implemented.
- Threat model, OS/container isolation guidance, audit, and security tests (wrong token, tampered/
  truncated/reordered chunks, wrong AAD, path traversal, key rotation, recovery, plaintext absence,
  crypto-shredding, header-parser fuzz target). The library-level tamper/truncation/reordering/
  context/shredding tests are delivered (EV-79), the vault envelope/sealed-object fuzz targets plus
  file/permission tests are delivered (EV-80), recovery code round-trip/checksum/project/one-shot
  tests are delivered (EV-84), key `mlock`/move/reset and idle-lock tests are delivered (EV-85),
  service path/scope/rotation/delete-shredding/audit-redaction coverage is delivered (EV-82/EV-83/
  EV-84), sealed-project lifecycle/reseal/tamper/idle coverage is delivered (EV-86), EV-87 adds
  object/header rewrap, rotation-journal completion/rollback, object/project view diagnostics, and
  CLI diff/export coverage, and EV-88 adds Shamir any-two reconstruction, bad-share/duplicate/mixed
  set rejection, rotation preservation, share fuzz coverage, and documents isolation/metadata
  policy.
- Pin libsodium (URL + SHA256 `URL_HASH`, ISC license, `LICENSES/`/`THIRD_PARTY_NOTICES.md`).
  **Delivered EV-79**: libsodium 1.0.22 (`adbdd8f1...`), ISC license bundled, built through a local
  autotools `ExternalProject`.

**Exit criteria:**

- Raw sealed files are ciphertext; unauthorized file readers get nothing useful. (Delivered for
  opt-in sealed projects by EV-86; `.voyabon/worktree` is plaintext while unlocked and documented.)
- Authorized API clients can read/edit a code-like view and validate it. (Delivered by EV-87:
  `object.view` and `project.view` return the text projection, canonical JSON, inferred schema, and
  line/column diagnostics; writes still go through the typed API or `object.write`.)
- Key loss/recovery, rotation, crypto-shredding, and Git/diff workflows are documented and tested.
  (Master-key rotation, project-KEK rotation, recovery codes and 2-of-3 Shamir shares,
  crypto-shredding, sealed ciphertext in Git, `voyabon diff`, and `voyabon export --plaintext` are
  delivered.)
- Honest limits documented: root/key theft, same-UID malware, TPM absence on WSL, and backup
  retention are out of scope unless isolated. ([`service-security.md`](service-security.md)
  sections 9, 13, and 14 record the threat model, deployment guidance, and metadata policy.)

**Depends on:** completed typed API; Phase 5 auth/service.

---

## Phase 7 - Asynchronous collaboration

**Status:** complete (2026-12-12, EV-89/EV-90/EV-91/EV-92/EV-94). 7.1 (deterministic JSON merge
preview and conflict reporting), 7.2 (persistent binary-asset reservations), 7.3 (audit-backed
document history), 7.4 (durable role handoffs), and the Git-plus-API review guide
([`collaboration.md`](collaboration.md)) are delivered. Content ETags/optimistic write
preconditions, atomic writes, approval stale re-review, audit, sealed-object history/diff, and
`project.diff` were already in place. The section is retained here as the Phase 7 exit-criteria
record; completed work is logged in [`AIWorkflow.md`](AIWorkflow.md).

**Goal:** let multiple people work on one project without silent overwrites.

**Work items:**

- Object versions/ETags and optimistic concurrency across documents. (Delivered for
  card/deck/asset/template writes; project config documents remain read-only through
  `project.mergePreview`/Git.)
- Conflict detection and merge guidance for JSON objects. (Delivered 7.1: `mergeJsonDocuments`,
  `project.mergePreview`, and `voyabon merge`; applying a clean merge still uses `expectedEtag`.)
- Locks/reservations for binary assets. (Delivered 7.2: `asset.lock|unlock|lockStatus`, a
  `.voyabon/asset-locks.json` store, stale-owner takeover, admin force-unlock, and enforcement on
  `asset.update|reimport|delete`.)
- Audit/history views and semantic diffs. (Delivered 7.3: `project.history` and `voyabon history`
  expose a bounded, content-free audit timeline with actor/role, action, document/asset, etag
  chain, and approval links; `project.diff`, `object.history|diff`, and approval previews provide
  the content diffs.)
- Async role handoff workflows (artist -> designer -> coder -> AI). (Delivered 7.4:
  `handoff.create|list|get|accept|decline|complete|cancel`, a durable
  `.voyabon/handoffs.json` store, role-targeted acceptance, admin force, and audit/history
  linkage; handoffs are advisory and do not lock assets or bypass approvals.)
- Documentation for Git plus API-based review. (Delivered EV-94:
  [`collaboration.md`](collaboration.md) covers ETag write discipline, merge previews and applying
  clean results, asset reservations, history/diffs, approvals, role handoffs, sealed-project review,
  and the remaining advisory limits.)

**Exit criteria:**

- Multiple users can edit asynchronously through Git/API without silent data loss. (Delivered:
  content ETags/`expectedEtag`, merge previews, approval stale re-review, and asset reservations.)
- Conflicts are reported with actionable context. (Delivered: deterministic JSON Pointer conflicts
  with base/local/remote values in `project.mergePreview`/`voyabon merge`.)
- Sealed projects still work. (Delivered: merge/history/diff/export run through the service for
  sealed documents; history and handoffs work while locked; sealed lifecycle tests cover reseal,
  tamper refusal, and idle cleanup.)

**Depends on:** Phase 5 auth/audit; Phase 6 object store.

---

## Phase 8 - General 2D engine and renderer (Phase 8a delivered; Phase 8b active)

**Status:** Phase 8a activated 2026-12-12 (EV-95); Phase 8b (runtime, scene, authoring, including
G-10/G-11) is active (EV-170, 2026-12-31; milestones M8b.0-M8b.5; M8b.0 complete EV-172,
M8b.1 complete EV-173; M8b.2-M8b.5 not started; previously deferred beyond the 1.1 schedule by
EV-157). M8.0 is
delivered:
`src/render2d` contains a standalone SDL_GPU/ImGui spike (`voyabon-render2d-spike`) that proves the
device, swapchain, offscreen target, nearest composite, and pixel readback on WSL software Vulkan.
M8.1 is delivered (EV-96): the SDL-free `voyabon-render2d` library adds the draw list, camera, atlas
metadata, stable sort/cull, CPU quad batcher, `NullDevice`, `Renderer2D`, and 26 deterministic
headless tests. M8.2 research and the six-section plan are recorded in EV-128; Checkpoint 1
(Sections A+B: preflight/locked decisions, `CompositeLayout`, pixel snapping, embedded bitmap text
batching, and extended headless device/pass boundary) is delivered in EV-129 (38 render2d tests),
and Checkpoint 2 (Sections C+D: committed shader artifacts with checked hashes, optional SDL_GPU
backend, and opt-in lavapipe scene smoke with pixel readback) is delivered in EV-130 (2026-12-18).
Section E is delivered in EV-131 (2026-12-18): the SDL-free `voyabon-play-scene`
library (project image texture cache, `gui::CardRenderPlan` -> `render2d::DrawList` adapter,
read-only Play snapshot/scene builder with hit targets), shared `voyabon-gui-visuals` card
composer, and opt-in `voyabon-player --render2d` direct-swapchain preview with SDL_Renderer
fallback. Section F is delivered in EV-132 (2026-12-18): extended headless render2d draw-call/
performance budgets for 1,000-2,000-sprite scenes (typical 4 < 20, worst case 40 < 50), pinned
2,000-sprite snapshots, GPU smoke `--expect-format`/`--swapchain`/`--benchmark` modes, local
hidden-window swapchain validation on WSL X11/llvmpipe, and Windows DXBC/macOS MSL smoke steps
wired into hosted CI (confirmed green in hosted runs 51924710136/51924710118 at `39fa580`, EV-151). M8.3 editor integration is delivered
locally in EV-133 (2026-12-18): GUI SDL_GPU + ImGui SDL_GPU3, `GpuDevice`-backed
`AssetTextureCache`, offscreen render2d `PlayView` shown in ImGui, and direct-swapchain
`voyabon-player` as the only windowed view (no SDL_Renderer fallback). M8.4 paper tier is delivered
locally in EV-134 (2026-12-18): `paper.hpp` profile/quality tiers, masked/unlit/lit/translucent
material paths, optional normal maps on Lit sprites, Point/Global forward lights capped at 0/4/8
by Low/Medium/High tiers, `masked.frag`/`lit.frag` artifacts, 8 new headless tests (50 render2d
tests total), and default GPU-smoke paper checks verified on WSL llvmpipe SPIR-V. The first M8.5
mobile-path slice is delivered locally in EV-135 (2026-12-18): SDL-free mobile profile/safe-area/
touch/lifecycle and ASTC4x4/RGBA8 policy, platform mobile identity, player touch/lifecycle/safe-area
wiring, Android NDK preset/toolchain foundation, and 9 new test cases (657 GoogleTest cases);
EV-136 adds the Android Gradle/SDLActivity wrapper + APK packaging/staging script and the
`voyabon-android-packaging` staging gate (70/70 ctest), and EV-138 verifies the real Android
arm64 native build + debug Gradle APK compile locally (Temurin JDK 21, SDK 35, NDK r27c, Gradle
8.12/AGP 8.9.1; arm64 `libSDL3.so`/`libmain.so` + `VoyabonActivity` in a 53 MB debug APK;
`platform_posix.cpp` uses `/dev/urandom` on Android API 26; APK not installed/launched). The iOS
Xcode project/build, APK install/on-device smoke, on-device profiling, and 60 FPS/device coverage
are deferred to a later date after substantial project work (EV-139) and not claimed. Hosted
Windows DXBC/macOS MSL shader smoke is confirmed green on hosted runners (EV-151;
virtual/software-backed devices), Windows D3D12 hardware-GPU renderer validation is recorded
(EV-152: AMD Radeon 8050S smoke/swapchain/offscreen benchmark), and interactive GUI/player
hardware validation is recorded on the same Windows D3D12 hardware (EV-155); Linux hardware
Vulkan validation remains pending and is not claimed; tier-2
lightmaps/shadows/post, the remaining M8.5 mobile work (deferred to a later date
by EV-139), and the remaining Phase 8b systems are not implemented yet (Phase 8b is active by
EV-170; M8b.0 complete EV-172, M8b.1 complete EV-173, M8b.2 next).
This section is the phase-level contract; the full technical plan is
[`2d-renderer.md`](2d-renderer.md) and the mobile slice/status is in [`mobile.md`](mobile.md).
Phase 8a was activated by an explicit user decision recorded in
[`AIWorkflow.md`](AIWorkflow.md) (EV-95); Phase 10 (1.0 completion and release, EV-111) is complete
(EV-127), M8.2 Sections A-F (EV-129..EV-132), M8.3 (EV-133), M8.4 paper tier (EV-134), the first
M8.5 mobile slice (EV-135), and the Android native build + debug APK compile (EV-138) are delivered
locally; remaining M8.5 iOS/on-device validation is deferred to a later date after substantial
project work (EV-139), while hosted Windows DXBC/macOS MSL shader smoke is confirmed green
(EV-151), Windows D3D12 hardware-GPU renderer validation is recorded (EV-152), and interactive
GUI/player hardware validation is recorded on Windows D3D12 hardware (EV-155; Linux hardware
Vulkan validation pending).

**Goal:** extend Voyabon beyond card games with a GPU-accelerated general 2D engine while keeping
the deterministic core and card product intact. Phase 8a delivers a 2D renderer suitable for pixel
art and "Paper2D-ish" layered sprites, integrated into the Play workspace as the game-content
renderer. Phase 8b (active, EV-170) adds the runtime, scene/authoring model, physics, audio,
animation, tilemaps, standalone player, and G-10/G-11 tools.

**Planning decisions:**

- `voyabon-render2d` is presentation-only. It consumes a read-only render snapshot and never mutates
  core/duel state. Presentation floats are allowed; game state stays fixed-point/integer.
- The renderer boundary is a flat, headless-testable `DrawList` (sprites, quads, text, lights), not a
  full ECS. A scene/actor model can feed the same list later.
- First backend: SDL_GPU (Vulkan/D3D12/Metal) behind a small `GpuDevice` interface, with a headless
  `NullDevice`. ImGui remains the editor UI and moves to the pinned SDL_GPU3 backend. The exact
  backend API is `ImGui_ImplSDLGPU3_*`; `ImGui_ImplSDLGPU3_PrepareDrawData` is mandatory before the
  render pass, and `ImTextureID` is `SDL_GPUTexture*` (ImGui >= 1.92.2).
- MVP batching is CPU-side quad batching with deterministic sorting and atlas pages. Vertex pulling
  is the planned next step for very high sprite counts; compute-first batching is rejected for the
  mobile baseline. Godot 4.6's 2D renderer overhaul (1.1x-7x GPU-bound from batching changes)
  supports this ordering.
- Pixel art uses a low-resolution render target (for example 480x270 or 640x360) with nearest
  filtering, integer scaling/letterboxing, and a nearest composite. Paper2D-ish rendering is a
  profile of the same renderer: masked/unlit/lit/translucent materials, optional normal maps, 2D
  lights, depth/y-sort, and quality tiers.
- The existing typed API, document/command layer, asset pipeline, permissions, and secure object
  store are reused. Sprites/atlases extend the asset pipeline; there is no second mutation path.
- Mobile is a first-class target with quality tiers. SDL_GPU is Vulkan-only on Android; iOS uses
  Metal. Android coverage is broader than the earlier "limited" wording: >85% of active phones
  support Vulkan, 81.5% support the 2025 Vulkan profile, >50% of new Unity games use Vulkan, and
  nearly 100% of Android 14+ devices provide Vulkan 1.1. Older/low-end devices and feature-profile
  variance still justify a GLES3 or bgfx decision at activation. SDL_GPU has no WebGPU backend;
  web remains a separate backend decision.
- Linux compatibility (EV-128): SDL_GPU is Vulkan-only on Linux and has no OpenGL backend. Target
  its baseline Vulkan feature set only (no optional extensions/ray tracing/mesh shaders/descriptor
  buffers/Roadmap-2026 requirement; RGBA8, nearest sampling, two passes), keep headless `NullDevice`
  tests plus an opt-in lavapipe scene smoke, and report a clear error if `SDL_CreateGPUDevice`
  fails (M8.3 removed the SDL_Renderer GUI/player fallback). No neural rendering/upscaling in
  M8.2; new-GPU/neural papers are recorded in EV-128/2d-renderer.md for context only.

**Activation decisions (EV-95):** the "main renderer" is game content only and ImGui stays the
editor UI; desktop/WSL comes first; M8.5 (EV-135) decided to stay SDL_GPU-only (Vulkan Android,
Metal iOS) with no GLES3/bgfx fallback; lighting starts at
tier 0/1 (baked plus forward normal-mapped sprites); sprite/atlas/animation document paths are
decided as `sprites/`, `atlases/`, and `animations/`; and the first integration renders game content
offscreen into an ImGui image while
direct swapchain presentation remains for Play/player.

**Phase 8a - 2D renderer foundation (first activatable slice):**

- **M8.0 spike (delivered 2026-12-12; spike real-GPU run pending):** SDL_GPU device/swapchain, ImGui
  SDL_GPU3 backend, one textured quad, offscreen target + nearest composite; verified on WSL
  llvmpipe software Vulkan. The 2026-12-07 probe found `/dev/dri/card0` + `renderD128` and Mesa
  Vulkan ICDs, but no `vulkaninfo`; a real SDL_GPU device probe of the spike itself is still
  pending (EV-152 validated the M8.2 GPU smoke/swapchain/benchmark on Windows D3D12 hardware).
- **M8.1 headless core (delivered 2026-12-12):** `DrawList`, `Camera2D`, culling, painter's-order
  sorting, CPU quad batcher, atlas metadata, `NullDevice`, `Renderer2D`, deterministic tests. The
  exit criterion is met: 1,000 sprites batch in one call and the vertex/index streams have pinned
  deterministic snapshots.
- **M8.2 pixel renderer (Phase 8a; originally 1.1 viewport work; delivered locally 2026-12-18; Sections A-F delivered EV-129..EV-132;
  hosted DXBC/MSL shader smoke confirmed in EV-151; Windows D3D12 hardware-GPU smoke/swapchain/
  benchmark recorded in EV-152):** low-res RGBA8
  target, nearest composite, integer scale/letterbox, camera/sprite snap, bitmap text, pinned
  SDL_shadercross sources/artifacts (SPIR-V/DXBC/DXIL/MSL, selected via
  `SDL_GetGPUShaderFormats`), optional SDL_GPU backend with blend pipelines and opt-in lavapipe
  scene smoke, Play card/table rendering as a read-only scene producer (`voyabon-play-scene`)
  plus opt-in direct-swapchain preview/demo (`voyabon-player --render2d`; editor embedding stays
  M8.3). Work is split into sections A-F across three checkpoints: A preflight/locked decisions +
  B headless pixel/composite/text batching (delivered EV-129); C shader artifacts + D SDL_GPU
  backend/pixel composite (delivered EV-130); E Play scene/font + player preview (delivered
  EV-131); F validation/performance/cross-platform checks/docs (delivered EV-132: 42 headless
  render2d tests with 1,000/2,000-sprite draw-call budgets, pinned 2,000-sprite snapshots, GPU
  smoke `--expect-format`/`--swapchain`/`--benchmark`, local llvmpipe swapchain validation, and
  Windows DXBC/macOS MSL smoke steps confirmed in hosted runs 51924710136/51924710118 at
  `39fa580` (EV-151)). EV-152 adds the Windows D3D12 hardware run (AMD Radeon 8050S; scene/paper
  hashes match llvmpipe, hidden-window swapchain passes, and the offscreen benchmark is
  0.28-0.48 ms/frame for 1,000-2,000 sprites, well under the 60 FPS budget). Full plan in
  [`2d-renderer.md`](2d-renderer.md) section 14.
- **M8.3 editor integration (Phase 8a; originally 1.1 viewport work; delivered locally 2026-12-18 in EV-133):** replaced
  SDL_Renderer with SDL_GPU in the GUI (shared `SdlGpuDevice` + `ImGui_ImplSDL_GPU3`), migrated
  `AssetTextureCache` to `GpuDevice`/native texture ids, embedded the read-only Play scene in an
  offscreen `PlayView` texture shown by ImGui with click hit routing, and made the direct-swapchain
  render2d view the only windowed `voyabon-player` view. Local `./verify.sh` 68/68 ctest (640
  GoogleTest cases at M8.3; 648 after M8.4; 69/69 and 657 after the M8.5 slice, EV-135;
  70/70 after the EV-136 Android packaging staging gate),
  sanitizers, determinism, install/package smoke, and WSL X11/llvmpipe launch smoke are green;
  hosted Windows/macOS builds and shader smoke are confirmed green in EV-151; EV-152 validated the
  render2d GPU smoke/swapchain/benchmark on Windows D3D12 hardware and EV-155 recorded interactive
  GUI/player hardware validation on the same hardware, while Linux hardware Vulkan validation
  remains pending.
- **M8.4 paper tier (Phase 8a; originally 1.1 viewport work; delivered locally 2026-12-18 in EV-134):** masked/unlit/lit/translucent
  materials, optional normal maps on Lit sprites, forward normal-mapped Point/Global 2D lights
  (4-8 per roadmap; implemented caps 0/4/8 for Low/Medium/High tiers), optional depth/y-sort (the
  existing painter's-order `layer`/`order`/`ySort` path), and quality tiers. Documented paper
  profile and API in `documents/2d-renderer.md` section 16; 8 new headless tests (50 render2d
  total) and default GPU-smoke paper checks verified on WSL llvmpipe SPIR-V. Tier 2 (screen-space
  lightmap with hard/soft shadow geometry, shaped lights, or light fields later) and post-processing
  remain future quality-tier work and are not implemented; deferred 2D G-buffers are not a fit for
  alpha-blended sprite art. Hosted Windows DXBC/macOS MSL shader smoke is confirmed in EV-151;
  paper scene/hash validated on Windows D3D12 hardware (EV-152); interactive GUI/player hardware validation recorded on Windows D3D12 hardware (EV-155); Linux hardware validation remains pending; M8.5 mobile has no build yet at M8.4 (Low tier adds no forward lights and M8.4
  adds no new render pass).
- **M8.5 mobile (first slice delivered locally 2026-12-18 in EV-135):** SDL-free mobile presentation
  core (`mobile.hpp`/`mobile.cpp`: Low 480x270 default, Medium 640x360, High 960x540, portrait swap,
  safe-area-aware composite layout, logical/normalized touch mapping, thread-safe lifecycle state
  machine, ASTC4x4/RGBA8 format policy + `GpuDevice::supportsTextureFormat` + sampled-only ASTC
  create/upload), `voyabon-platform` android/ios target identity, `voyabon-player` event-watch
  lifecycle handling, finger-down tap routing, safe-area layout, fullscreen mobile window, Android
  `libmain.so` target + `<SDL3/SDL_main.h>`, `android-arm64-release` NDK preset/toolchain wrapper,
  and 9 new headless tests (8 mobile + 1 platform; 657 GoogleTest cases). Decision
  (EV-135): stay SDL_GPU-only (Vulkan Android, Metal iOS), no GLES3/bgfx fallback in M8.5; RGBA8
  baseline, ASTC4x4 optional sampled-only (no asset cooking yet). Android Gradle/SDLActivity
  wrapper + APK packaging/staging (EV-136): `packaging/android/app/` (`VoyabonActivity` extracts
  bundled assets to internal files and passes the path to `SDL_main`), `packaging/android/build-apk.sh`
  (SDL android-project copy, wrapper overlay, jniLibs, project/package asset staging, optional
  Gradle `assembleDebug`, `--stage-only`), and the `voyabon-android-packaging` staging gate
  (70/70 ctest). EV-138 verifies the real Android arm64 native build + debug Gradle APK compile
  locally (2026-12-21): Temurin JDK 21, Android SDK 35, NDK r27c, Gradle 8.12/AGP 8.9.1;
  `libSDL3.so`/`libmain.so` (ARM aarch64 Android 26) and `VoyabonActivity` compiled into a 53 MB
  debug APK (`org.voyabon.player`, minSdk 26/target/compileSdk 35, Vulkan required, assets staged);
  `src/platform/src/platform_posix.cpp` guards `getrandom()` with `!defined(__ANDROID__)` so API
  26 uses `/dev/urandom`. The APK was not installed/launched. Build path details and remaining
  work are in [`mobile.md`](mobile.md).
  **Pending/deferred (not claimed verified):** APK install/launch and on-device smoke, iOS Xcode
  project/build, on-device profiling (RenderDoc/Arm Performance Studio/Xcode Metal), agreed
  target-device 60 FPS/coverage measurements, and ASTC device validation; by user decision EV-139
  (2026-12-21) this remaining mobile validation is deferred to a later date after substantial
  project work and is no longer the next active item.

**Exit criteria (Phase 8a):**

- `voyabon-render2d` is the game-content renderer in the Play workspace; ImGui remains editor UI.
- Pixel-art scenes at 480x270/640x360 internal resolution render crisply at common window sizes;
  paper mode renders masked/lit sprites with a documented quality tier.
- SDL_GPU is the only game-viewport backend; no SDL_Renderer dependency remains in the game view.
- Renderer logic is headless-tested; `ctest`, sanitizer, determinism, format, and install gates green.
- Desktop 60 FPS at 1080p output with the internal low-res target on the reference machine; mobile
  target devices meet the agreed frame budget (recorded at activation).
- No change to deterministic game state or existing card JSON formats.

**Phase 8b - runtime, scene, and authoring (active, EV-170; M8b.0 complete EV-172, M8b.1 complete EV-173):**

**Status:** Active (EV-170, 2026-12-31). Previously deferred beyond the 1.1 schedule by EV-157
(scheduled for 1.1 by EV-156); the user activated it after all scheduled gaps were delivered.
Includes the runtime-dependent gaps G-10 (live hot-reload/tuning loop) and G-11 (runtime
profiler/frame debugger). M8b.0 is complete (EV-172: `voyabon-runtime` +
`voyabon-runtime-render2d`, 31 runtime tests, runtime fuzz target; see `2d-runtime.md` §4.11).
M8b.1 is complete (EV-173: action-event dispatch, fixed-point 2D collision/physics, typed
sprites/atlases/animations with deterministic atlas packing/cache-path derivation, animation
playback/events, tilemap component/snapshot bridge, CPU particles, audio command boundary with
`NullAudioBackend` and optional SDL3 adapter, reference guards, 49 runtime tests and a second
runtime fuzz target; see `2d-runtime.md` §4.12). M8b.2 is next and M8b.2-M8b.5 are not started
and are defined below in order, with exit criteria fixed at activation. The research phase
requested before M8b.0 coding is recorded in EV-171:
[`2d-runtime.md`](2d-runtime.md) (M8b.0/later system design research, external projects/licenses,
papers) and [`ai-first-research.md`](ai-first-research.md) (creator/AI/engine communication and
token efficiency); the M8b.0 recommendations were approved and implemented in EV-172 and the
M8b.1 recommendations in EV-173.

**Goal:** add a deterministic, headless-first 2D scene/runtime/authoring tier on top of the
Phase 8a renderer: entity/component scenes, prefabs, a fixed-step runtime, input actions,
collision/physics, audio, animation, particles, tilemaps, a GUI authoring workspace, a standalone
runtime player, and the runtime-dependent G-10/G-11 tools.

**Locked decisions and boundaries:**

- A new SDL-free headless runtime library (working target name `voyabon-runtime`) owns
  deterministic scene/world/runtime state; `voyabon-render2d` remains presentation-only and
  consumes read-only snapshots/`DrawList`s; Dear ImGui remains the editor UI, and the Phase 14
  runtime UI toolkit stays game-content UI. The renderer never writes back into runtime state.
- No floating point in scene/runtime gameplay state: integer/fixed-point math, seeded SplitMix64
  RNG, and fixed-step ticks; floats are allowed only in read-only presentation snapshots,
  interpolation, editor chrome, and timing/profiling. Advancing N ticks must be invariant to
  frame batching and yield deterministic state checksums.
- One mutation path: all scene/prefab/2D asset edits go through the typed `voyabon-api` (schema,
  canonical plaintext JSON format 1, ETags, atomic writes, reference guards, package/sealed
  support, and CLI/MCP/service/GUI adapters); adapters stay thin and never write state directly.
  New document paths are `scenes/`, `prefabs/`, `sprites/`, `atlases/`, and `animations/`; existing
  card/deck/template/asset/campaign/replay/project/duel-config formats and deterministic outputs
  stay unchanged.
- No new dependency is scheduled: reuse pinned SDL3 3.4.22 (input/GPU/audio) behind engine
  boundaries; implement deterministic 2D collision/physics and the audio command boundary
  in-project; any new dependency still requires a pinned URL + SHA256 `URL_HASH` and
  license/notice updates. Platform-specific code stays in `voyabon-platform`.
- Hard rule (EV-157): do not edit bundled game/demo content under `projects/`; exercise engine
  behavior with temporary fixture projects in tests.
- Platform breadth stays frozen (EV-142): no web/console target; existing desktop gates and the
  recorded mobile build path are preserved, not expanded (EV-139 deferred mobile validation stays
  deferred).
- Phase 8b must not weaken determinism, headless testing, the typed API mutation path, or the
  MCP/service trust boundaries.

**Work items:**

- **M8b.0 - Headless scene model and fixed-step runtime (complete, EV-172; research EV-171).**
  Delivered SDL-free `voyabon-runtime` (Q16.16 fixed-point trig/checked math, sparse-set
  entity/component world with stable non-recycled EntityIds and ascending-ID queries, transform
  hierarchy with cycle/depth validation and dirty cache, scene/prefab format 1 canonical JSON
  load/save/validation and deterministic prefab expansion/overrides, fixed 60 Hz step with seeded
  SplitMix64 RNG and FNV-1a 64 state checksum, integer fixed-step accumulator, programmatic
  input `ActionMap`/`ActionState`) plus separate SDL-free `voyabon-runtime-render2d` snapshot
  bridge to `render2d::DrawList` (unrotated quads; rotated quads skipped in M8b.0). Headless
  `voyabon-runtime-tests` (31 cases) cover determinism, tick-batching invariance, validation
  errors, round-trips, snapshot immutability/NullDevice hashes, large scenes, and malformed
  documents; `voyabon-fuzz` gains a runtime scene/prefab mutation target. See
  [`2d-runtime.md`](2d-runtime.md) §4.11 and EV-172.
- **M8b.1 - Runtime systems and 2D asset documents (complete, EV-173).** Delivered action-event
  dispatch; deterministic fixed-point 2D collision/physics (`PhysicsWorld`, OBB/circle SAT and
  circle shapes, sequential-impulse solver with fixed iteration/substeps and warm start,
  overlap/raycast queries, layers/masks, structured bounds errors, atomic failed-tick rollback);
  typed `sprites/`, `atlases/`, and `animations/` format 1 canonical JSON documents with strict
  validation and deterministic order-independent atlas packing plus `assets/.cache/atlases/`
  cache-path/hash derivation (cache file/page writing lands with the M8b.2 typed API);
  tick-based animation playback (`once`/`loop`/`ping_pong`, boundary events); tilemap component
  with row-major snapshot/bridge output (tilemaps stay embedded components; no new document
  dirs); CPU particles with per-emitter seeded streams, caps, lifetimes, ramps, and state
  checksums; audio command boundary with `NullAudioBackend` and optional SDL3 adapter
  (`voyabon-runtime-audio-sdl`, WAV first, no new dependency); reference guards; 49 runtime tests
  and a second runtime fuzz target. See `2d-runtime.md` §4.12 and EV-173. Limits: discrete with
  substeps (no CCD/joints/sleep), root-local physics transforms, tile flip flags snapshot-only
  (render2d `SpriteDraw` has no flip field yet), audio asset catalog/project wiring deferred to
  M8b.2.
- **M8b.2 - Authoring, typed API, and editor integration (not started; next).** Scene/prefab/2D-asset
  operations in the typed API (schema export, ETags, atomic writes, reference guards, package and
  sealed-project support, CLI/MCP/service/GUI adapters); a GUI scene authoring workspace with scene
  hierarchy, inspector, asset browser integration, viewport (camera, selection, transform gizmos),
  and play-in-editor (start/pause/step/stop) using the document/command layer; headless editor
  model/routing tests.
- **M8b.3 - Standalone runtime player and packaging (not started).** A standalone runtime
  executable built on runtime + render2d + platform (SDL_GPU/SDL3 input/audio; no ImGui/editor
  dependency) that runs packaged scene projects from `build/<project>/`, with a deterministic
  headless smoke mode; packaging/install/CI wiring for existing release-gate platforms.
- **M8b.4 - G-10 hot-reload/tuning and G-11 runtime profiler (not started).** G-10: validated live
  hot-reload/tuning for running matches/scenes in play-in-editor and the standalone dev loop,
  applying valid document/asset changes or rejecting them with structured diagnostics without
  restarting, with bounded tuning overrides excluded from persisted game state/checksums. G-11:
  bounded tick/frame timing, system/draw-call/batch/entity counters, deterministic headless
  profile snapshots, and an editor profiler/frame-debugger panel; timing values never enter game
  state or checksums.
- **M8b.5 - Validation, docs, and status sync (not started).** Headless test/fuzz coverage, full
  `./verify.sh`, sanitizer, determinism, install/package, and formatting gates; docs/status/
  gap-register/AIHelper/engine-design/2d-renderer sync; no `projects/` edits.

**Not in scope:** bundled `projects/` content; changes to existing card/deck/template/asset/
campaign/replay/project/duel-config/player profile/match-save formats beyond additive schema
registry entries; a plugin/scripting runtime; multiplayer/networking (G-01/G-15), stores (G-13),
web/console export (G-21), localization (G-07), accessibility (G-17), telemetry (G-20), dataset
pipeline (G-25), tier-2 renderer lightmaps/shadows/post, remaining M8.5 on-device/iOS validation
(EV-139), 3D, real-time collaboration, or new platform scope.

**Exit criteria (Phase 8b, fixed at EV-170):**

- A headless, SDL-free runtime library owns deterministic entity/component scenes, transform
  hierarchies, prefabs, fixed-step ticking, seeded RNG, input actions, and the listed runtime
  systems; identical content/seed/inputs produce identical state checksums across runs/builds,
  advancing N ticks is invariant to frame batching, and floats never enter gameplay state.
- Scene/prefab and 2D asset documents are canonical plaintext JSON format 1 with structured
  validation, schema export, ETags, atomic writes, reference guards, package/sealed support, and
  CLI/MCP/service/GUI adapters; existing card-project and deterministic outputs are unchanged.
- GUI authoring supports scene/prefab authoring end-to-end (hierarchy, inspector, asset browser,
  viewport/gizmos, play-in-editor) and writes only through the typed API/document layer.
- A standalone runtime player runs a packaged scene project windowed through render2d/SDL_GPU
  plus a deterministic headless smoke, without ImGui/editor dependencies, and is included in
  install/package and existing platform gates.
- G-10 applies or deterministically rejects live changes/tuning without restarting and without
  corrupting game state; G-11 exposes bounded profiler/frame-debugger statistics headlessly and in
  the editor without affecting deterministic state/checksums.
- New headless tests and fuzz coverage are green; `./verify.sh`, sanitizers, determinism,
  install/package, and `git diff --check` pass; docs/status/gap-register/AIHelper/engine-design/
  2d-renderer are synced; no files under `projects/` are edited.

**Exit criteria (full Phase 8):** the Phase 8a exit criteria above plus the Phase 8b exit criteria
above; scenes/prefabs are authorable end-to-end, the runtime supports the listed systems,
play-in-editor and the standalone runtime work, and the API/security/asset boundaries are
preserved.

**Depends on:** completed foundation and Phases 3-7 for full Phase 8. Phase 8a was activated by
an explicit user decision and roadmap update (EV-95); EV-156 scheduled Phase 8b for the 1.1
release after v1.0.0, EV-157 deferred it, and EV-170 activated it with fixed exit criteria.

---

## Phase 9 - Cross-platform builds and distribution (complete, EV-122; hardware/display validation deferred)

**Status:** P9.0 foundation delivered 2026-12-12/13 (EV-98) and P9.1 complete 2026-12-13
(EV-99/EV-100/EV-101): the internal `voyabon-platform` library,
`CMakePresets.json`, the clang-cl+xwin toolchain, the prebuilt-libsodium path, CRT/stdio/UTF-8 fixes,
UTF-8 argv, detached spawn, local sockets, user/runtime directories, portable CMake gates, the
vault/service migrations, engine-only component options, and a portable Wilson interval are in
place. `windows-engine-msvc-release` builds and passes 29/29 tests natively with MSVC 14.52, and the
fixed-seed MCP output matches Linux x86_64 byte-for-byte. The promoted hosted `windows-2025`
engine/MCP workflow is green (29/29) and now runs on `main` pushes and pull requests. P9.2 delivered
the vault (EV-102) and service (EV-103) stages: `VOYABON_BUILD_VAULT` is independent of the service,
the pinned libsodium MSVC archive and protected owner-only DACLs are in place, and the service now
uses the platform AF_UNIX/TCP/MCP-HTTP transport, the audit appender, case-insensitive containment,
and best-effort WER hardening. `windows-vault-msvc-release` passes 30/30 and
`windows-service-msvc-release` passes 44/44 natively and the hosted `windows-service` job is green.
P9.3 delivered the full Windows CLI and GUI (EV-104/EV-105): the GUI is a Windows-subsystem SDL_main
binary with the shared per-monitor-v2 DPI/long-path/UTF-8 manifest, both executables carry release
PDBs, `windows-msvc-release` passes 54/54 natively and 55/55 in the hosted full preset, and the
install/package gate produces ZIP and NSIS artifacts. The hosted `windows-full` job is green in run
49247597561 at `81c4eec`. P9.5 delivered the macOS arm64 gate (EV-110): the hosted `macos-26` job
builds the full product (59/59 tests), ships `Voyabon.app` with the CLI, signs the bundle ad-hoc,
and verifies TGZ + DragNDrop DMG in run 49271131063 at `f8daf1d`; notarization is a follow-up. P9.4
is complete for Phase 9 exit (EV-122): the pinned SteamRT4 SDK container gate is green (60/60 +
install smoke; hosted runs 49669949774 and 49917062527, SDL Wayland/X11/Vulkan asserted) and the
Steamworks/SLR4/Flatpak install path is documented; SteamOS 3.9+ runtime/display verification on
Deck/Machine is deferred as best-effort external validation and not claimed verified. P9.7 is
complete for Phase 9 exit (EV-122): install/test documentation and the native-Android-APK decision
are recorded in EV-118 (ChromeOS is no longer a target), the Debian 12 userland proxy is green, and
actual Googlebook OS Terminal VM/device validation is deferred as best-effort external validation
and not claimed verified. P9.8's in-repo verification scope and decisions are implemented in EV-119
(35-check manifest adding deterministic service manifest + GUI smoke, service/GUI scope decision,
Windows ASan deferral, SteamRT4 install smoke, docs/CI link check); hosted confirmation is green in
EV-120 (cross-platform run 49669949707 at `efdc8ff`, 35/35 identical; SteamRT4 run 49669949774;
macOS run 49669949699; manylinux run 49669949645) and re-verified in EV-121 at `228a479` (runs
49917062206/49917062141/49917062527/49917062318). EV-122 closes Phase 9 on 2026-12-17 with only
WSL Linux fully supported for day-to-day work today and the two hardware/device checks deferred.
The 2026-12-15 judge audit backlog (`known-issues.md` section 6, EV-112) P0 output-quality gates
were cleared by EV-113..EV-115; P1 hardening AUD-P1-01..10 is completed locally in EV-124 (hosted
`linux-quality` workflow defined; EV-125 fixed its first run and EV-126 records hosted green).
Phase 8a's M8.2 Sections A-F are delivered (EV-129..EV-132; hosted DXBC/MSL shader smoke
confirmed in EV-151, Windows D3D12 hardware-GPU renderer validation recorded in EV-152,
interactive GUI/player hardware validation recorded on Windows D3D12 hardware in EV-155; Linux
Vulkan validation pending), M8.3 editor integration is delivered locally (EV-133), and M8.4
paper tier is delivered locally (EV-134), the first M8.5 mobile slice is delivered locally
(EV-135), and the real Android arm64 native build + debug APK compile are verified locally
(EV-138; APK not installed/launched); tier-2 lightmaps/shadows remain pending, while the iOS build
and on-device M8.5 validation are deferred to a later date (EV-139);
Phase 8b was deferred at this point, later scheduled for the 1.1 release by EV-156, deferred
beyond the 1.1 schedule by EV-157, and activated by EV-170.
Documentation/onboarding is renumbered Phase 11 (EV-93).

**Goal:** make Voyabon buildable, testable, packageable, and distributable on Windows x64, SteamOS
via Steam Linux Runtime 4.0, macOS arm64, major Linux distributions, and Googlebook OS (through
its Terminal app's Debian Linux VM; ChromeOS/Crostini dropped in EV-118),
while preserving determinism, headless testing, the typed API mutation path, and the service/MCP
trust boundaries. Build recipes, the target matrix, and the honest limits are in
[`platforms.md`](platforms.md).

**Priority order:** Windows x64 -> SteamOS/SLR4 -> macOS arm64 -> major Linux distributions ->
Googlebook OS. Windows is the first release gate; SteamOS is the second; macOS is third; Linux
packaging is fourth; Googlebook OS is the final convenience target.

**Target matrix:**

| Target | Arch | Toolchain / baseline | Artifacts |
|---|---|---|---|
| Windows 10 1809+/11 | x64 | MSVC 14.51+ (VS 2026), UCRT, static CRT `/MT`, Windows SDK 10.0.26100; clang-cl 19+ (20 tested) + xwin for WSL-local builds | ZIP + NSIS, PDBs |
| SteamOS 3.9+ / SLR 4.0 | x86_64 | pinned steamrt4 SDK container, Vulkan/Wayland | Steam depot; Flatpak/tarball editor |
| macOS 14+ | arm64 | Xcode 27/Apple Clang 21, Metal, `.app`/DMG | ad-hoc signed now; notarization later |
| Major Linux | x86_64 | manylinux_2_28 (glibc 2.28), GCC 14 | TGZ, DEB, RPM, AppImage, Flatpak |
| Googlebook OS | x86_64 (arm64 not built) | manylinux x86_64 in Terminal app Debian Linux VM; no native Googlebook OS/editor APK | `.deb`/tarball; Googlebook OS/editor APK unscheduled; M8.5 Android player APK path delivered/verified separately (EV-135/EV-136/EV-138) |

**Decisions (EV-97):** MSVC 2026 is authoritative for Windows and clang-cl+xwin is the WSL-local
convenience path; Windows 10 1809+ is the floor (a November 2026 Steam survey report still showed
~21.7% of Windows PCs on Windows 10); the first Windows artifact is `voyabon-mcp` + engine because
CLI/GUI link
`voyabon-service`; the Windows service uses AF_UNIX (Windows 10 1803+) with a short
`%LOCALAPPDATA%` path and a loopback-TCP fallback; SteamOS builds against SLR4, not host libraries;
macOS 27 ended Intel support, so arm64/macOS 14+ is the durable path and ad-hoc signing comes first;
Linux release builds use manylinux_2_28 for glibc reach; Googlebook OS is supported through its
Terminal app's Debian Linux VM and ChromeOS/Crostini is dropped (EV-118); GitHub
Actions public-repo standard runners are the CI gate (free); determinism at activation was
same-architecture cross-OS (x86_64 Windows/Linux; arm64 macOS separately), later extended by
Phase 16/EV-159 to compare the macOS arm64 manifest against Linux x86_64 (hosted-green EV-165: 47
outputs identical; big-endian untested).

**Workstreams:**

- **P9.0 Foundation (started, EV-98):** add the internal `voyabon-platform` library (atomic writes,
  bounded reads, owner-only permissions/ACLs, file locks, temp/user dirs, random bytes, process ids,
  memory locking, core-dump policy, console/argv UTF-8, detached process spawn, sockets); fix LLP64
  (`long`/`std::stoul`), binary-mode file I/O (replay JSONL, LSP/MCP stdio), UTF-8 paths, locale
  parsing, and canonical separators; add explicit `Threads::Threads` linkage; bump CMake to >=3.24
  (test 4.5.x) and add presets/toolchain files; replace the libsodium autotools-only path with
  per-platform targets (Windows prebuilt `/MT` archive, MinGW archive, existing Linux/macOS
  autotools); keep built-in `FetchContent_Populate` compatibility or convert ImGui/stb to interface
  targets; make POSIX-only tests guard/skip on Windows and convert the bash gates to
  CMake/portable equivalents. **Delivered:** platform library + tests (file I/O, locks, randomness,
  process helpers, UTF-8 argv, detached spawn, local sockets, user/runtime directories), CMake 3.24
  + presets + xwin toolchain, prebuilt-libsodium root path, binary JSONL/stdio, vault/service
  file-lock migrations, LLP64-safe unsigned parsing, Windows-side test guards, and portable CMake
  gates (`cmake/verify.cmake`, `cmake/verify-sanitizers.cmake`, `cmake/verify-determinism.cmake`;
  the shell scripts are wrappers). **Remaining:** ACLs, the service/GUI socket migration, Windows
  shell-adapter/install gate equivalents, and actual Windows/macOS/container builds.
- **P9.1 Windows MCP + engine (complete, EV-99/EV-100/EV-101):** MSVC x64 build of
  core/duel/replay/balance/dsl/lsp/skills/eval/code/agent/api/editor/mcp; binary stdio;
  `voyabon-mcp` running on Windows; engine/unit tests. **Delivered:** `VOYABON_BUILD_SERVICE|CLI|GUI`
  component options with an engine/MCP-only configuration (no libsodium), `linux-engine-release`,
  `windows-engine-msvc-release`, and `windows-engine-clangcl-xwin-release` presets, Windows test
  guards, and a portable unsigned-128 Wilson interval (MSVC has no `__int128`). The clang-cl 20 +
  xwin engine/MCP configure and build succeed and produce x64 PE binaries, including the Windows
  platform layer. A native MSVC 14.52 + Ninja build passes 29/29 Windows tests; the fixed-seed MCP
  simulation/check session is byte-identical to Linux x86_64 (4,955 bytes, EV-100). The hosted
  `windows-2025-vs2026` workflow is green (29/29, EV-101) and promoted to `main` pushes and pull
  requests; its checkout uses a plain clone because `actions/checkout` cannot fetch this
  repository's SHA-256 commit. The Windows service is now delivered by P9.2 and the CLI/GUI by
  P9.3; Windows is a build/package-verified Phase 9 platform (hosted full gate green; Phase 9
  complete, EV-122).
- **P9.2 Windows service/vault (complete, EV-102/EV-103):** Winsock transport (AF_UNIX or
  TCP), token store under `%LOCALAPPDATA%`, owner-only ACLs, `LockFileEx`, atomic `MoveFileEx`
  writes, bounded reads, reparse-point-safe containment, `BCryptGenRandom`/libsodium RNG, and a
  core-dump best-effort policy; service/vault/approval/asset-lock/handoff/sealed-project tests.
  **Delivered:** the separate `VOYABON_BUILD_VAULT` component, the pinned official libsodium 1.0.22
  MSVC x64 archive with `SODIUM_STATIC`, owner-only protected DACLs for private files/directories/
  lock files/sockets, UTF-8 vault error paths, and a native vault gate (30/30, EV-102; hosted job
  green). Stage 2 adds platform `TcpListener`/TCP connect/readable-wait/send-timeout primitives, the
  owner-only `FileAppender`, `pathIsWithin`, socket-path inspection/removal, the AF_UNIX/TCP service
  transport, the Windows MCP HTTP server, audit storage via the platform appender, case-insensitive
  reparse-safe containment, worktree cleanup before idle-lock status, WER no-UI best-effort
  hardening, and the full service-backed suites (44/44 native and hosted, EV-103).
- **P9.3 Windows CLI + GUI + packaging (complete, EV-104/EV-105):** UTF-8 argv reconstructed from
  the wide command line, console UTF-8, SDL_main GUI subsystem, external-editor spawn through the
  platform, DPI/long-path/UTF-8 manifest, ZIP + NSIS, PDBs; full Windows x64 gate. **Delivered:**
  `windows-msvc-release` builds core through GUI (54/54 native and 55/55 hosted; four POSIX-only CLI
  shell gates are documented skips), the GUI is a Windows GUI-subsystem binary with `SDL_main`, both
  executables embed
  the shared manifest, `spawnDetached`/editor quoting/config-directory portability is fixed, release
  PDBs are installed, CPack emits ZIP and NSIS when `makensis` is present, and
  `cmake/verify-windows-package.cmake` installs and smoke-runs the installed CLI/GUI/MCP before
  checking the packages. The hosted `windows-full` job is green in run 49165253187 at `f5d968b`,
  and ZIP+NSIS was re-verified in runs 49911023222 at `4e5f19b` and 49917062206 at `228a479`
  after the NSIS PATH fix (EV-121).
- **P9.4 SteamOS/SLR4 (complete for Phase 9 exit, EV-122; hardware/display verification deferred):** pinned steamrt4 SDK
  container/preset; build + ctest in-container; Wayland/gamescope/Vulkan; Steam depot layout/launch
  options and SLR 4.0 selection; Flatpak (or Steam app) editor; Steam Deck/Machine verification;
  Steam Frame arm64 note. **Delivered:** `verify-steamrt4.sh` and
  `.github/workflows/linux-steamrt4.yml` pin
  `registry.gitlab.steamos.cloud/steamrt/steamrt4/sdk:4.0.20261110.268882`, mount the repository at
  `/src`, assert SDL Wayland/X11/Vulkan, and run the `steamrt4-release` configure/build/ctest gate;
  the hosted job is green in run 49176511654 (58/58) and in runs 49669949774 at `efdc8ff` and
  49917062527 at `228a479` (60/60 + install smoke, EV-120/EV-121), and the docs name the
  SLR4/Steam depot/Flatpak path. Deck/Machine and display/gamescope/Vulkan verification are
  deferred as best-effort external validation (EV-122) and are not claimed verified.
- **P9.5 macOS arm64 (complete, EV-110):** Xcode 27 preset, macOS 14+ deployment target, Metal,
  `.app`/DMG, ad-hoc signing; service/vault POSIX/macOS fixes; CI `macos-26`. **Delivered:**
  `.github/workflows/macos-arm64.yml` and `cmake/verify-macos-package.cmake`; BSD
  `sockaddr_un.sun_len`, `_NSGetExecutablePath` skills discovery, and a libsodium build at the same
  deployment target; `Voyabon.app` with a custom Info.plist (bundle id, high-DPI,
  LSMinimumSystemVersion) installed at the package root; ad-hoc `codesign`; TGZ + DragNDrop DMG;
  and a package smoke that mounts the DMG and re-verifies the packaged signature and headless GUI
  smoke. Green in hosted run 49271131063 at `f8daf1d` (59/59 tests); 60/60 in runs 49669949699 at
  `efdc8ff` and 49917062141 at `228a479` (EV-120/EV-121).
- **P9.6 Linux distro packaging (complete, EV-116/EV-117):**
  manylinux_2_28 release build; CPack DEB/RPM/TGZ; AppImage; Flatpak; Ubuntu/Debian/Fedora/Arch/
  Debian userland-proxy matrix; glibc baseline documentation. **Delivered:** `cmake/toolchains/manylinux_2_28.Dockerfile`
  (pinned `quay.io/pypa/manylinux_2_28_x86_64:2026.12.11-1`, GCC 14 toolset, DEB/RPM/AppImage tools,
  SDL Wayland/X11/Vulkan headers), `verify-manylinux.sh` (builds on the container filesystem, runs
  ctest 60/60, asserts SDL features, checks the glibc 2.28 symbol baseline plus static
  libstdc++/libgcc, builds TGZ/DEB/RPM/AppImage with SHA256 sidecars, then runs pinned distro
  containers), `packaging/linux/build-appimage.sh` (pinned appimagetool 1.9.1 and type2-runtime
  20251108 with SHA256 verification), `packaging/flatpak/org.voyabon.Voyabon.yml`, desktop
  entry/AppStream/icon install, and `.github/workflows/linux-manylinux.yml` (implementation + distro
  matrix jobs; green in runs 49642468803 at `2da9ca4` (EV-117), 49669949645 at `efdc8ff` (EV-120),
  and 49917062318 at `228a479` after the Rackspace EPEL mirror and dnf retry hardening (EV-121)).
  Local matrix: Ubuntu 24.04 (`.deb` + AppImage), Debian 12
  (`.deb` + tarball), Fedora 43 (`.rpm` + tarball), Arch (tarball + AppImage), Googlebook OS
  Terminal Debian 12 userland proxy (historical job name `crostini`; `.deb` + tarball). Actual
  Googlebook OS testing remains P9.7.
- **P9.7 Googlebook OS (complete for Phase 9 exit, EV-118/EV-122; actual device validation deferred):** support the Android-based Googlebook OS
  successor to ChromeOS through its Terminal app's Debian Linux VM; `.deb`/tarball install/test,
  graphics-backend/GPU recording, device/VM validation checklist; record the Android decision;
  no editor APK in this phase. ChromeOS/Crostini is dropped as a target. **Delivered:** `documents/
  googlebook.md`, `packaging/linux/googlebook-verify.sh`, and the Debian 12 proxy mode/job renamed
  `googlebook`; actual Googlebook OS Terminal VM/device validation is deferred as best-effort
  external validation (EV-122) and is not claimed verified.
- **P9.8 Verification (in-repo scope implemented and decided, EV-119; hosted confirmation green in
  EV-120):** same-architecture cross-OS checksum gate (Windows x64 vs Linux x86_64;
  macOS arm64 separate), Windows ASan option decided, fuzzing on new platforms, headless GUI smoke,
  install/package smoke per OS, and a doc/CI link check.
  **Implemented:** the cross-OS manifest now has **35 checks** (was 33 in the hosted run
  49247597561 at `81c4eec`, 33/33 identical): the CLI surface
  (validate/schema/run/check/compile/simulate/balance/sensitivity/matchup/index/assets/templates/
  code/merge/history/archive/replay/skills/eval), generated reports/cards/logs, deterministic
  `voyabon service manifest`, MCP stdio + audit log, and `voyabon-gui --smoke` JSON. `windows-full`
  and `linux-cross-os` build the GUI (Unix console SDL on Linux) and pass both GUI/CLI/MCP binaries;
  `linux-cross-os` is now a full-product manifest job. Local 35-check manifests are repeatable; the
  hosted 35-check comparison is **green** in runs 49669949707 at `efdc8ff` and 49917062206 at
  `228a479` (35/35 identical, EV-120/EV-121). **Decision - service/GUI scope:** GUI `--smoke` is
  deterministic JSON and is now included; the live service transport stays out of the manifest
  because tokens are random by design, and no deterministic service fixture is added (the
  deterministic schema is covered by `service manifest`, transport/audit by cross-platform
  service suites). **Decision - Windows ASan:** not added to Phase 9 because MSVC ASan requires the
  dynamic CRT while the Windows release line and pinned libsodium archive use static `/MT`;
  Windows relies on the full ctest + package smoke gates. **Fuzzing:** the deterministic
  `voyabon-fuzz` ctest target already runs on Windows full, macOS arm64, SteamRT4, and manylinux
  suites; EV-119 re-verified an extended 1000-iteration local run (13 tests passed). **Headless GUI
  smoke:** covered by `voyabon-gui-smoke` ctest on every full preset, the package smokes, and the
  new cross-OS manifest entry. **Install/package smoke:** Windows/macOS/manylinux and `verify-install`
  were covered; EV-119 adds a SteamRT4 container install smoke (installed CLI/check/skills/service/
  MCP/GUI + packaged docs). **Doc/CI link check:** `cmake/verify-docs-links.cmake` validates
  relative Markdown links and `.github/workflows/*.yml` references; wired into `cmake/verify.cmake`
  and `linux-manylinux.yml`; fixed seven broken `AIHelper.md` links in `AIWorkflow.md` (30 files,
  282 relative links, 22 workflow references pass). The MCP `jobs.maximum` was host-dependent
  (4x hardware concurrency) and was fixed to the constant cap 64 in EV-124; EV-127 delivered the
  P10.4 release tag, notes, quick start, screenshot, and root release docs.
  **Hosted confirmation (EV-120):** cross-platform run 49669949707 at `efdc8ff` (all six jobs green:
  35/35 identical manifest, Windows full 55/55 + 35-check manifest + ZIP package gate; NSIS was
  skipped in this run because `makensis` was not found on PATH), SteamRT4 run 49669949774 (60/60 +
  install smoke), macOS run 49669949699 (60/60), and manylinux run 49669949645 (60/60 + docs/CI
  link check + five distro smokes). **EV-121 follow-up:** the Windows read-retry (`2ebdfae`), NSIS
  PATH (`4e5f19b`), and manylinux EPEL mirror (`228a479`) fixes resolved the caveat and CI flakes:
  cross-platform runs 49911023222 at `4e5f19b` and 49917062206 at `228a479` (35/35 identical;
  Windows full 55/55 + 35-check manifest + ZIP+NSIS package gate), macOS runs 49911022789 and
  49917062141 (60/60), SteamRT4 runs 49911022696 and 49917062527 (60/60 + install smoke), and
  manylinux run 49917062318 (60/60 + docs/CI link check + five distro smokes). **Phase 9 closeout
  (EV-122):** no in-repo or hosted scope remains open; the external P9.4 SteamOS hardware/display
  and P9.7 Googlebook OS Terminal VM/device validation are deferred as best-effort external checks,
  not exit gates, and are not claimed verified.

**Exit criteria:**

- Windows x64 release artifacts for `voyabon-mcp`, `voyabon-service`, `voyabon` CLI, and
  `voyabon-gui`, built with MSVC and green tests with documented skips; fixed-seed outputs match
  Linux x86_64. P9.3 produces ZIP/NSIS artifacts with 54/54 tests locally and 55/55 hosted, and the
  `windows-full` job is green (run 49247597561). P9.8's CLI/MCP cross-OS manifest gate was green
  in that run (33/33 identical); EV-119 expands it to 35 checks (service manifest + GUI smoke),
  resolves the service/GUI scope and Windows ASan decisions, and the 35-check hosted comparison is
  green in runs 49669949707 at `efdc8ff` and 49917062206 at `228a479` (EV-120/EV-121), with
  Windows ZIP+NSIS re-verified in runs 49911023222/49917062206 (EV-121).
- SteamOS: steamrt4-built binaries build, test (60/60 ctest), and install-smoke in the pinned SLR4
  SDK container with SDL Wayland/X11/Vulkan enabled; Steamworks launch/runtime selection and an
  editor install path (Flatpak or Steam) documented. **Met for Phase 9 exit (EV-122):** SteamOS
  3.9+ runtime/display verification on Deck/Machine (gamescope/Wayland/Vulkan/GPU) is deferred as
  best-effort external validation and is not claimed verified.
- macOS arm64: `.app` + CLI built with Xcode 27, ctest green, ad-hoc signed DMG; notarization is
  recorded as a follow-up requiring an Apple Developer account. **Met (EV-110):** hosted run
  49271131063 at `f8daf1d` builds `Voyabon.app` + CLI, passes 59/59 tests, signs ad-hoc, and
  verifies TGZ + DMG; 60/60 in hosted runs 49669949699 and 49917062141 (EV-120/EV-121).
- Linux: manylinux_2_28 TGZ/DEB/RPM/AppImage (and Flatpak manifest) with a green distro matrix.
  **Met (EV-116/EV-117):** glibc 2.28 baseline, 60/60 ctest, packages + Flatpak manifest, and the
  five-container matrix green locally and hosted (runs 49642468803 at `2da9ca4`, 49669949645 at
  `efdc8ff`, and 49917062318 at `228a479`, EV-117/EV-120/EV-121).
- Googlebook OS: Terminal app Debian Linux install/test documented; native Googlebook OS/editor
  APK decision recorded; Debian 12 userland proxy smoke green. **Met for Phase 9 exit (EV-118/EV-122):**
  `documents/googlebook.md` + `packaging/linux/googlebook-verify.sh`; actual Googlebook OS Terminal
  VM/device validation and windowed GUI behavior are deferred as best-effort external validation
  and are not claimed verified.
- CI: Windows/macOS/Linux matrix and steamrt4/manylinux container jobs green on public-repo runners.
  The manylinux workflow is green in runs 49642468803 at `2da9ca4` and 49650429872 at `5bfb2d2`
  (including the renamed `googlebook-debian-12` proxy job); EV-119's docs/CI link check and
  SteamRT4 install smoke are green in hosted runs 49669949645 and 49669949774 at `efdc8ff`
  (EV-120). All four workflows were re-verified at `228a479` after the EV-121 fixes:
  cross-platform 49917062206, macOS 49917062141, SteamRT4 49917062527, and manylinux 49917062318.
- `documents/platforms.md` and all affected docs/EVs updated; no second mutation path; determinism/
  headless/API/trust boundaries preserved.

**Exit sign-off:** Phase 9 is complete as of 2026-12-17 (EV-122). All in-repo, container, hosted,
and package gates are green; SteamOS hardware/display validation on Deck/Machine and actual
Googlebook OS Terminal VM/device validation are deferred as best-effort external checks and are not
claimed verified. Phase 10 (1.0 completion and release, EV-111) is complete (EV-127: P10.1
player/build-deploy EV-123; P10.2 `voyabon init` and P10.3 real-agent acceptance EV-125; P10.4
release hygiene and P10.5 verification EV-127, with the `v1.0.0` tag cut). **Depends on:** Phase 8a M8.1
(delivered, EV-96) for the renderer core; Phases 1-7 complete; CMake
>=3.24 (4.5.x compatibility is a Phase 9 gate); GitHub Actions public-repo standard runners; a Steamworks account/app id
only for actual Steam distribution; an Apple Developer account only for notarization.

**Risks:** the Windows service/vault port is the largest work item; Windows ACL/path-containment
semantics differ from 0600/0700 and case-sensitive lexical checks; macOS signing/notarization is an
external dependency; SteamOS is immutable and the editor needs Flatpak/Steam; the SDL_GPU shader path
needs DXBC (D3D12), DXIL, and MSL/METALLIB via SDL_shadercross; LLP64/CRLF/UTF-8 bugs can silently
break byte-identical output; the CI policy change must be recorded honestly.

---

## Phase 10 - 1.0 completion and release (complete, EV-127; v1.0.0 released)

**Status:** Complete (EV-127): P10.1 (player and deterministic build/deploy packaging) is delivered
(EV-123); P10.2 (`voyabon init` scaffolding) and P10.3 (real-agent acceptance) are delivered
(EV-125); P10.4 (release hygiene: v1.0.0 tag, release notes, clean-checkout quick start, real
screenshot, `CONTRIBUTING.md`/`SECURITY.md`/`SUPPORT.md`) and P10.5 (full local verification:
`./verify.sh`, sanitizers, determinism, install/player package smoke, cross-OS manifest, docs/CI
link check) are delivered (EV-127). This phase completes the 1.0 definition: a minimalistic full-feature engine plus GUI that
an AI can use to design and make elements, test, build, and deploy a playable project. It adds no
viewport or renderer; M8.2/M8.3/M8.4 were the planned 1.1 viewport work and are delivered locally
(M8.4 paper tier delivered locally in EV-134); no 1.1 release is scheduled (EV-157).

No local or remote `v1.0.0` Git tag existed before P10.4 (rechecked 2026-12-17, EV-124). Because
no public tag existed, the P10.4 release cut is the annotated `v1.0.0` tag (if a public tag had
existed, this release would have been v1.1.0 and the viewport v1.2.0). The work and exit criteria
are unchanged either way.

**Goal:** close the AI loop end-to-end. Today AI can design, make, test, and compile project content,
but no player/export path turns a finished project into a runnable package. This phase adds that
path, proves it with a recorded real-agent run, and ships a minimal, tagged release.

**Work items:**

- **P10.1 Player and build/deploy (delivered, EV-123):** added a separate lightweight
  `voyabon-player` (`voyabon-player-core` headless model + SDL3 minimal play view; `--smoke`
  fixed-seed JSON) and `voyabon-gui --play`; loads a project + `duel.json`, runs the existing
  fixed-step duel loop through the rules API, and reports structured missing-duel/asset errors.
  `voyabon build <project> [--player PATH]` packages `build/<project>/` with the player binary,
  project documents, assets (without `.voyabon`/`assets/.cache`), and a deterministic
  `build-manifest.json` carrying engine version, project content hash, target platform/arch, fixed
  seed/config, and no wall-clock timestamp. Packaging writes only under `build/` and never edits
  project documents. Tests cover load/play smoke, missing asset/duel errors, manifest contents,
  package smoke, and fixed-seed player checksum equality with the CLI simulation; the Windows,
  macOS, SteamRT4, manylinux, and local install/package smokes build and smoke the player package.
- **P10.2 Project scaffolding (delivered, EV-125):** added `voyabon init <dir> [--name NAME]`
  (`api::initProject()`) writing `project.json`, `match_config.json`, `duel.json`,
  `cards/strike.json`, and `decks/starter.json`, refusing non-empty/non-directory/symlink targets,
  and validating the scaffold; covered by API tests and the `voyabon-init-cli` gate
  (init -> validate -> check -> simulate).
- **P10.3 Real-agent acceptance (delivered, EV-125):** recorded a real-model OpenCode run
  (`opencode-go/deepseek-v4.1-flash`, session `ses_d7cbe380dffeR7pmBqaN3XRJvV`, 2026-12-17) in
  `evals/design-to-deploy.json` + `evals/transcripts/design-to-deploy.json`: MCP `create_card` for
  two new cards, `check_project`, service `deck.update`, simulate, balance, `voyabon build`, and a
  passing packaged `voyabon-player --smoke`. Non-fatal failures are recorded; the
  `voyabon-acceptance-eval` gate verifies the transcript.
- **P10.4 Release hygiene (delivered, EV-127):** the host-dependent MCP `jobs.maximum` was fixed at
  64 in EV-124; cut the annotated `v1.0.0` tag; wrote [`RELEASE_NOTES.md`](../RELEASE_NOTES.md);
  added a minimal README quick start and verified it from a clean checkout; captured a real
  CardForge Play screenshot (`documents/images/v1.0.0-play.png`); added minimal `CONTRIBUTING.md`,
  `SECURITY.md`, and `SUPPORT.md`. The full README rewrite was delivered in Phase 11 (EV-147).
- **P10.5 Verification (delivered, EV-127):** ran the full local gate on the 1.0 WSL Linux platform
  (`./verify.sh`, sanitizers, determinism, install/player package smoke), the local cross-OS
  manifest, and the doc/CI link check. No new platform matrix was added.

**Exit criteria:**

- AI completes design -> make -> test -> build -> deploy on the 1.0 platform(s), recorded and
  reproducible.
- A tagged release exists with a downloadable player/package and a working quick start.
- The player package builds and runs on every 1.0 platform; a platform that cannot build or run it
  is explicitly not a 1.0 platform.
- No viewport/renderer dependency, no second mutation path, and determinism, headless testing, and
  the API/trust boundaries are preserved.
- `ctest`, sanitizer, determinism, and install gates are green for the supported platform(s).

**Exit sign-off:** Phase 10 is complete as of 2026-12-17 (EV-127): the real-agent design ->
deploy run is recorded and reproducible (EV-125), the annotated `v1.0.0` tag and release notes exist,
the quick start was verified from a clean checkout, and the local WSL Linux gates plus player
package/install smoke, cross-OS manifest, and docs/CI link check are green. Phase 11 delivered the
full README/onboarding rewrite (EV-147); deferred external checks remain best-effort and are not
claimed verified.

**Depends on:** Phase 9's exit sign-off (complete in EV-122: all platform build/package gates and
P9.8 verification are green, with SteamOS hardware/display and actual Googlebook OS Terminal
VM/device validation deferred best-effort external checks) and P1 audit hardening in
`known-issues.md` section 6 (AUD-P1-01..10 completed locally in EV-124; EV-125 fixed the EV-124
hosted `linux-quality` run's clang-18/std::expected and manylinux quoting bugs, and EV-126 records
hosted green in run 50091534283 at `3e98304`). The P0 gates were cleared
by EV-113..EV-115. The player is presentation over the existing engine
and reuses the Phase 9 toolchains. Phase 11 (complete, EV-147) depended on this phase and M8.3.

**Risks:** player packaging is a new per-platform matrix even though it reuses Phase 9 toolchains;
the real-agent acceptance run may expose tool or documentation gaps; the version tag depends on
whether `v1.0.0` is already public; "deploy" means a local self-contained package, not Steam/store
submission or notarization.

---

## Phase 11 - Documentation, onboarding, and project presentation (complete; EV-147)

**Status:** Complete (EV-147, docs-only). Delivered the README rewrite with a choose-your-path
router, real Phase 8 renderer/editor screenshots and a representative Paper2D scene, quick start,
features, docs map, architecture, build/test/install commands, platform and branch/release policy,
known limitations, and contributing/security/license sections. AUD-P2-04 is fixed by a canonical
status/test-count source (`documents/status.json` -> generated `documents/status.md`) checked by
`cmake/verify-status.cmake`, with repeated current-status prose reduced across the linked docs.
See [`status.md`](status.md) and EV-147 in [`AIWorkflow.md`](AIWorkflow.md).

**Goal:** Turn the repository front door into a beginner-friendly, visually convincing, technically
complete onboarding path. Use Godot's approachable product/quick-start style together with Unreal's
source-onboarding rigor: a clear pitch, real screenshots, the shortest path to a running editor, and
the platform, build, branch/release, licensing, and contribution details a source user needs.

**Work items:**

- Rewrite the README around a short pitch, a current screenshot/GIF of the editor and Play viewport,
  status/maturity and supported platforms, a quick start, feature highlights, a docs map, the
  workspace/architecture summary, build/test/install commands, branch/release policy, known
  limitations, contributing, security, and license.
- Add a "choose your path" router for new users, evaluators, contributors, and AI agents.
- Capture fresh screenshots/GIFs from the Phase 8 renderer and viewport: CardForge in Play, the
  editor shell, Art/Design/Code/AI Ops workspaces, and a representative pixel-art/Paper2D scene.
- Review and refresh the onboarding files delivered in Phase 10 (`CONTRIBUTING.md`, `SECURITY.md`,
  `SUPPORT.md`; EV-127); add `CODE_OF_CONDUCT.md` only if external contributions are opened. State
  the contribution policy honestly if the project remains single-maintainer.
- Execute AUD-P2-04 alongside the rewrite (EV-142): establish one canonical status/test-count
  source and remove repeated status paragraphs across `AIHelper.md`, `AGENTS.md`, `README.md`,
  `roadmap.md`, `known-issues.md`, `engine-design.md`, `gap-register.md`, and `AIWorkflow.md`.
- Add the Unreal-style technical sections: supported platforms and prerequisites, source vs binary
  use, branch/release policy (currently `main`-only), license and third-party notices, known
  limitations, and troubleshooting.
- Keep long-form material in `documents/` and link it; the README stays a front door, not the
  manual.
- Verify every command and link from a clean checkout, and refresh test counts, phase claims, and
  screenshots before closing.

**Exit criteria:**

- A new user can clone, build, run the test gate, launch the GUI, and open CardForge using only the
  README quick start.
- The README contains current Phase 8 renderer/editor screenshots or a GIF, not mockups.
- The README covers status, supported platforms, features, quick start, build/test, install,
  documentation, contributing, security, license, and limitations.
- Technical source-onboarding detail is present or linked: prerequisites, platform matrix,
  branch/release policy, license/third-party notices, and known limits.
- All links and commands pass a docs check; no stale counts or phase claims remain.
- No runtime/API behavior change; `./verify.sh`, `git diff --check`, and a link check are green.

**Depends on:** Phase 10's 1.0 release, Phase 8a M8.2/M8.3 renderer/editor integration, Phase 9
cross-platform distribution, and a presentable GUI/viewport. Phase 8b is not required; refresh the
screenshots before closing if 8b changes the visuals. The phase is docs-only and must not add a
second mutation path, runtime behavior, or unplanned engine scope.

---

## Phase 12 - Playable card-game depth (activated EV-142; P12.1 delivered EV-143, P12.2 delivered EV-144, P12.3 delivered EV-145, P12.4 delivered EV-146; complete)

**Status:** Activated by user decision EV-142 (AUD-P3-01). It is a bounded card-game depth phase.
P12.1 (showcase termination) is delivered (EV-143): the default CardForge `check`/simulate match
now ends with `reason: "eliminated"` at tick 16, with check/simulate regression gates. P12.2
(effect queue/ordering contract and interaction model, G-02) is delivered (EV-144): the ordering
contract is documented in `engine-design.md` §5.4c and enforced by priority/stack resolution with
instant timing, deterministic triggered/continuous effects, replay format v5, card `timing`,
schema/DSL/LSP/skills/evals updates, and interaction tests. P12.3 (board/card entities, explicit
entity targeting, and graveyard/exile/discard/sideboard zones, G-03) is delivered (EV-145):
`engine-design.md` §5.4d records the model and compatibility contract; entity cards enter the
board with health, targeted entity effects need explicit target ids with deterministic fizzle,
zones and deck sideboards load/serialize/replay in format v6 (v2-v5 readable), and CardForge adds
`sentinel`, `flame_lash`, `reinforce`, `sunder`, `banish`, and `forbid` with deck sideboards.
P12.4 (card expressiveness, G-04) is delivered (EV-146): `engine-design.md` §5.4e records
conditions, alternative costs, and keywords (ward/hexproof/lifesteal), card JSON/DSL/schema/
MCP/LSP/GUI/player/replay v7 updates, and CardForge adds `ironclad`, `dusk_stalker`,
`crimson_drain`, `execute`, `rally`, and `reckless_blast`; the default showcase match ends by
elimination at tick 19. Online multiplayer (G-01), meta formats (G-08/G-14), runtime
UI/save/localization (G-05/G-06/G-07), Phase 8b, and all other gap-register items remained
unscheduled at Phase 12 close (the bounded G-05 play-interaction slice was later delivered in
Phase 13, EV-153, and the remaining G-05 runtime UI in Phase 14, EV-154), and platform breadth was
frozen (EV-142) at that close (EV-156 later recorded all gap decisions, put web export in scope,
and scheduled Phase 8b for 1.1). v1.0.0 is the development-environment/
toolchain release (EV-127/EV-142); playable card-game completeness is this phase's gate, not a
retroactive 1.0 change.

**Goal:** Make CardForge a credibly playable deterministic showcase and extend the duel with real
card-game interaction depth in bounded, testable increments, while keeping the typed API as the
single mutation path and preserving determinism, headless-first testing, and replay compatibility.

**Work items:**

- **P12.1 - Make the showcase match terminate and play credibly.** **Delivered EV-143.** Rebalanced
  the showcase decks only (no rule or policy changes): at EV-143 `fireball-main-1` was an 8-card
  curve (3 Spark, 3 Fireball, 2 Sword Attack) and `fireball-main-2` gained one Spark (2 Insight, 3
  Siphon, 1 Mend, 2 Fireball, 1 Sacrifice, 1 Spark). The default `voyabon check
  projects/cardforge`/simulate match ended `reason: "eliminated"` at tick 16 (`player-2` wins,
  final HP 0/4) with no `undecided-match` warning and no timeouts in the 8-match simulation;
  CLI/player/replay/balance outputs remain consistent and deterministic. EV-145 later rebalanced
  the decks again and added sideboards and the new showcase cards (default match still eliminated
  at tick 16). `tests/check_determinism.cmake` and `tests/cli_determinism.cmake` assert
  elimination with no `undecided-match` warning or `timeout` result/winner.
- **P12.2 - Effect queue/ordering contract and card interaction model (G-02).** **Delivered
  EV-144.** Documented the deterministic effect queue/ordering contract in `engine-design.md`
  §5.4c and added card `timing` (`sorcery` default, `instant`), LIFO priority/stack resolution with
  explicit `pass` actions and implicit auto-pass when no affordable instant exists (legacy
  behavior/checksums unchanged for legacy cards), closed trigger events (`card_played`,
  `turn_start`, `damage_taken`) with APNAP/played-order deterministic ordering, additive clamped
  continuous modifiers, structured resolution bounds, replay format v5 with v2-v4 readability,
  DSL/schema/LSP/MCP/skills/evals updates, and duel/replay/DSL/LSP/agent/MCP/fuzz tests. The
  default CardForge showcase match stays elimination at tick 16.
- **P12.3 - Board/card entities, targeting, and zones (G-03).** **Delivered EV-145.** Added card
  `kind` (`spell` default/`entity` with bounded `health`), board entities (`BoardEntity`) with
  damage/heal/destroy/exile behavior, static trigger/continuous abilities active from board as
  well as the played pile, explicit entity targeting (`self_entity`/`enemy_entity`, `target_id` in
  actions/stack/replay; one target scope per card, deterministic fizzle, targetless cards
  unplayable), discard and the per-player graveyard/exile/discard/sideboard zones, optional deck
  `sideboard` loader/schema/API support, replay format v6 with v2-v5 readability and version-gated
  vocabulary, updated greedy policy (entity health + effective target impact + target tie-break),
  balance deck/report metrics (formats v2/v4 with legacy readability), DSL/LSP/schema/GUI/player/
  MCP/skills/evals updates, six new showcase cards, and duel/replay/loader/API/MCP/editor/play-
  scene/fuzz tests. The default showcase match ends `reason: "eliminated"` at tick 16.
- **P12.4 - Card expressiveness (G-04).** **Delivered EV-146.** Added `condition` records over
  six closed state checks (`self_hp_at_most`, `enemy_hp_at_most`, `self_controls_entity`,
  `enemy_controls_entity`, `self_hand_at_least`, `enemy_hand_at_least`), card-level
  `alternative_cost` (`life`/`discard` payment instead of mana with explicit legal-action modes
  and replay marker), and static keywords (`ward N`, `hexproof`, `lifesteal`) to the shared
  effect model, DSL (`condition`, `alt_cost`, `keyword`), and schema; added CardForge cards
  `ironclad`, `dusk_stalker`, `crimson_drain`, `execute`, `rally`, and `reckless_blast` with deck
  updates; bumped replay format to v7 with v2-v6 readability/version gates; updated DSL/LSP/schema/
  MCP/service/GUI/player/balance/fuzz tests, skills, and evals. The default showcase match still
  ends `reason: "eliminated"` (tick 19, `player-2`) and exercises lifesteal, hexproof, ward, a
  condition, and an alternative-cost play.
- **Cross-cutting:** extend headless unit/golden tests, fuzz targets, replay/state format versions
  and backward-read migration tests, determinism gates, `voyabon check`, and the acceptance eval/
  skills that teach card effects; keep `getLegalActions`/`applyAction` as the rules API and all
  adapters over the typed API. EV-144 added the interaction-model duel/replay/DSL/LSP/agent/MCP
  tests, the `Fuzz.DuelStateJson` target (19 targets total), replay v5 with v4 migration test,
  `card-design` skill/reference + eval task for interaction cards, and the `voyabon check`
  interaction-DSL simulation test. EV-145 adds board/entity/target/zone tests across duel,
  replay (v6 archive/seek/verify + v5 readability/vocabulary rejection), loaders/API, MCP/HTTP,
  LSP, editor, play-scene, balance and fuzz corpus, a seventh held-out card-design eval task, and
  `voyabon check` still finishes the default showcase match by elimination. EV-146 adds
  condition/alternative-cost/keyword tests across duel, replay (v7 archive/seek/verify + v6
  readability/vocabulary rejection), DSL, schema, loaders/API, MCP/HTTP approvals, LSP, editor,
  composer/effect lines, balance and fuzz corpus, plus an eighth task (held out) in the card-design eval suite.

**Exit criteria:**

- Default CardForge `check`/simulate ends decisively (no `undecided-match`/`max_ticks` warning), and
  the existing packaged player/Play view can run the upgraded match loop; no new runtime-UI/
  menus/settings/deck-select scope is added (G-05 remained unscheduled at Phase 12 close; the
  bounded G-05 play-interaction slice was later delivered in Phase 13, EV-153, and the remaining
  G-05 runtime UI in Phase 14, EV-154).
- The effect queue/ordering contract is documented and enforced deterministically; priority/stack,
  instant timing, and triggered/continuous effects work with tests.
- Board/card entities, targeting, and the scoped zones exist in state/schema/loaders/replay and
  CardForge cards exercise them.
- Conditions, alternative costs, and keywords/abilities are representable in schema/DSL and
  demonstrated in CardForge.
- Determinism/replay/balance/fuzz tests and `./verify.sh` are green; format changes are versioned
  with backward-read/migration tests.
- No second mutation path; no new platform scope; no gap outside G-02/G-03/G-04 is pulled in
  without a new EV.

**Depends on:** v1.0.0 (EV-127) and the typed API/duel/replay/balance stack; not on Phase 8b or
Phase 8a mobile validation. Phase 11 documentation/onboarding was completed in EV-147.

---

## Phase 13 - Bounded G-05 Play interaction slice (complete, EV-153)

**Status:** Complete (EV-153; the remaining G-05 runtime UI was later delivered in Phase 14,
EV-154). Activated by user decision after the advisory review of locally doable work; bounded to
interactive play interaction in the GUI Play workspace and `voyabon-player`, not full runtime
game UI.

**Goal:** let a human playing CardForge choose among the legal play modes (mana vs a card's
alternative cost) and explicit board-entity targets instead of auto-picking the first legal
action, and render board entities as selectable cards alongside the existing panel count summary,
while keeping the typed API/rules API as the single mutation path and staying
deterministic/headless-testable.

**Work items:**

- **P13.1 - Interactive Play picker and board entity cards.** **Delivered EV-153.** Added the
  headless `voyabon-play-scene` `play_interaction` model (`legalPlayChoices`,
  `playModeChoices`, `playTargetChoices`, `hiddenPlayTargets`, `PlayPicker`,
  `clickPlayCard`/`choosePlayMode`/`choosePlayTarget`/`scrollPlayTargets` and
  `routePlaySceneHit`) plus `PlaySceneSnapshot` board entity/choice captures and scene overlays:
  board entities render as card faces with HP badges (first five per player, `+N` overflow with
  paged hidden-target selection), mode selection on multi-cost cards, highlighted selectable
  entity targets for multi-target plays, Cancel handling, and deterministic hit targets for both
  the ImGui Play workspace (click routing through `applyDuelAction`) and the direct-swapchain
  player (`applyPlayerAction`). Single-action plays still apply immediately; no state changes
  bypass `duel::applyAction`.
- **Not in scope:** G-05 menus/HUD/settings/deck select, G-06 save/load/profile/progression,
  G-08/G-14 meta formats, G-01 multiplayer, Phase 8b, and the other gaps were unscheduled at this
  close (EV-142/EV-153); EV-156 later recorded all gap decisions and scheduled Phase 8b for 1.1.

**Exit criteria:**

- Cards with multiple legal cost modes open a mode picker instead of auto-picking mana or the
  alternative cost; cards with multiple legal entity targets require an explicit highlighted
  card target (or paged hidden-target button); single-action cards still apply immediately.
- Both players' board entities render as card faces with names/HP badges in addition to the
  existing panel counts, with deterministic hit targets (highlighted while a target picker is
  active) and shared routing in GUI Play and `voyabon-player`.
- `PlayPicker` state resets on restart and every applied action; no second mutation path; legacy
  duel/replay/state schemas and checksums are unchanged.
- Headless tests cover the picker flow, labels, hidden-target paging, scene overlays and hit
  routing; `./verify.sh`, formatting, docs/status/link checks, and `git diff --check` are green.

**Exit sign-off:** Phase 13 P13.1 is complete as of 2026-12-26 (EV-153): the shared headless
picker/routing model and scene board-card/picker overlays are wired into GUI Play and the player,
tests are green, and the bounded remaining G-05 runtime UI scope later delivered in Phase 14
(EV-154) stayed unscheduled through this close; platform breadth was frozen (EV-142) at this
close (EV-156 later recorded all remaining gap decisions and scheduled Phase 8b for 1.1).

**Depends on:** Phase 12 card depth (`kind`/`health`, explicit targets, alternative costs;
EV-146) and the Phase 8a/10 Play scene and player (EV-131, EV-133, EV-123). No new platform,
dependency, or format scope.

**Risks:** Play scene layout/hit targets are presentation-only; keeping the picker deterministic
and layered above cards requires tests and headless ImGui/NullDevice coverage. Hidden targets
beyond the visible board row remain reachable only through the paged overlay.

---

## Phase 14 - G-05 runtime UI: custom runtime UI toolkit, menus, HUD, settings, deck select (complete, EV-154)

**Status:** Complete (EV-154). Activated by explicit user decision after the advisory review and
an activation question; bounded to the remaining G-05 runtime UI scope with a custom runtime UI
toolkit for game content, leaving ImGui as the editor UI and not expanding platform/runtime scope.

**Goal:** deliver the remaining G-05 runtime game UI — main menu, in-match HUD, settings, and deck
select — through a deterministic, headless-testable custom runtime UI toolkit shared by the GUI
Play viewport and `voyabon-player`, keeping the typed API/duel rules API as the single mutation
path and leaving deterministic game state, replay formats, and legacy outputs unchanged.

**Work items:**

- **P14.1 - Custom runtime UI toolkit (delivered EV-154).** New SDL-free
  `src/play/include/voyabon/runtime_ui.hpp` / `src/play/src/runtime_ui.cpp` (`voyabon::ui`):
  `UiTheme`, `UiInsets`, `UiAlign`, `UiButtonState`, `UiHitTarget`, deterministic design-space
  `UiLayout::{inset, columns, rows}`, and `UiCanvas::{map, panel, surface, bar, label, button}`
  mapped from the 640x360 Play design space to virtual pixels with embedded bitmap-font
  wrapping/truncation/alignment, clamped bar fractions, Normal/Selected/Disabled button styles,
  and enabled-only hit regions.
- **P14.2 - Runtime UI model, screens, HUD, and adapter wiring (delivered EV-154).** New headless
  `play_ui.hpp/.cpp` (`PlayUiScreen`, `PlayUiSettings`, `PlayUiState`, `PlayUiControl`,
  `PlayUiEffect`, `initPlayUiState`, `applyPlayUiDecks`, deck labels/paging,
  `routePlayUiControl`); `PlaySceneSnapshot.decks`, `PlaySceneOptions.ui`,
  `PlaySceneHitKind::RuntimeUi`/hit fields; `buildPlayScene` renders MainMenu, DeckSelect (two
  deck slots, five rows/page, pager, Back/Start Match), Settings (Quality Low/Medium/High, HUD
  hints On/Off, Back), and a toolkit-based Playing HUD (title/tick/Menu, player HP/mana bars and
  counts, turn/priority/stack/outcome, End Turn/Pass Priority, match-over New Match/Main Menu,
  optional hint line). GUI: `ViewportState.playUi`, deck-aware `restart`, runtime hit routing in
  `drawDuelPanel`, quality tier passed to renderer lighting, editor chrome gated by runtime
  screen. Player: default MainMenu, seeded deck selection, StartMatch/New Match/R create a fresh
  match through `beginMatch` with selected decks, Escape cancels picker/pauses to menu/quits on
  the menu, quality tier passed to renderer lighting.
- **Not in scope:** save/load/profile/progression (G-06), localization (G-07), meta formats
  (G-08/G-14), multiplayer (G-01), gameplay changes, persisting settings, keyboard focus/navigation
  beyond player Escape/R shortcuts, Phase 8b, and the other gaps were unscheduled at this close
  (EV-142); EV-156 later recorded all gap decisions and scheduled Phase 8b for 1.1.

**Exit criteria:**

- A deterministic headless runtime UI toolkit exists in `voyabon-play-scene` (layout, panels,
  bars, labels, buttons, hits) with no SDL/ImGui dependency and no mutation path.
- Main menu, deck select (project decks with paging/sideboard counts), settings (quality tier and
  HUD hints, presentation-only), and the in-match HUD/menu/buttons are reachable in GUI Play and
  `voyabon-player` through shared hit routing; settings affect presentation (quality tier passed
  to renderer lighting; hint visibility) and deck selection changes only the match config passed
  to `duel::createDuel`.
- No change to duel state/schema/JSON/checksums/replay formats or dependencies/licenses; no
  second mutation path.
- Headless tests cover toolkit widgets/layout, state transitions, deck selection/config,
  HUD/match-over hits, GUI/player render determinism, and GUI restart deck application; docs and
  canonical status updated; `./verify.sh`, sanitizers, determinism, install, docs/links/status
  checks, formatting, and `git diff --check` are green.

**Exit sign-off:** Phase 14 P14.1/P14.2 are complete as of 2026-12-26 (EV-154): the custom runtime
UI toolkit and shared runtime UI model/screens/HUD are wired into GUI Play and `voyabon-player`,
tests and gates are green, and no other gap was scheduled at this close; platform breadth stayed
frozen (EV-142) at this close (EV-156 later recorded all remaining gap decisions and scheduled
Phase 8b for 1.1).

**Depends on:** Phase 13 G-05 play-interaction slice (EV-153), Phase 12 card depth (EV-146), and
the Phase 8a/10 Play scene/player/editor integration (EV-131/EV-133/EV-123). No new platform,
dependency, or format scope.

**Risks:** Runtime screens are presentation-only; deterministic hit ordering and modal picker
layering need headless tests. Runtime controls remain mouse/touch-only, settings are in-memory,
and deck select covers the first two deck slots (documented limits).

---

## Phase 15 - G-06 save/load, player profile, meta progression (complete, EV-157/EV-158)

**Status:** Complete (EV-157 activation; EV-158 delivery). Activated by explicit user decision
after the advisory review of next steps; bounded to G-06 without editing the bundled game/demo
content (`projects/cardforge/` remains untouched).

**Goal:** give the standalone player save/load, a persistent per-project player profile, and
deterministic campaign/unlock/collection meta progression, while keeping project documents
read-only to the player, preserving all duel/replay/project state formats, and keeping the typed
API/duel rules API boundaries intact.

**Work items:**

- **P15.1 - Optional campaign project document + save-format support (delivered EV-158).** New
  `campaign.json` format 1 loader/validator/schema in `voyabon-duel` (`campaign.hpp/.cpp`,
  `duel_schema` `campaignFile`, `ProjectSession` campaign fields plus validity/errors, agent check
  validation, package copy, service/sealed allow-list, API `schema("campaign")`/bundle definition,
  MCP/service/GUI/object-view schema adapters, CLI help); optional ordered stages (`id`,
  `name`, `opponent_deck`, optional fixed `player_deck`, optional `rewards` cards/decks),
  optional `starting_unlocks`, bounded sizes/names, unique safe stage ids, existing card/deck
  references validated against the parsed project, and cumulative playability of fixed/every
  stage deck (`unplayable-deck`). `ReplayEntry::fromJSON` added for validated save-log parsing.
  No duel rules, effects, state JSON, checksum, seed, or replay format changes.
- **P15.2 - Player profile, match saves, progression, and store (delivered EV-158).** New
  `voyabon-player-core` header/source `player_profile.hpp/.cpp`: `PlayerSettings` (quality tier,
  HUD hints), `PlayerProfile` (format 1: project, player name, settings, selected decks, sorted
  completed stages, matches played/won), `resolveUnlocks`/`isDeckPlayable`/`isStageUnlocked`,
  `applyMatchOutcome` (stats, one-time stage completion/rewards, newly unlocked diff), project
  content fingerprint, `MatchSave` (format 1: slot, project name/version/fingerprint, optional
  campaign stage, config, `DuelState`, state checksum, replay log) with strict validation,
  `PlayerStore` (per-project profile + save paths under the data root, missing-profile default,
  canonical JSON, bounded reads/atomic bounded writes, structured errors, invalid-slot checks),
  `captureMatchSave`/`restoreMatchSave`/`isMatchSaveLoadable`, `defaultPlayerDataRoot`/
  `resolvePlayerDataRoot`. Bounds/guards: save cap 16 MiB, log cap 100,000, bounded checksum,
  in-progress saves only; symlinked data-root components rejected; data root inside project
  rejected. No campaign file means all cards/decks unlocked; decks require unlocked deck id +
  unlocked cards; profile/save files are player-local JSON outside project documents (profiles
  have no checksum; match-save checksum/fingerprint are FNV-1a 64 integrity checks).
- **P15.3 - Runtime UI screens and player wiring (delivered EV-158).** `PlayUiProgress`/
  `PlayUiStage`/`PlayUiCollectionEntry` plus `Campaign`/`Collection` screens, `Continue`,
  `StartCampaignStage`/`ContinueMatch` effects, stage/collection paging, locked-deck disabling/
  guards and all-locked project guards in `play_ui`/`play_scene` (default progress keeps GUI Play
  and old tests on the original four-button menu). `voyabon-player` loads project content
  (including optional `campaign.json`) and opens `PlayerStore` at `--data-dir` (default per-user
  config `voyabon/player`) for the per-project profile/saves, populates profile/campaign/
  collection/Continue/locked decks, persists settings/deck selections, autosaves after each
  action/start, applies match outcomes/rewards and keeps the in-progress autosave if a profile
  write fails, validates Continue availability, shows reward/start-failure notices, and keeps
  `--smoke` pure/deterministic and project documents read-only. GUI Play compiles/routes the
  shared model with default profile-less state (no profile store).
- **P15.4 - Tests, docs, and hard game-content boundary (delivered EV-158).** Headless tests for
  profile/save/store validation and canonical persistence, campaign validation/progression/
  unlocks, save/load deterministic resume/tamper/project-binding errors, runtime UI
  profile/campaign/collection/locked-deck screens and effects, package campaign copy/invalid
  campaign rejection, sealed campaign coverage, package/loader symlink rejection, schema
  adapters, and deterministic fuzz targets for `campaign.json` + player profile/match-save JSON.
  Docs record the formats/limits, EV-157/EV-158, and the always-read hard rule that bundled
  game/demo content under `projects/` is human-owned and must not be edited by agents unless
  explicitly requested.

**Not in scope:** editing the bundled CardForge demo/game content (`projects/`), duel-rule or
card-content changes, replay/project format version changes, named-slot save UI (API supports
slots; the player UI uses one autosave slot), deck-building/collection acquisition economies/UI,
GUI Play profile store wiring, localization, meta formats, Phase 8b, and other gaps.

**Exit criteria:**

- Optional `campaign.json` is validated in `ProjectSession`, exported as schema `campaign`,
  copied by packages, and rejects malformed/newer/duplicate/unknown-reference documents with
  structured errors without changing legacy project validation.
- Profile and match saves are versioned canonical JSON persisted with atomic bounded writes under
  an explicit/injected data root; missing profile loads defaults; malformed/newer/oversized/
  wrong-project files return structured errors; match saves validate project identity/config/
  state checksum/replay log and resume deterministically.
- Campaign progress/completion/rewards/unlocks/collection are deterministic and one-time; no
  campaign unlocks everything; deck playability requires unlocked deck + cards.
- Runtime UI exposes profile summary, Continue, Campaign, Collection, locked decks, and persists
  player settings/decks; `voyabon-player` uses profile/autosave while remaining read-only over
  project documents; `--smoke` outputs and all legacy deterministic outputs are unchanged.
- No bundled game/demo content edits; the hard rule is documented in `AGENTS.md`, `AIHelper.md`,
  `documents/ai-context.md`, `skills/project-conventions/SKILL.md`, `README.md`, `CONTRIBUTING.md`,
  and `llms.txt`.
- Headless tests, status/docs links, full verify, sanitizers, determinism, install, formatting,
  and `git diff --check` are green.

**Exit sign-off:** Phase 15 is complete as of 2026-12-27 (EV-158): G-06 is delivered, no game/demo
content was edited, docs/status updated, and gates are green; Phase 8b was deferred at that close
(EV-157) and is active now (EV-170), `v1` remains current, platform breadth stays frozen
(EV-142), and no other gap is scheduled.

**Depends on:** Phase 10 player/packaging (`voyabon-player`, EV-123), Phase 14 runtime UI
(EV-154), Phase 12 card depth (EV-146), and the typed API/duel rules boundaries. No new
dependency or platform scope.

**Risks:** New persistence formats and campaign references need strict validation/bounds and
deterministic canonical bytes; match-save `state_checksum`/project fingerprint use FNV-1a 64
integrity checks (not authentication) and profiles carry no checksum; runtime UI must stay
presentation-only with no second mutation path. Profile/save files are player-local user data and
must never be written into project directories (data roots inside the project/package are
rejected); the bundled demo is human-owned content (hard rule).

---

## Phase 16 - G-22/Q-08 cross-architecture determinism proof (complete, EV-159; EV-165 hosted confirmation)

**Status:** Complete (EV-159 activation; EV-164 macOS temp-root test fix; EV-165 hosted
confirmation). Activated
by explicit user decision after the macOS arm64 hosted runner made a second architecture
available, triggering G-22 (recorded trigger-based in EV-156). Scope is the existing deterministic
manifest surface; no engine behavior, output format, dependency, or platform breadth changes.

**Goal:** prove that the deterministic CLI/MCP/GUI-smoke surface produces byte-identical outputs
across architectures (x86_64 vs arm64, little-endian) by comparing the existing macOS arm64
manifest with the Linux x86_64 (and Windows x64) manifests in hosted CI.

**Work items:**

- **P16.1 - Cross-architecture manifest gate (delivered locally EV-159; hosted-confirmed
  EV-165).** `.github/workflows/windows-engine.yml` adds a `macos-cross-os` job on `macos-26`
  (asserts `uname -m` is `arm64`, builds `voyabon-cli`, `voyabon-mcp-server`, `voyabon-gui` with
  the `macos-arm64-release` preset, verifies the macOS bundle GUI executable
  `Voyabon.app/Contents/MacOS/Voyabon`, runs `tests/cross_os_determinism.cmake` into
  `cross-os-macos.txt`, and uploads it). The existing `cross-os-determinism` job keeps
  `needs: [linux-cross-os, windows-full]` (Linux vs Windows); a new independent
  `cross-architecture-determinism` job needs `[linux-cross-os, macos-cross-os]` and compares
  Linux x86_64 vs macOS arm64 with `tests/compare_cross_os_manifests.cmake`. Keeping the jobs
  separate means a macOS runner outage does not skip the established Linux/Windows gate. Comments
  in the workflow and `tests/CMakeLists.txt` document the split comparison. EV-164 fixed the
  player/package tests' temp-root canonicalization so the hosted macOS arm64 full test gate
  passes again (the `/var` -> `/private/var` symlink mismatch exposed by EV-158's path
  canonicalization).

**Not in scope:** big-endian proof (no big-endian target available), live service transport
(excluded by EV-119), new platform breadth, new deterministic outputs, engine/rules/format
changes, and any other gap.

**Exit criteria (met in EV-165):**

- Hosted CI on `43bb3a3` ran `macos-cross-os` (job 161574476634) and
  `cross-architecture-determinism` (job 161577240151) green in run 52248647259, with the 47-output
  manifests identical (`CROSS-OS DETERMINISM PASS: 47 outputs identical` for Linux x86_64 vs
  macOS arm64); recorded in EV-165. The separate `macOS arm64` run 52248647422 is green after the
  EV-164 test fix.
- Cross-architecture identity is claimed for little-endian x86_64 vs arm64; big-endian remains
  untested. The existing `cross-os-determinism` Linux/Windows job remains independent and green.

**Exit sign-off:** Signed off in EV-165 (run 52248647259 at `43bb3a3`).

**Depends on:** Phase 9 P9.5 macOS arm64 runner (EV-110) and P9.8 cross-OS manifest gate
(EV-108/EV-119/EV-151). No new dependency.

**Risks:** arm64/macOS output could diverge from x86_64 Linux (signed `char`, library ordering,
formatting); if the hosted comparison fails, the diverging label must be diagnosed and fixed
without weakening determinism guarantees. Hosted macOS runner capacity can delay the
cross-architecture job (seen in EV-126), but the separate `cross-os-determinism` Linux/Windows
gate remains unaffected.

---

## Phase 17 - G-09 AI opponent depth (complete, EV-160/EV-161)

**Status:** Complete (EV-160 activation, EV-161 delivery). Activated by explicit user decision
selecting G-09 from the next-phase candidates after EV-156.

**Goal:** give CardForge a deterministic opponent with difficulty levels, personalities, and deck
archetypes without changing rules, state/checksums, replay/project/duel-config formats, or
bundled content.

**Work items:**

- **P17.1 - deterministic AI policy module (delivered EV-161).** `voyabon-duel`
  `ai.hpp/ai.cpp` and `chooseAiAction()`/`DuelRunOptions`: difficulty Easy/Normal/Hard (Normal
  default is byte-identical legacy greedy; Easy uses deterministic myopic mistakes; Hard is
  bounded 2-ply lookahead over the top 16 candidates plus one legacy-greedy opponent reply),
  personality Aggressive/Balanced/Defensive, and archetype Aggro/Midrange/Control with documented
  integer weights; strict JSON parse/serialize and structured errors. `chooseAction()` delegates
  to the default policy; `runDuel()` accepts optional per-seat policies; existing callers are
  unchanged.
- **P17.2 - player/GUI integration and settings (delivered EV-161).** Standalone player and GUI
  Play auto-play seat 1 (the AI opponent) through `chooseAiAction()` after start/continue/human
  actions and accept Playing input only on seat 0; `runOpponentAi()` in `voyabon-player-core` is
  bounded (4096 actions, `ai-action-limit`); the runtime Settings screen adds
  Difficulty/Personality/Archetype option rows
  (`PlayUiControl::{DifficultyOption, PersonalityOption, ArchetypeOption}`); the standalone player
  persists optional profile `settings.opponent_ai` (profile format 1, legacy bytes unchanged,
  validated on load, omitted at default); GUI Play is session-only; the GUI Play adapter
  auto-runs the AI in `applyDuelAction()`.
- **P17.3 - tests/docs (delivered EV-161).** Unit tests for policy JSON/validation, default
  equivalence with legacy action and `runDuel` output, personality/archetype choice differences,
  Easy tick/cheapest rules, Hard lookahead avoiding opponent lethal, and deterministic hard
  matches; player-core tests for profile persistence/validation and `runOpponentAi` determinism
  and bounds; runtime UI settings tests; GUI Play auto-AI test; docs `engine-design` §5.4h,
  status/AIHelper/known-issues/gap-register/roadmap/AIWorkflow; no `projects/` edits.

**Not in scope:** rule/state/checksum/replay/project/duel-config format changes; new dependencies;
new search algorithms beyond bounded lookahead; AI policy in `duel.json`/MCP/API schemas;
simulation/balance/CLI/MCP policy selection; GUI Play profile store; bundled content edits; other
gaps.

**Exit criteria:**

- `AiPolicy`/`chooseAiAction`/`DuelRunOptions` shipped with default byte-identical behavior and
  difficulty/personality/archetype behavior tests green.
- Seat-1 AI auto-play wired into `voyabon-player` and GUI Play; Settings controls and optional
  profile persistence tested; human-only seat input and bounded AI loop enforced.
- `./verify.sh` green (build, ctest, docs/CI links, status counts); no files under `projects/`
  changed; EV-160/EV-161 recorded; gap register/status/roadmap/AIHelper/engine-design/known-issues
  synced.

**Exit sign-off:** Complete (EV-161 local validation).

**Depends on:** Phase 12 interaction/board/expression model, Phase 13-15 Play/runtime UI and
profile store. No new dependency.

**Risks:** AI weight tuning could make policies behaviorally similar (tests pin specific choices);
Hard lookahead must stay bounded/deterministic (top 16 candidates, one reply); legacy callers must
stay byte-identical (default policy equivalence tests); profile compatibility is handled by the
optional omitted-at-default `opponent_ai` field.

---

## Phase 18 - G-08 meta formats (complete, EV-162/EV-163)

**Status:** Complete (EV-162 activation, EV-163 delivery). Activated by explicit user decision
selecting G-08 (meta formats: best-of-3, sideboard, draft/sealed, tournament rules) from the
in-scope unscheduled gaps after EV-156.

**Goal:** provide a deterministic, headless meta-format layer for CardForge (format/deck
legality, pre-game sideboard plans, best-of-N series, sealed/draft limited pools, limited deck
building, and ordered-pair round-robin tournaments) exposed through the typed API and CLI
without changing duel rules, state/checksums, replay/project/duel-config formats, dependencies,
or bundled content.

**Work items:**

- **P18.1 - format rules and sideboards (delivered EV-163).** `voyabon-duel`
  `formats.hpp/formats.cpp` adds `FormatRules` (canonical JSON + strict parser; min/max main
  deck, combined main+sideboard copy cap, sideboard size, swap cap, sorted banned cards),
  `validateDeckForFormat` structured errors in deterministic order, `SideboardSwap`/
  `SideboardPlan` strict JSON parsers, and `applySideboard` (order-preserving copy,
  insufficient/invalid/rules errors, never mutates registered decks).
- **P18.2 - best-of-N series (delivered EV-163).** `runSeries` with odd `bestOf` in `[1, 9]`,
  per-seat per-game sideboard plans validated up front, base-seed game 0 matching `runDuel`,
  deterministic derived seeds for later games (`series-game|...` SplitMix64 mix), early stop at
  majority, bounded draw handling (at most `bestOf` games; no majority = draw with seat -1), and
  per-game winner/reason/ticks/seed/checksum JSON. Best-of-1 without sideboards matches
  `runDuel` result/checksum.
- **P18.3 - sealed/draft and limited deck building (delivered EV-163).** Deterministic pack
  sheet/draw (`limited-pack|...` SplitMix64 shuffle, bounded seats/packs/cards/copies, sorted
  card ids), `generateSealedPools`, `runDraft` with simultaneous deterministic pick value
  (integer effect/cost/health/timing/alternative-cost score, smallest card id tie-break) and
  passing packs, and `buildLimitedDeck` (same ranking, target size, rules validation, sorted
  entries, no sideboard).
- **P18.4 - tournament rules and typed API/CLI/docs (delivered EV-163).** `runTournament`
  ordered-pair round-robin over `[2, 16]` distinct decks with per-pair deterministic seeds,
  match/game standings by match wins/game differential/game wins/deck id, champion, format
  validation; typed API read-only `format.*`/`meta.*` methods and service read/simulate handlers;
  CLI `format-check`, `series`, `sealed`, `draft`, `tournament` commands; tests in
  `duel_test.cpp`/`api_test.cpp`/`service_test.cpp` (plus EV-163 manual CLI smoke); docs
  `engine-design.md` §5.4i, status/roadmap/gap-register/known-issues/AIHelper/AIWorkflow/
  AGENTS/ai-context/llms/README/CONTRIBUTING; no `projects/` edits.

**Not in scope:** duel rule/state/checksum/replay/project/duel-config format changes; new
dependencies; `meta.json`/format project document or schema kind; player/GUI sideboard/series/
limited-format UI; new MCP tools for meta formats (the service manifest/dispatch exposes the API
methods as read/simulate handlers); persistence of format/tournament configuration; draft AI opponent behavior changes; bundled game/demo content edits; other gaps.

**Exit criteria:**

- Format rules/sideboards/series/sealed/draft/limited decks/tournament module implemented,
  deterministic integer-only behavior, structured errors, and unit tests green.
- Typed API methods + manifest entries and CLI commands wired, API test green, CLI smoke runs
  return deterministic JSON.
- `./verify.sh` green (build, ctest, docs/CI links, status counts); no files under `projects/`
  changed; EV-162/EV-163 recorded; gap register/status/roadmap/AIHelper/engine-design/
  known-issues synced.

**Exit sign-off:** Complete (EV-163 local validation).

**Depends on:** Phase 12 zones/sideboard loader, Phase 15 player/project infrastructure,
`voyabon-duel`/`voyabon-api`/CLI. No new dependency.

**Risks:** format bounds/defaults could accidentally reject legacy decks (defaults are
permissive and aligned with core upper bounds - max main/sideboard size, per-zone card quantity,
and swap total; default `maxCopiesPerCard` is `2 * kMaxDeckQuantity` and default
`maxSideboardSwaps` is `kMaxDeckSize`, with only `minMainDeck=0` looser than the loader's
non-empty main-deck rule; format validation is opt-in); series seed
derivation
must keep game 0 byte-identical to `runDuel` and draw handling bounded (tested); draft/sealed
pool generation must stay deterministic across platforms (integer SplitMix64/FNV-1a only, sorted
inputs); tournaments must stay bounded (max 16 decks, odd bestOf <= 9, per-game tick cap).
Limits: no interactive player/GUI sideboard-series or draft/sealed UI; no project-document
formats/tournament persistence; headless engine/API/CLI plus service read/simulate handlers only.

---

## Phase 19 - G-16 player tutorial/onboarding (complete, EV-166/EV-167)

**Status:** Complete (EV-166 activation, EV-167 delivery). Activated by explicit user decision
selecting G-16 (player tutorial/onboarding) from the in-scope prioritized unscheduled gaps after
EV-156.

**Goal:** deliver a deterministic, headless-testable first-match tutorial/onboarding flow in the
shared runtime UI used by GUI Play and `voyabon-player`, without editing bundled game/demo content
(`projects/`), adding dependencies, changing duel rules/state/checksums/replay/project/duel-config
formats, or creating a second mutation path.

**Work items:**

- **P19.1 - tutorial model, screens, and onboarding (delivered EV-167).** `voyabon-play-scene`
  adds `PlayUiScreen::Tutorial`, `PlayUiTutorial` (`page`, `completed`, `active`, `step`) and
  `PlayUiTutorialStep` (`None`/`PlayCard`/`OpponentTurn`/`Finish`), four deterministic
  lesson pages (`tutorialPageTitle`/`tutorialPageBody`), `tutorialCoachText`, practice/coach
  helpers (`beginPlayUiTutorialPractice`, `exitPlayUiTutorialPractice`,
  `finishPlayUiTutorialPractice`, `notePlayUiTutorialCardPlayed`, `notePlayUiTutorialEndTurn`,
  `notePlayUiTutorialHumanTurn`), controls (`OpenTutorial`, `TutorialNextPage`,
  `TutorialPrevPage`, `StartTutorialMatch`, `FinishTutorial`, `TutorialExit`) and effect
  `StartTutorialMatch`. `routePlayUiControl`/`routePlayUiKey` reject stale/wrong-screen controls,
  keep page paging bounded, mark onboarding complete on `FinishTutorial`, clear active practice
  on `TutorialExit`/`Menu`/`Escape` without completing it, and ignore tutorial start without a
  playable deck. MainMenu adds a Tutorial button, compact button spacing for the extra row, and a
  first-run onboarding hint while incomplete; the Tutorial screen renders paged lessons with
  Prev/Next, Done, Start Practice (disabled without playable decks), and Back; Playing renders a
  coach bar with step copy and an Exit control while practice is active (and still shows notices
  such as AI failures).
- **P19.2 - adapter integration and optional profile persistence (delivered EV-167).** GUI Play
  (`render_panels`, `viewport`) starts tutorial practice after restart + `beginPlayUiTutorialPractice`,
  advances coach steps from human PlayCard/EndTurn actions in `applyDuelAction`, returns to
  `Finish` after the human main phase resumes (stack-response priority stays `OpponentTurn`),
  shows a completion notice, and completes onboarding when the match ends (session-only in GUI
  Play).
  `voyabon-player` (`render2d_view`) starts tutorial practice from the Tutorial screen, skips
  autosave and match stats during tutorial practice, completes onboarding on match end (or via
  Done), keeps the tutorial active across R restarts, clears it on Menu/Escape/TutorialExit, and
  persists completion as optional `progression.tutorial_completed` (profile format 1; omitted at
  default false so legacy profile bytes stay unchanged; strict boolean validation; explicit false
  normalizes to omitted). `PlayerProfile`/`PlayerStore` loads/saves the field; `--smoke` and
  project documents remain untouched.
- **P19.3 - tests and docs (delivered EV-167).** `tests/play_scene_test.cpp` adds
  `RuntimeUi.TutorialScreenAndOnboardingFlow`,
  `RuntimeUi.TutorialPracticeCoachTransitionsAndExit`, and
  `RuntimeUi.TutorialCoachHidesDuringPickerAndLayoutsStayDisjoint` covering lesson copy/paging,
  menu hint/button changes, FinishTutorial/TutorialExit/Menu/NewMatch/Escape semantics, deckless
  guards, coach transitions, picker-overlay suppression, disjoint hit layout, deterministic
  rendering, and read-only duel checksums; `tests/player_test.cpp` adds
  `Player.ProfileTutorialCompletionDefaultsAndValidates` and extends profile store round-trip
  coverage; `tests/gui_shell_test.cpp` adds `PlayUiState.TutorialPracticeAdvancesCoachAndCompletes`;
  `tests/play_view_test.cpp` covers Tutorial/practice rendering and hit targets through
  `PlayView`; `tests/fuzz_test.cpp` seeds `tutorialCompleted` in the profile fuzz corpus; docs
  (`engine-design.md` §5.4j, `2d-renderer.md` §18, status, AIHelper, gap-register, known-issues,
  roadmap, AIWorkflow, README/AGENTS/ai-context/llms) synced; no `projects/` edits.

**Not in scope:** bundled game/demo content edits; new project documents/schema kinds or
`tutorial.json`; localization/custom lesson text; tutorial rewards or campaign integration; new
dependencies; duel/replay/project/duel-config format or checksum changes; new typed API/CLI/MCP
commands; keyboard focus/navigation beyond existing Escape/R; Phase 8b or other gaps.

**Exit criteria:**

- Tutorial screen paging, onboarding hint, Start Practice/FinishTutorial/TutorialExit/Menu/Escape
  routing, coach step transitions, and deckless guards behave deterministically in the headless
  model/toolkit; rendering stays byte-deterministic for identical UI state and never mutates duel
  state or project documents.
- GUI Play and `voyabon-player` wire tutorial practice through the existing rules API only;
  tutorial practice skips autosave/match stats; player profile persists optional
  `progression.tutorial_completed` with omitted default preserving legacy bytes.
- Tests green (`./verify.sh`), docs/status/gap-register/roadmap/AIHelper/engine-design synced;
  no files under `projects/` changed; EV-166/EV-167 recorded.

**Exit sign-off:** Complete (EV-167 local validation).

**Depends on:** Phase 14 runtime UI toolkit/screens, Phase 15 player profile store, Phase 17
seat-1 AI opponent. No new dependency.

**Risks/limits:** onboarding copy is generic (no hard-coded card/deck ids and no per-project
tutorial authoring); tutorial practice uses the player's selected decks and ordinary AI policy;
GUI Play completion is session-only (no profile store); runtime controls remain mouse/touch-only
and lesson text is English-only; tutorial practice never autosaves or changes match stats.

---

## Phase 20 - G-24 asset storage: Git LFS migration (complete, EV-168/EV-169)

**Status:** Complete (EV-168 activation, EV-169 delivery). Activated by explicit user decision
selecting G-24 (Git LFS asset storage migration) from the post-Phase-19 advisory options after
EV-156 decided to adopt Git LFS.

**Goal:** track binary media assets (images/audio/fonts) in Git LFS with forward-only conversion
of the current tracked PNG assets, CI and contributor fetch support, and a portable pointer/rule
gate, without rewriting published history, touching bundled game/demo content, or adding a
runtime dependency.

**Work items:**

- **P20.1 - attributes and forward migration (delivered EV-169).** `.gitattributes` adds
  `filter=lfs diff=lfs merge=lfs -text` rules for binary media extensions (`png`, `jpg`, `jpeg`,
  `gif`, `webp`, `bmp`, `tga`, `psd`, audio `wav`/`ogg`/`mp3`/`flac`, fonts `ttf`/`otf`/`woff`/
  `woff2`). Git LFS 2.12+ is required for this SHA-256 repository (locally verified with 3.8.1); run
  `git lfs install` once per machine or `git lfs install --local` per clone. The nine tracked PNGs (`documents/images/*.png` and
  `packaging/linux/org.voyabon.Voyabon.png`) are converted to LFS pointer entries in the index
  with `git add --renormalize` and their objects stored under `.git/lfs/objects`; working-tree
  files stay real images via the smudge filter. The conversion is forward-only: no history
  rewrite/force-push, and historical binary blobs remain in Git history. Compiled render2d shader
  artifacts (`src/render2d/shaders/compiled/**`) intentionally stay in plain Git: they are tiny,
  generated, hash-pinned build inputs that must check out byte-for-byte without Git LFS (and in
  source archives/tarballs). SVG stays plain text. No content-addressed store.
- **P20.2 - CI and portable gate (delivered EV-169).** Every workflow checkout step runs
  `git lfs version`, `git lfs install --local`, and `git lfs pull` after the plain clone/checkout
  (Ubuntu, macOS, and Windows jobs). New `cmake/verify-lfs.cmake` parses `.gitattributes`
  (comments/order-insensitive, strict media allowlist, rejects filter overrides/nested
  `.gitattributes`), requires the compiled-shader `-text` rule, rejects LFS pointer files across
  root/source directories (excluding build/VCS output) and compiled shader artifacts, and checks
  all nine required assets exist; it runs without git/git-lfs inside containers built from a
  fetched checkout (Git source archives with unresolved pointer files fail by design) as ctest
  test `voyabon-lfs-assets` (ctest 70 -> 71; GoogleTest unchanged 818).
- **P20.3 - docs and status (delivered EV-169).** Contributor/README/platform docs state the
  Git LFS 2.12+ requirement (`git lfs install` once per machine or `--local` per clone, then
  `git lfs pull`) and the shader-artifact exclusion;
  `engine-design.md` §10.3, `known-issues.md`, `gap-register.md`, `roadmap.md`, `AIWorkflow.md`
  (EV-168/EV-169), `status.json`/`status.md`, `AIHelper.md`, `AGENTS.md`, `llms.txt`, and
  `ai-context.md` are synced; no files under `projects/` were edited.

**Not in scope:** rewriting Git history or force-pushing; deleting/GCing historical binary blobs;
content-addressed asset store; moving compiled shader artifacts to LFS; new runtime library
dependencies or license bundle changes; changing project asset paths/formats or the typed API;
bundled game/demo content edits; Phase 8b or other gaps.

**Exit criteria:**

- `.gitattributes` carries the Git LFS rules for images/audio/fonts while compiled shader
  artifacts remain plain Git; the nine current tracked PNGs are LFS pointer entries with real
  working-tree content after smudge.
- CI checkouts fetch LFS objects; `cmake/verify-lfs.cmake`/ctest `voyabon-lfs-assets` pass
  locally and in a `.git`-less source copy (no git/git-lfs required; source archives with
  unresolved pointer files fail by design), and fail on pointer files or missing/overridden rules.
- Contributor/platform docs describe the Git LFS prerequisite; status/gap-register/roadmap/
  known-issues/AIHelper/AIWorkflow synced; `./verify.sh` green; no `projects/` changes; no
  published history rewritten.

**Exit sign-off:** Complete (EV-169 local validation incl. `.git`-less source-copy check;
container gates and hosted CI were not rerun for this local change).

**Depends on:** Git LFS 2.12+ contributor/CI tool (SHA-256 repository support; verified locally
with 3.8.1; no linked runtime dependency). EV-156 G-24 policy decision; `.gitattributes` already
carried the shader `-text` rule.

**Risks/limits:** existing repository history was not rewritten, so old binary blobs remain in
Git history (~265 KB); clones without `git lfs install`/`git lfs pull` see pointer files and fail
`voyabon-lfs-assets` with instructions; GitHub source archives/zip downloads and `git archive`
return LFS pointers for tracked media (not usable without LFS fetch); fork PRs adding new LFS
objects may need an LFS fetch from the head repository (not validated against a fork PR); Git LFS
hosting quota/bandwidth applies to the public GitHub repo; compiled shader artifacts stay outside
LFS by design.

---

## Gap register (EV-156 decisions recorded, updated by EV-157/EV-158/EV-159/EV-160/EV-161/EV-162/EV-163/EV-165/EV-166/EV-167/EV-168/EV-169/EV-170/EV-171/EV-172/EV-173; G-22 delivered in Phase 16; G-09 delivered in Phase 17; G-08 delivered in Phase 18; G-16 delivered in Phase 19; G-24 delivered in Phase 20; Phase 8b active with G-10/G-11; no other gap work active or scheduled; G-02/G-03/G-04 delivered in Phase 12; G-05 delivered in Phases 13-14; G-06 delivered in Phase 15; do not start new gaps)

[`gap-register.md`](gap-register.md) records gaps that are **not** planned as implementation work
by this roadmap: multiplayer/cross-play, localization, remaining in-scope unscheduled gaps,
plugin/store ecosystem, accessibility, consented dataset pipelines, and related polish (G-06
save/load/player profile/meta progression was delivered in Phase 15, EV-157/EV-158; G-09 AI
opponent depth was delivered in Phase 17, EV-160/EV-161; G-08 meta formats was delivered in
Phase 18, EV-162/EV-163; G-16 player tutorial/onboarding was delivered in Phase 19, EV-166/EV-167;
G-24 Git LFS asset storage migration was delivered in Phase 20, EV-168/EV-169). The card-depth gaps G-02 (card interaction model), G-03 (board/card entities, targeting,
zones), and G-04 (card expressiveness) were accepted by EV-142 into the bounded Phase 12 above;
EV-153 accepted the bounded G-05 play-interaction slice (mode/target pickers and selectable
board entity cards) into Phase 13 and EV-154 accepted the remaining G-05 runtime UI
(menus/HUD/settings/deck select with a custom runtime UI toolkit) into Phase 14, EV-157/EV-158
activated and delivered G-06 into Phase 15, EV-160/EV-161 activated and delivered G-09 (AI
opponent depth: deterministic difficulty/personality/archetype policies and player/GUI settings)
into Phase 17, EV-162/EV-163 activated and delivered G-08 (meta formats: format rules,
sideboards, best-of-N series, sealed/draft pools, ordered-pair tournaments) into Phase 18,
EV-166/EV-167 activated and delivered G-16 into Phase 19, and EV-168/EV-169 activated and
delivered G-24 (Git LFS asset storage migration) into Phase 20.
EV-156 answered all remaining product decisions:
Phase 8b (including G-10/G-11) was scheduled for the 1.1 release; G-08 meta formats was
delivered in Phase 18 (EV-162/EV-163); G-16 tutorial/onboarding was prioritized and is delivered
in Phase 19 (EV-166/EV-167); G-20 opt-in telemetry and opt-in crash reporting and G-21 web
export are in scope but unscheduled; G-09 was a next-phase candidate and is delivered in
Phase 17 (EV-160/EV-161); G-07 localization is deferred with localization planned on activation;
G-24 adopted Git LFS and is delivered in Phase 20 (EV-168/EV-169); G-13 is deferred;
G-01/G-12/G-15/G-18 are out of scope for now;
G-14/G-17/G-19/G-25 are deferred/unscheduled; G-23 is trigger-based; G-22's trigger appeared
with the macOS arm64 runner and EV-159 activated it as bounded Phase 16, hosted-confirmed in
EV-165 (47 outputs identical Linux x86_64 vs macOS arm64; big-endian untested). EV-157 deferred
Phase 8b (including G-10/G-11) beyond the 1.1 schedule until all scheduled gaps are done; EV-170
activated Phase 8b (including G-10/G-11); `v1` remains the current line. Only Phase 8b is active,
and no other gap work is scheduled.

**Only Phase 8b is active; nothing else is scheduled.** Phase 7, Phase 9, Phase 10, Phase 11
(EV-147), Phase 12 (EV-146), Phase 13 (EV-153), Phase 14 (EV-154), Phase 15 (EV-157/EV-158), bounded
Phase 16 (G-22/Q-08 cross-architecture determinism, EV-159; EV-165 hosted confirmation), Phase 17
(EV-160/EV-161), Phase 18 (EV-162/EV-163), Phase 19 (EV-166/EV-167), and Phase 20 (G-24 Git LFS
asset storage migration, EV-168/EV-169) are complete; Phase 8a is delivered locally with hosted
Windows DXBC/macOS MSL shader smoke confirmed (EV-151), Windows D3D12 hardware-GPU renderer
validation recorded (EV-152), and interactive GUI/player hardware validation recorded on Windows
D3D12 hardware (EV-155; Linux hardware Vulkan validation pending); Phase 8b (runtime, scene,
authoring, including G-10/G-11) is active (EV-170; milestones M8b.0-M8b.5; M8b.0 complete
EV-172, M8b.1 complete EV-173, M8b.2-M8b.5 not started). Platform breadth is frozen (EV-142) except web export (G-21)
in scope (EV-156;
unscheduled, console deferred). Current phase state, counts, and deferred checks live in
[`status.md`](status.md). The register is a decision aid, not scope: it must not delay the card
product or expand Phase 8b beyond its fixed exit criteria. Starting any additional in-scope or
candidate gap requires a user decision, an `EV` entry, a new phase with exit criteria, and a
roadmap update.

The Phase 8a/8b, Phase 9, Phase 10, Phase 11, Phase 12, Phase 13, Phase 14, and Phase 15 work
items above are unchanged by this register, except the EV-142 activation of G-02/G-03/G-04 into
Phase 12, the EV-153 bounded G-05 play-interaction slice into Phase 13, the EV-154 bounded G-05
runtime UI into Phase 14, the EV-157/EV-158 activation and delivery of G-06 into Phase 15, the
EV-159 activation and EV-164/EV-165 hosted confirmation of G-22 into Phase 16, the
EV-160/EV-161 activation and delivery of G-09 into Phase 17, the EV-162/EV-163 activation and
delivery of G-08 into Phase 18, the EV-166/EV-167 activation and delivery of G-16 into
Phase 19, the EV-168/EV-169 activation and delivery of G-24 into Phase 20, and the EV-170
activation of Phase 8b (including G-10/G-11).
The register does not add audio, animation, scene authoring, localization, networking, store
distribution, or web support to the existing phases.

The activation questions are all answered: multiplayer (EV-156: out of scope for now), duel vs
full TCG (EV-142 chose bounded playable card depth; EV-156 kept G-08 in scope; EV-162/EV-163
delivered it in Phase 18 and G-14 remains deferred), shipping (EV-156: web export only in scope, console/stores deferred), game UI
strategy (EV-154 chose a custom runtime UI toolkit for game content in `voyabon-play-scene`/
`voyabon-render2d`, shared by GUI Play and the player; ImGui remains the editor UI), privacy /
telemetry (EV-156: opt-in telemetry and opt-in crash reporting in scope), extension model
(EV-156: skills/MCP/code mode and the typed API only; plugin API/mod marketplace out of scope for
now), and asset storage (EV-156: adopt Git LFS; delivered in Phase 20, EV-168/EV-169).

---

## Dependencies and constraints

- New dependencies must be pinned by URL and SHA256 `URL_HASH`; update
  `THIRD_PARTY_NOTICES.md` and `LICENSES/` in the same commit.
- Dear ImGui docking branch `5635ee04` is already pinned; bump only with a commit + hash. The pinned
  commit contains the SDL_GPU3 backend (`ImGui_ImplSDLGPU3_Init`/`NewFrame`/`PrepareDrawData`/
  `RenderDrawData`) and `ImGui_ImplSDL3_InitForSDLGPU`; `ImTextureID` is `SDL_GPUTexture*` since
  1.92.2, so Phase 8a does not require an ImGui bump.
- SDL 3.4.22 is the current stable and is already pinned; the first Phase 8a backend uses SDL_GPU.
  SDL 3.6 is not released; do not chase it for Phase 8a. SDL_GPU still has no WebGPU backend;
  web export (G-21) is in scope (EV-156) but unscheduled, and a web backend decision is still
  required before web work starts.
- `SDL_shadercross` (Zlib) is pinned to commit `2397ead4` and generated the committed M8.2
  SPIR-V/DXBC/DXIL/MSL shader artifacts offline; it is a build-time-only tool, not linked at
  runtime, and its notice/license live in `THIRD_PARTY_NOTICES.md` and `LICENSES/`.
- Phase 6 added **libsodium 1.0.22** (ISC) for XChaCha20-Poly1305 secretstream, Argon2id, and
  memory/zeroization helpers; it is pinned by URL + SHA256 and built by a private autotools
  `ExternalProject` (EV-79). Licenses/notices were updated in the same change.
- Phase 9 (EV-97) requires CMake >=3.24 (4.5.x compatibility is a Phase 9 gate;
  `nlohmann/json` 3.11.3's old `cmake_minimum_required` needs a compatibility bypass or dependency
  update), explicit `Threads::Threads` linkage, and an internal `voyabon-platform` library. Windows
  uses the pinned libsodium 1.0.22 prebuilt MSVC archive (`/MT`, `SODIUM_STATIC`) or the MinGW
  archive; Linux/macOS keep the autotools build. CI uses GitHub Actions public-repo standard runners
  (`windows-2025`, `macos-26`, `ubuntu-24.04/26.04`) plus steamrt4/manylinux container jobs; larger
  runners and private-repository minutes are excluded.
- SteamOS builds use the pinned `registry.gitlab.steamos.cloud/steamrt/steamrt4/sdk` container and
  target Steam Linux Runtime 4.0; Linux release builds use manylinux_2_28 (glibc 2.28). The macOS
  target is arm64/macOS 14+ with Xcode 27 and ad-hoc signing until notarization is available.
- P5.6 code mode uses QuickJS-ng v0.18.0 (MIT, pinned URL + SHA256) behind a `CodeRuntime`
  interface. The runtime is capability-bound with no ambient filesystem/network/std/os modules.
  QuickJS-in-WASM under Wasmtime or a Deno subprocess remains the hardening path and requires its
  own pin/license/eval entry if adopted.
- `AGENTS.md` and `llms.txt` are documentation-only agent context files; they add no runtime
  dependency.
- `stb_image`/`stb_image_write` are pinned for Phase 3 asset probing/thumbnails; `stb_truetype`
  is reserved for card-template font rendering and is not yet added.
- The card JSON format stays backward compatible; sealed projects are opt-in. `visual` is
  optional so existing cards and ETags are unchanged.
- No phase may weaken determinism, headless testing, the typed API mutation path, or the existing
  MCP/service trust boundaries. Phase 8a must keep the renderer presentation-only.

## Risks and open decisions

| Risk / decision | Why it matters | Status |
|---|---|---|
| Card art binaries in Git | Assets are not diff-friendly and may grow. | Phase 3 foundation stored binaries unchanged in Git (EV-61); policy decided EV-156: adopt Git LFS for binary assets (content-addressed store not chosen); delivered in Phase 20 (EV-168/EV-169): `.gitattributes` LFS rules for images/audio/fonts, nine current PNGs converted forward-only (no history rewrite), CI LFS fetch + `voyabon-lfs-assets` gate; compiled render2d shader artifacts stay plain Git by design |
| Role permissions in a local app | UI gating is not security. | Enforce at the API service from Phase 5 |
| MCP 2026-07-28 migration uplift | The stateless protocol removes the handshake/session shape; hand-rolled servers need real work. | Addressed in P5.3: legacy stdio kept; modern local HTTP is a separate protocol path behind the service; no in-place rewrite |
| External remote MCP auth | OAuth 2.1/CIMD/PRM is a large surface, and deployed clients still mix DCR/CIMD. | Defer to P5.7; local loopback token mapping is explicitly non-OAuth; add external auth only with its own threat model |
| Code-mode escape | The interpreter is not a sandbox; the exposed functions are the boundary. | Delivered P5.6 (EV-77): capability-bound QuickJS-ng, no ambient FS/network/process/std/os/timers, scopes inside every host function, caps/audit, approval for writes; harden with WASM/Wasmtime or Deno if the threat model grows |
| AI context rot / eval gap | More docs/tools can reduce accuracy; unmeasured tools regress silently. | Progressive disclosure, fewer workflow tools, held-out evals, transcript review, token/turn budgets |
| Key isolation on WSL | Same-user access defeats encryption; WSL has no TPM/Secret Service here. | Passphrase + service-held key default; optional keyring/TPM; separate service user/container guidance and the metadata policy are documented ([`service-security.md`](service-security.md) sections 13-14, EV-88); same-UID limits remain |
| Vault crypto misuse | Nonce reuse/long-lived plain GCM keys and poor recovery can lose data. | XChaCha20-Poly1305/XAES, per-object DEKs, Argon2id, AAD, recovery codes, KATs/tamper tests |
| 2D scope creep | The card product must ship first. | Phase 8a is delivered locally (EV-95 activation; M8.0/M8.1, M8.2 Sections A-F, EV-129..EV-132; M8.3 editor integration, EV-133; M8.4 paper tier, EV-134; first M8.5 mobile slice, EV-135; Android native build + debug APK compile, EV-138; Phase 10 complete, EV-127; remaining M8.5 on-device/iOS validation deferred by EV-139); Phase 8b (including G-10/G-11) is active (EV-170; M8b.0 complete EV-172, M8b.1 complete EV-173, M8b.2-M8b.5 not started) with fixed exit criteria and milestones M8b.0-M8b.5; further 2D scope needs a new EV |
| 1.0 deploy gap | AI can design, make, test, and compile project content, but the Play view is editor-only and no player/export path produces a runnable game. | Phase 10 (EV-111): `voyabon-player` and deterministic `build/<project>/` packaging delivered (EV-123), `voyabon init` and a recorded real-agent design -> deploy run delivered (EV-125); Phase 10 is complete (EV-127) with the tagged v1.0.0 release, release notes/quick start/screenshot/root release docs, and full local verification |
| Documentation/onboarding gap | The README was long, had no visual proof, and mixed phase history with onboarding; screenshots taken before the renderer would be stale. | Closed by Phase 11 (EV-147): README rewrite with real renderer-era workspace/Paper2D screenshots, quick start, features, docs map, architecture, build/test/install, platform and branch/release policy, limits, and contributing/security/license; choose-your-path router; canonical status source and check (`status.json` -> `status.md`, AUD-P2-04 fixed) |
| Unplanned gap scope creep | The register lists large, high-demand gaps; implementing them all would delay the card product and Phase 11. | `gap-register.md` records EV-156 decisions with EV-157/EV-158/EV-159/EV-160/EV-161/EV-162/EV-163/EV-165/EV-166/EV-167/EV-168/EV-169/EV-170/EV-171/EV-172/EV-173 updates; G-22 is delivered in bounded Phase 16 (EV-159; EV-165 hosted confirmation), G-16 is delivered in bounded Phase 19 (EV-166/EV-167), and Phase 8b (including G-10/G-11) is active by EV-170; no other gap work is active or scheduled; G-02/G-03/G-04 were accepted into the bounded Phase 12 by EV-142, the bounded G-05 play-interaction slice into Phase 13 P13.1 by EV-153, the bounded remaining G-05 runtime UI into Phase 14 by EV-154, G-06 into Phase 15 by EV-157/EV-158, G-09 into Phase 17 by EV-160/EV-161, G-08 into Phase 18 by EV-162/EV-163, G-16 into Phase 19 by EV-166/EV-167, and G-24 into Phase 20 by EV-168/EV-169; starting any other in-scope/candidate gap needs a new roadmap phase, exit criteria, and EV entry |
| Runtime UI toolkit vs editor UI | A custom runtime widget layer could be mistaken for replacing ImGui or become a second mutation path. | EV-154 bounds it to game-content UI in `voyabon-play-scene`/`voyabon-render2d` (SDL-free, presentation-only, deterministic hits) shared by GUI Play and the player; EV-158 adds profile/campaign/collection/Continue/locked-deck screens in the same model; EV-167 adds Tutorial/onboarding screen, first-run hint, guided practice coach, and optional profile tutorial completion; ImGui remains the editor UI; every play/match start still routes through `duel::applyAction`/`duel::createDuel`; player settings/decks/tutorial completion persist through the player profile, GUI Play stays profile-less |
| Playable card-depth scope creep | G-02/G-03/G-04 are large (L/XL) and could displace Phase 11 or pull in multiplayer/formats/runtime UI. | Phase 12 is bounded to the CardForge showcase and those three gaps in incremental slices (EV-142); EV-156 kept G-08 in scope and EV-162/EV-163 delivered bounded Phase 18 meta formats, G-14 remains deferred, and G-01/G-15 are out of scope for now; Phase 8b (including G-10/G-11) is active (EV-170; M8b.0 complete EV-172, M8b.1 complete EV-173, M8b.2-M8b.5 not started) |
| SDL_GPU Android coverage | Vulkan is broad on modern devices but feature profiles and low-end drivers vary. | >85% active Vulkan, 81.5% VP2025, >50% new Unity games; M8.5 (EV-135) stays SDL_GPU-only with no GLES3/bgfx fallback; revisit only with measured coverage and an explicit EV |
| ImGui/SDL_GPU migration | The migration touches all editor rendering and texture handling. | M8.0 spike delivered (WSL software Vulkan); M8.3 migration delivered locally (EV-133: shared SDL_GPU device, GPU asset textures, PlayView ImGui image, direct-swapchain player); hosted builds/shader smoke confirmed (EV-151); Windows D3D12 hardware renderer smoke/swapchain/benchmark recorded (EV-152), interactive GUI/player hardware validation recorded on Windows D3D12 hardware (EV-155) |
| Shader toolchain | SPIR-V (Vulkan), DXBC/DXIL (D3D12), and MSL/METALLIB (Metal) must be produced reliably; ImGui's SDL_GPU3 backend uses DXBC on D3D12. | SDL_shadercross (Zlib) pinned with committed offline artifacts/hashes/licenses (EV-130); EV-132 adds `--expect-format` Windows DXBC/macOS MSL smoke steps in hosted CI (confirmed green in hosted run 51924710136/51924710118 at `39fa580`, EV-151) |
| Windows service/vault port | The service/vault are the largest POSIX surface (UDS, `flock`, `0600`/`0700`, `O_NOFOLLOW`, `/dev/urandom`, core dumps). | Phase 9 P9.2: AF_UNIX/TCP, ACLs, `LockFileEx`, `MoveFileEx`, reparse-point-safe containment; documented same-user limits |
| Windows path/ACL semantics | NTFS is case-insensitive and supports junctions/8.3 names; `0600`/`0700` do not map to ACLs. | Final-path, case-insensitive containment; explicit owner-only DACLs; traversal/reparse tests |
| macOS signing/notarization | Gatekeeper blocks unsigned apps; notarization needs an Apple Developer account. | Ad-hoc signing now; notarization is a recorded follow-up, not a Phase 9 exit blocker |
| SteamOS immutable root | `/usr` is read-only and updates are atomic; system package installs do not persist. | Editor via Flatpak/Steam; builds in steamrt4/Distrobox; no host-library linking |
| SteamOS/Googlebook hardware validation | No local SteamOS/Googlebook hardware or VM is available; support claims must not outrun verification. | P9.4 container and P9.7 Debian 12 proxy gates are green; SteamOS Deck/Machine display and actual Googlebook OS Terminal VM/device/windowed-GUI validation are deferred as best-effort external checks (EV-122) and are not claimed verified |
| Cross-OS determinism | LLP64 (`long`), CRLF text mode, UTF-8 paths, and locale parsing can silently change output. | Fix in P9.0; same-arch checksum gate hosted-green (EV-151); cross-architecture manifest comparison hosted-green (Phase 16/EV-159; EV-165: 47 outputs identical Linux x86_64 vs macOS arm64); big-endian remains untested |
| Hosted CI policy | EV-27 accepted local-only CI; cross-OS support needs repeatable builds. | EV-97 allows free public-repo GitHub Actions standard runners; record the change and keep the local gate authoritative |
| 2D mobile fill rate | Overdraw and extra passes dominate 2D mobile cost. | Low-res target, batching, no HDR/MSAA by default, quality tiers; profile on device |

## How phase completion is tracked

When a phase is done:

1. Remove the completed phase from the active plan (a short exit-criteria record may remain).
2. Record the decisions/verification in `AIWorkflow.md`.
3. Update `AIHelper.md`, `engine-design.md`, `known-issues.md`, and (for platform work)
   `platforms.md` plus its support matrix.
4. Run the phase's gate (for Phase 9, each target's build/test/package gate; for Phase 10, the
   player/package, real-agent acceptance, and release gates) and commit.
