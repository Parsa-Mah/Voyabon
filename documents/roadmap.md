# Voyabon Roadmap

Forward-looking plan only. Completed work is recorded in
[`AIWorkflow.md`](AIWorkflow.md); the verified current state and defects live in
[`known-issues.md`](known-issues.md). When a phase is completed, remove it from this file and
update `AIHelper.md` and the relevant design docs.

- **Vision source of truth:** [`blueprint.md`](blueprint.md)
- **Last updated:** 2026-12-07
- **Starting point:** v1.0.0 is shipped; Phases 1-4 are complete: typed API/document foundation,
  dockable role-workspace editor shell, asset pipeline/Art browser, card visual templates, and the
  Design/balance workspace (deck analysis, reports, dashboard, matchup matrix, replay viewer).
  Phase 5 P5.1/P5.2 is complete: authenticated local service, scoped tokens, audit, and the
  persistent approval queue with structured diffs. Phase 8 now has a detailed deferred renderer plan.
- **Product direction:** card-game engine first. A general 2D engine is deferred to Phase 8; it is
  preserved, not cancelled, and its renderer foundation is now planned in detail in
  [`2d-renderer.md`](2d-renderer.md). It is not activated.
- **Current phase:** Phase 5 - Code workspace, AI Ops, and permissions.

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

Not in scope for this roadmap: networking, real-time collaborative editing, hosted CI, 3D, and a
full general-purpose 2D engine before Phase 8.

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
        +--> MCP adapter (curated tools -> typed API)
        |
        +--> Code Mode (optional; generated SDK -> typed API)
