# MCP Conformance & Trust Boundary

This document records the MCP subset Voyabon implements, the trust boundary around
tools, and the conformance evidence. It is the reference for what an agent may rely
on; it is not a claim of full MCP compliance.

- **Implemented protocol versions:** `2025-06-18` (legacy stdio) and `2026-07-28`
  (modern stateless subset: stdio probe + local loopback Streamable HTTP)
- **Transports:** stdio, newline-delimited JSON-RPC 2.0; and opt-in
  `voyabon-service --mcp-http HOST:PORT` with POST `/mcp` JSON responses
- **Servers:** `voyabon-mcp` (stdio, version 1.1.0) and `voyabon-service` (HTTP modern
  surface, version 1.2.0 with code-mode `search`/`execute`, 21 tools there; POST `/mcp` JSON
  responses, service version 1.13.0). Hand-rolled; no MCP SDK dependency. The service's admin
  `vault.*` and scoped `object.*` methods, plus sealed-project `project.seal*`/`project.unseal`
  and the `project.list|read|view|diff|history|mergePreview`,
  `asset.lock|unlock|lockStatus`, and
  `handoff.create|list|get|accept|decline|complete|cancel` adapters,
  are service-only (not MCP tools; the
  vault/object/seal lifecycle methods are also denied in code mode).
- **Last legacy conformance run:** 2026-12-17, TypeScript SDK 2.x
  (`@modelcontextprotocol/client` 2.5.0 + `@modelcontextprotocol/core` 2.5.0), Node 22.24.0.
  The run covers the 19-tool legacy surface and nine schema definitions; the earlier
  2026-12-05 SDK 1.32.2 run (six tools) is superseded. EV-158 added the `campaign` schema kind
  (`get_project_schema` enum/description, service resource `voyabon://schema/campaign`, GUI
  schema list, object-view `campaign.json` mapping; current bundle has ten `$defs`); the
  recorded run above is the historical nine-definition baseline.
- **Modern conformance evidence:** deterministic in-process tests
  (`voyabon-mcp`) and raw-wire HTTP tests (`voyabon-mcp-http`) cover discovery,
  headers, `_meta`, `resultType`, scopes, approvals, resources, and prompts. Do
  not claim full modern SDK conformance from this record.

---

## 1. Supported subset

### Protocol evolution and the P5.3 implementation

| Revision | Shape | Voyabon status |
|---|---|---|
| `2025-06-18` | initialize handshake, sessions, ping/logging, stdio | **implemented** (legacy stdio) |
| `2025-11-25` | OIDC discovery, icons, CIMD, URL elicitation, experimental tasks | not implemented; legacy clients generally fall back |
| `2026-07-28` | stateless core, `server/discover`, per-request `_meta`, `resultType`, header-routed Streamable HTTP, resources/prompts | **implemented locally** (stdio probe + service HTTP); MRTR/tasks/sessions/SSE deferred |
| `2026-07-28` external | OAuth 2.1/PRM/CIMD/TLS, internet-facing | **P5.7, deferred** |

The modern revision removes `initialize`/`notifications/initialized`, `ping`, `logging/setLevel`,
`Mcp-Session-Id`, the HTTP GET stream, `Last-Event-ID` resumability, and server-initiated requests
on SSE. Every request carries protocol version/client identity/capabilities in `_meta`; results
carry `resultType`; servers must implement `server/discover`. Streamable HTTP requires
`MCP-Protocol-Version`, `Mcp-Method`, and `Mcp-Name` headers, validates them against the body, and
uses request-scoped SSE or JSON. Authorization for remote HTTP is OAuth 2.1 (PRM/RFC 9728,
resource/audience, PKCE, CIMD preferred, DCR deprecated).

**P5.3 implementation:** the stdio server is dual-era (legacy `initialize` and modern
`server/discover`/`_meta` requests), and `voyabon-service --mcp-http` hosts the modern
surface on loopback. `Authorization: Bearer` maps to existing project token scopes and
approval modes; this is an implementation-specific local extension, not OAuth
conformance. Responses are JSON (the transport permits the server to choose JSON or SSE;
SSE/subscriptions are deferred). The service audit log and approval queue remain
authoritative. **P5.7** covers internet-facing remote MCP with OAuth 2.1/PRM/CIMD/TLS;
do not claim remote MCP support.

### Legacy lifecycle (stdio)

