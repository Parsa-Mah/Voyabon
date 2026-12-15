# Deterministic Fuzz Gate (Q-02)

Phase 3 includes fuzzing the adversarial input surfaces: the JSON loaders, the
card DSL parser, and MCP JSON-RPC framing. The gate is `voyabon-fuzz`, run by
`ctest` and by `./verify.sh`.

- **Status:** implemented and green 2026-12-05 (EV-47).
- **Target:** `tests/fuzz_test.cpp` (`voyabon-fuzz-tests`).
- **Default budget:** fixed seed `0x564f5941424f4e` ("VOYABON"), 300 iterations
  per target.
- **Runtime:** about 0.2 s in the normal build; it also runs in the ASan/UBSan
  and TSan builds.

---

## 1. What it covers

| Target | Entry point | Inputs |
|---|---|---|
| Card JSON loader | `core::CardDefinition::fromJSON` | Mutated JSON values and mutated JSON text |
| Effect JSON loader | `core::EffectRecord::fromJSON` | Mutated JSON values and mutated JSON text |
| Duel config loader | `duel::DuelConfig::fromJSON` | Mutated JSON values and mutated JSON text |
| DSL parser | `dsl::compileCardSource` | Mutated DSL sources (grammar, comments, CRLF, invalid bytes) |
| MCP framing | `mcp::McpServer::handleLine` | Mutated JSON-RPC lines, notifications, batches, malformed JSON, oversized messages, modern `_meta`/discover requests |
| HTTP request parser | `service::detail::parseHttpRequest` | Mutated request lines, headers, `Content-Length`, chunked bodies, oversized bodies |
| Project loader | `core::loadProject` | A valid project tree with one file mutated per iteration |
| Vault key envelope | `vault::KeyEnvelope::fromJSON` | Mutated envelope JSON: version/source, KDF bounds, project id, recovery block, hex fields |
| Vault recovery code | `vault::decodeRecoveryCode` / `vault::unlockProjectKeyWithRecovery` | Mutated recovery-code text: prefixes, separators, alphabet, checksum, length caps |
| Vault recovery share | `vault::unlockProjectKeyWithRecoveryShares` | Mutated `VYS1` share text combined with a valid share: prefixes, separators, alphabet, threshold/index metadata, checksum, length caps, duplicate indexes |
| Sealed object | `vault::openObject` | Mutated sealed-object headers/chunks, truncation, trailing bytes |
| Sealed-project manifest | `service::detail::parseSealedProjectManifest` | Mutated manifest JSON: format/sealed/project id, duplicate/unsorted paths, bounds, hashes, counts |
| Code-like object view | `service::detail::buildObjectView` | Mutated object bytes/schema-kind views: JSON/canonical text and diagnostics stability |

The mutation engine is deliberately small and deterministic. It applies byte
edits (insert/delete/replace/duplicate/truncate) biased toward JSON, DSL, and
JSON-RPC punctuation, plus structural JSON edits (type changes, extreme
integers, unknown keys, nested values). Text mutations include invalid UTF-8
and NUL bytes; the parsers must reject them without throwing or crashing.

The checks are:

- no exception escapes an API that promises structured errors;
- a successful parse produces an object that serializes back to valid JSON;
- parsed cards/effects preserve their documented invariants;
- an MCP response is a JSON-RPC 2.0 object with `id` and exactly one of
  `result`/`error`;
- a failed project load never returns a project object, and a successful load
  has no errors;
- a parsed HTTP request has a non-empty method/path and a body within the
  configured cap; malformed/chunked/duplicate-length requests are rejected
  without reading unbounded input;
- a valid key envelope serializes back to an acceptable envelope, and a sealed
  object that opens successfully returns exactly the original plaintext;
- a parsed sealed-project manifest re-serializes to a manifest that parses again
  under the same project id.

## 2. Reproduce and extend

The default run is deterministic and needs no external toolchain:

```sh
./build/tests/voyabon-fuzz-tests
```

A failure prints the seed and iteration through `SCOPED_TRACE`, so the same
sequence can be replayed. Optional longer runs use environment variables; the
iteration cap is 100,000:

```sh
VOYABON_FUZZ_SEED=12345 VOYABON_FUZZ_ITERATIONS=5000 ./build/tests/voyabon-fuzz-tests
```

The sanitizer builds run the same gate:

```sh
./verify-sanitizers.sh
```

## 3. What the first run found

The DSL parser accepted invalid UTF-8 in the free-form `name` directive and in
error context. `CardCompileResult::toJSON()` then produced a JSON value whose
`dump()` threw `json.exception.type_error.316`, breaking the promise that the
compiler always returns machine-readable structured errors.

Fix (EV-47):

- validate the whole card source as UTF-8 before parsing and return a structured
  `invalid-utf8` error;
- sanitize file paths, directive names, and messages in error records to valid
  UTF-8 as defense in depth;
- regression tests: `CardDsl.MultibyteUtf8NameAccepted`,
  `CardDsl.InvalidUtf8NameRejected`, and the `Fuzz.DslParser` target.

## 4. Limits (honest scope)

This is a **deterministic mutation fuzz gate**, not a coverage-guided fuzzing
campaign. It does not use libFuzzer or AFL, because the project gate runs with
the native g++ toolchain and does not add clang or an external fuzzing service.
A fixed seed and budget mean a green run is repeatable evidence, not proof that
every path has been reached.

The gate is intended to catch the failures that matter for this surface:
crashes, sanitizer findings, escaping exceptions, non-serializable output, and
broken post-conditions on hostile input. A future coverage-guided campaign can
reuse the same entry points if clang becomes part of the toolchain; it would
supplement, not replace, this gate.

## 5. Relationship to Phase 3

Q-02 is closed by this gate. Phase 3's other exit criteria - resource limits,
conformance against a real MCP client, and the documented trust boundary - are
recorded in [`mcp-conformance.md`](mcp-conformance.md). The gate remains part of
the current Linux ctest suite (60 tests at EV-114), including `voyabon-fuzz`
(13 mutation targets), `voyabon-mcp`, and `voyabon-mcp-transport`.

## 6. Post-v1.0 scope

The typed API and authenticated service are covered indirectly through the MCP
framing, HTTP parser, and project-loader targets. The Phase 6 vault key-envelope
parser, recovery-code parser, recovery-share parser, sealed-object bytes, sealed-project manifest,
and the code-like object view (JSON parse plus schema validation) are explicit
targets (EV-80/EV-84/EV-86/EV-87/EV-88). The same deterministic seed/budget model
applies; the API must never throw across its boundary and must return structured
errors for hostile input.

**Phase 9 P9.8 (EV-119):** the same `voyabon-fuzz` ctest target (13 targets, 300 iterations)
runs in the full suites on Windows x64, macOS arm64, SteamRT4, and manylinux in addition to the
normal Linux gate. An extended local run with `VOYABON_FUZZ_ITERATIONS=1000` passed 13/13 in
EV-119. This remains the fixed deterministic mutation gate; no platform-specific fuzzer or
coverage-guided campaign is added.
