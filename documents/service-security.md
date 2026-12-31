# Service security and scoped API access

Status: **P5.1-P5.3 implemented; P5.4-P5.6 and the Phase 6 crypto/persistence/service layer are
implemented (service-held key, sealed object APIs, history/diff, master-key and project-KEK
rotation, recovery codes and 2-of-3 Shamir shares, sealed-project opt-in/migration, code-like views,
diff/export, isolated-service guidance, and the metadata-leakage policy); Phase 7 collaboration
primitives and the Git-plus-API review guide are complete (EV-90/EV-91/EV-92/EV-94); external OAuth
(P5.7) remains deferred; Phase 9 adds the Windows/macOS transport and permission plan (EV-97).**
This document describes the authenticated local service, its token/scope model, approval queue,
audit trail, path policy, and the limits of the guarantee. It is the reference for Phase 5 slices
P5.3-P5.7 and the Phase 6 vault service. The 2026 research review (EV-70/EV-71/EV-72) added the
modern MCP boundary and the vault cryptography/key-isolation baseline.

## 1. Why a service

The in-process typed API is convenient for the CLI and GUI, but an AI agent with filesystem access
can edit any file the user can edit. The service adds a policy boundary:

- The service process owns the project connection.
- Clients authenticate with a per-project token and only the scopes they were issued.
- Every allowed and denied call is appended to an audit log.
- Path-shaped parameters are confined to the project (or explicit import roots).

It is **not** an OS sandbox. See section 9.

## 2. Process and transport

One service process serves one project directory. It runs in the foreground:

```sh
./build/src/service/voyabon-service projects/cardforge
```

Default endpoint: `$XDG_RUNTIME_DIR/voyabon/<project-hash>.sock` (fallback
`/tmp/voyabon-<uid>/<project-hash>.sock`). The parent directory is `0700`; the socket is `0600`.
An explicit Unix socket or loopback TCP endpoint can be selected:

```sh
voyabon-service projects/cardforge --socket /tmp/voyabon-cardforge.sock
voyabon-service projects/cardforge --listen 127.0.0.1:47831
voyabon-service projects/cardforge --mcp-http 127.0.0.1:47832 \
    --mcp-docs-root /path/to/docs --mcp-examples /path/to/cardforge
```

Only `127.0.0.1`, `localhost`, and `::1` are accepted. Non-loopback addresses are rejected before
bind. There is no TLS: local traffic is plaintext, and same-user processes that can observe the
socket can observe it. TCP is opt-in for clients that cannot use a Unix socket. `--mcp-http` is a
separate opt-in listener for the modern MCP HTTP endpoint; port 0 binds an ephemeral port and the
startup JSON reports the actual `mcp_http_endpoint`.

The transport is POSIX Unix sockets and loopback TCP on Linux/macOS. Phase 9 (EV-97) implements the
Windows transport on the `voyabon-platform` layer: AF_UNIX (Windows 10 1803+) with a short
`%LOCALAPPDATA%` socket path and a loopback-TCP fallback, `LockFileEx` for the JSONL/lock stores,
owner-only DACLs instead of `0600`, and reparse-point-safe path containment. P9.2 (EV-102/EV-103)
ships the Windows vault and service gate: protected owner-only DACLs for private files, directories,
lock files, and sockets, the AF_UNIX/TCP JSON-RPC transport, and the Windows MCP HTTP endpoint.
Answering clients are still same-user only; the service is not a sandbox.

Framing is newline-delimited JSON-RPC 2.0 with a 1 MiB request cap and an 8 MiB response cap by
default. Batch requests are rejected. The first request must be `service.hello`; unauthenticated
connections are closed after the handshake timeout (default 5 s). Authenticated connections that
send no request are closed after the connection idle timeout (default 5 min,
`--connection-idle-timeout-ms`), freeing their `maxConnections` slot. Clients bound each call with a
read/request deadline (default 30 s via `ClientOptions::requestTimeoutMs`, or an absolute deadline
via `Client::setRequestDeadline`); a timeout returns a structured `request-timeout` error and
closes the connection.

The opt-in modern MCP HTTP listener (`--mcp-http`) serves requests from a bounded worker pool
(default 4 workers, `--mcp-http-workers`) with at most `--max-connections` accepted connections.
Its total request deadline (default 5 s, `--mcp-http-timeout-ms`) covers reading the request,
authentication, and the upstream service call: stalled uploads and upstream calls that exceed the
deadline return HTTP 408 with `service_code: "request-timeout"`.

## 3. Tokens

Create a token while the service is stopped or running; the service reloads the store for each
handshake and request, so revocation takes effect immediately.

```sh
voyabon token create projects/cardforge --name designer --role designer
voyabon token list projects/cardforge
voyabon token revoke projects/cardforge --id tok_...
```

The secret is printed **once** by `token create`. `token list` never includes it. Tokens are random
(`vbt_` + 32 random bytes hex) and stored with `0600` permissions in:

```text
$VOYABON_STATE_DIR/services/<project-hash>.json       (or)
$XDG_CONFIG_HOME/voyabon/services/<project-hash>.json (or)
$HOME/.config/voyabon/services/<project-hash>.json
```

The file contains the secret so the service can verify it; the directory and file are user-only.
The store is keyed by the canonical project path. `VOYABON_STATE_DIR` is the test/CI override.
Token creation, revocation, and `last_used_seq` updates take a sibling exclusive lock file
(`<project-hash>.json.lock`), reload the latest store, apply the change, and atomically replace the
store; a concurrent revoke therefore cannot be overwritten by a stale handshake or request copy.
Reads take a shared lock when the store exists.

### Roles

| Role | Scopes | Default write approval |
|---|---|---|
| `artist` | read, write | auto |
| `designer` | read, write, simulate | auto |
| `coder` | read, write, simulate | auto |
| `agent` | read, write, simulate | queue |
| `admin` | read, write, simulate, admin | auto |

