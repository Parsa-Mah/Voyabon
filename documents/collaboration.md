# Asynchronous Collaboration and Review

**Status:** Phase 7 complete (EV-89/EV-90/EV-91/EV-92/EV-94). The service provides a read-only three-way
JSON merge preview, advisory binary-asset reservations, a content-free document history, and
durable role handoffs. This guide is the Git-plus-API review reference for multi-user and agent
work on one project. It adds no code, authority, or mutation path.

Related documents:

- [`service-security.md`](service-security.md) - tokens, scopes, approvals, audit, path policy,
  sealed storage, and honest limits.
- [`roadmap.md`](roadmap.md) - Phase 7 scope and exit criteria.
- [`engine-design.md`](engine-design.md) - typed API, service, and editor architecture.
- [`AIWorkflow.md`](AIWorkflow.md) - EV-89/EV-90/EV-91/EV-92/EV-94 decisions and verification.
- [`known-issues.md`](known-issues.md) - verified state and remaining open work.

---

## 1. What collaboration means here

Voyabon is asynchronous-first. People and agents work in separate sessions, branches, and agent
runs, then reconcile through Git and the typed API. There is no real-time co-editing, presence, or
CRDT layer, and none is planned by Phase 7.

The model has two layers:

- **Git** stores the project history. Plaintext projects commit JSON documents and binaries;
  sealed projects commit ciphertext and the sealed manifest. Git is the durable content history.
- **The typed API** is the only mutation path. The authenticated `voyabon-service` adds tokens,
  scopes, approvals, audit, document history, asset reservations, and role handoffs around the
  same API. MCP, the CLI, the GUI, code mode, and external agents are adapters over it.

The collaboration model rests on five primitives. None of them writes project content on its own:

| Primitive | Kind | Enforces | Does not do |
|---|---|---|---|
| Content ETags + `expectedEtag` | API precondition | Reject stale writes on cards, decks, assets, and templates | Force callers to send an ETag |
| `project.mergePreview` / `voyabon merge` | Read-only merge | Report conflicts with JSON Pointer paths | Apply the merged document |
| `asset.lock\|unlock\|lockStatus` | Advisory reservation | Block other service tokens' asset writes | Lock embedded API or same-UID access |
| `project.history` / `voyabon history` | Read-only timeline | Show content-free change metadata | Store document content or replace Git |
| `handoff.*` / `voyabon handoff` | Advisory coordination | Track one role-targeted task per object | Grant scopes, lock assets, or gate writes |

Two operating modes matter throughout this guide:

- **Service-mediated collaboration (recommended for teams and agents).** All project writes go
  through `voyabon-service` with per-role tokens. Scopes, approvals, audit, asset reservations,
  and handoffs are active at the service boundary.
- **Embedded/Git-only collaboration.** The CLI, GUI, and stdio MCP link the typed API in-process.
  Git still provides content history and ETags still protect API calls that send them, but service
  audit, approvals, asset reservations, and handoffs do not apply. Same-UID processes are outside
  the service boundary by design.

This distinction is not a defect; it is the documented trust boundary. Use the service path when
another person or agent may write concurrently.

---

## 2. Set up a collaborative service

One service process serves one project directory. The default transport is a user-only Unix socket;
loopback TCP is opt-in. See [`service-security.md`](service-security.md) sections 2 and 3 for
transport, token storage, and threat-model details. Commands below assume the built `voyabon` and
`voyabon-service` executables are on `PATH`; from a checkout, use the matching paths under `build/`.

```sh
# Start the service for the shared project.
voyabon-service projects/cardforge

# Create one token per person or agent. The secret is printed once.
voyabon token create projects/cardforge --name artist --role artist
voyabon token create projects/cardforge --name designer --role designer
voyabon token create projects/cardforge --name coder --role coder
voyabon token create projects/cardforge --name agent --role agent
voyabon token create projects/cardforge --name lead --role admin

# Verify identity, scopes, and counters.
voyabon service status projects/cardforge --token "$ADMIN_TOKEN"
voyabon service manifest
```

Role presets are convenience defaults; `--scopes read,write` overrides them:

| Role | Scopes | Default write approval |
|---|---|---|
| `artist` | read, write | auto |
| `designer` | read, write, simulate | auto |
| `coder` | read, write, simulate | auto |
| `agent` | read, write, simulate | queue |
| `admin` | read, write, simulate, admin | auto |

Scopes are independent: `admin` does not imply `read`. A token with `admin` but without `read`
cannot inspect documents or history. Issue the smallest set of scopes that lets the role do its
job.

Operational rules:

