# Voyabon Roadmap

Forward-looking plan only. Completed work is recorded in
[`AIWorkflow.md`](AIWorkflow.md); the verified current state and defects live in
[`known-issues.md`](known-issues.md). When a phase is completed, remove it from this file and
update `AIHelper.md` and the relevant design docs.

- **Vision source of truth:** [`blueprint.md`](blueprint.md)
- **Last updated:** 2026-12-07 (2026 research review, EV-70/EV-71/EV-72)
- **Starting point:** v1.0.0 is shipped; Phases 1-4 are complete: typed API/document foundation,
  dockable role-workspace editor shell, asset pipeline/Art browser, card visual templates, and the
  Design/balance workspace (deck analysis, reports, dashboard, matchup matrix, replay viewer).
  Phase 5 P5.1/P5.2 is complete: authenticated local service, scoped tokens, audit, and the
  persistent approval queue with structured diffs. The 2026 research review re-baselined the
  remaining Phase 5 slices: MCP is now dual-era (legacy stdio plus a local modern `2026-07-28`
  surface), the Code workspace starts with external-editor + LSP, AI Ops adopts Agent Skills and a
  teaching/context layer, and code mode is server-side with a capability-bound runtime. Phase 6 now
  has an explicit vault key hierarchy/cipher plan; Phase 8 has a detailed deferred renderer plan.
- **Product direction:** card-game engine first. A general 2D engine is deferred to Phase 8; it is
  preserved, not cancelled, and its renderer foundation is now planned in detail in
  [`2d-renderer.md`](2d-renderer.md). It is not activated.
- **Current phase:** Phase 5 - MCP adapter modernization (P5.3), then Code workspace/LSP (P5.4),
  AI Ops/Skills (P5.5), and code mode (P5.6).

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

Not in scope for this roadmap: product networking, real-time collaborative editing, hosted CI, 3D,
and a full general-purpose 2D engine before Phase 8. Local MCP transports and the opt-in loopback
service are in scope; internet-facing remote MCP is a deferred decision (P5.7).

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

---

## Phase 5 - Code workspace, AI Ops, and permissions

**Status:** P5.1/P5.2 complete (EV-67/EV-69). P5.3-P5.6 remain; P5.7 is a deferred follow-on.

**Goal:** make coding and AI collaboration a first-class, auditable workflow, and teach agents the
project through the API/MCP instead of fine-tuning a model.

**Research baseline (2026-12-07, EV-70/EV-71):** the current MCP revision is `2026-07-28` (stateless
core, `server/discover`, per-request `_meta`, `resultType`, header-routed Streamable HTTP, resources
and prompts). Agents need progressive disclosure and workflow tools, not a one-to-one REST wrapper;
code mode reduces context but is not a sandbox; and architecture/design knowledge is best delivered
through resources, prompts, skills, diagnostics, and evals. See
[`ai-context.md`](ai-context.md) and [`mcp-conformance.md`](mcp-conformance.md).

### P5.3 - MCP adapter modernization (local, dual-era)

- Keep the existing `2025-06-18` stdio server and its sixteen tools for compatibility.
- Add a modern `2026-07-28` path over loopback Streamable HTTP: `server/discover`, per-request
  `_meta` (`protocolVersion`, `clientInfo`, `clientCapabilities`), required `resultType`,
  `MCP-Protocol-Version`/`Mcp-Method`/`Mcp-Name` headers, JSON or request-scoped SSE, `Origin`
  validation, and loopback bind.
- Add `resources` and `prompts` capabilities for the teaching surface: `voyabon://manifest`, schema,
  docs, examples, project objects, skills, reports; prompts for author-card, tune-deck,
  debug-replay, review-change, explain-architecture, onboard-contributor.
- Map `Authorization: Bearer` to the existing per-project token scopes. This is an
  implementation-specific local auth extension, not a claim of OAuth conformance. Use
  `server/discover` to advertise supported versions and capabilities.
- Deterministic `tools/list` ordering; caching hints (`ttlMs`, `cacheScope`); structured output
  where useful. No one-to-one REST wrappers; add workflow tools only when an eval shows a gain.
- External remote MCP (internet-facing) is **P5.7, deferred**; it requires OAuth 2.1, Protected
  Resource Metadata, audience validation, CIMD, and TLS.