```

Two operating modes:

- **Embedded card mode (default):** CLI, GUI, and MCP link the typed API in-process. Card JSON stays
  plaintext and git-friendly.
- **Service mode (sealed projects):** a local API service holds the vault key; clients connect
  through authenticated calls. Raw object files are ciphertext.

---

## Phase 5 - Code workspace, AI Ops, and permissions

**Goal:** make coding and AI collaboration a first-class, auditable workflow.

**Work items:**

- Code workspace: project tree, DSL editor/diagnostics, schema/API explorer, simulation controls,
  logs, and test/gate shortcuts.
- External-editor integration first; optional embedded code editor only if needed.
- AI Ops workspace: connected clients/agents, token scopes, activity/audit, approval queue, diffs,
  Skills, and code-mode sessions.
- Authenticated local API service (JSON-RPC over a local socket or localhost) with tokens and scopes
  (`read`, `write`, `simulate`, `admin`).
- Audit log for API/MCP operations; UI gating plus service enforcement.
- Curated MCP workflow tools over the API; retain the six v1.0 tools for compatibility.
- Add Skills for card design, deck tuning, replay debugging, and project conventions.
- Code-mode prototype: sandboxed scripts against a generated TypeScript/Python client.
- Role presets: Artist, Designer, Coder, AI Agent, Admin.

**Exit criteria:**

- Coders can edit DSL, read diagnostics, inspect schema/API, and run checks in the editor.
- AI agents use scoped API/MCP access; every write is auditable and approvable.
- Permissions are enforced by the service, not only by hidden UI.
- MCP remains compatible and bounded.

**Depends on:** completed typed API/editor shell; Phase 3/4 workspaces.

---

## Phase 6 - Secure object store and sealed projects

**Goal:** deliver the API-mediated object store for future 2D objects and opt-in sealed card
projects.

**Work items:**

- Encrypted vault backend (AES-256-GCM through a vetted library), per-project data keys, key
  rotation, recovery, and backup guidance.
- Isolated local service owns the key; agents receive only scoped API access.
- Virtual object paths and object APIs: list/read/write/delete/diff/history.
- Code-like text projection plus canonical JSON view; schema validation and line/column diagnostics.
- Opt-in sealed mode for card projects; future actor/prefab/node objects default to sealed.
- Ciphertext in Git; `voyabon diff` and `voyabon export --plaintext` through authorized API calls.
- Threat model, OS/container isolation guidance, audit, and security tests (wrong token, tampered
  ciphertext, path traversal, key rotation, plaintext absence).

**Exit criteria:**

- Raw sealed files are ciphertext; unauthorized file readers get nothing useful.
- Authorized API clients can read/edit a code-like view and validate it.
- Key loss/recovery and Git/diff workflows are documented and tested.
- Honest limits documented: root/key theft is out of scope.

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
  `NullDevice`. ImGui remains the editor UI and moves to the pinned SDL_GPU3 backend.
- MVP batching is CPU-side quad batching with deterministic sorting and atlas pages. Vertex pulling
  is the planned next step for very high sprite counts; compute-first batching is rejected for the
  mobile baseline.
- Pixel art uses a low-resolution render target (for example 480x270 or 640x360) with nearest
  filtering, integer scaling/letterboxing, and a nearest composite. Paper2D-ish rendering is a
  profile of the same renderer: masked/unlit/lit/translucent materials, optional normal maps, 2D
  lights, depth/y-sort, and quality tiers.
- The existing typed API, document/command layer, asset pipeline, permissions, and secure object
  store are reused. Sprites/atlases extend the asset pipeline; there is no second mutation path.
- Mobile is a first-class target with quality tiers. SDL_GPU is Vulkan-only on Android and limited
  to devices with suitable drivers; iOS uses Metal. Broad low-end Android/web coverage requires a
  later GLES3 or bgfx backend decision.

**Phase 8a - 2D renderer foundation (first activatable slice):**

- **M8.0 spike:** SDL_GPU device/swapchain, ImGui SDL_GPU3 backend, offscreen target, nearest
  composite; verify Vulkan on WSL and at least one real GPU.
- **M8.1 headless core:** `DrawList`, `Camera2D`, culling, painter's-order sorting, CPU quad batcher,
  atlas metadata, `NullDevice`, deterministic tests.
- **M8.2 pixel renderer:** low-res RGBA8 target, nearest composite, integer scale/letterbox,
  camera/sprite snap, sprite/text shaders, Play-workspace card/table rendering.
- **M8.3 editor integration:** replace SDL_Renderer with SDL_GPU in the GUI, migrate
  `AssetTextureCache` to GPU textures, ImGui SDL_GPU3 backend, render game to texture/ImGui viewport
  and direct Play.
- **M8.4 paper tier:** masked/unlit/lit/translucent materials, normal maps, forward 2D lights,
  optional depth/y-sort, quality tiers. Light/shadow textures are quality-tier only.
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
  commit already contains the SDL_GPU3 backend and `ImGui_ImplSDL3_InitForSDLGPU`, so Phase 8a does
  not require an ImGui bump.
- SDL_GPU is part of the pinned SDL3 dependency; the first Phase 8a backend uses it. `SDL_shadercross`
  is a planned shader-translation tool, not yet a dependency; if added, pin/hash/license it.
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
| Key isolation on WSL | Same-user access defeats encryption. | Separate service user/container; document limits |
| 2D scope creep | The card product must ship first. | Phase 8 now has a detailed plan (EV-68) but remains deferred; no 2D code starts until explicit activation |
| SDL_GPU Android coverage | Vulkan driver support is not universal on Android. | Modern Vulkan + Metal first; decide GLES3/bgfx fallback at Phase 8a activation |
| ImGui/SDL_GPU migration | The migration touches all editor rendering and texture handling. | M8.0 spike; keep SDL_Renderer until parity; pinned ImGui already has the SDL_GPU3 backend |
| Shader toolchain | SPIR-V/DXIL/MSL must be produced reliably for each backend. | Use SDL_shadercross with offline artifacts; pin/hash/license if added |
| 2D mobile fill rate | Overdraw and extra passes dominate 2D mobile cost. | Low-res target, batching, no HDR/MSAA by default, quality tiers; profile on device |

## How phase completion is tracked

When a phase is done:

1. Remove the completed phase from this roadmap.
2. Record the decisions/verification in `AIWorkflow.md`.
3. Update `AIHelper.md`, `engine-design.md`, and `known-issues.md`.
4. Commit and push.