Roles are convenience presets; `--scopes read,simulate` overrides them. Scopes are independent:
`admin` does not imply `read`.

### Scopes

- `read`: project/card/deck/asset/template inspection, schema, replay listing/seek, asset thumbnails,
  meta-format reads/helpers (`format.validateDeck`, `format.sideboardPreview`, `meta.sealed`,
  `meta.draft`, `meta.buildLimitedDeck`).
- `write`: card/deck/asset/template mutations, DSL compilation, writing replay logs.
- `simulate`: `check.run`, `simulation.run`, mass simulation, balance, matchup, archive,
  `meta.series`, `meta.tournament`.
- `admin`: `service.shutdown`, approval listing/decisions, and future token administration.

Some methods require more than one scope. `simulation.archive` requires `simulate` and `write`.
A write is also required dynamically when `check.run` compiles (`compile` defaults to true) and when
`simulation.massSimulate`/`simulation.balance` are given a `logPath`; this prevents simulate-only
tokens from writing through a simulation method. A manifest of every method and its scopes is
available locally:

```sh
voyabon service manifest
```

`service.ping` requires no scope. `service.status` and `service.manifest` require `read`.

## 4. Approvals (P5.2)

Tokens can carry `approval: auto` or `approval: queue`. A queued token's **write-class** request is
previewed without mutating the project, persisted, audited as pending, and returned as
`approval-required` (JSON-RPC `-32003`) with `data.approval_id`, `data.status: "pending"`, and the
structured diff. Reads and ordinary simulations still run immediately.

```sh
voyabon approval list projects/cardforge --token "$ADMIN_TOKEN" --state pending
voyabon approval get projects/cardforge apr_3 --token "$ADMIN_TOKEN"
voyabon approval approve projects/cardforge apr_3 --token "$ADMIN_TOKEN"
voyabon approval reject projects/cardforge apr_3 --token "$ADMIN_TOKEN" --reason "not now"
```

- **Authorization:** `approval.list`, `approval.approve`, and `approval.reject` require `admin`.
  `approval.get` is available to an admin token or the token that submitted the request. A
  submitting token without `read` sees its own status/result but not the diff (redacted); admins
  always see it. Other agents cannot see another agent's queue entries.
- **Preflight:** a queued request that would fail immediately (missing object, duplicate id, invalid
  DSL, caller-supplied stale `expectedEtag`, invalid source) is rejected before it enters the queue.
  Unknown write methods without a preview fail closed.
- **Structured diff:** deterministic `{path, op: add|replace|remove, before?, after?}` actions for
  JSON objects, file-level diffs for `authoring.compile`, and source metadata for asset imports.
  Deletes include card/deck/template/asset references. Diffs are capped at 500 actions.
- **Staleness:** the preview snapshots the target ETag, file-hash tree, or source hash. The queued
  write always executes with the snapshot ETag. If the project changed while the request waited,
  `approval.approve` returns `approval-stale` (`-32006`), refreshes the stored diff and snapshot, and
  keeps the request pending for a second review. A second approve then executes the reviewed change.
- **Exactly-once decisions, at-most-once execution:** only one transition leaves `pending`.
  Repeating approve/reject returns `approval-decided` (`-32007`) with the recorded state. The service
  persists `executing` before dispatch; if it crashes mid-execution, the entry is marked `failed`
  (`execution-interrupted`) at the next start and is never retried automatically. This is not a
  distributed transaction guarantee. If the approved write itself fails (for example, a new
  reference guard or an I/O error), the entry becomes `failed` with the structured error and
  `voyabon approval approve` exits non-zero.
- **Owner revocation:** if the submitting token is revoked before approval, the entry is marked
  `failed` (`owner-revoked`) and the write never executes.
- **Storage:** `<project>/.voyabon/approvals.json` (file `0600`, directory `0700`, atomic writes).
  A sibling `approvals.lock` is used for cross-process advisory locking. Raw params are needed to
  execute the request and are stored only while it is pending; they are cleared on decision and are
  never exposed by `approval.get`/`list` or written to the audit log. The store is capped (16 MiB on
  load; enqueue fails with `approval-store-full` before exceeding it). `.voyabon/` is Git-ignored.
- **Restart:** pending and decided entries persist across service restarts. Decided entries beyond
  the retention cap are pruned oldest-first; pending/executing entries are never pruned.

Approval calls themselves are audited. The original request gets a `pending` line at enqueue, then
an execution line (`allowed`/`ok` or `allowed`/`error`) or a rejection line
(`denied`/`rejected`); every approval-related line carries `approval_id`.

**AI Ops panel.** The GUI AI Ops panel is a client of the same service, not a second authority. It
holds a token only in memory (entered as a password or copied from `VOYABON_TOKEN`, cleared after a
successful `service.hello`), calls `approval.list|get|approve|reject` with that token's scopes, reads
the project audit file read-only, and renders local skills/eval artifacts. It never displays token
secrets, creates or revokes tokens (that remains `voyabon token`), runs agent code, embeds a model,
or mutates project state directly. Approval decisions remain exactly-once service transactions, and
the panel's stale-preview path is the same `approval-stale` re-review flow described above.

**Code mode (P5.6).** `code.search` requires `read` and only reads the manifest, schemas, service
method list, and Markdown docs under the configured docs root (contained, sorted, size-capped).
`code.execute` intentionally declares no static scope because the script decides which operations to
attempt; each host call re-enters the service dispatch table and is authorized independently:

- `service.*`, `approval.*`, recursive `code.*`, `vault.*`, `object.*`, and the
  `project.seal*`/`project.unseal` lifecycle are refused (`method-not-allowed`). A script cannot
  administer the service, decide approvals, start another code session, or bypass the vault/sealed
  object boundary.