- Store token secrets in a password manager or an environment variable, never in the repository.
  Tokens live in the user state directory with `0600` permissions; the service reloads the store
  for each handshake, so revocation is immediate.
- Use one token per person or agent run. Do not share a queue-mode token between people; approval
  ownership and audit attribution become ambiguous.
- `VOYABON_TOKEN` is read by the CLI for convenience. Do not commit it to a shell profile or a
  project file.
- The project audit log is `<project>/.voyabon/audit.jsonl`; approvals are
  `<project>/.voyabon/approvals.json`; asset reservations and handoffs live beside them. All of
  `.voyabon/` is Git-ignored.

For a sealed project, unlock the vault before content reads/writes:

```sh
voyabon service call projects/cardforge --method vault.status --token "$ADMIN_TOKEN"
voyabon service call projects/cardforge --method vault.unlock \
  --params '{"passphrase":"..."}' --token "$ADMIN_TOKEN"
```

Metadata-only history and handoffs work while the vault is locked. Merge previews, content
diffs, document reads, and writes need the vault unlocked because they read or mutate project data.

---

## 3. Safe writes with ETags

Every card, deck, asset, and template view carries an `etag`: a content hash of the canonical JSON
(FNV-1a 64, `0x`-prefixed). It is an optimistic-concurrency token, not a security hash. The API
recomputes it on read, so an external file edit changes the next ETag. FNV-1a 64 is likewise used
for asset/project content hashes, package/manifest hashes, replay checksums, and audit
`params_hash`: these are fast deterministic identifiers for change detection and correlation, not
collision-resistant or tamper-proof integrity proofs. Where collision resistance is needed (for
example a future content-addressed asset store), use SHA-256 instead (AUD-P2-06).

The collaborative write loop is always:

1. Read the current object and keep its `etag`.
2. Edit a copy of the document.
3. Write with `expectedEtag` set to the value you read.
4. If the write returns `version-mismatch`, re-read and reconcile before retrying.

```sh
# 1. Read the card and its current ETag.
voyabon service call projects/cardforge --method card.get \
  --params '{"id":"spark"}' --token "$DESIGNER_TOKEN"

# 2. Edit the returned "card" object in a local file.

# 3. Send the whole card plus the expected ETag.
voyabon service call projects/cardforge --method card.update \
  --params-file /tmp/spark-update.json --token "$DESIGNER_TOKEN"
```

`/tmp/spark-update.json` has the shape:

```json
{
  "card": { "id": "spark", "name": "Spark", "cost": 2, "effects": [] },
  "expectedEtag": "0x0123456789abcdef"
}
```

Supported preconditions:

| Operation | `expectedEtag` |
|---|---|
| `card.update`, `card.addEffect`, `card.delete` | optional |
| `deck.update` | optional |
| `asset.update`, `asset.reimport`, `asset.delete` | optional |
| `template.update`, `template.delete` | optional |
| `card.create`, `asset.import`, `template.create` | not applicable (new object) |

The parameter is optional at the API level, which preserves simple single-user use. In a
collaborative workflow it is mandatory discipline. Without it, two writers can silently replace
each other; the last writer wins.

When a write returns `version-mismatch`, someone changed the object between your read and write.
Do not retry the same payload blindly:

1. Re-read the object and its new ETag.
2. Run a merge preview (section 4) with your local document against the current one.
3. Apply the resolved document with the new ETag.
4. If the object is a binary asset, check the reservation and re-coordinate (section 5).

Reference guards are separate from ETags: deleting a card, deck, asset, or template that is still
referenced fails. A card referenced by a deck cannot be deleted even with `force`; update the deck
first so the project stays valid. For assets and templates, forcing a delete is a coordination
decision; inspect references first. `voyabon index` and the service's
`asset.references`/`template.references` methods help.

**Surface differences.** The GUI's card and deck saves pass the ETag loaded with the document and
surface `version-mismatch` instead of overwriting a concurrent edit; asset metadata editing and
template saves also pass ETags. Embedded (in-process) CLI/GUI writes bypass the service's audit,
approvals, reservations, and handoffs, but not validation or caller-supplied ETags. When another
writer may touch the same card or deck through a service, use the service API (or a
service-mediated agent path) and send the ETag explicitly.

**Direct file edits.** For plaintext projects, editing JSON on disk is possible because the typed
API reloads the project per call. Those edits are not audited, approval-queued, or ETag-checked by
the service, and they do not appear in `project.history`. Treat them as Git-only changes: commit
them deliberately and re-read before the next API write. For sealed projects, direct edits under
`sealed/` or `.voyabon/worktree` are not supported; use the service.

---

## 4. Three-way merge preview

