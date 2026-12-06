# Service security and scoped API access

Status: **P5.1 implemented (2026-12-06).** This document describes the authenticated local
service, its token/scope model, audit trail, path policy, and the limits of the guarantee. It is
the reference for Phase 5 slices P5.2-P5.6 and the Phase 6 vault service.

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
```

Only `127.0.0.1`, `localhost`, and `::1` are accepted. Non-loopback addresses are rejected before
bind. There is no TLS: local traffic is plaintext, and same-user processes that can observe the
socket can observe it. TCP is opt-in for clients that cannot use a Unix socket.

Framing is newline-delimited JSON-RPC 2.0 with a 1 MiB request cap and an 8 MiB response cap by
default. Batch requests are rejected. The first request must be `service.hello`; unauthenticated
connections are closed after the handshake timeout (default 5 s).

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

- `read`: project/card/deck/asset/template inspection, schema, replay listing/seek, asset thumbnails.
- `write`: card/deck/asset/template mutations, DSL compilation, writing replay logs.
- `simulate`: `check.run`, `simulation.run`, mass simulation, balance, matchup, archive.
- `admin`: `service.shutdown` and future token/approval administration.

Some methods require more than one scope. `simulation.archive` requires `simulate` and `write`.
A manifest of every method and its scopes is available locally:

```sh
voyabon service manifest
```

`service.ping` requires no scope. `service.status` and `service.manifest` require `read`.

## 4. Approvals (P5.1 seam)

Tokens can carry `approval: auto` or `approval: queue`. In P5.1, queued **write** operations are
rejected with `approval-required` (JSON-RPC `-32003`) and audited with `decision: denied`,
`outcome: pending`. Reads and simulations still work for an agent token. P5.2 replaces this stub
with the approval queue, structured diffs, and exactly-once decisions.

## 5. Audit

Every call appends one canonical JSON line to `<project>/.voyabon/audit.jsonl` (directory `0700`,
file `0600`). Sequence numbers continue across restarts. There are no timestamps, so fixed call
sequences remain byte-deterministic; the audit is not a wall-clock activity feed.

```json
{"client":"voyabon-cli","client_version":"1.0.0","decision":"allowed","error":"","method":"card.list","outcome":"ok","params_hash":"0x...","required_scopes":["read"],"seq":7,"token_id":"tok_...","token_name":"designer"}
```

- Both allowed and denied calls are recorded.
- The token secret and raw params are never recorded; `params_hash` is a stable FNV-1a hash.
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
| Concurrent connections | 32 |
| Unauthenticated handshake | 5000 ms |
| Simulation jobs | 64 |

The API-level balance/matchup caps still apply. The service cap is enforced before dispatch.

## 8. Invariants and tests

P5.1 tests assert:

- missing, wrong, malformed, revoked, and wrong-project tokens fail closed;
- the scope matrix is enforced per method, including simulate-only tokens;
- agent queue tokens cannot write but can read/simulate;
- revocation takes effect mid-session;
- path traversal, outside imports, missing paths, and absolute escapes are rejected;
- oversized frames, malformed JSON, and unauthenticated calls are rejected;
- the audit sequence is monotonic across restarts, redacts secrets, and records client identity;
- Unix socket permissions are `0600`; non-loopback binds fail;
- token-store and audit permissions are user-only.

## 9. Threat model (honest limits)

**Protects against:**

- an agent that is given only a scoped token, accidentally or deliberately trying a method outside
  its scopes;
- silent writes: every write is audited (and will be approvable in P5.2);
- path traversal and accidental import of arbitrary files;
- a stale/revoked token after the operator revokes it.

**Does not protect against:**

- same-user processes reading `~/.config/voyabon/services/` or the socket; file permissions do not
  isolate processes running as the same user;
- root/sudo, memory/key theft, ptrace, or a compromised host;
- an authorized token exfiltrating data it is allowed to read;
- traffic analysis on loopback when TCP is enabled (tokens travel in plaintext).

Strong isolation requires a separate OS user/container and, for sealed projects, the Phase 6
service boundary. The service is a policy and audit layer, not a sandbox.

## 10. Platform note

P5.1 implements POSIX Unix sockets and loopback TCP. The repository's supported execution target is
native Linux/WSL. A Windows transport (Winsock/Unix-socket support) is not implemented in this
slice and must be added before claiming Windows service support.