- Each remaining method checks its declared scopes (`read`/`write`/`simulate`); dynamic writes
  (`check.run` compile, simulation logs) additionally require `write`, exactly as for direct calls.
- For a queue-mode token, a write is previewed read-only, checked for a stale ETag, persisted with
  its structured diff, audited as `pending`, and returned to the script as `approval-required`; it
  is not applied. Approval remains an admin-only, exactly-once service transaction.
- Every nested call appends an audit line with the called method, required scopes (including the
  dynamic `write`), decision/outcome, error code, params hash, and approval id. The top-level
  `code.execute` line records the session call; nested lines record the operations.

The runtime is a fresh QuickJS-ng context per execution with only JavaScript built-ins and one
injected host bridge. There is no ambient filesystem, network, process, module loader, `std`/`os`,
or timer access; `JS_SetCanBlock(false)` disables blocking atomics. Hard caps: 64 KiB script, 32
calls default (max 256), 1 s default timeout (max 5 s), 16 MiB memory, 128 KiB output default (max
1 MiB), and 1 MiB per host result/doc file. **The interpreter is not a sandbox**: the exposed
function list plus service scopes/approvals/audit are the boundary. A WASM/Wasmtime or Deno runtime
is the hardening path, not the current implementation (Q-20). The legacy stdio MCP server does not
expose `execute` because it has no token/approval authority.

**Phase 7 collaboration primitives (7.1/7.2/7.3/7.4, EV-90/EV-91/EV-92).** The service adds a
read-only merge preview, persistent advisory asset reservations, a content-free document history
view, and a durable role handoff queue; none is a second mutation path.

- `project.mergePreview` (`read`) takes a project document `path` plus caller-supplied `base` and
  `local` JSON values, reads the current document through the same sealed/plaintext document path as
  `project.read`, and returns `clean`, the best-effort `merged` JSON, `conflicts` with JSON Pointer
  paths and base/local/remote values, and the current `etag`. Objects merge per key; arrays are
  atomic; scalar clashes, add/add clashes, delete/modify clashes, type mismatches, and differing
  array edits become conflicts. A conflicted result prefers the local value but `clean: false` means
  the caller must not apply it. Applying still uses the existing typed API write with `expectedEtag`.
  The method is also available as `voyabon merge` (service mode, or a local `--remote FILE` mode).
- `asset.lock|unlock|lockStatus` (`write`, `write`, `read`) reserve an asset id for one token. The
  store is `<project>/.voyabon/asset-locks.json` (file `0600`, directory `0700`, atomic replacement,
  4 MiB cap, at most 4096 reservations) with a sibling `asset-locks.lock` for cross-process advisory
  locking. Entries record the asset id, owner token id/name/role, optional note, and a monotonic
  sequence; there are no timestamps, so outputs stay deterministic. A reservation held by a revoked
  or missing token is reported as `stale` and can be taken over; an admin may break an active lock
  with `force: true`.
- Enforcement covers `asset.update`, `asset.reimport`, and `asset.delete`: the operation fails with
  `asset-locked` before a queued preview is created and again at dispatch. Queued approvals execute
  with the submitting token's identity for lock checks, so the admin decision does not inherit or
  bypass the owner's reservation. Lock operations themselves are never queued (they are metadata),
  even for queue-mode tokens.
- Limits: reservations are advisory. Embedded CLI/GUI API calls bypass the service and therefore the
  lock store; same-UID processes remain outside the boundary. Lock metadata (asset ids, token names,
  notes) is plaintext under `.voyabon/`. Releasing is explicit; there is no wall-clock expiry.
- `project.history` (`read`) returns the audit-backed change timeline for one `path`, one `asset`, or
  the whole project. Document-change audit lines add content-free metadata: `change`, the
  project-relative `document` or `asset` id, the resulting `etag`, `token_role`, and `approval_id`.
  No document content, JSON values, paths beyond the document path, or params are stored, so sealed
  projects keep plaintext out of `.voyabon/` history. The method scans a bounded 8 MiB tail window,
  returns at most 500 entries (default 100) with `limit`/`before` paging and `truncated`, skips
  malformed lines, and computes a `previous_etag` chain. It does not require the sealed worktree, so
  it stays available while the vault is locked. Compile and seal/unseal are project-wide events
  (they have no single document path). `voyabon history` reads the audit log directly in
  local mode (optional `--audit-log`) or calls the scoped method with `--token`.
- `handoff.create|list|get|accept|decline|complete|cancel` (`write` except `list`/`get`, which are
  `read`) move coordination responsibility for one card/deck/template/asset to a role. The store is
  `<project>/.voyabon/handoffs.json` (file `0600`, directory `0700`, 4 MiB cap, at most 4096
  entries) with a sibling `handoffs.lock` for cross-process advisory locking. Entries record the
  target kind/id, the derived project document or asset id, the source token identity, `to_role`,
  optional note and etag snapshot, state, assignee, closer, and short transition notes; there are no
  timestamps, so outputs stay deterministic. Ids are monotonic (`hnd_<n>`).
- Handoffs are role-targeted: any token whose role matches `to_role` may accept or decline a pending
  handoff; the assignee completes it. The creator may cancel while pending, and an admin may cancel
  any open handoff. Admin `force: true` can accept/decline/complete across roles. One `pending` or
  `accepted` handoff may exist per target; terminal entries are pruned oldest-first at the cap.
  A handoff may target an object that does not exist yet (for example a requested new card), and it
  never validates or stores document content.
- Handoffs are **advisory coordination**, not authorization or locking. They do not grant scopes,
  block writes, reserve assets, or bypass approvals; `asset.lock` and the approval queue remain
  authoritative. `handoff.create` and the other handoff methods are never queued as approvals, even
  for queue-mode tokens.
