# Voyabon Roadmap

Forward-looking plan only. Completed work is recorded in
[`AIWorkflow.md`](AIWorkflow.md); the verified current state and defects live in
[`known-issues.md`](known-issues.md). When a phase is completed, remove it from this file and
update `AIHelper.md` and the relevant design docs.

- **Vision source of truth:** [`blueprint.md`](blueprint.md)
- **Last updated:** 2026-12-06
- **Starting point:** v1.0.0 is shipped (deterministic card engine, replay/mass-simulation, MCP,
  DSL, agent loop, and a card/deck viewport).
- **Product direction:** card-game engine first. A general 2D engine is deferred to Phase 8; it is
  preserved, not cancelled.
- **Current phase:** Phase 1 - Typed API and document foundation.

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
        |      |- project, card, deck, simulation, authoring, check services
        |      |- typed requests/responses, stable errors, versions/ETags
        |      |- document/command layer for editor clients
        |      |- auth, scopes, audit (later)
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

## Phase 1 - Typed API and document foundation

**Goal:** create the single typed service layer and the headless document/command foundation that
every later editor, AI, security, and collaboration feature builds on.

**Work items:**

- Add `voyabon-api` (new `src/api/` module, static library).
- Services: project load/validate/schema, card list/get/create/update/delete/validate, deck
  list/get/update, simulation run/archive/replay/simulate, DSL compile, and agent check.
- Typed request/response structs, structured errors, stable method names, and object versions/ETags.
- Atomic writes and validation owned by the API, not by MCP or GUI handlers.
- Add a headless document/command foundation (`voyabon-editor` or an API-adjacent library):
  document identity, open/close, selection, dirty state, bounded undo/redo, and command execution.
- Refactor MCP tools to call the API while preserving the curated tool surface and JSON results.
- Refactor CLI commands to call the same services.
- Keep the current GUI behavior unchanged; migrate the GUI to the API in Phase 2.
- Add API schema/manifest export and a headless API test suite.
- Record the API/security decisions in `AIWorkflow.md` and update `AIHelper.md`/`engine-design.md`.

**Exit criteria:**

- MCP and CLI use the typed API for every card/deck/simulation/check operation.
- The API has typed services, stable errors, version checks, and schema export.
- The document/command foundation is headless-tested.
- Existing MCP, CLI, determinism, sanitizer, and GUI smoke gates stay green.
- No card JSON format change.

**Depends on:** v1.0.0 baseline.

---

## Phase 2 - Editor shell

**Goal:** replace the single fixed ImGui window with a dockable, role-oriented editor shell over the
document/command layer.

**Work items:**

- Switch Dear ImGui to the docking branch at a pinned commit and SHA256 hash; update the license
  notice and dependency pins.
- Editor shell: menu bar, document tabs, dockable panels, panel registry, saved layouts, and
  workspace presets.
- Initial workspaces: Home, Art, Design, Code, AI Ops, Play. Workspaces are layouts over shared
  panels, not separate applications.
- Panels: project tree, card list, deck list, card preview, inspector, diagnostics/console, asset
  browser placeholder, AI Ops placeholder, and document history.
- Migrate the existing card editor, deck editor, project sidebar, diagnostics, and duel view into
  the new shell without losing current behavior.
- Document model integration: open/close, dirty tracking, save/discard prompts, selection context,
  bounded undo/redo, and layout persistence.
- Keep `--smoke` headless and add editor-shell model tests; windowed interaction remains manual
  until an automated GUI harness exists.
- Update docs and record the shell/workspace decision.

**Exit criteria:**

- The editor opens with docking, tabs, and role workspaces.
- Card and deck documents can be opened, edited, saved, discarded, and undone/redone from the shell.
- Workspace layouts can be switched and restored.
- `voyabon-gui --smoke` and all existing gates stay green.
- No duplicate mutation path: shell edits go through the API/document layer.

**Depends on:** Phase 1.

---

## Phase 3 - Art workspace, asset pipeline, and card visuals

**Goal:** give artists a real import/design workflow and decouple card visuals from gameplay data.

**Work items:**

- Asset pipeline: import card art, frames, icons, and fonts; `.meta.json` sidecars with stable IDs,
  content hashes, dimensions, tags, source/license, and import settings.