`mergeJsonDocuments` is a deterministic, read-only three-way merge. `project.mergePreview` applies
it to the current project document, and `voyabon merge` exposes local and service modes. The merge
never writes; applying a clean result still uses a normal typed-API write with `expectedEtag`.

The three inputs are:

- **base**: the common ancestor both sides started from.
- **local**: your edited document.
- **remote**: the current document on the service (or a file in local mode).

Semantics:

- Objects merge per key.
- Arrays are atomic: if only one side changed an array, that side wins; if both changed it, the
  result is an `array-conflict`.
- Identical changes coalesce.
- Scalar clashes, add/add clashes, delete/modify clashes, type mismatches, and differing array
  edits become conflicts.
- A conflicted result is best-effort and prefers the local value, but `clean: false` means do not
  apply it. `truncated: true` also means do not apply it.
- Conflicts carry a JSON Pointer path (RFC 6901; the empty string is the document root), a stable
  reason (`both-modified`, `both-added`, `delete-modify`, `type-mismatch`, or `array-conflict`),
  and the base/local/remote values with presence flags.

Example: base has `name: "Spark"` and `cost: 1`; you change the name, the service changes the
cost. The preview is clean and contains both changes. If both sides change `name`, the preview
returns a conflict at `/name` and `clean: false`.

### 4.1 Local preview

```sh
voyabon merge projects/cardforge \
  --base /tmp/spark-base.json \
  --local /tmp/spark-local.json \
  --remote /tmp/spark-remote.json
```

Output is deterministic JSON with `clean`, `truncated`, `merged`, `conflicts`, and a `mode` field
set to `local`. Exit status is `0` when clean, `1` when conflicts or merge errors exist, and `2`
for usage errors.

### 4.2 Service-backed preview

```sh
voyabon merge projects/cardforge \
  --base /tmp/spark-base.json \
  --local /tmp/spark-local.json \
  --path cards/spark.json \
  --token "$DESIGNER_TOKEN"
```

The service reads its current sealed or plaintext document and returns `path`, `etag`, `clean`,
`truncated`, `merged`, `conflicts`, and a `mode` field set to `service`. The same operation is
available as:

```sh
voyabon service call projects/cardforge --method project.mergePreview \
  --params-file /tmp/merge-request.json --token "$DESIGNER_TOKEN"
```

with `{"path":"cards/spark.json","base":{...},"local":{...}}` in the request file. The method
requires `read` and does not modify the project.

### 4.3 Applying a clean merge

A clean merge is only a proposal. Apply it with the current ETag from the preview:

1. Write the `merged` JSON into the API document shape (for a card,
   `{"card": <merged>, "expectedEtag": <preview etag>}`).
2. Call `card.update` (or the matching deck/asset/template method).
3. If the result is `version-mismatch`, the document changed after the preview. Re-run the preview
   against the new current document and repeat.
4. Re-run `voyabon check` when the change affects cards, decks, or configuration.

### 4.4 Git plus merge preview

A typical branch reconciliation uses the merge base as `base`, your branch file as `local`, and the
service as `remote`:

```sh
git fetch origin
git show "$(git merge-base HEAD origin/main):cards/spark.json" > /tmp/spark-base.json
cp cards/spark.json /tmp/spark-local.json
voyabon merge projects/cardforge \
  --base /tmp/spark-base.json \
  --local /tmp/spark-local.json \
  --path cards/spark.json \
  --token "$DESIGNER_TOKEN"
```

For a sealed project the service path is the only practical remote because the Git file is
ciphertext. For a plaintext project, `--remote` can point at the target branch's file when no
service is running, but applying the result is still an API write if the service is the authority.

Conflict handling:

- Edit the local document to resolve one or more conflicts, then re-run the preview.
- Resolve an array conflict by choosing the final array deliberately; the merge will not invent an
  element order.
- Do not apply `merged` when `clean` is false or `truncated` is true.
- Keep conflicts actionable in review: quote the JSON Pointer and the base/local/remote values in
  the commit or pull-request discussion.
- The merge helper is bounded (default 100 conflicts, depth 64). A truncated preview is a
  conflict, not a partial success.

---

## 5. Binary asset reservations

Binary assets cannot be merged line by line. `asset.lock|unlock|lockStatus` reserve an asset id for
one token so two editors do not silently replace each other's binary content. The reservation is
coordination state, not authorization.

```sh
# Reserve an existing asset before repainting or replacing it.
voyabon service call projects/cardforge --method asset.lock \
  --params '{"id":"hero-art","note":"repainting frame"}' --token "$ARTIST_TOKEN"

# Inspect one asset or all reservations.
voyabon service call projects/cardforge --method asset.lockStatus \
  --params '{"id":"hero-art"}' --token "$DESIGNER_TOKEN"

# Release when done.
voyabon service call projects/cardforge --method asset.unlock \
  --params '{"id":"hero-art"}' --token "$ARTIST_TOKEN"
```