- Handoff mutations add `change: "handoff"`, the target `document`/`asset`, and `handoff_id` to the
  audit line. They appear in the target's `project.history` timeline but are excluded from the
  content-etag chain. The methods do not require project data, so they remain available for sealed
  projects while the vault is locked. Notes and target ids are plaintext metadata under
  `.voyabon/`; do not put secrets in a handoff note. `voyabon handoff list|get|create|accept|
  decline|complete|cancel` is the CLI adapter and supports `--mine`, role/state/target filters, and
  `--force` for admins.
- The end-to-end workflow, ETag discipline, merge/apply procedure, review checklist, sealed-project
  review, and troubleshooting are in [`collaboration.md`](collaboration.md) (EV-94).

## 5. Audit

Every call appends one canonical JSON line to `<project>/.voyabon/audit.jsonl` (directory `0700`,
file `0600`). Sequence numbers continue across restarts. There are no timestamps, so fixed call
sequences remain byte-deterministic; the audit is not a wall-clock activity feed.

```json
{"approval_id":"","change":"update","client":"voyabon-cli","client_version":"1.13.0","decision":"allowed","document":"cards/spark.json","error":"","etag":"0x...","method":"card.update","outcome":"ok","params_hash":"0x...","required_scopes":["write"],"seq":7,"token_id":"tok_...","token_name":"designer","token_role":"designer"}
```

- Both allowed and denied calls are recorded. Queued writes start as `decision: "pending"`,
  `outcome: "pending"`; rejections record `decision: "denied"`, `outcome: "rejected"`.
- `approval_id` is empty for ordinary calls and set for the enqueue, decision, and execution lines.
  `handoff_id` is set on handoff lifecycle lines.
- Document-change calls add `change`, `document`/`asset`, `etag` (on success), and `token_role`; the
  same fields are persisted on approval entries so the enqueue and execution lines stay linked.
  Handoff calls add `change: "handoff"`, the target `document`/`asset`, and `handoff_id`. Legacy
  lines without these fields remain readable and are simply absent from the history view.
- The token secret and raw params are never recorded; `params_hash` is a stable FNV-1a 64
  non-cryptographic hash used for correlation only.
- **Hash scope (AUD-P2-06):** ETags, `params_hash`, asset `contentHash`, sealed-manifest
  `plaintext_etag`/`sealed_etag`, replay checksums, and package/manifest hashes are fast FNV-1a 64
  identifiers for deterministic change detection and correlation. They are not collision-resistant
  and do not authenticate or protect integrity; sealed-object confidentiality/authenticity comes from
  the libsodium AEAD/key-envelope cryptography. If collision resistance is required later (for
  example a content-addressed asset store), use SHA-256 rather than these identifiers.
- `service.hello` hashes redacted params (the token is removed).
- Authentication failures have an empty `token_id` and the reason in `error`.
- The service fails closed if the audit log cannot be opened. A failed append is reported as an
  internal error (the operation may already have been executed; the audit remains append-only).

`.voyabon/` is Git-ignored.

## 6. Path policy

The service is bound to one canonical project root. Path-shaped parameters behave as follows:

- `asset.import` / `asset.reimport` sources must be a regular file under the project or an explicit
  `--import-root`; absolute paths are accepted only when they resolve inside an allowed root.
- Replay log paths and report/log outputs must resolve inside the project. Relative paths are
  interpreted relative to the project root; `..` and symlink escapes are rejected.
- Missing output parents are created inside the project and set to `0700`.
- The service never accepts arbitrary filesystem paths for project data.

## 7. Caps

Default limits (configurable on `voyabon-service`):

| Limit | Default |
|---|---|
| Request line | 1 MiB |
| Response | 8 MiB |
| Simulation matches per call | 4096 |
| Concurrent connections (per listener) | 32 |
| Unauthenticated handshake | 5000 ms |
| Authenticated connection idle timeout | 300000 ms |
| Service client request deadline | 30000 ms |
| MCP HTTP total request deadline | 5000 ms |
| MCP HTTP worker threads | 4 |
| Simulation jobs | 64 |
| Pending approvals | 100 |
| Retained approval entries | 200 |
| Approval store size | 16 MiB |

The API-level balance/matchup caps still apply. The service cap is enforced before dispatch.

## 8. Invariants and tests

P5.1/P5.2 tests assert:

- missing, wrong, malformed, revoked, and wrong-project tokens fail closed;
- the scope matrix is enforced per method, including simulate-only tokens and dynamic writes
  (`check.run` compile, simulation log paths);
- agent queue tokens queue writes, can read/simulate, and cannot bypass approval;
- queued writes are previewed with structured diffs and leave the project unchanged;
- approval decisions are exactly-once, stale approvals require re-review, and revoked owners fail;
- interrupted executions become `failed` and are never retried;
- pending approvals persist across restarts; the queue cap and malformed-store paths fail closed;
- revocation takes effect mid-session;
- path traversal, outside imports, missing paths, and absolute escapes are rejected;
- oversized frames, malformed JSON, and unauthenticated calls are rejected;
- the audit sequence is monotonic across restarts, redacts secrets, records `approval_id`, and
  records client identity;
- Unix socket permissions are `0600`; non-loopback binds fail;
- token-store, approval-store, and audit permissions are user-only.
- P5.3 modern HTTP tests assert: unauthenticated `server/discover` is allowed but all other methods
  require a Bearer token; invalid tokens are 401; `MCP-Protocol-Version`/`Mcp-Method`/`Mcp-Name`
  mismatches are 400/`-32020`; unsupported versions are 400/`-32022`; non-loopback `Origin`/`Host`
  are 403; scope-filtered tool lists hide unusable tools; write calls with a read-only token are
  audited and denied; queued writes return `approval_required` and do not mutate until approved;
  resources/prompts/skill resources are read-only and cannot bypass scopes; skill references are
  contained under the skill directory; GET/DELETE are 405; oversized/malformed requests are
  rejected; the HTTP parser is fuzzed; a stalled client returns 408 without blocking concurrent
  requests; upstream calls and long simulations exceeding the deadline return 408
  `request-timeout`; `voyabon-service` client calls return structured `request-timeout` errors;
  and authenticated idle connections close and free their `maxConnections` slots.