- Generated cache: thumbnails and previews; deterministic import output; atomic writes.
- Asset browser: folders, search, tags, thumbnails, preview, missing-reference diagnostics.
- Asset inspector: metadata, source, usage, reimport, delete with reference guards.
- Asset references by ID from cards/templates, not file paths.
- Card visual template model: canvas, layers, art slot, frame, title, cost badge, effect text,
  footer, anchors, nine-slice, fonts, colors.
- Per-card visual data: template ID, art asset ID, optional overrides.
- Card template editor and live card preview composed with real card data.
- Validation: missing art/font/template, text overflow, safe areas, broken references.
- CLI/API/MCP asset import and inspection with write permissions.
- Add image/font dependencies at pinned versions with license notices.

**Exit criteria:**

- An artist can import card art and a font, build a card template, assign art to a card, and preview
  it without editing JSON.
- The game/editor renderer uses the same composed card visual.
- Asset import is deterministic, headless-testable, and validated.
- Existing card editing and simulation gates stay green.

**Depends on:** Phase 2.

---

## Phase 4 - Design and balance workspace

**Goal:** make card/deck design and balance work a first-class visual workflow.

**Work items:**

- Card and deck documents in dedicated Design workspace panels.
- Deck builder: search/filter, add/remove, quantities, validation, mana curve.
- Balance dashboard: run mass simulations, win-rate/reason distributions, matchup matrix, card
  usage, damage/heal/draw summaries, and run-to-run comparison.
- Charts for mana curve and balance results (simple draw-list charts first; optional pinned chart
  library if needed).
- Replay viewer: select a match, step through ticks, inspect hands/decks/HP/mana, and compare runs.
- Deterministic report export and compact AI-facing summaries.
- Headless tests for deck analysis, simulation aggregation, and replay navigation.

**Exit criteria:**

- A designer can change a card, run a batch, compare balance, inspect a replay, and save the result
  without leaving the editor.
- Reports are deterministic and machine-readable.
- All existing gates stay green.

**Depends on:** Phase 2; Phase 3 for visuals.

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

**Depends on:** Phase 1 API; Phase 2 shell; Phase 3/4 workspaces.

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

**Depends on:** Phase 1 API; Phase 5 auth/service.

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

## Phase 8 - General 2D workspace (deferred)

**Goal:** extend Voyabon beyond card games once the card engine and editor foundation are stable.

**Work items:**

- Entity/component scene model, transform hierarchy, scenes, prefabs.
- 2D renderer: sprites, texture atlas, camera, layers/sorting, text, shapes.
- Runtime: fixed-step loop, input actions, collision/physics, audio, animation, particles, tilemaps.
- Authoring: scene hierarchy, inspector, asset browser, viewport/gizmos, play-in-editor.
- Reuse the typed API, document/command layer, asset pipeline, permissions, and secure object store.

**Exit criteria:** defined when the phase is activated; no general 2D work starts before Phases 1-7
are stable.

**Depends on:** Phases 1-7.

---

## Dependencies and constraints

- New dependencies must be pinned by URL and SHA256 `URL_HASH`; update
  `THIRD_PARTY_NOTICES.md` and `LICENSES/` in the same commit.
- Dear ImGui docking branch is a Phase 2 dependency; pin a commit, not a floating branch.
- Image/font loading (`stb_image`, `stb_truetype`) is a Phase 3 dependency.
- The card JSON format stays backward compatible; sealed projects are opt-in.
- No phase may weaken determinism, headless testing, or the existing MCP trust boundary.

## Risks and open decisions

| Risk / decision | Why it matters | Status |
|---|---|---|
| Typed API refactor touches every caller | A botched migration can change output or split mutation paths. | Mitigate with API tests and byte-stable MCP/CLI gates |
| Docking branch switch | Dependency pinning and UI layout behavior change. | Phase 2; pin a commit + hash |
| Card art binaries in Git | Assets are not diff-friendly and may grow. | Decide on Git LFS/content-addressed store in Phase 3 |
| Role permissions in a local app | UI gating is not security. | Enforce at the API service from Phase 5 |
| Key isolation on WSL | Same-user access defeats encryption. | Separate service user/container; document limits |
| 2D scope creep | The card product must ship first. | Phase 8 remains deferred until explicitly activated |

## How phase completion is tracked

When a phase is done:

1. Remove the completed phase from this roadmap.
2. Record the decisions/verification in `AIWorkflow.md`.
3. Update `AIHelper.md`, `engine-design.md`, and `known-issues.md`.
4. Commit and push.
