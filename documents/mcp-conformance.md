# MCP Conformance & Trust Boundary

This document records the MCP subset Voyabon implements, the trust boundary around
tools, and the conformance run against a real MCP client. It is the reference for
what an agent may rely on; it is not a claim of full MCP compliance.

- **Protocol version:** `2025-06-18`
- **Transport:** stdio, newline-delimited JSON-RPC 2.0 (one JSON object per line)
- **Server:** `voyabon-mcp` (`src/mcp/`), hand-rolled; no MCP SDK dependency (current version 1.0.0)
- **Last conformance run:** 2026-12-05, TypeScript SDK `@modelcontextprotocol/sdk` 1.32.2. The run
  predates the 1.0.0 version bump and the Phase 3 asset/template tools; framing, lifecycle, and the
  original six tools are unchanged.

---

## 1. Supported subset

### Lifecycle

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
`-32600` (`invalid request`).

### Explicitly not implemented

`resources/*`, `prompts/*`, `sampling/*`, `roots/*`, `logging/*`, `completion/*`,
subscriptions, HTTP/SSE transports, and JSON-RPC batching. The server advertises only
the `tools` capability, so a conforming client must not assume these exist.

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
| `create_card` | write | Create a card under `cards/`. Refuses duplicate ids and unsafe filenames. | cost <= 1,000,000; effects <= 64. |
| `add_effect` | write | Append one effect to an existing card and rewrite it. | effects per card <= 64; effect amount and per-type totals <= 1,000,000 (duel). |
| `compile_project` | write | Compile `cards/*.dsl` to canonical `cards/*.json`. All-or-nothing writes. | project loader/deck caps apply after compile. |
| `run_simulation` | read | Run N headless matches; deterministic aggregate JSON. | matches <= 1,000,000; jobs <= 4 x hardware concurrency (0 = hardware). |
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

### What is not rate-limited

There is no wall-clock or cross-request rate limiter. The server is single-threaded,
and every request is individually bounded by the caps above, so a client cannot make
one request unbounded. A client can still issue many bounded requests; the deployment
controls that with `--allowed-tools`, `--allow-write`, the audit log, and process-level
supervision. This is an accepted limitation, not a hidden guarantee.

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
  only; it does not bypass caps, the allowlist, or write gating. It is read-only.
- **No secrets in responses.** Internal exception text is reduced to `internal error`
  for the client; the audit log keeps the reason.

---

## 4. Conformance run (2026-12-05)

Client: official TypeScript SDK, `@modelcontextprotocol/sdk` 1.32.2, Node 22.23.5.
Harness: [`tests/mcp_conformance.mjs`](../tests/mcp_conformance.mjs). The server was
launched with `--no-audit --allow-write` against a temporary copy of
`projects/cardforge`.

Result:

```json
{
  "client": "typescript-sdk",
  "protocolVersion": "2025-06-18",
  "ping": "ok",
  "tools": [
    "add_effect",
    "check_project",
    "compile_project",
    "create_card",
    "get_project_schema",
    "run_simulation"
  ],
  "schemaDefs": ["card", "deck", "duel", "duel_effect", "effect", "match_config", "project"],
  "check": "ok",
  "simulation": "ok",
  "compile": "ok",
  "unknownMethod": "rejected -32601",
  "writeGate": "denied without --allow-write",
  "ok": true
}
```

The run exercised: initialize + ping; `tools/list` (the original six tools, every input schema
is an object); `get_project_schema` (all seven `$defs`); `check_project` (`ok=true`);
`run_simulation` (4 matches, `valid=true`); `compile_project` on the temp copy;
unknown-method rejection (`-32601`); and the write gate (the same `compile_project`
call is refused without `--allow-write`).

This recorded run predates EV-61/EV-63/EV-64. The default `$defs` bundle now also contains the
`asset` metadata and `card_template` schemas (nine defs); `get_project_schema` accepts `kind=asset`
and `kind=template`; and the tool list now has sixteen entries with asset/template CRUD. The native
MCP tests cover all new tools, write gating, ETags, and paging. A fresh SDK conformance run is
pending but framing and the original six tools are unchanged.

### Reproduce

The harness is optional because it needs the real SDK. From a scratch directory:

```sh
npm install @modelcontextprotocol/sdk@1.32.2
MCP_BIN=/abs/path/to/build/src/mcp/voyabon-mcp \
MCP_PROJECT=/abs/path/to/projects/cardforge \
node /abs/path/to/tests/mcp_conformance.mjs
```

It is not part of `ctest`; the deterministic in-process and stdio gates remain the
required local gate. The SDK run is recorded here as the conformance evidence.

---

## 6. Forward direction (post-v1.0)

MCP remains the compatibility adapter, not the implementation owner. Post-v1.0 Phase 1 (EV-59)
added the typed `voyabon-api` service layer; the curated MCP tools are now thin, allowlisted
adapters over it. The v1.0 tool names, write gate, audit log, caps, and stdio transport stay
compatible; P5.1 added the separate authenticated service with scoped tokens, audit, and path/cap
policy. P5.3 will add an MCP client mode over that service; the in-process stdio mode remains. An AI
Ops approval surface follows.
Tool search/deferred loading is now worth revisiting: the curated surface has grown to sixteen
tools. The six v1.0 names remain stable; the new asset/template tools are thin adapters over the
typed API. Code Mode is an optional later surface over the same API, not a replacement for MCP.