## 9. Threat model (honest limits)

**Protects against:**

- an agent that is given only a scoped token, accidentally or deliberately trying a method outside
  its scopes;
- silent writes: every write is previewed, auditable, and (for queued tokens) approvable;
- path traversal and accidental import of arbitrary files;
- a stale/revoked token after the operator revokes it;
- approving content that changed since it was reviewed (stale re-review).

**Does not protect against:**

- same-user processes reading `~/.config/voyabon/services/` or the socket, or editing
  `.voyabon/approvals.json`; file permissions do not isolate processes running as the same user;
- root/sudo, memory/key theft, ptrace, or a compromised host;
- an authorized token exfiltrating data it is allowed to read;
- traffic analysis on loopback when TCP is enabled (tokens travel in plaintext);
- the opt-in modern MCP HTTP listener: it is plaintext loopback HTTP without OAuth/TLS; it is not
  internet-facing, and a same-user/loopback observer can see Bearer tokens. Do not expose it.

Strong isolation requires a separate OS user/container and, for sealed projects, the Phase 6
service boundary. The service is a policy and audit layer, not a sandbox. On the current WSL image
there is no TPM (`/dev/tpm*` absent) and no Secret Service keyring, so a passphrase-unlocked key held
by the service process is the realistic default; TPM/keyring unlock is optional on other platforms.
This does not change the same-user limit.

Platform differences (Phase 9): Windows uses NTFS ACLs (owner-only DACLs, not `0600`), `LockFileEx`
instead of `flock`, AF_UNIX/TCP transport, and best-effort core-dump suppression; macOS uses
`SO_NOSIGPIPE`, `sun_len`, and shorter UDS paths (P9.5 runs the POSIX service/vault suites on
`macos-26` arm64); SteamOS is immutable and runs the editor from Flatpak/Steam; Googlebook OS is
supported through its Terminal app's Debian Linux VM and has variable GPU acceleration (ChromeOS
is dropped in EV-118). These are documented in [`platforms.md`](platforms.md) and
[`googlebook.md`](googlebook.md); Windows and macOS parity is test-covered, while SteamOS
hardware/display and Googlebook OS Terminal VM behavior are unverified and deferred as best-effort
external validation (EV-122), so do not claim them verified.

## 10. Platform note

P5.1 implements POSIX Unix sockets and loopback TCP. The verified execution targets are native
Linux/WSL and, since P9.5, macOS 26 arm64 with the `SO_NOSIGPIPE`/`sun_len` fixes (59/59 tests,
including the service/vault suites). Phase 9 (EV-97) adds the Windows transport: AF_UNIX (Windows 10
1803+) with a short `%LOCALAPPDATA%` socket path and a loopback-TCP fallback, `LockFileEx`,
owner-only DACLs, `MoveFileEx` atomic replacement,
`BCryptGenRandom`/libsodium randomness, and reparse-point-safe containment. P9.0 provides the
platform-side socket, file-lock, atomic-write, randomization, and UTF-8 argv primitives. P9.2
(EV-102/EV-103) adds protected owner-only DACLs for private files, directories, lock files, and
sockets, plus the Windows AF_UNIX/TCP service transport and MCP HTTP endpoint; the full
service-backed suite passes on Windows. Windows ACLs are not `0600`/`0700`;
Administrators/SYSTEM can bypass them, and core-dump suppression is best-effort
(`dump_policy_best_effort`). See [`platforms.md`](platforms.md) for the matrix and
[`known-issues.md`](known-issues.md) Q-21/Q-22.

## 11. MCP boundary (P5.3 local; external P5.7)

The existing MCP server remains a separate stdio process (`2025-06-18`), and P5.3 adds a
**local modern** surface over loopback Streamable HTTP (`2026-07-28`) hosted by the
service:

- `server/discover` advertises supported versions, capabilities, and identity. Every request carries
  `_meta` (`protocolVersion`, `clientInfo`, `clientCapabilities`); results carry `resultType`.
- Streamable HTTP uses `MCP-Protocol-Version`, `Mcp-Method`, and `Mcp-Name` headers; the server
  rejects mismatches (`-32020`) and unsupported versions (`-32022`), validates `Origin` and `Host`
  against loopback, and binds only loopback.
- `Authorization: Bearer` maps to the existing per-project token scopes, approval mode, revocation,
  and audit. This is an implementation-specific local auth extension; it is not OAuth 2.1
  conformance. An invalid token is 401; a missing scope is audited and returned as a tool error.
- The HTTP layer calls the service through its own public `service::Client` endpoint
  (`hello` + mapped method), so scopes, the approval queue, path policy, and audit are not
  reimplemented. Queued writes return `approval_required` and do not mutate.
- Resources (`voyabon://...`) and prompts are read-only context/workflow templates. They never grant
  authority, bypass scopes, or expose tokens/approval params. Project/docs reads require `read`;
  tools remain allowlisted and scoped.
- No sessions, GET streams, SSE/subscriptions, MRTR, or tasks. The endpoint is plaintext loopback
  HTTP with JSON responses; closing the connection is cancellation.
- External internet-facing MCP is P5.7 and requires OAuth 2.1 resource-server behavior: Protected
  Resource Metadata, authorization-server discovery, PKCE, resource/audience validation, `iss`
  validation, CIMD (DCR fallback), TLS, and per-tool scopes. Do not expose the local endpoint
  publicly or claim remote MCP support before that lands.

## 12. Phase 6 vault boundary (complete: service-held key, sealed object APIs, Shamir recovery, isolation guidance, metadata policy)