| Method | Support | Notes |
|---|---|---|
| `initialize` | yes | Returns `protocolVersion`, `capabilities.tools.listChanged=false`, `serverInfo`. |
| `notifications/initialized` | yes | Marks the session initialized. No response. |
| `ping` | yes | Allowed before initialization, per spec. |
| `tools/list` | yes | Advertises only tools the session may use (write tools hidden without `--allow-write`). |
| `tools/call` | yes | Allowlisted dispatch, permission check, structured `isError` results. |
| Any other method | rejected | JSON-RPC `-32601` (`method not found`). |
| Notifications other than `notifications/initialized` | ignored | No response, per spec. |

Requests other than `initialize` and `ping` before initialization are rejected with
`-32600` (`invalid request`). Legacy resources/prompts are not advertised on this path.

### Modern methods (`2026-07-28` subset)

The stdio server supports `server/discover` and the modern tool methods. Resources and
prompts are registered by the service HTTP endpoint (`voyabon-service --mcp-http`).

| Method | Support | Notes |
|---|---|---|
| `server/discover` | yes | `supportedVersions`, capabilities, `serverInfo`, `instructions`, `ttlMs`, `cacheScope`. |
| `tools/list` | yes | Deterministic order, pagination cursor, scope-filtered, `ttlMs`/`cacheScope`. |
| `tools/call` | yes | `content` + `structuredContent`; tool failures use `isError:true`. |
| `resources/list` | yes | Static/index resources; deterministic order and pagination. |
| `resources/templates/list` | yes | Schema/docs/project/examples/reports/skills templates. |
| `resources/read` | yes | Text contents; not found is `-32602`. |
| `prompts/list` | yes | Six workflow prompts; deterministic order. |
| `prompts/get` | yes | Validates required/unknown arguments; invalid is `-32602`. |
| `subscriptions/*`, `completion/*`, `elicitation/*`, MRTR, tasks | no | Advertised as false/absent; not planned for P5.3. |
| `logging/*`, `sampling/*`, `roots/*` | no | Deprecated in `2026-07-28`; not planned. |

Modern requests require `_meta.io.modelcontextprotocol/protocolVersion` and
`clientCapabilities`; `clientInfo` is optional. A missing/invalid `_meta` is `-32602`
(HTTP 400). An unsupported version is `-32022` with the supported list. Requests over
HTTP are stateless: no `Mcp-Session-Id`, no GET stream, no `Last-Event-ID`.

### Error model

| Code | Meaning |
|---|---|
| `-32700` | Parse error: malformed JSON, oversized line, or invalid JSON-RPC envelope. |
| `-32600` | Invalid request: missing method, request before initialization, non-object params. |
| `-32601` | Method not found. |
| `-32602` | Invalid params: missing/invalid `name`, non-object `arguments`. |
| `-32603` | Internal error; details stay in the audit log, never in the client response. |

Tool execution failures are **not** transport errors: `tools/call` returns a normal
result with `isError: true` and a text content block. This is the spec's sanctioned
shape for tool-level failures (validation, permission, missing project, etc.).

### Tool input schemas

Every tool carries a JSON Schema object in `tools/list` under `inputSchema`. Project
file schemas are exported separately by `voyabon schema` and the
`get_project_schema` tool (JSON Schema 2020-12).

---

## 2. Tool surface