What the lock does:

- Enforcement covers `asset.update`, `asset.reimport`, and `asset.delete`. Another active token's
  write fails with `asset-locked` before a queued preview is created and again at dispatch.
- Queue-mode approvals execute with the submitting token's identity, so an admin approving the
  write does not bypass the owner's reservation.
- A lock owned by a revoked or missing token is reported as `stale` and can be taken over.
- An admin may break an active lock with `force: true`. That is a coordination decision; tell the
  owner first.
- Lock operations themselves are never queued for approval, even for queue-mode tokens. They are
  metadata, not project content.
- `asset.lock` requires the asset to exist; import a new asset before reserving it.

The store is `<project>/.voyabon/asset-locks.json` (file `0600`, directory `0700`, atomic
replacement, 4 MiB cap, at most 4096 reservations) with a sibling `asset-locks.lock`. Entries
record the asset id, owner token id/name/role, optional note, and a monotonic sequence. There are
no timestamps, so output stays deterministic. Release is explicit; there is no wall-clock expiry.
`asset.lock` and `asset.unlock` require `write`; `asset.lockStatus` requires `read`.

Limits:

- Reservations are advisory. Embedded CLI/GUI API calls bypass the service and therefore the lock
  store; same-UID processes remain outside the boundary.
- Lock metadata (asset ids, token names, notes) is plaintext under `.voyabon/`. Do not put secrets
  in a note.
- A lock does not prevent edits to cards or templates that reference the asset. It only guards the
  binary and its metadata.
- A lock is not a handoff. Use a handoff to say who works next; use a lock to protect the binary
  while they work.

---

## 6. History, audit, and content diffs

`project.history` is the review timeline for document changes. It is audit-backed and
content-free: it records what changed, who changed it, and the resulting ETag, but never document
content, JSON values, or approval params.

Recorded fields include:

- sequence, method, `change` (`create`, `update`, `delete`, `import`, `reimport`, `compile`,
  `seal`, `unseal`, or `handoff`), decision, and outcome.
- project-relative `document` path or `asset` id.
- resulting `etag` and a computed `previous_etag` chain.
- actor token id/name/role and client name/version.
- `approval_id` for queued writes and `handoff_id` for coordination events.

Read it locally (same-user audit file) or through the scoped service:

```sh
# Local mode: reads <project>/.voyabon/audit.jsonl by default.
voyabon history projects/cardforge --path cards/spark.json --limit 20 --format text

# Service mode: requires read; works for sealed projects and while locked.
voyabon history projects/cardforge --asset hero-art --token "$DESIGNER_TOKEN"
```

Paging uses sequence numbers, not time: `--limit` is 1..500, `--before SEQ` returns older entries,
and the output reports `truncated` and `skipped`. The service scans a bounded 8 MiB tail window, so
very old audit entries may be outside the returned window. History is intentionally content-free;
use Git for plaintext content history and the diff views below for content review.

Content review tools:

| Tool | Use |
|---|---|
| `git diff` | Plaintext JSON/binaries; the primary content review for Git changes |
| `voyabon diff --path PATH --from ETAG --to ETAG` | Sealed object-store revision diff (`.voyabon/objects`) |
| `voyabon diff --left PATH --right PATH` | Compare two project documents currently in the project |
| `project.view` / `object.view` | Code-like pretty JSON, canonical JSON, schema, and diagnostics |
| approval previews | Structured before/after diff for a queued write, linked by `approval_id` |

Review recipe for a change:

1. `voyabon history` to see who touched the document or asset and the ETag chain.
2. `git diff` for plaintext content, or `voyabon diff`/`project.view` for sealed content.
3. For a queued write, `voyabon approval get` to review the structured preview.
4. Run `voyabon check` (and a simulation or balance run when behavior changed) before approving or
   merging.

`project.history` is not a replacement for Git. It has no timestamps, no content, and no commit
messages. It answers "who changed which document through the service, under which role and
approval" rather than "what exactly is the new content".

---

## 7. Agent approvals

A token's approval mode is `auto` or `queue`. Queue-mode tokens are the normal control for agents.
A write-class request is previewed without mutating the project, persisted, audited as pending, and
returned as `approval-required` with an `approval_id` and a structured diff.

```sh
# The agent's request returns approval-required with an approval_id.

# An admin reviews and decides exactly once.
voyabon approval list projects/cardforge --state pending --token "$ADMIN_TOKEN"
voyabon approval get projects/cardforge apr_3 --token "$ADMIN_TOKEN"
voyabon approval approve projects/cardforge apr_3 --token "$ADMIN_TOKEN"
voyabon approval reject projects/cardforge apr_3 --token "$ADMIN_TOKEN" \
  --reason "not this turn"
```