`voyabon-vault` implements the headless crypto boundary (EV-79): Argon2id master keys, project-KEK
wrap/unwrap, per-object DEKs, XChaCha20-Poly1305 secretstream, versioned context-bound headers, and
crypto-shredding. EV-80 adds canonical key-envelope JSON with passphrase unlock and atomic
`0600`/`0700` sealed-object file I/O with bounded reads and vault fuzz targets. EV-82/EV-83 add the
service-held key, admin `vault.*` lifecycle, scoped `object.list|read|write|delete|history|diff`,
bounded sealed history, master-key rotation, and forced re-key cleanup; EV-84 adds one-time,
project-bound recovery codes; EV-85 adds page-level key `mlock`, core-dump suppression, and idle
auto-lock. EV-86 adds opt-in sealed projects: project documents migrate to ciphertext under
`sealed/`, and while the vault is unlocked the typed API is served from `.voyabon/worktree`.
EV-87 adds project-KEK rotation (journal-backed header rewrap, manifest rehash, and a fresh
recovery code), `object.view`/`project.view` code-like views with schema diagnostics,
`project.list|read|diff`, and the CLI diff/export adapters; Phase 7 adds `project.mergePreview`,
`asset.lock|unlock|lockStatus`, `project.history`, and `handoff.*` (section 4), and EV-94 adds the
Git-plus-API review guide in [`collaboration.md`](collaboration.md). EV-88 completes Phase 6 with
optional 2-of-3 Shamir recovery shares, explicit isolated-deployment guidance, and the
metadata-leakage policy (sections 13 and 14).

- **Service-held key:** `VaultKeyHolder` keeps the unlocked project KEK in service memory behind a
  mutex and zeroizes it on `vault.lock`/exit. Keys are page-locked with best-effort `sodium_mlock`
  and re-locked after moves; `vault.status` reports `key_mlocked`. Clients never receive key
  material. Status exposes lock state, key id, project id, envelope path, idle timeout/remaining
  time, and the last lock reason. Locked vaults return `vault-locked` before object existence is
  checked.
- **Process and idle hardening:** `Server::start()` lowers `RLIMIT_CORE` to 0 (failing closed) and
  clears Linux `PR_SET_DUMPABLE`, so a service crash cannot write key material to a core dump;
  `service.status` reports both controls. The key holder auto-locks after
  `vaultIdleTimeoutMs` (default 900000 ms, `0` disables; `--vault-idle-timeout-ms`) with no
  successful key use; a watchdog zeroizes the key and appends `vault.lock` / `error: "idle-timeout"`
  to the audit log. Metadata-only `object.list`/`object.history` and `vault.status` do not refresh
  the timer. A request that arrives between ticks still observes `vault-locked`.
- **Admin lifecycle:** `vault.create` (fresh envelope + unlock; `force` replaces the envelope and
  removes prior ciphertext; `recoveryMode: "code"|"shares"` selects the recovery encoding),
  `vault.unlock`, `vault.recover` (one code or a threshold of shares), `vault.recovery`,
  `vault.recoveryShamir`, `vault.rotate`
  (rewrap the KEK under a new passphrase), `vault.rotateProject`, `vault.lock`, and `vault.status`
  require `admin`. Passphrases, recovery codes, and recovery shares are never queued for approval;
  all are erased from audit params before hashing.
- **Sealed objects:** `object.list|read|write|delete` operate on canonical virtual paths under
  `.voyabon/objects`; paths reject absolute/traversal/odd segments. Plaintext is capped at 1 MiB and
  is accepted as text or `0x` hex. `expectedEtag` provides optimistic concurrency. Queue-mode
  `object.write`/`object.delete` are previewed and enqueued; nothing mutates before approval.
  `object.delete` authenticates the object first and removes every revision.
- **Sealed projects (EV-86):** `project.sealStatus` (read) reports the manifest and working-tree
  state; `project.seal` and `project.unseal` require `admin` and an unlocked vault. Sealing covers
  `project.json`, `match_config.json`, `duel.json`, optional `campaign.json` (EV-158; older sealed
  manifest readers reject manifests containing it), `cards/**`, `decks/**`, `templates/**`, and
  `assets/**` (not the derived `.cache`) with caps of 4096 files, 64 MiB per file, and 512 MiB total;
  symlinks are rejected. Document requests hold a shared lock; seal/unseal/lock take it
  exclusively so migration cannot race an API call. Ciphertext lives in `sealed/objects/<path>.sealed` with a canonical
  `sealed/manifest.json` (persistent project id, sorted paths, plaintext/sealed hashes; format v2
  writes the id, v1 manifests remain readable and keep their stored id); `sealed/` is
  Git-visible, unlike `.voyabon/`. While unlocked, the service roots the typed API at
  `.voyabon/worktree` (0700/0600), reseals changed files after every successful document write, and
  removes the tree on `vault.lock`, idle lock, shutdown, and startup. `vault.create` is refused while
  sealed. Unseal verifies every object before writing, refuses to overwrite existing plaintext, and
  restores the docs before removing the sealed store. The working tree is plaintext and same-UID
  readable while unlocked; a crash between a write and the next reseal loses the newest edit because
  startup removes the tree; manifest paths/sizes and `.voyabon` state still leak. Embedded CLI/GUI/
  stdio-MCP file access is not supported for a sealed project; use the service.
- **Concurrency (EV-124):** project mutations serialize behind one process-wide recursive mutation
  guard (`projectMutationMutex`) in dispatch; approval execution holds it across the precondition
  recheck and dispatch so concurrent clients and approvals cannot interleave read-modify-write
  updates or race a queued write's snapshot. Reads remain lock-free and rely on atomic writes and
  ETags; the final step still assumes one service process per project.