**Exit:** legacy stdio clients still work; a modern local client can discover and call tools; no
scope/approval regression; resources/prompts are read-only and scoped.

### P5.4 - Code workspace

- External-editor integration first; project tree, DSL diagnostics, schema/API explorer, simulation
  controls, logs, and test/gate shortcuts in the workspace.
- Ship `voyabon lsp` over stdio for `.dsl` diagnostics, hover, and completion; reuse the existing
  structured compiler errors and file/line positions.
- Optional embedded editor or webview is deferred until real demand appears.
- The workspace is a client of the typed API; no second mutation path.

**Exit:** a coder can open a project, edit DSL, see diagnostics in their editor and the GUI, inspect
schema/API, and run check/simulation/gates without leaving the workflow.

### P5.5 - AI Ops and Skills

- AI Ops is a control plane over sessions/clients, token scopes, audit, approvals, diffs, skills,
  and code-mode session status; it does not execute agent code in the UI process.
- Adopt the open Agent Skills standard: `skills/<name>/SKILL.md` with metadata, body, references,
  and optional deterministic scripts. Ship card-design, deck-tuning, replay-debugging,
  project-conventions, and architecture-review skills.
- Expose skills via MCP resources (`voyabon://skills/...`) and a `list_skills`/`get_skill` workflow
  tool until a standard skills extension exists. `allowed-tools` is a hint; scopes/approvals enforce.
- Add the teaching/eval harness: held-out tasks, transcript review, tool-selection/schema-validity/
  check-pass/token/turn metrics, and regression runs on tool/skill changes.

**Exit:** agents can discover and use skills/docs/schema; the eval suite runs; no skill/resource can
bypass the service or approvals.

### P5.6 - Code mode (prototype)

- Generate a typed SDK/client from `describe()`; expose server-side `search` (manifest/docs) and
  `execute` (scoped script) tools.
- Put a `CodeRuntime` boundary behind the tools. First prototype: capability-bound QuickJS with no
  ambient filesystem/network; hardening path: QuickJS-in-WASM under Wasmtime or a Deno subprocess.
  The runtime is not the security boundary; every host function is scoped, capped, and audited.
- Writes still go through scopes and the approval queue; output/time/memory/nested-call caps; no
  secrets in the interpreter.
- Code mode is optional over the same typed API; it does not replace MCP or create a second
  mutation path.

**Exit:** a scoped script can query the manifest, call a small set of API operations, and return a
filtered result; the same operations are denied without scope; limits and audit are tested.

### P5.7 - External remote MCP (deferred)

- Internet-facing MCP requires OAuth 2.1 as a resource server: Protected Resource Metadata,
  authorization-server discovery, PKCE, resource/audience validation, `iss` validation, and CIMD
  (DCR fallback only where needed). Add TLS, `Origin` validation, and explicit scopes per tool.
- Track client/IdP adoption; CIMD is preferred but DCR remains common in deployed servers. This is
  not part of the Phase 5 exit and should not be claimed until implemented and tested.

### Cross-cutting quality items

- Per-tick simulation state checksums and a replay divergence report (first divergent tick, both
  states, input window, build/rules version).
- Per-document undo/redo and compound commands; agent writes become reviewable change sets with
  preconditions, diffs, and rollback.
- Asset/template duplicate-ID detection, move/rename tests, and a project-wide ID index.
- Balance reports gain confidence intervals, sample-size warnings, and one-card sensitivity.
- Document the effect queue/ordering contract before triggered/continuous effects; keep the closed
  DSL and add effect kinds explicitly instead of an unrestricted scripting runtime.

**Exit criteria (Phase 5):**

- Coders can edit DSL, read diagnostics, inspect schema/API, and run checks in the editor/LSP.
- AI agents use scoped API/MCP access; every write is auditable and approvable.
- Modern local MCP works alongside the legacy stdio path; permissions are enforced by the service.
- Skills/resources/prompts teach the project without a fine-tuned model; evals cover the surface.
- Code-mode prototype is scoped, capped, and unable to bypass the service.
- MCP remains compatible and bounded; one typed API mutation path remains.