| Tool | Permission | Purpose | Hard limits |
|---|---|---|---|
| `create_card` | write | Create a card under `cards/`. Refuses duplicate ids and unsafe filenames. Optional `timing` is `sorcery`/`instant`; optional `kind` is `spell`/`entity` with required `health` in [1, 1000000] for entities; optional `alternative_cost` object (`life`/`discard`); effects follow `duel_effect` (immediate damage/heal/draw/destroy/exile/discard including entity targets, trigger, continuous, condition, keyword). | cost <= 1,000,000; effects <= 64. |
| `add_effect` | write | Append one effect to an existing card and rewrite it. Accepts immediate (player/entity targets, destroy/exile/discard), trigger, continuous, condition, and keyword `duel_effect` shapes and revalidates the whole card with the duel parser. | effects per card <= 64; immediate/trigger/discard per-type totals <= 1,000,000, absolute continuous per-stat totals <= 1,000,000, and one entity target scope per card (duel). |
| `compile_project` | write | Compile `cards/*.dsl` to canonical `cards/*.json`. All-or-nothing writes. | project loader/deck caps apply after compile. |
| `run_simulation` | read | Run N headless matches; deterministic aggregate JSON. | matches <= 1,000,000; jobs <= 64 (0 = hardware). |
| `check_project` | read | Load, validate, and optionally play one match; returns `CheckReport`. Never compiles or writes. | one match, bounded by `match_config.max_ticks`. |
| `get_project_schema` | read | Return the project-file JSON Schema bundle (or one kind, including `asset` metadata and `template`). | static output. |
| `list_assets` | read | List imported image/font assets with hashes, tags, license, source, and paths. | `limit <= 1000`, offset >= 0; sorted by id. |
| `get_asset` | read | Return one asset plus cards/templates that reference it. | one asset; reference scan is project-bounded. |
| `import_asset` | write | Copy an image/font into `assets/`, probe it, and write the sidecar. | source <= 64 MiB; image dimensions <= 8192 and 16,777,216 pixels; tags <= 32. |
| `update_asset` | write | Update tags/license/source with optional ETag. | metadata <= 1 MiB per sidecar; tags <= 32. |
| `delete_asset` | write | Delete an asset; refuses references unless `force=true`. | reference-scanned; optional ETag. |
| `list_templates` | read | List card visual templates with etags and file paths. | `limit <= 1000`, offset >= 0; sorted by id. |
| `get_template` | read | Return one template plus cards that reference it. | one template; reference scan is project-bounded. |
| `create_template` | write | Create `templates/<id>.json` from a template object. | <= 64 layers; canvas 64..4096; validated ids/rects/assets/fonts. |
| `update_template` | write | Replace a template with optional ETag. | same shape/reference limits; optimistic concurrency. |
| `delete_template` | write | Delete a template; refuses card references unless `force=true`. | reference-scanned; optional ETag. |
| `diagnose_replay` | read | Verify a replay log's per-tick checksums or compare two matches; returns the first divergent tick, both states/actions, and checksums. | one/two logs; project-confined in service mode. |
| `search` (service modern only) | read | Search the typed API manifest, `$defs` schemas, the service method surface, and contained docs. | `limit <= 50`; deterministic ranking; docs <= 100 files x 1 MiB. |
| `execute` (service modern only) | read (per-call scopes) | Run a capability-bound JavaScript script against the generated SDK; every host call is scope-checked, audited, and write-queued for queue-mode tokens. | script <= 64 KiB; calls <= 256 (default 32); timeout <= 5 s (default 1 s); 16 MiB memory; output <= 1 MiB (default 128 KiB). |

`check_project` sets `compile=false` deliberately: compilation writes files, so it is
a separate write-permission tool (`compile_project`). An agent can therefore inspect
and diagnose a project without being able to mutate it.

### Transport limit

The stdio transport accepts at most **1 MiB** per line by default
(`McpConfig::maxMessageBytes`, `--max-message-bytes N`). Oversized lines are discarded
and rejected with `-32700`; the server keeps serving subsequent lines. The bounded
reader never buffers more than the configured limit. The same framing entry point is
exercised by the deterministic fuzz gate (`voyabon-fuzz`, Q-02/EV-47; see
[`fuzzing.md`](fuzzing.md)).

### Modern HTTP transport (`voyabon-service --mcp-http`)

- **Endpoint:** `POST http://127.0.0.1:PORT/mcp`; loopback only; JSON responses
  (`Content-Type: application/json`), `Connection: close`, `Cache-Control: no-store`.
- **Headers:** `MCP-Protocol-Version` must match `_meta`; `Mcp-Method` must match the
  body method; `Mcp-Name` is required for `tools/call`, `resources/read`, and
  `prompts/get` (base64 sentinel accepted). Mismatches are HTTP 400 + `-32020`.
- **Auth:** `Authorization: Bearer <token>` maps to the service's existing token store,
  scopes, approval mode, revocation, and audit. Missing/invalid tokens are HTTP 401;
  missing scope on a tool call is audited and returned as a tool error. `server/discover`
  may run unauthenticated; a present-but-invalid token is rejected.
- **Origin/Host:** `Origin`, when present, must be a loopback origin; `Host`, when
  present, must be loopback. Otherwise HTTP 403. This is DNS-rebinding defense.
- **Limits:** 16 KiB headers, 1 MiB body by default (`--max-message-bytes`), 8 MiB
  response (`--max-response-bytes`), 5 s total request deadline (`--mcp-http-timeout-ms`) covering
  request read, authentication, and the upstream service call (stalled uploads, slow upstream calls,
  and long simulations that exceed it return HTTP 408 with `service_code: "request-timeout"`),
  bounded worker pool (default 4 workers,
  `--mcp-http-workers`) with at most `--max-connections` accepted connections, no chunked bodies,
  one `Content-Length`. GET/DELETE return 405; unknown paths 404.