- **History and diff:** writes archive the prior sealed bytes under `.voyabon/history` (20 revisions,
  atomic 0600 files, numeric ordering, no timestamps). `object.read` accepts an `etag` to open a
  historical revision; `object.history` lists current + past metadata; `object.diff` returns
  deterministic text-line and JSON-Pointer changes (or `binary: true`). History metadata works while
  locked; reading/diffing content requires an unlocked vault. Paths, sizes, revision counts, and
  timestamps still leak, as documented below.
- **Rotation:** `vault.rotate` rewraps the project KEK under a fresh Argon2id master key and
  re-unlocks to verify. Ciphertext and per-object DEKs are unchanged, so rotation is cheap and keeps
  existing objects readable; the old passphrase stops working. `vault.rotateProject` generates a new
  project KEK, rewraps every object/history/sealed-project header without re-encrypting payloads,
  refreshes manifest sealed hashes, and writes a fresh recovery code when the old envelope had one.
  A 0600 journal stores the original headers and old envelope; `vault.unlock` completes or rolls
  back an interrupted rotation before materializing a sealed working tree.
- **Code-like views and export:** `object.view`/`project.view` return the decrypted pretty JSON
  text, canonical JSON, inferred project-file schema, and parse/schema diagnostics with line/column
  locations; `project.list|read|diff` expose the sealable document set through scoped service calls.
  Full inline project reads cap at 4 MiB; larger documents use 1 MiB `offset`/`length` hex chunks,
  and `project.view` omits the view body above 4 MiB. `voyabon diff` and `voyabon export
  --plaintext` are CLI adapters over those authorized calls; both require a token with the `read`
  scope (scopes are independent, so `admin` alone is not enough) and the unlocked-key requirement
  for content; they do not bypass scopes or the unlocked-key requirement. Export refuses symlinked destinations, targets, and parent components,
  and writes each file atomically with owner-only permissions (0600 on POSIX; a protected
  current-user DACL on Windows) after verifying permission setup succeeded. Same-UID processes and
  administrators can still read exported plaintext because file permissions are not a process
  boundary; treat the output directory as inside the same-UID boundary and delete it after review,
  or use a separate user/container for strong isolation.
- **Key hierarchy:** master key (Argon2id-derived passphrase or random platform key) wraps a
  per-project KEK; the KEK wraps a random per-object DEK; the DEK encrypts the object. Key IDs and
  format versions are in the object header.
- **Cipher:** XChaCha20-Poly1305 secretstream via libsodium by default; XAES-256-GCM if AES is
  required. Plain AES-256-GCM with random 96-bit nonces is not the default for long-lived project
  keys. Chunk large objects; bind project id, path, version/ETag, header version, and key id as AAD.
- **KDF bounds (EV-124):** `KeyEnvelope::fromJSON` and `deriveMasterKeyWithSalt` share explicit
  bounds in `vault.hpp`: `ops_limit` 1..16, `mem_limit_bytes` 8 MiB..1 GiB, parallelism 1
  (defaults 2 / 64 MiB). A tampered envelope outside those bounds is rejected with structured
  `invalid-envelope`/`invalid-argument` errors instead of making admin unlock stall or OOM.
- **Unlock:** passphrase + service-held key is the default on WSL (no TPM/Secret Service). Optional
  OS keyring/TPM where available. Zeroization, page-level `mlock`, core-dump suppression, and idle
  lock are delivered; same-UID access to an unlocked process remains outside the boundary. The
  service never returns the KEK to clients.
- **Deletion:** crypto-shredding by destroying the per-object DEK (or project KEK) is the deletion
  model; overwriting is unreliable on SSDs/CoW. The service removes the sealed object and every
  history revision on delete; backups may retain old ciphertext/keys, so the retention boundary
  must still be documented.
- **Recovery:** `vault.create` optionally (default on) adds a second project-KEK wrap under a fresh
  random 256-bit key and returns a one-time `VYB1-...` code (Crockford base32 + 4-byte project-bound
  checksum). The code is never written to disk. `vault.recover` unlocks with the code and removes the
  wrap, so the code is one-shot; `vault.recovery` mints a new code while the vault is unlocked, and
  `vault.rotate` preserves the existing wrap. Recovery bypasses Argon2id because the code is already
  high entropy.
- **Shamir shares (EV-88):** `vault.create` with `recoveryMode: "shares"` or `vault.recoveryShamir`
  splits a fresh 256-bit recovery key into three `VYS1-...` shares with threshold 2 (any two
  reconstruct it; one share reveals nothing). Each share is a Crockford-base32 payload carrying the
  share index, threshold, total, and a project-bound 4-byte checksum; duplicate indexes, insufficient
  or excess shares, mixed sets, wrong-project shares, and tampered checksums fail before any key
  material is returned. `vault.recover` accepts `recoveryShares` instead of `recoveryCode`, consumes
  the wrap so the set is one-time, and `vault.rotateProject` re-mints shares when the envelope is in
  share mode (a single code otherwise). Code and share modes are mutually exclusive; losing more
  than `total - threshold` shares is permanent data loss.
- **Recovery limits:** losing all recovery material is permanent data loss. Store shares separately
  from the passphrase and from each other; a share is equivalent to a key fragment, and any two
  shares together are equivalent to the recovery code. Backup copies of the envelope or shares
  extend the exposure window, and old ciphertext in backups is not covered by crypto-shredding.
- **Limits:** same-UID malware can call the service with a stolen token or influence an unlocked
  process; root/key theft is out of scope. Strong isolation requires a separate service user or
  container (section 13). Paths, sizes, revision counts, timestamps, and the sealed-project manifest
  leak by design; the explicit policy is in section 14. The unlocked sealed-project working tree is
  plaintext on disk and must be treated as inside the same-UID boundary. The project id is
  persistent: generated randomly (`proj_<32 hex>`) and stored in `project.json`, mirrored in
  `sealed/manifest.json` format v2, with legacy v1/path-derived ids migrated when first unlocked or
  created. Moving, cloning, or checking out a sealed project at another path therefore keeps the
  manifest and object AAD valid; lock the vault and stop the service before moving files so a stale
  working tree is not left behind.
