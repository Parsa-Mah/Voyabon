# Architecture review checklist

## Ownership

- Which module owns the rule after the change?
- Does any caller reimplement loading, validation, writing, or policy?
- Does a higher layer leak into a lower layer for convenience?
- Is the renderer still presentation-only?

## Mutation path

- Is every write routed through `voyabon-api`?
- Do CLI/GUI/MCP/LSP remain adapters?
- Are approvals and token scopes still enforced by the service?
- Can a resource, prompt, or skill bypass the tool/scope path?

## Determinism

- Fixed-point/integer game state; no `float`/`double`.
- Seeded RNG; no `random_device`, wall clock, locale, timezone, or address order.
- Stable container iteration and stable sort keys.
- JSON output byte-identical across builds and job counts.
- Replay/checksum behavior preserved.

## Formats and schemas

- Additive or breaking change?
- Is `format_version` bumped or is the old format still readable?
- Is the exported schema updated with the code?
- Are errors structured with a stable code and actionable message?
- Are card/deck/template references unique and resolvable?

## Security and trust

- Required scopes match the operation.
- Write operations use the approval mode.
- Every call is audited.
- Paths are contained; resources have byte caps; ids are validated.
- No secret/token/key material enters context, logs, or resources.

## Agent surface

- Tool description says when to use it, not only what it does.
- Input schema is strict enough to fail fast.
- A skill/resource teaches judgment rather than duplicating docs.
- `allowed-tools` is a hint, not authority.
- An eval task covers the new or changed surface.

## Verification

- Smallest relevant test added/updated.
- Full `ctest`, sanitizers, determinism, and install gates run.
- `git diff --check` clean.
- Decision recorded in `documents/AIWorkflow.md`.
- Current-state docs updated; roadmap item removed only when complete.