- **JSON-RPC validation:** every legacy, modern, and HTTP request must carry a string
  `"jsonrpc":"2.0"` field; missing, non-string, or different values return `-32600`
  (`invalid-request`) with the request id when present. `jsonrpc` is validated before
  notification/dispatch handling in `McpServer::handleMessage`.
- **Locally handled tools:** `list_skills` and `get_skill` run in the HTTP service bridge but
  enforce the same `read` scope check as resources; a token without `read` receives a
  `missing-scope` tool error.
- **Dynamic write rules:** the service manifest and `api::Client::describe()` publish
  `write_when` for `check.run` (`compile`) and `simulation.massSimulate`/`simulation.balance`
  (`logPath`); the generated SDK/search view carries them so agents can see when a read-class
  call writes. `run_simulation`'s `jobs.maximum` is the fixed cap 64 on every runner (not
  hardware-derived); `seedHashOverride` accepts a 16-digit hex string or non-negative integer.
- **Not implemented:** sessions (`Mcp-Session-Id` is ignored), GET streams,
  `Last-Event-ID`, SSE/subscriptions, MRTR, tasks, and external OAuth. Closing the
  connection is the cancellation signal.
- **Resources:** `voyabon://manifest`, `voyabon://schema/{kind}`,
  `voyabon://docs/{topic}`, `voyabon://project/{kind}/{id}`,
  `voyabon://project/summary`, `voyabon://examples/{kind}/{id}`,
  `voyabon://reports/{kind}`, `voyabon://skills/{name}`, and
  `voyabon://skills/{name}/references/{file}`. Shipped skills are concrete resources in
  `resources/list`; the templates remain the read path. Reads are read-only and require the
  `read` scope for project/docs data.
- **Prompts:** `author-card`, `tune-deck`, `debug-replay`, `review-change`,
  `explain-architecture`, `onboard-contributor`. Prompts are static and embed resource
  links; they never grant authority.
- **Scopes → tools:** read tools need `read`; write tools need `write` (queued tokens
  return `approval_required` and do not mutate); `run_simulation`/`check_project` need
  `simulate`. `admin` does not imply the others.
- **Docs/examples:** `--mcp-docs-root` (repository root in a build tree; installed
  `share/doc/voyabon`) and `--mcp-examples` (showcase project). Missing roots simply
  omit those resources; no data is fabricated.

### What is not rate-limited

There is no wall-clock or cross-request rate limiter. The stdio server is single-threaded, and the
modern HTTP listener processes requests on a bounded worker pool with a bounded connection queue;
every request is individually bounded by the caps and request deadline above, so a client cannot
make one request unbounded. A client can still issue many bounded requests; the deployment controls
that with `--allowed-tools`, `--allow-write`, the audit log, and process-level supervision. This is
an accepted limitation, not a hidden guarantee.

---

## 3. Trust boundary

- **Write authority is opt-in.** Without `--allow-write`, every write-permission tool
  is hidden from `tools/list` and refused at dispatch with a structured error. The
  refusal is audited.
- **Allowlist.** `--allowed-tools name,name,...` hides and refuses anything not listed,
  independent of the read/write split.
- **Path validation.** `create_card` / `add_effect` and asset/template ids accept only lowercase
  letters, digits, `-`, `_`, `.` (max 64 chars), so ids cannot escape `cards/`, `assets/`, or
  `templates/`. Every tool requires an existing project directory; imported source paths are read by
  the API with a 64 MiB cap.
- **Audit log.** Every tool call, allowed or denied, writes one JSONL record with a
  deterministic per-session sequence number, tool, permission, decision, reason, and
  `result_ok`. No timestamps. The log is truncated per server launch.
- **`seedHashOverride`.** This is a deterministic test/replay hook for
  `run_simulation`, not a resource or authority lever. It changes the seeded RNG input
  only; it does not bypass caps, the allowlist, or write gating. It is read-only. It accepts a
  16-digit hex string (`0x...`) or non-negative integer; `run_simulation` returns hex
  `match_checksums` and omits host-dependent `jobs` metadata.
- **No secrets in responses.** Internal exception text is reduced to `internal error`
  for the client; the audit log keeps the reason.

---

## 4. Conformance run (2026-12-17)