- **Audit/tests:** audit unlock/lock/rotate/export/shred without secrets; KATs, tamper/truncation/
  reorder/wrong-AAD/wrong-key tests, plaintext-absence scans, and vault envelope/sealed-object fuzz
  targets (EV-80). EV-82/EV-83 add service path/scope, locked-vault, history/diff, rotation, audit
  redaction, delete-shredding, and forced-rekey tests; EV-84 adds recovery checksum, project-binding,
  one-shot consumption, re-minting, and rotation-preservation tests; EV-85 adds key mlock/move/reset,
  idle lock/countdown refresh, synthetic lock audit, and core-dump/dumpability status tests; EV-86
  adds sealed-project lifecycle, write-through reseal, tamper refusal, re-key refusal, and
  idle-working-tree cleanup tests plus a manifest fuzz target; EV-88 adds Shamir any-two
  reconstruction, insufficient/duplicate/mixed/tampered/wrong-project share rejection, code/share
  mode separation, rotation-preservation, audit redaction, and a share-parser fuzz target.

## 13. Isolated-service deployment guidance (Phase 6, EV-88)

The service is a policy/audit boundary, not an OS sandbox. The key-holding process and its clients
share the same UID in the default setup, so any process running as that user can read the project,
the socket, the token store, and the unlocked `.voyabon/worktree`. Use stronger isolation when the
project or its key must survive a compromised agent process.

**Recommended deployment: a dedicated container or VM.** Run `voyabon-service` and the clients that
need its socket inside the same container (or VM), with only the project directory (and the chosen
state directory) mounted. Agents run inside that boundary with a scoped token; no agent runs on the
host with the service user's filesystem access. Keep the container image disposable and do not bake
tokens, the key envelope, or recovery shares into it. One project per service instance.

**Separate OS user.** A dedicated, non-interactive service user owns the project and the token
store. This only isolates clients that are outside that user if they reach the service through a
mediator: the Unix socket is created `0600`, so clients running as another user cannot connect
directly. Either run the clients inside the same container/user, or add an authenticated broker or
socket-activation proxy; the repository does not ship one. Do not weaken the socket to group/world
access as a shortcut.

**Do not expose the transport.** The optional loopback TCP listener and the modern MCP HTTP endpoint
are plaintext bearer-token transports with no TLS/OAuth; bind loopback only, never a routable
interface, and keep the container network private. External MCP remains P5.7.

**Host hardening.** Give the service user a memlock limit high enough for the key pages (`ulimit -l`;
`vault.status.key_mlocked` reports the actual result), keep core dumps disabled (checked at start),
and do not run the service under a debugger or with `ptrace`-attached agents. Protect the key
envelope, recovery material, and `.voyabon` state; `sealed/` ciphertext is Git-visible by design.
The default envelope path is the Git-ignored `<project>/.voyabon/key-envelope.json`; the admin
`envelopePath` parameter may only relocate it within the project boundary (see section 14).
Backups must cover `sealed/` plus the key envelope (and recovery material) separately; losing the
envelope and all recovery material is permanent data loss, and backups retain old ciphertext after
deletion.

**Honest result.** Same-UID isolation is not achieved by the current default. A container/VM or a
separate user plus a mediated transport is the boundary; without one, treat the service as an audit
and accidental-write control, not as protection from hostile code running as the same user.

## 14. Metadata-leakage policy (Phase 6, EV-88)

Sealed projects protect document contents, not their metadata. Phase 6 deliberately keeps the sealed
manifest readable so Git review, diffing, and repair remain possible; the accepted leak is:

| Surface | Visible metadata |
|---|---|
| `sealed/manifest.json` | format version 2 project id, every sealed path, plaintext/sealed byte counts, FNV content hashes |
| `sealed/objects/**` | ciphertext paths and sizes (object names derive from document paths) |
| `.voyabon/objects`, `.voyabon/history` | virtual object paths, sizes, etags, revision counts |
| `.voyabon/key-envelope.json` | project id, KDF algorithm/params/salt, master/recovery key ids, wrapped-key ciphertext (default project-local state; `project.json` carries the same persistent project id) |
| `.voyabon/audit.jsonl`, `approvals.json`, rotation journal | method names, scopes, decisions, params hashes, approval metadata, original headers while rotation is pending |
| Plaintext side state | logs, reports, skills, docs, and GUI state are not sealed |

The policy is **accept and disclose** for Phase 6:

1. Path names, directory structure, file counts/sizes, and content hashes can reveal topic, card
   names, deck composition, or asset provenance even though the bytes are encrypted. Treat a sealed
   project's file layout as public to anyone who can read the repository.
2. Do not seal projects whose file names or sizes are themselves secrets without renaming them to
   neutral ids first; sealing does not pseudonymize the tree.
3. Do not commit `.voyabon/` (it is Git-ignored), audit logs, reports, or exported plaintext. The
   Git-visible surface for a sealed project is `sealed/` (ciphertext + manifest).
4. The key envelope and recovery material are local service state, not repository content. The
   default envelope is `<project>/.voyabon/key-envelope.json`, inside the Git-ignored `.voyabon/`
   directory (the `envelopePath` admin parameter is project-confined); never commit it. Back it up
   separately (outside the repository, with owner-only permissions) together with the recovery
   material.
5. An encrypted manifest with opaque ids is a possible future hardening, but it is not implemented:
   it would hide paths/sizes at the cost of Git-visible readability, lookup, and repair, and needs
   its own format/decision. Phase 6 does not claim metadata confidentiality.

This policy is a limit, not a defect: ciphertext-at-rest and crypto-shredding remain the guarantee;
metadata minimization is an operational responsibility of the project owner.