**Depends on:** completed typed API/editor shell; Phase 3/4 workspaces.

---

## Phase 6 - Secure object store and sealed projects

**Goal:** deliver the API-mediated object store for future 2D objects and opt-in sealed card
projects.

**Cryptography baseline (2026-12-07, EV-72):** envelope encryption with a master key, a per-project
KEK, and per-object DEKs; **XChaCha20-Poly1305** streaming encryption via libsodium
(`crypto_secretstream_xchacha20poly1305`) by default, or **XAES-256-GCM** if AES is required. Plain
AES-256-GCM with random 96-bit nonces is not the default for long-lived project keys. Passphrases
use Argon2id (`m=64 MiB, t=2, p=1` interactive baseline; tune on target hardware); AAD binds project
id, canonical object path, version/ETag, header version, and key id. Per-object DEKs make
crypto-shredding possible.

**Work items:**

- Vault library: versioned object header, wrapped DEK, 64 KiB secretstream chunks, key IDs, atomic
  writes, `0600` files, `0700` directories.
- Key hierarchy: master key (passphrase-derived or random) -> project KEK -> per-object DEK.
  Rotation rewraps KEKs or re-encrypts objects; deletion destroys the relevant key.
- Passphrase unlock with Argon2id; optional OS keyring/TPM where available. On WSL, passphrase +
  service-held key is the default (no TPM/Secret Service in the current image). `mlock`, zeroize,
  disable core dumps, lock on idle.
- Recovery: one-time recovery code at project creation; optional Shamir 2-of-3 for teams; document
  that losing all recovery material is permanent data loss.
- Isolated local service owns the unlocked key; agents receive only scoped API access. Strong
  isolation requires a separate OS user/container; same-UID processes remain outside the guarantee.
- Virtual object paths and object APIs: list/read/write/delete/diff/history; code-like text
  projection plus canonical JSON view; schema validation and line/column diagnostics.
- Opt-in sealed mode for card projects; future actor/prefab/node objects default to sealed.
- Ciphertext in Git; `voyabon diff` and `voyabon export --plaintext` through authorized API calls.
- Metadata leakage: paths/sizes/timestamps still leak unless an encrypted manifest/opaque-id scheme
  is added; decide this explicitly.
- Threat model, OS/container isolation guidance, audit, and security tests (wrong token, tampered/
  truncated/reordered chunks, wrong AAD, path traversal, key rotation, recovery, plaintext absence,
  crypto-shredding, header-parser fuzz target).
- Pin libsodium (URL + SHA256 `URL_HASH`, ISC license, `LICENSES/`/`THIRD_PARTY_NOTICES.md`).

**Exit criteria:**

- Raw sealed files are ciphertext; unauthorized file readers get nothing useful.
- Authorized API clients can read/edit a code-like view and validate it.
- Key loss/recovery, rotation, crypto-shredding, and Git/diff workflows are documented and tested.
- Honest limits documented: root/key theft, same-UID malware, TPM absence on WSL, and backup
  retention are out of scope unless isolated.

**Depends on:** completed typed API; Phase 5 auth/service.

---

## Phase 7 - Asynchronous collaboration

**Goal:** let multiple people work on one project without silent overwrites.

**Work items:**

- Object versions/ETags and optimistic concurrency across documents.
- Conflict detection and merge guidance for JSON objects.
- Locks/reservations for binary assets.
- Audit/history views and semantic diffs.
- Async role handoff workflows (artist -> designer -> coder -> AI).
- Documentation for Git plus API-based review.

**Exit criteria:**

- Multiple users can edit asynchronously through Git/API without silent data loss.
- Conflicts are reported with actionable context.
- Sealed projects still work.

**Depends on:** Phase 5 auth/audit; Phase 6 object store.

---

## Phase 8 - General 2D engine and renderer (deferred; detailed plan recorded)

**Status:** Deferred and not activated. No `src/render2d/`, `src/runtime/`, `src/physics2d/`,
`src/audio/`, or `src/player/` code exists. This section is the phase-level contract; the full
technical plan is [`2d-renderer.md`](2d-renderer.md). Starting implementation requires an explicit
user decision and an `EV` entry in [`AIWorkflow.md`](AIWorkflow.md).