Client: official TypeScript SDK 2.x, `@modelcontextprotocol/client` 2.5.0 and
`@modelcontextprotocol/core` 2.5.0, Node 22.24.0. Harness:
[`tests/mcp_conformance.mjs`](../tests/mcp_conformance.mjs). The server was launched
with `--no-audit --allow-write --skills-root <repo>/skills` against a temporary copy
of `projects/cardforge`.

Result:

```json
{
  "client": "typescript-sdk 2.x (client/core 2.5.0)",
  "protocolVersion": "2025-06-18",
  "ping": "ok",
  "tools": [
    "add_effect",
    "check_project",
    "compile_project",
    "create_card",
    "create_template",
    "delete_asset",
    "delete_template",
    "diagnose_replay",
    "get_asset",
    "get_project_schema",
    "get_skill",
    "get_template",
    "import_asset",
    "list_assets",
    "list_skills",
    "list_templates",
    "run_simulation",
    "update_asset",
    "update_template"
  ],
  "schemaDefs": [
    "asset",
    "card",
    "card_template",
    "deck",
    "duel",
    "duel_effect",
    "effect",
    "match_config",
    "project"
  ],
  "skills": 5,
  "check": "ok",
  "simulation": "ok",
  "compile": "ok",
  "unknownMethod": "rejected -32601",
  "writeGate": "denied without --allow-write",
  "ok": true
}
```

The run exercised: initialize + ping; `tools/list` (all nineteen tools, every input schema
is an object); `get_project_schema` (all nine `$defs`); `list_assets`/`list_templates`;
`list_skills` (five shipped skills) and `get_skill` (`card-design`); `check_project`
(`ok=true`); `run_simulation` (4 matches, `valid=true`); `compile_project` on the temp copy;
unknown-method rejection (`-32601`); and the write gate (the same `compile_project` call
is refused without `--allow-write`). The legacy stdio surface still serves `2025-06-18`;
the modern `2026-07-28` HTTP surface is covered by the native `voyabon-mcp-http` tests.
The earlier 2026-12-05 run used `@modelcontextprotocol/sdk` 1.32.2 and covered the
original six tools; this run supersedes it.

### Reproduce

The harness is optional because it needs the real SDK. Copy the harness into a scratch
directory so Node resolves the `@modelcontextprotocol/*` packages there:

```sh
mkdir -p /tmp/voyabon-mcp-conformance && cd /tmp/voyabon-mcp-conformance
npm install @modelcontextprotocol/client@2.5.0
cp /abs/path/to/tests/mcp_conformance.mjs .
MCP_BIN=/abs/path/to/build/src/mcp/voyabon-mcp \
MCP_PROJECT=/abs/path/to/projects/cardforge \
node mcp_conformance.mjs
```

When the script derives the repo `skills/` directory from `MCP_PROJECT`, it passes
`--skills-root` automatically so the skills checks run.

It is not part of `ctest`; the deterministic in-process and stdio gates remain the
required local gate. The SDK run is recorded here as the conformance evidence.

---

## 6. Forward direction (post-v1.0)

MCP remains the compatibility adapter, not the implementation owner. Post-v1.0 Phase 1 (EV-59)
added the typed `voyabon-api` service layer; the curated MCP tools are now thin, allowlisted
adapters over it. The v1.0 tool names, write gate, audit log, caps, and stdio transport stay
compatible; P5.1 added the separate authenticated service with scoped tokens, audit, and path/cap
policy.

P5.3 is implemented: legacy stdio remains, and the service hosts a **local modern**
`2026-07-28` surface over loopback Streamable HTTP with `server/discover`, `_meta`,
`resultType`, header validation, deterministic list ordering, caching hints, resources,
and prompts. It does **not** add external remote MCP; P5.7 (deferred) covers OAuth
2.1/PRM/CIMD/TLS for internet-facing use.

Tool search/progressive discovery is worth adopting: the curated stdio surface has grown to
nineteen tools, and the service-hosted modern surface adds `search`/`execute` (21). The six v1.0
names remain stable; the asset/template/diagnose/skills tools are thin adapters. New tools should be
workflow-oriented, not one-to-one REST wrappers.
Code mode is implemented (P5.6, EV-77): `search`/`execute` are service-only because they need token
scopes and the approval queue; the legacy stdio server does not expose `execute`. Code mode is
optional over the same API and does not replace MCP or create a second mutation path. P5.5 delivered
Agent Skills (`list_skills`/`get_skill` + `voyabon://skills/...`), the transcript eval harness, and
the AI Ops control-plane panel. Resources/prompts remain the P5.3 teaching surface.