Rules that matter for collaboration:

- Only an admin can list, approve, or reject approvals. A submitting token can get its own entry,
  but cannot decide it.
- Preflight rejects requests that would fail immediately (missing object, duplicate id, invalid
  DSL, stale caller-supplied ETag, invalid source). A well-formed but stale queued write is
  detected at approval time.
- If the project changed while the request waited, approval returns `approval-stale`, refreshes
  the stored diff and snapshot, and keeps the request pending. The admin must review the refreshed
  diff and approve again.
- Decisions are exactly-once and execution is at-most-once. If the service crashes mid-execution,
  the entry is marked `failed` at the next start and is never retried automatically.
- If the submitting token is revoked before approval, the write fails with `owner-revoked`.
- Approval does not bypass asset reservations: a queued asset write executes as the submitting
  token and is still checked against that token's locks.
- Approval does not replace a handoff. Approvals authorize a write; handoffs coordinate who does
  the work next.

Code mode goes through the same path: a queue-mode script's write host call is previewed and
returned to the script as `approval-required`; it does not mutate the project. The AI Ops panel is
the human review surface over the same queue, audit, skills, and evals; it adds no authority.

---

## 8. Role handoffs

A handoff is a durable, advisory queue entry that says "this card/deck/template/asset is the
`to_role`'s next task". It is not a permission, lock, or approval gate.

States:

| State | Meaning | Who can move it |
|---|---|---|
| `pending` | Waiting for the target role | Matching-role token accepts or declines; creator cancels; admin can force |
| `accepted` | A matching-role token owns it | Assignee completes; admin can force complete |
| `declined` | Target role declined | Terminal |
| `completed` | Assignee finished | Terminal |
| `cancelled` | Creator or admin closed it | Terminal |

Any token whose role matches `to_role` may accept or decline a pending handoff. The accepting token
becomes the assignee and completes it. The creator may cancel while pending; an admin may cancel any
open handoff. Admin `force: true` can accept, decline, or complete across roles.

```sh
# Artist asks the designer to pick up tuning after the art pass.
voyabon handoff create projects/cardforge \
  --kind card --id spark --to-role designer \
  --note "art pass done; tune cost" --token "$ARTIST_TOKEN"

# Designer sees pending work for their role, accepts it, and later completes it.
voyabon handoff list projects/cardforge --mine --state pending --token "$DESIGNER_TOKEN"
voyabon handoff accept projects/cardforge hnd_1 --token "$DESIGNER_TOKEN"
voyabon handoff complete projects/cardforge hnd_1 \
  --note "cost set to 2; check passed" --token "$DESIGNER_TOKEN"

# Declining or cancelling records the reason; admins can force when needed.
voyabon handoff decline projects/cardforge hnd_2 --note "needs art first" --token "$DESIGNER_TOKEN"
voyabon handoff cancel projects/cardforge hnd_3 --note "superseded" --token "$ARTIST_TOKEN"
```

Details:

- Targets are `card`, `deck`, `template`, or `asset` by id. A handoff may target an object that
  does not exist yet (for example, a requested new card).
- `handoff.list` and `handoff.get` require `read`; create/accept/decline/complete/cancel require
  `write`. Admin `force: true` additionally requires the `admin` scope.
- One `pending` or `accepted` handoff may exist per target. Creating a second open handoff fails
  with `handoff-conflict`; close the current one first.
- Ids are monotonic (`hnd_<n>`), entries have no timestamps, and the store is capped at 4096
  entries / 4 MiB. Terminal entries are pruned oldest-first at the cap.
- Notes and target ids are plaintext metadata under `.voyabon/handoffs.json`. Do not put secrets in
  a handoff.
- Handoff mutations add `change: "handoff"`, the target document/asset, and `handoff_id` to audit
  and `project.history`. They are excluded from the content ETag chain.
- Handoff methods do not require project data, so they work for sealed projects and while the vault
  is locked.
- Handoffs never grant scopes, block writes, reserve assets, or bypass approvals. If the next
  worker must not overwrite a binary, use `asset.lock` as well.

A typical asynchronous chain is `artist -> designer -> coder -> agent`:

1. The artist reserves and updates the asset, then creates a handoff to `designer`.
2. The designer accepts, reads history, edits the card with `expectedEtag`, runs a check, and
   creates a handoff to `coder`.
3. The coder accepts, runs balance/matchup simulations, reviews the diff, and hands off to
   `agent`.