**Goal:** extend Voyabon beyond card games with a GPU-accelerated general 2D engine while keeping
the deterministic core and card product intact. Phase 8a delivers a 2D renderer suitable for pixel
art and "Paper2D-ish" layered sprites, integrated into the Play workspace as the game-content
renderer. Phase 8b later adds the runtime, scene/authoring model, physics, audio, animation,
tilemaps, and standalone player.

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

**Phase 8a - 2D renderer foundation (first activatable slice):**

- **M8.0 spike:** SDL_GPU device/swapchain, ImGui SDL_GPU3 backend, offscreen target, nearest
  composite; verify Vulkan on WSL and at least one real GPU. The 2026-12-07 probe found
  `/dev/dri/card0` + `renderD128` and Mesa Vulkan ICDs, but no `vulkaninfo`; a real SDL_GPU device
  probe is still required.
- **M8.1 headless core:** `DrawList`, `Camera2D`, culling, painter's-order sorting, CPU quad batcher,
  atlas metadata, `NullDevice`, deterministic tests.
- **M8.2 pixel renderer:** low-res RGBA8 target, nearest composite, integer scale/letterbox,
  camera/sprite snap, sprite/text shaders, Play-workspace card/table rendering.
- **M8.3 editor integration:** replace SDL_Renderer with SDL_GPU in the GUI, migrate
  `AssetTextureCache` to GPU textures, ImGui SDL_GPU3 backend, render game to texture/ImGui viewport
  and direct Play.
- **M8.4 paper tier:** masked/unlit/lit/translucent materials, normal maps, forward normal-mapped
  2D lights (4-8), optional depth/y-sort, quality tiers. Tier 2 is a screen-space lightmap with
  hard/soft shadow geometry (or light fields later); full light/shadow textures remain quality-tier
  only. Deferred 2D G-buffers are not a fit for alpha-blended sprite art.
- **M8.5 mobile:** Android/iOS build path, touch/lifecycle, resolution scaling, ASTC/RGBA8 textures,
  on-device profiling; decide GLES3/bgfx fallback if broad Android coverage is required.

**Phase 8b - runtime, scene, and authoring (after Phase 8a and Phases 5-7):**

- Entity/component scene model, transform hierarchy, scenes, prefabs.
- Runtime: fixed-step loop integration, input actions, collision/physics, audio, animation,
  particles, tilemaps.
- Authoring: scene hierarchy, inspector, asset browser, viewport/gizmos, play-in-editor.
- Standalone player target.

**Exit criteria (Phase 8a):**

- `voyabon-render2d` is the game-content renderer in the Play workspace; ImGui remains editor UI.
- Pixel-art scenes at 480x270/640x360 internal resolution render crisply at common window sizes;
  paper mode renders masked/lit sprites with a documented quality tier.
- SDL_GPU is the only game-viewport backend; no SDL_Renderer dependency remains in the game view.
- Renderer logic is headless-tested; `ctest`, sanitizer, determinism, format, and install gates green.
- Desktop 60 FPS at 1080p output with the internal low-res target on the reference machine; mobile
  target devices meet the agreed frame budget (recorded at activation).
- No change to deterministic game state or existing card JSON formats.

**Exit criteria (full Phase 8):** defined at full-phase activation; at minimum scenes/prefabs are
authorable end-to-end, the runtime supports the listed systems, play-in-editor works, and the API/
security/asset boundaries are preserved.

**Depends on:** completed foundation and Phases 3-7 for full Phase 8. The existing gate remains: no
general 2D work starts before Phases 1-7 are stable. Phase 8a is the first activatable slice; an
earlier activation would require an explicit user decision and roadmap update, and must not weaken
determinism, headless testing, the typed API mutation path, or the MCP/service trust boundaries.

---

## Dependencies and constraints

- New dependencies must be pinned by URL and SHA256 `URL_HASH`; update
  `THIRD_PARTY_NOTICES.md` and `LICENSES/` in the same commit.
- Dear ImGui docking branch `5635ee04` is already pinned; bump only with a commit + hash. The pinned
  commit contains the SDL_GPU3 backend (`ImGui_ImplSDLGPU3_Init`/`NewFrame`/`PrepareDrawData`/
  `RenderDrawData`) and `ImGui_ImplSDL3_InitForSDLGPU`; `ImTextureID` is `SDL_GPUTexture*` since
  1.92.2, so Phase 8a does not require an ImGui bump.
