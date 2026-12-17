# Security Policy

## Supported versions

Security fixes are made against the current `main` branch and the latest release line (currently
1.0.x). Older builds and unreviewed forks are not maintained. Always include the exact commit or
release version when reporting an issue.

## Reporting a vulnerability

Do not open a public issue for a suspected vulnerability. Use GitHub's private vulnerability
reporting for this repository: open the repository's **Security** tab and choose **Report a
vulnerability**. If private reporting is unavailable to you, open a minimal public issue asking for
a private reporting channel without including vulnerability details, reproduction steps, secrets,
or exploit code.

Please include, as applicable:

- affected commit/release and platform/toolchain;
- the component (`voyabon-service`, vault/sealed projects, MCP stdio/HTTP, code mode, CLI, GUI, or a
  library);
- a concise impact statement and threat model assumption (for example, same-user access or a
  remote/loopback client);
- minimal reproduction steps or a test case, using synthetic projects and throwaway tokens/secrets;
- whether the issue is a known documented limitation or a boundary bypass.

Use only synthetic data. Never send real passphrases, key envelopes, recovery codes/shares, service
tokens, private project content, or production audit logs. Reports are handled best-effort with no
paid SLA.

## Security model and scope

Voyabon's trust boundaries are documented in
[documents/service-security.md](documents/service-security.md),
[documents/mcp-conformance.md](documents/mcp-conformance.md), and
[documents/collaboration.md](documents/collaboration.md). In particular:

- `voyabon-service` is a policy and audit boundary, not an OS sandbox. Its socket/TCP transport,
  token scopes, approvals, audit log, path containment, mutation serialization, and request/timeout
  bounds are in scope. Same-UID processes that can read a user's tokens or unlocked files remain
  outside the boundary by design.
- The `voyabon-vault` cryptography, key envelopes, KDF caps, sealed objects, sealed projects,
  recovery codes/shares, rotation, and key handling are in scope. Sealed projects are service-only;
  the unlocked `.voyabon/worktree` is same-UID plaintext while unlocked, and manifest metadata is
  plaintext by design (see the documented limits).
- The local MCP stdio server and service-hosted modern MCP HTTP surface, including protocol
  validation, tool allowlists, write gating, scopes, and Origin/Bearer checks, are in scope. External
  remote MCP/OAuth is not implemented.
- Code mode is a capability-bound runtime, not a process sandbox. Escaping the exposed host
  function/SDK boundary, bypassing service scopes/approvals/audit, or accessing ambient
  filesystem/network/process/time/random capabilities from a script is in scope. Process-level
  isolation from a hostile native runtime is not promised.
- Collaboration primitives (asset locks, handoffs) are advisory coordination, not authorization;
  bypassing them through same-UID or embedded API access is a documented limit, not a vulnerability.
  Approval precondition bypasses, stale-decision replay, double execution, or scope/audit suppression
  in the service are in scope.
- Plaintext projects are ordinary local files readable by any process with filesystem access.
  Leaking sealed/object/audit metadata beyond the documented policy or writing sealed plaintext to
  unintended locations is in scope.

Good-faith research that stays within your own local test environment and does not disrupt other
users is welcome. Please give reasonable time to triage and fix before public disclosure.

## Hardening reminders

- Keep `.voyabon/key-envelope.json`, sealed-project backups of the envelope/service state, service
  tokens, and recovery material out of Git and shared logs; the default envelope location is
  Git-ignored local state.
- Treat the service account and its `0600` state directory as security-sensitive; use loopback
  transport or a confined Unix socket path.
- See [documents/service-security.md](documents/service-security.md) for the metadata-leakage
  policy, isolated-service guidance, and backup/recovery guidance, and
  [documents/known-issues.md](documents/known-issues.md) for recorded limits.