4. The agent proposes queue-mode writes; an admin reviews the previews and approves or rejects.
   Completion of the handoff is separate from approval of the writes.

The chain is a convention, not enforcement: any role with the right scopes can write at any time.
Handoffs make responsibility visible; they do not serialize work.

---

## 9. Git plus API review workflow

### 9.1 What goes in Git

| Path | Plaintext project | Sealed project |
|---|---|---|
| `project.json`, `match_config.json`, `duel.json` | Commit | Ciphertext under `sealed/`; commit manifest and ciphertext |
| `cards/`, `decks/`, `templates/` | Commit canonical JSON | Ciphertext under `sealed/` |
| `assets/` | Commit binaries and `.meta.json`; `.cache/` ignored | Ciphertext under `sealed/` |
| `.voyabon/` (including `key-envelope.json`) | Never commit (tokens, audit, approvals, locks, handoffs, worktree, envelope) | Never commit; back up the envelope separately |
| `replays.jsonl`, `reports/`, `mcp-audit.jsonl` | Never commit (derived) | Never commit |

Plaintext JSON is the review format. Sealed projects trade semantic Git diffs for encryption at
rest; review goes through the service adapters in section 10. Do not commit token secrets, decrypted
exports, worktrees, or approval/lock/handoff state.

### 9.2 Before you commit

1. Re-read the objects you touched and check the ETags you expect.
2. Run `voyabon check <project>` and any relevant simulation or balance command.
3. Run `voyabon history <project> --path ...` to confirm the service recorded your changes under
   the expected role and approval.
4. Run `git diff --check` and review `git diff` for accidental files.
5. Commit the project documents, not derived state.

### 9.3 Reviewing a pull request

- For plaintext projects, review `git diff` as usual. Use `voyabon history` to see service-side
  actors and approvals, and `voyabon check` on a clean checkout before merging.
- For sealed projects, unlock the service and review with `project.view`, `voyabon diff`, and
  `voyabon export --plaintext` in a temporary directory. Never hand-edit ciphertext or the
  manifest. See section 10.
- Review asset changes with the reservation owner. Binary diffs are not reviewable in Git; compare
  the thumbnail or reimport source, and confirm the reservation was released.
- Review agent changes through the approval preview. The admin should approve only after reading
  the structured diff and confirming the expected ETag/snapshot.
- If the branch touched configuration (`project.json`, `match_config.json`, `duel.json`), those
  files are Git/API read-only through the service in this phase. Review them in Git and apply them
  with the rest of the branch; `project.mergePreview` can preview the JSON merge through the
  service when the document is sealable. For a sealed project, unseal before changing these files
  and re-seal afterwards; there is no typed-API write for configuration documents.

### 9.4 Reconciling before merge

Use the merge preview rather than guessing:

```sh
git fetch origin
git show "$(git merge-base HEAD origin/main):cards/spark.json" > /tmp/base.json
cp cards/spark.json /tmp/local.json
voyabon merge projects/cardforge \
  --base /tmp/base.json --local /tmp/local.json \
  --path cards/spark.json --token "$DESIGNER_TOKEN"
```

If clean, apply `merged` with the returned ETag. If conflicted, resolve locally and repeat. After
the API write, re-read the object to confirm the ETag and re-run the check. Then commit the
canonical result.

Do not let a Git merge silently write over a live service document. The safe order is:

1. Stop the service or coordinate a quiet window with other writers.
2. Reconcile with `project.mergePreview` against the current service document.
3. Apply through the typed API with `expectedEtag`.
4. Re-run validation.
5. Commit the canonical Git state.

### 9.5 A review checklist

- [ ] The branch is based on the current target; the base document is the merge base.
- [ ] `voyabon merge` reports `clean: true` and `truncated: false`, or every conflict has an
      explicit resolution.
- [ ] Writes used `expectedEtag` and no unexplained `version-mismatch` was ignored.
- [ ] Asset reservations are respected and released; no force-unlock without agreement.
- [ ] `voyabon history` shows the expected actors, roles, ETag chain, and approval links.
- [ ] Queued writes have an approval decision and were reviewed with the refreshed diff.
- [ ] Handoffs are accepted/completed or explicitly cancelled; no stale open target remains.
- [ ] `voyabon check` passes; simulations/balance runs are recorded when behavior changed.
- [ ] No secrets, `.voyabon/`, derived reports, or decrypted sealed exports are staged.
- [ ] For sealed projects, the manifest/ciphertext is intact and review used the service.

---

## 10. Sealed projects

Sealed projects use the same service paths, but the content boundary changes what Git and the API
can show.

What works:

- `project.sealStatus` (read) reports sealed state and manifest metadata. `project.seal` and
  `project.unseal` require `admin` and an unlocked vault.
- `project.history` and `handoff.*` work while the vault is locked because they never read project
  content.
- `project.mergePreview`, `project.diff`, `project.view`, `voyabon diff`, and
  `voyabon export --plaintext` require a token with the `read` scope (scopes are independent, so
  `admin` alone is not enough) and an unlocked vault. `project.seal`/`project.unseal` require
  `admin`; `project.sealStatus` requires `read`.
- Card/deck/asset/template writes go through the service and reseal changed files before the
  response. While unlocked, the service serves the typed API from `.voyabon/worktree`.

What to know:

- `sealed/` is Git-visible. Commit `sealed/manifest.json` and `sealed/objects/**`; never commit the
  unlocked `.voyabon/worktree`.
- Sealing covers `project.json`, `match_config.json`, `duel.json`, `cards/**`, `decks/**`,
  `templates/**`, and `assets/**` (not the derived `assets/.cache/`), with caps of 4096 files,
  64 MiB per file, and 512 MiB total; symlinks are rejected.
- The manifest is plaintext by policy: paths, sizes, and hashes are visible to anyone with the
  repository. Use neutral names when names are sensitive (see `service-security.md` section 14).
- Do not hand-edit ciphertext or the manifest. A Git merge that changes `sealed/` is an opaque
  snapshot, not a semantic merge. Treat a sealed conflict as a whole-snapshot decision: unseal
  before the merge and work in plaintext Git, or choose one side and verify it through the service.
- Project mutations are serialized behind a process-wide mutation guard in the service, and
  approval execution holds it across the precondition recheck and dispatch. Reads rely on atomic
  writes and ETags.
- Before switching branches or moving the project, lock the vault and stop the service. The service
  removes the worktree on lock, idle, shutdown, and start. Project ids are persistent
  (`project.json` `project_id`, mirrored in `sealed/manifest.json` format v2), so a sealed project
  can be moved, cloned, or checked out at a different path and still decrypt as long as its key
  envelope is available (the envelope is Git-ignored local state; copy/back it up separately).
  Legacy v1 manifests still carry their stored id and remain readable.
- Reviewing an older sealed revision: lock the service, check out the older revision (a different
  path or clone is fine now), start and unlock the service, and export to a temporary directory.
  Then stop, check out the current revision, unlock again, and compare the two exports.
  Because `.voyabon/key-envelope.json` is Git-ignored local service state, an old sealed revision
  checked out after a project-KEK rotation may not be decryptable with the current envelope; back
  up the envelope alongside the revision if historical review is required. Clean up decrypted
  exports immediately; they are written atomically as owner-only files (0600 on POSIX, a protected
  current-user DACL on Windows), and symlinked output paths are refused, but they are still
  plaintext and same-UID processes can read them: treat the export directory as inside the
  same-UID boundary and delete it after review.
- For branch-heavy collaboration, the simplest sealed workflow is still to unseal before integration,
  merge and validate the plaintext in Git, then re-seal and commit the new ciphertext. Keep the
  envelope and recovery material out of Git.
- A crash between a direct worktree edit and reseal loses the newest edit, because startup removes
  the worktree. Service writes reseal before responding; direct `.voyabon/worktree` edits are not
  supported.
- Same-UID processes can read the unlocked worktree and audit metadata. Strong isolation requires a
  separate user/container boundary; see `service-security.md` section 13.

Sealed review commands:

```sh
voyabon service call projects/cardforge --method project.list \
  --params '{}' --token "$REVIEWER_TOKEN"

voyabon diff projects/cardforge --token "$REVIEWER_TOKEN" \
  --left cards/spark.json --right cards/insight.json --format text

voyabon export --plaintext projects/cardforge --out /tmp/cardforge-review \
  --kind project --token "$REVIEWER_TOKEN"
```

Compare the exported plaintext with `diff -ru` or a normal review tool, then delete the export.
Never apply edits to an export and expect the sealed project to change; writes go through the
service.

---

## 11. Troubleshooting and limits