- SDL 3.4.22 is the current stable and is already pinned; the first Phase 8a backend uses SDL_GPU.
  SDL 3.6 is not released; do not chase it for Phase 8a. SDL_GPU still has no WebGPU backend.
- `SDL_shadercross` is a planned shader-translation tool, not yet a dependency. It is Zlib-licensed,
  takes SPIR-V/HLSL and outputs DXBC/DXIL/SPIR-V/MSL/HLSL, and provides an offline CLI; it depends on
  SPIRV-Cross plus DXIL/DXBC tooling. If added, pin URL + SHA256 and update licenses/notices.
- Phase 6 plans to add **libsodium** (ISC) for XChaCha20-Poly1305 secretstream, Argon2id, and
  memory/zeroization helpers; pin URL + SHA256 and update licenses/notices when implementation
  starts. No crypto dependency is added by this documentation change.
- P5.6 code mode will choose a runtime behind a `CodeRuntime` interface: QuickJS first for a
  capability-bound prototype; QuickJS-in-WASM under Wasmtime or a Deno subprocess as the hardening
  path. No QuickJS/Wasmtime/Deno dependency is added yet; the choice needs its own pin/license/eval
  entry.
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
| Card art binaries in Git | Assets are not diff-friendly and may grow. | Phase 3 foundation stores binaries unchanged in Git (EV-61); Git LFS/content-addressed store remains an open decision |
| Role permissions in a local app | UI gating is not security. | Enforce at the API service from Phase 5 |
| MCP 2026-07-28 migration uplift | The stateless protocol removes the handshake/session shape; hand-rolled servers need real work. | Dual-era path: keep legacy stdio, add modern local HTTP behind a protocol adapter; do not rewrite the existing path in place |
| External remote MCP auth | OAuth 2.1/CIMD/PRM is a large surface, and deployed clients still mix DCR/CIMD. | Defer to P5.7; local loopback token mapping is explicitly non-OAuth; add external auth only with its own threat model |
| Code-mode escape | The interpreter is not a sandbox; the exposed functions are the boundary. | Capability-bound runtime, no ambient FS/network, scopes inside every host function, caps/audit, approval for writes; harden with WASM/Wasmtime or Deno |
| AI context rot / eval gap | More docs/tools can reduce accuracy; unmeasured tools regress silently. | Progressive disclosure, fewer workflow tools, held-out evals, transcript review, token/turn budgets |
| Key isolation on WSL | Same-user access defeats encryption; WSL has no TPM/Secret Service here. | Passphrase + service-held key default; optional keyring/TPM; separate service user/container; document limits |
| Vault crypto misuse | Nonce reuse/long-lived plain GCM keys and poor recovery can lose data. | XChaCha20-Poly1305/XAES, per-object DEKs, Argon2id, AAD, recovery codes, KATs/tamper tests |
| 2D scope creep | The card product must ship first. | Phase 8 now has a detailed plan (EV-68) but remains deferred; no 2D code starts until explicit activation |
| SDL_GPU Android coverage | Vulkan is broad on modern devices but feature profiles and low-end drivers vary. | >85% active Vulkan, 81.5% VP2025, >50% new Unity games; decide GLES3/bgfx fallback at Phase 8a activation |
| ImGui/SDL_GPU migration | The migration touches all editor rendering and texture handling. | M8.0 spike; keep SDL_Renderer until parity; pinned ImGui already has the SDL_GPU3 backend |
| Shader toolchain | SPIR-V/DXIL/MSL must be produced reliably for each backend. | Use SDL_shadercross (Zlib) with offline artifacts; pin/hash/license if added |
| 2D mobile fill rate | Overdraw and extra passes dominate 2D mobile cost. | Low-res target, batching, no HDR/MSAA by default, quality tiers; profile on device |

## How phase completion is tracked

When a phase is done:

1. Remove the completed phase from this roadmap.
2. Record the decisions/verification in `AIWorkflow.md`.
3. Update `AIHelper.md`, `engine-design.md`, and `known-issues.md`.
4. Commit and push.
