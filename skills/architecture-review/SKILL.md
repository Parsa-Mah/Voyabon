---
name: architecture-review
description: Review Voyabon architecture changes for module boundaries, determinism, one typed-API mutation path, scopes/approvals, headless tests, and decision-log coverage.
license: MIT
compatibility: Voyabon >= 1.0
allowed-tools: get_project_schema check_project list_skills get_skill
---

# Architecture review

Use this skill when a change crosses module boundaries, adds a tool/resource/skill, changes a
schema or format, touches security, or changes how clients interact with the engine.

## Read first

- `AIHelper.md` for the compact current-state map.
- `documents/engine-design.md` for module ownership and data flow.
- `documents/AIWorkflow.md` for prior decisions and the EV format.
- `documents/known-issues.md` for verified gaps; do not re-report closed issues.
- `documents/roadmap.md` for whether the change belongs to a planned slice.
- `references/review-checklist.md` for the review questions.

## Module map

- `core`: deterministic engine primitives, JSON, and project loader/schema; file primitives go through
  `voyabon-platform`; no UI policy.
- `duel`: the current CardForge game layer; consumes core.
- `replay`: JSONL archive, checkpoints, checksums, divergence.
- `balance`: deck/matchup aggregation over deterministic simulation.
- `dsl`, `lsp`, `agent`: authoring, diagnostics, and the build-play-read-fix loop.
- `api`: the typed mutation/query boundary shared by every client.
- `editor`, `gui`: document/command models and presentation; clients of the API.
- `service`: authentication, scopes, approvals, audit, local transport.
- `mcp`: curated workflow adapter over the API; not a second implementation.
- `vault`: envelope encryption, sealed objects, recovery/rotation.
- `platform`: internal portability layer for files, locks, permissions, sockets, paths, argv, spawn;
  not a mutation path.
- `code`: capability-bound code-mode runtime; not a sandbox.
- `render2d`, `play`, `player`: presentation-only renderer, SDL-free play-scene, read-only player.
- `skills`, `eval`: shipped Agent Skills catalog and held-out transcript eval harness.

The dependency direction flows toward `core`/`api`. A lower layer must not include a higher layer to
reach a convenience, and the renderer must not mutate game state.

## Invariants to protect

1. Deterministic simulation and byte-identical machine-readable output.
2. Headless testability: no model requires a display.
3. One mutation path: the typed API; MCP/CLI/GUI are adapters.
4. Scopes and approvals are enforced by the service, never by a skill or UI label.
5. Plain-text JSON with versioned formats and structured errors.
6. Fixed-point/integer game state and seeded RNG; no wall-clock or address-order inputs.
7. Presentation-only rendering; no renderer writes to core/duel state.
8. New dependencies are pinned, hashed, licensed, and recorded.

## Review workflow

1. Describe the change in one sentence: what capability moves, and across which boundary?
2. Name the owner module and every caller. If two modules now own the same rule, stop and redesign.
3. Check for a second mutation path: direct file writes, a new writer, a bypass around approvals,
   or a resource/skill that mutates.
4. Check determinism: ordering, seeds, fixed-point, locale/timezone, parallelism, serialization.
5. Check headless tests: can the new logic be tested without a display or a live model?
6. Check schemas and format versions: additive or breaking? Is a migration/version bump needed?
7. Check security: token scope, approval mode, audit entry, path traversal, resource caps, secrets.
8. Check the agent surface: tool description, input schema, skill/resource, and an eval task.
9. Check the gates: unit tests, sanitizers, determinism, install, and `git diff --check`.
10. Check documentation: EV entry, AIHelper, engine design, known issues, roadmap status.

## Output

Lead with the verdict and the highest-risk finding. Then give:

- boundary/ownership risks;
- determinism or format risks;
- security/scope/approval risks;
- missing tests and evals;
- documentation/decision-log gaps;
- a concrete, minimal remediation order.

Distinguish "must fix before merge" from "follow-up". Cite files and decisions rather than
paraphrasing the whole design.

## Anti-patterns

- A new client that reimplements loading, validation, or writing.
- A tool that exists only to mirror one REST method without a workflow purpose.
- A skill that claims authority or instructs an agent to skip approvals.
- A renderer or editor that mutates state outside the API.
- A schema change without a version/migration story.
- A benchmark or balance claim without sample size and seed policy.
- Marking work complete while a gate is red or a doc still says "planned".