| Symptom | Meaning | Next step |
|---|---|---|
| `version-mismatch` | The object changed since your read | Re-read, merge preview, apply with the new ETag |
| `asset-locked` | Another active token reserves the asset | Check `asset.lockStatus`; coordinate; owner unlocks or admin force-unlocks |
| `asset-lock-forbidden` | Only the owner or an admin can release the lock | Use the owner token or an admin `force` decision |
| `handoff-conflict` | The target already has an open handoff | Get the open handoff; complete/cancel it or coordinate |
| `handoff-state` | The requested transition is invalid in the current state | Re-read the handoff and use the valid transition |
| `handoff-forbidden` | The token's role does not match and it is not an admin force | Use a matching-role token or an admin |
| `approval-required` | A queue-mode token submitted a write | Admin reviews the preview and approves/rejects |
| `approval-stale` | Content changed while the approval waited | Review the refreshed diff and approve again |
| `owner-revoked` | The submitting token was revoked | The write cannot execute; resubmit with a valid token |
| `vault-locked` | Content requires the unlocked vault | Unlock; metadata history/handoffs still work |
| `project-document-outside-seal-set` | The path is not a sealable project document | Use a sealed object or a valid project path |
| `mergePreview` missing field | `base` or `local` was not supplied | Send both JSON values plus `path` |

Hard limits:

- Asynchronous only: no real-time editing, presence, or CRDT merge.
- Advisory coordination: asset locks and handoffs do not bind embedded API or same-UID access.
- ETags are caller discipline at the raw API/CLI layer: a writer that omits `expectedEtag` can
  still overwrite. The GUI card/deck editors pass their loaded ETag and surface `version-mismatch`.
- No automatic merge application: `project.mergePreview` never writes.
- No content snapshots in history: `project.history` is metadata-only and bounded.
- No wall-clock ordering: sequence numbers replace timestamps; lock/handoff expiry does not exist.
- No hosted collaboration service, TLS, or internet-facing auth: the service is local and
  loopback-only by design.
- Sealed projects remain service-only; embedded CLI/GUI/stdio MCP file access is unsupported, and
  the unlocked worktree is same-UID plaintext.
- AI Ops is a review surface, not a chat or agent runtime; it adds no authority.

If a change cannot be reconciled through these primitives, stop and treat it as a Git-level
decision. Do not hand-edit sealed state, disable preconditions, or force a lock/handoff without
recording the reason.

---

## 12. Phase 7 exit-criteria evidence

| Exit criterion | Evidence |
|---|---|
| Multiple users edit asynchronously through Git/API without silent data loss | Content ETags and `expectedEtag` on card/deck/asset/template writes; `project.mergePreview`; approval stale re-review; `voyabon-json-merge`, `voyabon-service-merge`, `voyabon-asset-locks`, `voyabon-document-history`, and `voyabon-handoff` coverage |
| Conflicts are reported with actionable context | Deterministic three-way merge with JSON Pointer paths, reasons, and base/local/remote values; local and service `voyabon merge` modes; CLI gates |
| Sealed projects still work | `project.mergePreview` reads sealed documents through the same path as `project.read`; history/handoffs work locked; content review uses service diff/export/view; sealed lifecycle tests |
| Review workflow is documented | This guide plus `service-security.md` sections 4 and 12 |

At EV-92 the suite was 56/56 ctest (515 GoogleTest cases), with ASan+UBSan, TSan, cross-build
determinism, install/package, and `git diff --check` green. The EV-94 closeout reran `./verify.sh`
(56/56) and `git diff --check`; this guide is a documentation-only Phase 7 closeout and changes no
code, service version, schema, dependency, or test count.
Phase 9 cross-platform builds and distribution is complete (EV-122; SteamOS hardware/display and
actual Googlebook OS Terminal VM/device validation deferred best-effort external checks). Phase 10
(1.0 completion and release, EV-111) is complete (EV-127; P10.1/P10.2/P10.3 EV-123/EV-125, P10.4
release hygiene and P10.5 local verification, annotated v1.0.0 tag). Remaining project work is
Q-08 cross-architecture determinism, Q-06's public-repo CI workflow, Q-20 code-mode hardening if
the threat model changes, deferred P5.7 external MCP, the Phase 8 renderer milestones (M8.2
Sections A-F are delivered, EV-129..EV-132; M8.3 editor integration is delivered locally, EV-133;
M8.4 paper tier is delivered locally, EV-134; first M8.5 mobile-path slice is delivered locally,
EV-135; Android Gradle/SDLActivity wrapper + APK packaging/staging script delivered locally,
EV-136; real Android arm64 native build + debug Gradle APK compile verified locally, EV-138;
hosted DXBC/MSL confirmation, hardware-GPU validation, and tier-2 lightmaps/shadows/post remain
pending; the iOS build, APK install/launch, and on-device mobile validation are deferred to a
later date after substantial project work by user decision EV-139), the queued Phase 11
documentation/onboarding pass (EV-93), and the Phase 12 playable card-game depth activation
(EV-142; P12.1 showcase termination delivered EV-143; P12.2 interaction model delivered EV-144;
P12.3 delivered EV-145; P12.4 delivered EV-146, Phase 12 complete; bounded to G-02/G-03/G-04;
platform breadth frozen).
