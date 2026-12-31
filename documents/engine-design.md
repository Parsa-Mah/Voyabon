# Voyabon Engine Design - C++23

**Status:** see [`status.md`](status.md) for canonical phase state, test/artifact counts, open
audit items, and deferred external checks. Phase 16 (G-22/Q-08 cross-architecture determinism) is
complete (EV-159 activation; EV-164 test fix; EV-165 hosted confirmation: Linux x86_64 vs macOS
arm64 47 outputs identical, big-endian untested). Phase 11
(documentation/onboarding, EV-147), Phase 12 (playable card-game depth, EV-146), the bounded
Phase 13 P13.1 G-05 play-interaction slice (EV-153), Phase 14 G-05 runtime UI (EV-154: custom
runtime UI toolkit, menus, HUD, settings, deck select), Phase 15 G-06 save/load/player
profile/meta progression (EV-157/EV-158), Phase 17 G-09 AI opponent depth (EV-160/EV-161), and
Phase 18 G-08 meta formats (EV-162/EV-163: format rules, sideboards, best-of-N series,
sealed/draft pools, tournaments), Phase 19 G-16 player tutorial/onboarding (EV-166/EV-167:
runtime UI Tutorial screen, guided practice coach, onboarding hint, optional profile tutorial
completion), and Phase 20 G-24 Git LFS asset storage migration (EV-168/EV-169: binary media
assets tracked in Git LFS via `.gitattributes`, nine current PNGs converted forward-only, CI
checkout LFS fetch, portable `voyabon-lfs-assets` ctest gate; compiled render2d shader artifacts
stay plain Git)
are complete; `v1` remains the current line and
`v1.0.0` is the development-environment/toolchain release; platform breadth is frozen (EV-142)
except web export (G-21) in scope (EV-156); Phase 8b (runtime, scene, authoring, including
G-10/G-11) is active (EV-170; milestones M8b.0-M8b.5; M8b.0 complete EV-172, M8b.1 complete EV-173, M8b.2-M8b.5 not started).
This document owns architecture, format, and interaction contracts; verified current state and
limits live in [`known-issues.md`](known-issues.md), and decisions/evidence in
[`AIWorkflow.md`](AIWorkflow.md).

---

## 1. Vision & scope guardrails

Voyabon is an AI-native game development IDE for card games, built on three pillars:

1. **Deterministic engine core** - deterministic integer duel game state and Q16.16 fixed-point
   runtime state (no floats; `Fixed` is used by `voyabon-runtime`, M8b.0/M8b.1 EV-172/EV-173), seeded RNG,
   fixed-step loop (headless)
2. **Headless simulation backend** - replay-capable mass-simulation
3. **MCP server + IDE shell** - AI agents control the engine programmatically; humans get a viewport for testing and editing

Non-negotiable guardrails (from the blueprint, unchanged):

- No floating-point math in game state - duel state is plain integers; `voyabon-runtime` state
  uses Q16.16 fixed-point (`core::Fixed`, M8b.0/M8b.1 EV-172/EV-173)
- Seeded RNG derived from immutable session inputs (hash of deck contents)
- Fixed-step simulation loop decoupled from frame rate and rendering
- Plain-text JSON project files, schema-validated
- Rules-engine-first engine layer: `getLegalActions()` -> `applyAction()` - a black box. `voyabon-duel` is the current game engine; `voyabon-core` is the deterministic library beneath it (EV-43).
- Headless-first: no UI in the first milestone; viewport arrives at M6

**AI-first philosophy (new):** every design decision favors what is easier for an AI agent to do over human UX or visualization. Humans get a minimal terminal interface and, at M6, a viewport - but everything before that stays CLI-driven with machine-readable output.

> **Hard boundary (EV-157/EV-158) - do not edit the bundled game/demo content inside the engine:**
> Voyabon is an **AI-first, human-second game engine**. Engine/agent work belongs in engine,
> player, API, editor, runtime, docs, and tests; the game/demo content bundled inside the engine
> (`projects/`, especially `projects/cardforge/`) is human-owned. Agents must not edit, add,
> delete, rename, regenerate, or reformat files under `projects/` or otherwise change the bundled
> demo unless the user explicitly requests that exact game-content change. Exercise engine
> behavior with temporary fixture projects in tests. See `AGENTS.md`.

---

## 2. Language & build system

| Item | Choice | Rationale |
|---|---|---|
| Language | C++23 (latest standard) | User decision; supersedes Rust (EV-17) |
| Build system | CMake >=3.24 (4.5.x compatibility is a Phase 9 gate) + Ninja; per-platform presets (Linux GCC, Windows MSVC, Windows clang-cl+xwin, steamrt4, macOS arm64, manylinux) | Native WSL Linux is the current toolchain (EV-29/EV-30); Phase 9 adds multi-OS presets (EV-97) |
| Generator | Ninja (single-config) | `ctest` and `cmake --build` need no `-C <config>` |
| Execution environment | WSL (Ubuntu, Linux-native) primary; multi-OS release builds are Phase 9 (complete, EV-122: P9.0-P9.3 and P9.5-P9.8 delivered; SteamOS/Googlebook hardware/device validation deferred) | OpenCode runs natively in WSL; Windows-side OpenCode retired (EV-20). Windows builds use MSVC 2026 (native or hosted CI) or clang-cl+xwin; macOS uses Xcode 27; SteamOS uses steamrt4; Linux distro packages use manylinux_2_28 |
| Targets | `voyabon-platform`, `voyabon-core`, `voyabon-duel`, `voyabon-replay`, `voyabon-balance`, `voyabon-vault`, `voyabon-dsl`, `voyabon-lsp`, `voyabon-skills`, `voyabon-eval`, `voyabon-code`, `voyabon-agent`, `voyabon-api`, `voyabon-editor`, `voyabon-render2d`, `voyabon-runtime`, `voyabon-runtime-render2d`, optional `voyabon-runtime-audio-sdl`, `voyabon-gui-visuals`, `voyabon-play-scene`, `voyabon-mcp`, `voyabon-player-core`, `voyabon-service-client` (static libs) + `voyabon-mcp-server`, `voyabon-service` (+ executable), `voyabon-cli` ("voyabon"), `voyabon-gui`, and `voyabon-player` (executables); `voyabon-quickjs` and libsodium are third-party libraries; `voyabon-platform` is the internal P9.0 portability layer | Production modules/targets mirroring the blueprint's architecture; the platform layer is not a new mutation path; `voyabon-runtime` is SDL-free and links `voyabon-core` only, while `voyabon-runtime-render2d` is the separate snapshot→DrawList bridge (M8b.0 EV-172) and the optional `voyabon-runtime-audio-sdl` target wraps SDL3 audio for the M8b.1 command boundary (EV-173); `voyabon-gui-visuals` shares the headless card composer and `voyabon-play-scene` is the read-only Play presentation bridge (both added by M8.2 Section E); `voyabon-service-client` is the lightweight client surface linked by GUI/CLI (EV-140) |
| Dependencies | nlohmann/json (MIT) for JSON; GoogleTest (BSD-2-Clause) for tests; Dear ImGui (MIT) + SDL3 (zlib) for the editor; stb (public domain/MIT) for assets; QuickJS-ng (MIT) for code mode; libsodium 1.0.22 (ISC) for the vault | Trusted sources only; pinned tags/commits + SHA256 `URL_HASH` (EV-50); license aggregation in `LICENSES/` (EV-53); libsodium uses autotools on Linux/macOS and pinned prebuilt MSVC/MinGW archives on Windows (Phase 9) |
| Distribution | Runtime `install()` component + CPack TGZ/DEB/RPM, Linux AppImage + Flatpak manifest (P9.6), Windows ZIP/NSIS (P9.3), macOS `.app`/DMG (P9.5, ad-hoc signed); formatter/analysis configs | CLI/MCP/GUI + showcase + docs/licenses installed via `GNUInstallDirs` (EV-53); `.clang-format`/`.clang-tidy`/`.editorconfig` (EV-52); Linux desktop entry/AppStream/icon installed under `share/` |

### Naming conventions (international C++ style, no Unreal style)

Standard international C++ styling used across millions of famous codebases (Google C++ Style Guide / LLVM style):

| Element | Convention | Example |
|---|---|---|
| Types (classes, structs) | PascalCase | `Fixed`, `EngineState`, `CardDefinition` |
| Functions | camelCase | `getLegalActions()`, `applyAction()` |
| Variables / parameters | snake_case or camelCase per style guide | `tickCount`, `deckHash` |
| Constants | SCREAMING_SNAKE_CASE | `MAX_TICKS_PER_ADVANCE` |
| Namespaces | lowercase | `voyabon::core` |
| Files | snake_case.hpp / .cpp | `fixed_point.hpp`, `engine_state.hpp` |

No Unreal Engine style anywhere: no `F`/`U`/`A` prefixes, no `.uproject`-style manifests, no UE branded identifiers or macros. Voyabon invents its own names throughout.

### 2.1 Cross-platform targets (Phase 9, EV-97)

Phase 9 makes the same codebase buildable and distributable beyond WSL Linux. The design keeps the
engine, typed API, and mutation path unchanged; platform differences live behind the internal
`voyabon-platform` layer.

| Target | Toolchain / baseline | Notes |
|---|---|---|
| Windows 10 1809+/11 x64 | MSVC 14.51+/VS 2026, UCRT, static CRT `/MT`; clang-cl 19+ (20 tested) + xwin from WSL | Engine/MCP subset built and tested with MSVC 14.52 natively and in hosted CI (P9.1/EV-100/EV-101); vault built and tested with pinned libsodium and owner-only ACLs (P9.2/EV-102); service transport built and tested (P9.2/EV-103); then CLI/GUI |
| SteamOS 3.9+/SLR 4.0 x86_64 | pinned steamrt4 SDK container, Vulkan/Wayland | Build in the runtime; do not link host libraries; container build/test/install smoke green, hardware/display validation deferred (EV-122) |
| macOS 14+ arm64 | Xcode 27/Apple Clang 21, Metal, `.app`/DMG | Ad-hoc signing first; notarization later |
| Major Linux x86_64 | manylinux_2_28 (glibc 2.28), GCC 14 | TGZ/DEB/RPM/AppImage + Flatpak manifest; 60/60 ctest and distro matrix green locally and hosted (P9.6/EV-116/EV-117, run 49642468803) |
| Googlebook OS | Terminal app Debian Linux VM; no native Googlebook OS/editor APK | `.deb`/tarball; Debian 12 proxy verified; actual VM/device validation deferred (EV-122); Googlebook OS/editor APK unscheduled (EV-118; ChromeOS dropped); M8.5 Android player APK path delivered/verified separately (EV-135/EV-136/EV-138) |

`voyabon-platform` (P9.0) implements atomic owner-only file writes, bounded reads, private
directories, file locks, random bytes, process ids, memory locking, core-dump policy, binary/UTF-8
standard streams, UTF-8 paths/argv, generic file-URI paths, detached spawn, AF_UNIX/TCP sockets and
listeners, owner-only appenders, case-insensitive containment, and per-user config/runtime
directories. P9.1 builds and tests the Windows implementation natively with
MSVC 14.52 and in hosted `windows-2025` CI, passing the engine/MCP subset (29/29, EV-100/EV-101).
P9.2 adds the independent `VOYABON_BUILD_VAULT` component, the pinned libsodium MSVC x64 archive,
protected owner-only DACLs, and the Windows service/MCP-HTTP transport; the Windows vault preset
passes 30/30 and the service preset 44/44 tests (EV-102/EV-103). P9.3 delivers the CLI/GUI and
packaging gates (54/54 native, 55/55 hosted, ZIP+NSIS). The Windows service transport is
AF_UNIX (Windows 10 1803+) with a short `%LOCALAPPDATA%` path and a loopback-TCP fallback; macOS
needs `SO_NOSIGPIPE`, `sun_len`, and `<sys/time.h>`. File I/O is binary, paths are UTF-8, and JSON
uses canonical `/` separators. CI uses public-repo GitHub Actions standard runners;
same-architecture cross-OS determinism is the release gate (hosted-green, EV-151), and bounded
Phase 16/EV-159 wires the macOS arm64 manifest into the same gate for x86_64-vs-arm64
cross-architecture comparison (hosted-green EV-165: 47 outputs identical; big-endian untested).
Googlebook OS
(Terminal app Debian Linux VM) is the P9.7 convenience target (EV-118);
ChromeOS/Crostini is dropped. P9.7 closed for Phase 9 in EV-122 with the Debian 12 userland proxy;
actual Terminal VM/device validation is deferred. Details and recipes are in
[`platforms.md`](platforms.md) and [`googlebook.md`](googlebook.md).

---

## 3. Determinism contract

The engine is deterministic by construction: same seed + same action list -> byte-identical serialized state for the same architecture and toolchain. Cross-architecture identity is the design target; Phase 9 adds a same-architecture cross-OS gate (Windows x64 vs Linux x86_64), and bounded Phase 16/EV-159 wires macOS arm64 into the manifest comparison (hosted-green EV-165: Linux x86_64 vs macOS arm64 47 outputs identical, so cross-architecture identity is claimed for little-endian x86_64 vs arm64; big-endian remains untested).

### 3.1 Fixed-point utility (Q16.16; AUD-P2-05, runtime use EV-172)

- **Format:** Q16.16 - signed 32-bit integer backing; 16 integer bits + 16 fractional bits
- **Type:** `voyabon::core::Fixed` - a thin wrapper around `int32_t` with explicit arithmetic operators
- **Current status:** used by `voyabon-runtime` (M8b.0, EV-172) for scene/runtime gameplay state,
  rotation turns, and camera-independent transforms (JSON numeric fields are decimal strings).
  The CardForge duel state remains plain integers; do not describe the duel as fixed-point-based.
- **No floats anywhere in game/runtime state** - all game/runtime state math is integer-backed;
  floats appear only in read-only presentation snapshots/bridges, editor chrome, and timing
- **Rounding:** `fromDecimal` rounds the fractional part to the nearest Q16.16 unit (half away from
  zero) and truncates digits beyond 4 fractional digits; `toString` renders 4 fractional digits
  rounded half away from zero so accepted decimal strings round-trip to the same backing/text;
  `mul` and `div` truncate toward zero
- **Overflow behavior:** checked at compile time where possible; runtime overflow returns an error (never silently wraps)
- **Backend:** hand-rolled in-core (EV-07 resolved) - no external dependency needed for this, fully deterministic by construction

### 3.2 Seeded RNG + deterministic hash

- **Hash function:** FNV-1a (hand-rolled, 64-bit) - simple, fast, deterministic across platforms; never `std::hash` (non-deterministic across compilers/platforms)
- **Non-cryptographic scope (AUD-P2-06):** FNV-1a 64 is a fast deterministic identifier for ETags,
  asset/project content hashes, package/manifest hashes, replay checksums, and audit `params_hash`.
  It is used for change detection and correlation, is not collision-resistant, and must not serve
  as an authentication, signature, or tamper-detection boundary. Sealed-object and key-envelope
  authenticity comes from the libsodium AEAD/key-envelope cryptography. If a future
  content-addressed store or integrity boundary needs collision resistance, use SHA-256 (for
  example libsodium's `crypto_hash_sha256`) rather than changing the existing deterministic format
  identifiers ad hoc.
- **Seed derivation:** hash of deck contents (immutable session input) -> seed for the PRNG
- **PRNG:** SplitMix64 or PCG32 - simple, fast, deterministic; seeded from the deck hash
- **No `std::random_device`, no time-based seeds** - all randomness flows from immutable inputs

### 3.3 Fixed-step loop

- **API:** `advance(ticks)` - advances simulation by N ticks in one call
- **Tick alignment:** every observable moment corresponds to a tick count; no wall-clock dependency
- **Invariant:** `advance(N)` == N single-tick advances (verified by tests at M3)

### 3.4 State serialization

- JSON output must be byte-identical across runs - stable key order, no timestamps, no random ordering
- nlohmann/json uses `std::map` for object keys (sorted alphabetically) by default - this gives us deterministic key order for free; do not use unordered containers in serialized state

---

## 4. Data model (flat, data-oriented)

The duel game uses a flat data-oriented state (cards, players, hands, boards are plain structs with JSON serialization). `voyabon-runtime` (M8b.0, EV-172) adds a typed sparse-set entity/component world with stable non-recycled `EntityId`s, ascending-ID query order, and `transform`/`quad` components; no third-party ECS framework or scripting/reflection system is used.

### Core types (implemented; matches `src/core/include/voyabon/types.hpp`)

```cpp
struct CardDefinition {
    std::string id;                     // unique card identifier
    std::string name;                   // display name
    std::int32_t cost;                  // whole-number mana cost (>= 0); gates playability
    std::vector<EffectRecord> effects;  // structured effect records
    CardVisual visual;                  // optional template/art bindings
    std::string timing;                 // game-defined; CardForge: sorcery (default) | instant
    std::string kind;                   // game-defined; CardForge: spell (default) | entity
    std::int32_t health;                // game-defined entity health; 0/omitted for spells
};

struct Player {
    std::string id;                     // unique player identifier
    std::vector<CardInstance> hand;     // cards in hand
};

struct EngineState {
    std::uint64_t tickCount;            // current tick (fixed-step loop)
    std::uint64_t seedHash;             // hash of deck contents (immutable session input)
    std::vector<Player> players;        // all players in the match
    std::vector<CardInstance> board;    // cards on the board
};
```

Game-specific state (HP, hand/deck/played, board entities, graveyard/exile/discard/sideboard
zones, stack/priority state, current player, winner) lives in the duel layer
(`src/duel/include/voyabon/duel_state.hpp`), not in `core`.

### Rules API and ownership (EV-43)

`voyabon-duel` is the current game engine. `voyabon-core` is the deterministic
library it builds on: integer duel game state, the Q16.16 `Fixed` utility used by
`voyabon-runtime`, RNG/hash, JSON, the tick clock, and the flat state model. The core keeps the
rules-engine *shape* so a future game can reuse the pattern, but its only action
today is `advance`:

```cpp
// Core: pure tick-clock actions. The only legal action is { "advance", ticks }.
std::vector<Action> getLegalActions(const EngineState& state);
std::expected<EngineState, ErrorRecord> applyAction(const EngineState& state, const Action& action);
```

The duel layer implements the real rules API used by the CLI, replay, MCP,
agent, and viewport:

```cpp
// Duel: the current engine boundary.
std::vector<DuelAction> getLegalActions(const DuelState& state, const Project& project);
std::expected<DuelState, ErrorRecord> applyAction(const DuelState& state,
                                                  const DuelAction& action,
                                                  const Project& project);
```

- Both APIs are pure/deterministic black boxes; callers never mutate state directly
- `core::advance` is the tick-clock primitive; game actions live in the duel layer
- A second game reuses `voyabon-core` and either reuses or replaces the duel layer - it does not get a new engine from `core` today

---

## 5. Project loader & schema validation

### 5.1 Project files

Plain-text JSON under `projects/cardforge/` (the CardForge showcase game):

```
projects/cardforge/
  project.json        // manifest: format_version, name, version
  cards/              // card definitions (fireball.json; optional fireball.dsl source)
  match_config.json   // match configuration (HP counts, turn model)
  decks/              // deck lists
```

### 5.2 Schema validation

- Every project file is validated on load - malformed projects are rejected with clear error records
- Validation checks: required fields present, types correct, values in range (e.g. HP > 0), references resolve (card IDs exist)
- Error format: structured JSON record `{ "code": "...", "message": "...", "context": { ... } }` - machine-readable for AI agents
- No external schema library - validation is hand-rolled in our own code (keeps dependencies minimal)
- **Exported schema (EV-44):** the same contract is available as JSON Schema 2020-12 via
  `voyabon schema [--kind ...]` and the MCP `get_project_schema` tool. The core exports
  project/card/match_config/deck/effect; the duel layer exports `duel.json`, the stricter
  CardForge effect shape, and the optional `campaign.json` document (EV-158). The loaders stay
  authoritative; cross-file invariants (resolved deck/card references, unique ids, deck-count/
  player agreement, unique safe campaign stage ids) remain loader checks, not schema checks.

### 5.3 JSON serialization

- nlohmann/json for parsing and writing
- Stable key order (std::map default) for byte-identical output
- No timestamps, no random ordering - deterministic by construction

### 5.4 Format versioning (D-05, EV-37)

Both on-disk formats carry an explicit version:

- **Project format:** `project.json` has an optional integer `format_version`. Missing = `1`.
  The loader rejects a version newer than `kProjectFormatVersion` (currently `1`) with the
  structured code `unsupported-format-version`; an older project is read as version 1. An optional
  persistent `project_id` (`proj_...`) may be present; the service writes one on first vault/seal
  need and validates it in the loader.
- **Campaign format (EV-158):** optional `campaign.json` requires `"format_version": 1`; newer
  versions fail with `unsupported-format-version` (missing/malformed version is a structured
  error). It is additive and optional; projects without it keep byte-identical validation and
  deterministic outputs.
- **Player profile / match-save formats (EV-158):** player-local JSON documents outside the
  project tree carry `format_version: 1` (`PlayerProfile`, `MatchSave`; see §5.4g). A newer
  version fails with `unsupported-format-version`; missing profiles load defaults, while
  malformed/newer/oversized files return structured errors and are not silently overwritten.
- **Replay format:** every JSONL `match_start` event carries `format_version`. Missing = `1`.
  Current = `7` (EV-146 adds the optional play-action `alternative_cost` marker; EV-145 added per-player `board` entities and `graveyard`/`exile`/`discard`/
  `sideboard` zone fields and play-action/stack `target_id`; v5/EV-144 added explicit `pass`
  actions plus `stack`/`priority_player`/`passes`/`turn_pending` state fields on non-empty-stack
  states; hex `seed_hash` and per-tick state checksums from v4/EV-124). Versions `6`, `5`, `4`,
  `3`, and `2` remain readable (numeric `seed_hash` is accepted and checksums are recomputed over the
  legacy numeric encoding, so v3 checksums still verify; legacy stack-free and zone-free states
  keep their exact JSON/checksums); version `1` predates mana and is rejected. `seekTo` rejects a
  newer log with `unsupported-format-version` and verifies v3-v7 checksums; v5 logs carrying
  board/zone fields or `target_id`, and v6-or-older logs carrying `alternative_cost`, are rejected
  rather than reinterpreted. Diagnosis (`verifyReplayChecksums`/`compareReplays`) reports the first
  stale/tampered/divergent tick.

Migration policy: version `7` is the current format. A future format change must either (a) keep
reading supported older versions (backward compatible), or (b) ship a migration path / a versioned
reader. Old logs and projects are never silently reinterpreted under new semantics.

### 5.4b Card effects (Phase 2, EV-40; extended Phase 12 P12.2, EV-144; P12.3, EV-145)

Card effects are game-defined payloads on the core's `EffectRecord`. The duel layer interprets
immediate, triggered, and continuous records:

```
damage  <amount> to self|enemy|self_entity|enemy_entity   // default target: enemy
heal    <amount> to self|enemy|self_entity|enemy_entity   // default target: self
draw    <amount> to self|enemy                            // default target: self
destroy self_entity|enemy_entity                          // default target: enemy_entity
exile   self_entity|enemy_entity                          // default target: enemy_entity
discard <amount> to self|enemy                            // default target: enemy
trigger <when> [subject] -> nested immediate effects      // card_played, turn_start, damage_taken
continuous <stat> <+/-amount> [target scope]              // damage/heal/draw; self/enemy/any
condition <check> [value] -> nested immediate effects     // closed state predicate (EV-146)
keyword ward <n>|lifesteal|hexproof                       // static keyword (EV-146)
alternative_cost {"type":"life"|"discard","amount":N}     // card-level alt cost (EV-146)
```

- `amount` is an integer in `[1, kMaxDamage]`; per-card totals are bounded per effect type
  (including nested trigger effects and discard). Continuous modifiers are signed non-zero
  integers with absolute per-stat totals bounded at `kMaxDamage`.
- A missing `target` uses the type default, so pre-Phase-2 `{ "amount": N }` damage records keep
  their meaning. Unknown/disallowed targets are rejected with `invalid-target`; unknown timings
  with `invalid-timing`; unknown kinds with `invalid-kind`; missing/invalid entity health with
  `invalid-health`.
- Cards carry optional `timing` (`"sorcery"` default, omitted from canonical JSON; `"instant"`),
  optional `kind` (`"spell"` default, omitted; `"entity"`), and entity `health` (required for
  entities in `[1, kMaxEntityHealth]`, omitted when absent/0). Resolution is data-driven in
  `src/duel/effects.{hpp,cpp}` (`parseEffect`, `parseCardEffects`, `sumEffects`,
  `validateCardTiming`, `validateCardKind`, `cardEntityTarget`), shared by validation,
  `applyAction`, the policy, replay summaries, MCP, and the GUI. Immediate effects apply in
  source order: player damage floors HP at 0, player heal caps at `DuelState.maxHp`, draw pulls
  from the target's deck, and entity/zone effects follow §5.4d. A self-destruct that drops both
  players to 0 loses for the active player.
- Card/board targeting and zones are described in §5.4d; conditions, alternative costs, and
  keywords/abilities are described in §5.4e.

### 5.4c Effect queue/ordering contract and interaction model (Phase 12 P12.2, EV-144)

CardForge's interaction model is a bounded, deterministic priority/stack system layered over the
same integer rules API (`getLegalActions`/`applyAction`). Legacy projects (no instant timing and
no `trigger`/`continuous` effects) keep their exact behavior, action vocabulary, state JSON, and
checksums; all new behavior is additive and opt-in per card.

**Actions and ticks.** One applied action advances `tick_count` by one: main-phase `play` or
`end_turn`, or a response-window `play` (instant) or `pass` (`PassPriority`). Implicit automatic
passes are engine steps, not actions: they do not advance the tick and produce no replay entries.

**Priority and the stack.**
- The stack is LIFO (`DuelState.stack`, back = top). Priority belongs to the active player in the
  main phase (empty stack); while the stack is non-empty it belongs to `priority_player`.
- Main phase: the active player may play any affordable hand card (`sorcery` or `instant`), which
  spends its cost, removes it from hand, puts it on the stack, fires `card_played` triggers,
  advances the tick, and passes priority to the opponent; or they may `end_turn`.
- Response window: the priority holder may play an affordable **instant-timed** hand card (same
  cost/stack/tick rules; sorcery-timed cards are rejected with `invalid-action` and context
  `reason: "timing"`), or explicitly `pass`. An explicit pass advances the tick.
- Automatic pass: whenever the priority holder has no affordable instant in hand, the engine
  passes for them. When both players have passed consecutively, the top stack item resolves,
  priority returns to the active player, and automatic passes/resolution continue until a player
  has a real instant decision or the stack empties.
- A turn completes when the action's stack empties: the active player draws `draw_per_turn`, the
  active player alternates (ramp/refill via `beginTurn`), and `turn_start` triggers fire. An
  `end_turn` action completes the turn immediately (then fires `turn_start` triggers).
  Turn-start trigger stacks resolve with the new active player's priority and do not trigger a
  second turn completion when they empty; a card played as a response to a turn-start trigger
  follows the same rule.
- Winner/state-based check: after each stack item's complete resolution batch, any player at
  <= 0 HP ends the match immediately; the remaining stack and pending triggers are discarded. If
  both players are at 0, the active player loses (self-destruct backfires). A play-resolution death
  keeps the legacy draw/alternate bookkeeping so legacy final states and checksums are unchanged.

**Effect resolution batch (FIFO) and triggers.**
- Resolving a stack item applies its immediate effects strictly in source (`effects` array) order.
  `trigger` and `continuous` records are static abilities, not immediate effects; they do nothing
  when the card resolves.
- A resolving spell moves from the stack to its controller's `played` pile only after its
  immediate effect batch finishes; a resolving entity moves to its controller's board (see
  §5.4d). A card's own `trigger`/`continuous` records are therefore not active for its own
  resolution; they become active on subsequent events and effects from the played pile/board.
- Trigger events (closed set): `card_played` (subject = player who played a card; fires when the
  card is put on the stack), `turn_start` (subject = player whose turn begins), `damage_taken`
  (subject = player whose HP actually decreased from a damage effect). Payload `subject` filters
  by the trigger controller: `self` (default), `enemy`, or `any`. Nested `effects` are immediate
  damage/heal/draw records; their `self`/`enemy` targets resolve relative to the trigger
  controller.
- Triggered abilities caused during a batch are collected at event time (evaluated against the
  played piles at that moment) and placed on the stack after the resolving item's complete batch,
  above any items already on the stack. Same-event ordering is deterministic: active player's
  triggers first, then the non-active player's; within a player, played-pile order (oldest first)
  then effect index order. Triggers from earlier events in the same batch precede later ones.
  Because the stack is LIFO, the first item in that canonical order is on top and resolves first.
- Triggered effects can themselves cause events; resolution is bounded at
  `kMaxResolutionSteps = 4096` steps per action (and `kMaxStackItems = 1024` stack items),
  returning a structured `resolution-limit-exceeded` error instead of looping.

**Continuous layer.** `continuous` records are static additive modifiers active while their source
card is in its controller's played pile or on their board (in-play order). Payload: `stat` (`damage`/`heal`/`draw`), signed non-zero
`amount`, optional `target` scope (`self` = effects targeting the controller, `enemy` = effects
targeting the opponent, `any` default = both). At each immediate effect application, the engine
sums the source controller's active continuous modifiers matching the stat and resolved target
scope, adds the exact integer sum to the base amount, and clamps the final amount to
`[0, kMaxDamage]`. Modifiers stack additively (order-independent exact `int64` sum, with a wide
overflow guard for hostile in-memory states, then one final clamp); a zero final amount applies
nothing and fires no `damage_taken` event. Continuous modifiers apply to immediate effects from
cards and triggered abilities controlled by the same player; the resolving card's own continuous
effects are not active until it enters the played pile.

**Policy.** `chooseAction()` keeps the greedy score over declared immediate effects: in the main
phase it picks the highest positive score else `end_turn`; in a response window it picks the
highest positive affordable instant else `pass`. Ties break by lowest cost, then the same seeded
SplitMix64 hash keyed by `(tick, acting player, cardId)` (P12.3 adds optional `target_id` to the
key when nonzero; see §5.4d for entity scoring).

**Validation and bounds.** Card timing defaults to `sorcery` and is serialized only when
non-default (so legacy card JSON/ETags are unchanged). `parseEffect`/`parseCardEffects` validate
timing, immediate records, trigger payloads (event, subject, non-empty nested immediate effects up
to 64), continuous records, and the P12.4 condition/keyword/alternative-cost shapes; a card
declares at most `kMaxCardEffects = 64` top-level effect records (the exported card schema
`maxItems` and the core `CardDefinition` loader enforce the same cap) and at most 64
destroy/exile immediate effects in total including condition-nested effects. Per-card totals per
effect type (`<= kMaxDamage`, including nested trigger and condition effects) and absolute
continuous modifiers per stat (`<= kMaxDamage`) stay bounded.

**State, replay, and compatibility.** Stack fields (`stack`, `priority_player`, `passes`,
`turn_pending`) are serialized only while the stack is non-empty, and `DuelState::fromJSON`
defaults legacy states to an empty main-phase stack, so legacy state JSON and FNV-1a checksums are
byte-identical. Replay format v5 added explicit `pass` actions; P12.3 bumps the format to v6 for
board/zone fields and `target_id` (§5.4d); P12.4 bumps it to v7 for `alternative_cost` (§5.4e).
v2 remains readable without checksum verification, while v3-v7 checksums verify. `actingPlayerIndex(state)` names the player who
would act next (active player in main phase, priority holder with a stack). Card `timing`, card
`kind`/`health`, and the P12.2/P12.3 effect records are additive under project format 1;
projects using them require an EV-144-or-newer build for timing/interaction, an EV-145-or-newer
build for entities/targeting/zones, and an EV-146-or-newer build for conditions, alternative
costs, and keywords (older builds ignore new card fields and reject unknown effect types).

### 5.4d Board entities, targeting, and zones (Phase 12 P12.3, EV-145)

CardForge's P12.3 board model is additive and opt-in per card. Legacy projects (all `spell`
cards, no entity targets, no sideboards) keep their exact behavior, action JSON, state JSON, and
FNV-1a checksums.

**Card kinds and entities.** `kind == "entity"` cards require `health` in
`[1, kMaxEntityHealth]` (`kMaxEntityHealth = 1'000'000`). A resolving entity card runs its
immediate effect batch, then enters its controller's `board` as `BoardEntity { instance_id,
card_id, health }` with its card `health` (up to `kMaxBoardEntities = 1024` entities) instead of
the `played` pile. Spells keep entering `played` as before. Triggered and continuous records are
active while their source card is in its controller's `played` pile **or** on their board;
in-play ordering is played-pile order then board order (then effect index), preserving legacy
ordering when boards are empty. Entity health is reduced by entity-targeted `damage`; reaching 0
moves the card instance to its controller's `graveyard`. `heal` restores up to the card's
`health`. `destroy` moves the entity to `graveyard`; `exile` moves it to `exile`.

**Targeting.** Immediate effects may target board entities: `damage`/`heal` with
`self_entity`/`enemy_entity`; `destroy`/`exile` with `self_entity`/`enemy_entity` (default
`enemy_entity`). A card's top-level immediate effects may not mix `self_entity` and
`enemy_entity`; parsing rejects that with `invalid-target`. When a card requires an entity
target, `getLegalActions()` emits one `PlayCard` action per valid board entity in board order
(`DuelAction::targetInstanceId`, serialized as `target_id`; `getLegalActions()` still includes
`end_turn`/`pass`). If no entity exists for the required scope the card is not playable. A
non-entity-targeting card must carry target id 0. `applyAction()` validates that the chosen
`targetInstanceId` is on the required board (structured `invalid-target` otherwise), stores it
on the stack item, and resolution applies the entity-targeted effects to that entity. If the
target left play before resolution, the effect fizzles deterministically. Entity-targeted effects
are not modified by `continuous` modifiers (those apply to player-targeted damage/heal/draw
only). Trigger nested effects remain player-targeted `damage`/`heal`/`draw` only; mixing
different entity target scopes or nesting entity/zone effects in a trigger is rejected by the
shared parser.

**Zones and sideboards.** Each `DuelPlayer` has `board` (entities), `graveyard` (destroyed
entities), `exile`, `discard` (cards discarded from hand), and `sideboard`. `discard <amount>
[to self|enemy]` (default enemy) moves that many cards from the target's hand, newest first, to
the target's `discard` zone; a short hand discards what exists. A deck file may declare an
optional `sideboard` array with the same `{card, quantity}` entries and validation as `cards`
(known card ids, positive bounded quantities, unique within the array, total <= `kMaxDeckSize`,
loader + API + schema); `createDuel()` expands sideboard entries into deterministic sequential
instance ids after that player's main-deck ids and stores them in `sideboard` (never dealt or
drawn). Decks without sideboards consume no ids and keep identical seeds via
`canonicalDeckString()` (sideboard lines are appended only when non-empty).

**Policy.** The greedy score keeps legacy player-effect weights and adds entity impact: playing
an entity card adds its board `health`; entity damage/destroy/exile adds +/-2x effective impact
against the chosen target (health capped), entity heal adds missing-health heal, and enemy
discard adds the number of cards actually discarded (self discard penalized). Entity target
ties break through the seeded `(tick, actor, cardId, target_id)` hash (target included only when
nonzero, so legacy keys are unchanged). The policy therefore plays entities and entity-targeting
cards when legal, while pure-static spells still score 0.

**Match outcome and stalemate.** `duel::matchOutcome(state, project)` is the single source for
match-end classification used by the run loop, GUI viewport, Play scene, and player: a winner is
eliminated, the tick cap is `max_ticks`, and a stalemate requires both players to have empty hands
and decks, an empty stack, and no active `turn_start` trigger in either played pile or board (so a
board entity that still fires each turn keeps the match alive instead of ending it early).

**State, replay, and compatibility.** Per-player `board`/`graveyard`/`exile`/`discard`/
`sideboard` are serialized only when non-empty; `fromJSON` defaults missing fields to empty and
validates types, board size/uniqueness (including entity ids shared across both boards, and
`instance_id >= 1` for board entities, card instances, and stack items), health range, and zone
array caps. Stack `target_id` is
serialized only when nonzero; `DuelAction`/`ReplayEntry` carry `target_id` only when nonzero and
action event summaries add `entity_damage`/`entity_heal`/`destroy`/`exile`/`discard` only when
nonzero, so legacy outputs/checksums stay byte-identical. Replay format 6 adds these state and
action fields; v5-or-older logs with zone/target/action-summary vocabulary are rejected with
`unsupported-format-version`, malformed `target_id` type/range/play-only values are rejected by
the shared action preflight (list/seek/verify/compare/viewer), while v2-v5 logs remain
readable/verifiable as before (format 7 further adds `alternative_cost` for §5.4e). Card `kind`/`health` and new effect types are
additive under project format 1; older builds ignore `kind`/`health` and an unknown `sideboard`
deck field, and reject unknown effect types. Balance deck analysis (format v2) reports
entity cards/health and entity/zone declared totals, and balance reports (format v4) aggregate
the new per-action totals with legacy v1-v3 reports readable (missing fields default zero).
CardForge showcase cards `sentinel`, `flame_lash`, `reinforce`, `sunder`, `banish`, `forbid` and
deck sideboards exercise the model; the default showcase match ends by elimination with entities,
targeting, and discard/zone state present. EV-153 (Phase 13) delivered the interactive Play
picker and selectable board entity cards: the GUI Play workspace and `voyabon-player` ask for a
cost mode when a card has both mana and alternative-cost actions, highlight and route explicit
entity targets, render both players' board entities as card faces with HP badges (the first five
per player, with `+N` overflow handled by a paged hidden-target overlay), and reset picker state
after every applied action/restart. Phase 14 (EV-154) adds the shared runtime UI toolkit and
remaining G-05 screens/HUD (main menu, deck select, settings, in-match HUD) — see §5.4f. Other
gaps follow the EV-156 dispositions (updated by
EV-157/EV-158/EV-159/EV-160/EV-161/EV-162/EV-163/EV-165/EV-166/EV-167/EV-168/EV-169: G-06 delivered in
Phase 15; G-22 delivered in bounded Phase 16 (EV-159 activation; EV-164 test fix; EV-165 hosted
confirmation, 47 outputs identical Linux x86_64 vs macOS arm64, big-endian untested); G-09 AI
opponent depth delivered in Phase 17 (§5.4h); G-08 meta formats delivered in Phase 18 (§5.4i);
G-16 player tutorial/onboarding delivered in Phase 19 (§5.4j); G-24 Git LFS asset storage
migration delivered in Phase 20 (§10.3); Phase 8b active (EV-170; milestones M8b.0-M8b.5;
M8b.0 complete EV-172, M8b.1 complete EV-173, M8b.2-M8b.5 not started, including G-10/G-11); G-23 remains trigger-based;
other gaps in scope but
unscheduled, deferred, or out of scope for now) and only Phase 8b is active, with no other gap
work scheduled.

### 5.4e Card expressiveness: conditions, alternative costs, keywords (Phase 12 P12.4, EV-146)

P12.4 is additive and opt-in per card: legacy cards, actions, states, and FNV-1a checksums stay
byte-identical. It completes the Phase 12 card-depth content (G-04).

**Conditions.** A `condition` record wraps a non-empty array of immediate effects (up to
`kMaxNestedConditionEffects = 64`; no nested conditions, triggers, continuous records, or
keywords) and a closed state predicate evaluated against the resolving controller when the record
resolves: `self_hp_at_most` / `enemy_hp_at_most` (`value` in `[0, kMaxHp]`),
`self_controls_entity` / `enemy_controls_entity` (no `value`), and `self_hand_at_least` /
`enemy_hand_at_least` (`value` in `[0, kMaxDamage]`). A false check skips its nested effects.
Nested immediate effects count toward the card's cumulative per-effect bounds and the single
`self_entity`/`enemy_entity` target-scope rule; `cardEntityTarget` scans into conditions, and
`sumEffects`/`cardEffectSummary` count declared conditional effects as potential output (replay
and balance totals are declared summaries). The greedy policy evaluates conditions against the
current state when scoring.

**Alternative costs.** A card may declare one optional `alternative_cost` object
(`{"type":"life"|"discard","amount":N}`) validated by `parseAlternativeCost` (life `N` in
`[1, kMaxHp]`, discard `N` in `[1, kMaxDamage]`, structured `invalid-alternative-cost`). The mana
cost remains the default payment; `getLegalActions()` emits mana-mode actions first, then
alternative-mode actions when the alternative is payable, and a card with no payable mode has no
play action. Paying `life` requires HP > `N` and subtracts `N` HP at play time (not damage, so no
`damage_taken` trigger); paying `discard` requires at least `N` other cards in hand and moves the
newest `N` remaining hand cards to the controller's discard zone. Unpayable alternative requests
fail with `insufficient-resource`; requesting an alternative on a card without one fails with
`invalid-action` (`reason: "alternative-cost"`). `DuelAction`/`ReplayEntry` and replay action
events carry `alternative_cost: true` only for alternative-mode plays (omitted otherwise, so
legacy JSON is unchanged); the policy prefers the mana payment when score and mana cost tie, and
the seeded tie-break key appends an alt marker only for alternative plays.

**Keywords.** A static `keyword` record has `{"name": ...}` with an optional `amount`:
`ward <N>` (entity-only, `N` in `[1, kMaxDamage]`) reduces incoming entity-targeted damage by `N`,
floored at 0 (`destroy`/`exile` are unaffected); `hexproof` (entity-only) removes the entity from
`enemy_entity` target choices in `getLegalActions()` and is rejected by `applyAction()` with
`invalid-target` (`reason: "hexproof"`), while the controller's own `self_entity` effects may still
target it; `lifesteal` (any kind) heals the controller by the HP actually lost whenever a damage
effect sourced from that card reduces the opponent player's HP (capped at `maxHp`, including
triggered effects sourced from the card; self-damage never heals). Duplicate keywords and
ward/hexproof on spells are rejected with `invalid-keyword`. Keywords do not change
`sumEffects()`/declared summaries. The greedy policy keeps its existing scoring (a lifesteal
damage card still scores through its damage; an entity's ward does not add presence value).

**State, replay, and compatibility.** No new state fields are serialized. Replay format bumps to
`7` for the optional play-action `alternative_cost` marker: v6-or-older logs carrying it are
rejected with `unsupported-format-version`, while v2-v6 logs remain readable and seekable through their
existing vocabulary (v3-v6 checksums verify; v2 has no checksums). Canonical card JSON omits empty `alternative_cost`; new
effects are additive under project format 1 and require an EV-146-or-newer build. CardForge
showcase cards `ironclad` (ward entity), `dusk_stalker` (hexproof entity), `crimson_drain`
(lifesteal damage), `execute` (HP condition), `rally` (board-control condition + discard
alternative cost), and `reckless_blast` (life alternative cost) are wired into the showcase
decks; the default match still ends by elimination (tick 19, `player-2`) and exercises lifesteal,
hexproof, ward, a condition, and an alternative-cost play. EV-153 (Phase 13) replaced the GUI
Play/`voyabon-player` auto-pick behavior with the shared headless `play_interaction` picker:
single-action cards still apply immediately, multi-mode cards ask for mana vs alternative cost,
multi-target entity cards highlight visible board entity cards (or page hidden targets) for an
explicit target choice, and picker state resets after each applied action. Phase 14 (EV-154)
delivers the remaining G-05 runtime UI (§5.4f). The GUI
editor displays/removes alternative costs and structured condition/keyword records (and can add a
default life-2 alternative cost); full condition/keyword/alternative-cost authoring remains
JSON/DSL-first, like trigger/continuous records.

### 5.4f Runtime game UI (Phase 14, EV-154)

Phase 14 completes G-05 with a custom **runtime UI toolkit** for game content (presentation-only;
ImGui remains the editor UI) shared by the GUI Play viewport and `voyabon-player`. It lives in
`voyabon-play-scene` (SDL-free, render2d-based) and adds no mutation path, no persisted state,
and no duel/replay/project format change.

**Toolkit (`src/play/include/voyabon/runtime_ui.hpp`, `voyabon::ui`).** `UiTheme` palette,
`UiInsets`, `UiAlign`, `UiButtonState` (Normal/Selected/Disabled), `UiHitTarget` (virtual-pixel
rect + caller id/value), deterministic design-space layout helpers `UiLayout::{inset, columns,
rows}` (invalid, non-finite, negative-gap, or overflowing inputs return zero-sized rects
without throwing), and `UiCanvas` mapping 640x360 design rectangles into virtual pixels through
the Play scene scale/offset: `panel`/`surface` (filled quad + border), `bar` (clamped fraction
gauge; NaN draws no fill and +/-inf clamps to 0/1), `label` (embedded bitmap font single-line
truncation or wrapping capped to the label height, horizontal alignment, optional vertical
centering; single-line labels
replace ASCII control/newline bytes with spaces — also applied by the scene's single-line
`truncateText` for card/picker labels), and `button` (themed states; enabled/selected
buttons emit a hit, disabled buttons do not). Calls with a non-finite/non-positive scale,
non-finite offset, or empty/non-finite rectangle are ignored. The toolkit appends ordinary
`render2d::DrawList` quads/text on the caller's layer and is deterministic for identical inputs.

**Headless model (`play_ui.hpp`).** `PlayUiScreen` (`MainMenu`, `DeckSelect`, `Settings`,
`Playing`; default `Playing` for existing scene callers), `PlayUiSettings` (`QualityTier` default
Medium, `showHudHints` default true, `opponentAi` default normal/balanced/midrange; shared model
defaults; player persists via profile in
§5.4g while GUI Play stays session-only), `PlayUiState` (screen, player and
opponent deck ids, deck page, settings), `PlayUiControl` (StartMatch, OpenDeckSelect, OpenSettings,
Quit, Back, DeckPlayer/DeckOpponent + prev/next page, Menu, NewMatch, MainMenu, QualityOption,
HintsOption, DifficultyOption, PersonalityOption, ArchetypeOption), `PlayUiEffect`
(`None`/`StartMatch`/`StartCampaignStage`/`ContinueMatch`/`Quit`), and `PlayUiStep`. `initPlayUiState`
seeds/repairs deck ids from the project/config while preserving valid selections and clamps the
deck page; `applyPlayUiDecks` copies the base `DuelConfig` and applies valid selected deck ids to
the first two slots only (unknown ids and later slots keep base values); `deckSummaryLabel`/
`deckOptionLabel` format `<id> (<N> card[s][, sb M])` (empty id renders as `(unnamed)`; the
`sb` suffix appears only when non-zero); `routePlayUiControl` implements per-screen
transitions and ignores stale/wrong-screen controls and paging at a bound. `StartMatch` and
`Quit` are effects for the adapter; `StartMatch`/`NewMatch` do not change the screen themselves
— adapters commit `PlayUiScreen::Playing` only after `applyPlayUiDecks` + `duel::createDuel`
succeed, and deckless projects reject start controls. `routePlayUiKey` routes player keys
headlessly (`Escape` cancels an active picker, returns to `MainMenu` from other screens, or
requests quit on `MainMenu`; `Restart` requests a fresh match and picker cancel while leaving the
screen for the adapter to commit on success). The model never creates/applies a duel or mutates
project/config.

**Scene screens and HUD (`play_scene`).** `PlaySceneSnapshot.decks` captures project deck entry
counts in project order; `PlaySceneOptions.ui` carries `PlayUiState`; `PlaySceneHitKind::RuntimeUi`
plus `PlaySceneHitTarget::{uiControl, uiValue}` carry toolkit hits. `buildPlayScene` renders:
- `MainMenu`: title/project/selected-decks summary and Start Match (disabled when the project
  has no decks) / Deck Select / Settings / Quit.
- `DeckSelect`: two columns for the player/opponent deck slots, five deck rows per page with
  selected highlight, `< Prev`/`Next >` pager (disabled at bounds), page label, Back, Start Match
  (disabled when the project has no decks); labels show card/sideboard counts.
- `Settings`: Quality Low/Medium/High, HUD hints On/Off, AI difficulty Easy/Normal/Hard, AI
  personality Aggressive/Balanced/Defensive, and AI archetype Aggro/Midrange/Control selected
  option rows, presentation note, Back (Phase 17 §5.4h).
- `Playing`: background/table, toolkit HUD header (title, tick, Menu button), player panels with
  HP/mana bars and wrapped counts (two-line cap; normal duel counts fit all
  hand/deck/played/zone tokens inside the panel),
  turn/priority/stack/outcome status, End Turn/Pass Priority button
  (preserving the `EndTurn` hit kind), match-over New Match (disabled with no decks)/Main Menu
  buttons, and the optional HUD hint line; hand/board cards, HP badges, and EV-153 picker
  overlays are unchanged and picker blockers remain topmost.
Non-Playing screens draw only the background and toolkit screen (`cardsDrawn = 0`) and produce
only `RuntimeUi` hits. Screens never mutate duel/project state.

**Adapters.** GUI: `ViewportState.playUi`; `restart` normalizes the selection with
`initPlayUiState` and creates the duel from `applyPlayUiDecks` (so deck select persists across
restart/reload while settings/screen survive restarts); `drawDuelPanel` routes `RuntimeUi` hits
through `routePlayUiControl` (StartMatch -> `restart`, committing the Playing screen only when
`restart` succeeds; Quit -> Design workspace, transitions -> screen updates; picker cancels),
gates EndTurn/picker hits on the Playing screen, and
`PlayView::render` applies `settings.qualityTier` to `RenderOptions::lighting`. GUI
`applyDuelAction` also auto-plays seat 1 with `chooseAiAction(..., playUi.settings.opponentAi)`
after every applied action until a human decision is pending or the match ends (Phase 17 §5.4h).
Player:
`render2d_view.cpp` starts on `MainMenu`, seeds deck ids and the opponent AI policy, passes the UI
state to `PlaySceneOptions` and `RenderOptions::lighting.qualityTier`, and routes `RuntimeUi` hits
ignoring SDL key repeat; Start Match/New Match/R create a fresh match with `applyPlayUiDecks`
through a copied `PlayerState` + `beginMatch` (rules API) and commit the Playing screen only on
success (failed starts log `state.error` and keep the previous screen), Quit exits, Escape/R
route through `routePlayUiKey` (Escape cancels an active picker or opens the main menu, quitting
on the main menu), and stale hit geometry is cleared after any activation and on Escape/R
transitions; non-RuntimeUi hits are ignored outside the Playing screen and quit clears hits,
skipping queued input/final frame. During Playing the player accepts input only for the human
seat (player 0) and runs `runOpponentAi` for seat 1 after start/continue/human actions; the
player remains read-only over project documents.

**Limits/decisions.** Runtime UI controls are mouse/touch-only (no keyboard focus/navigation;
player keys are Escape/R only, with key repeat ignored; Android Back is not mapped yet).
Settings are presentation-only in the shared model; the standalone player persists them
(including the Phase 17 `opponent_ai` policy) through its profile store (Phase 15 §5.4g), while
GUI Play stays profile-less/default (session-only settings). Deck select covers
the first two deck slots (`deckIds[0..1]`) and, since Phase 15, locks decks whose unlock state is
not satisfied. Quality tier flows to renderer lighting settings; the current Play scene uses
unlit card/fallback quads. `StartMatch` changes only the match config passed to
`duel::createDuel`; project/deck files are never written. G-17 accessibility remains deferred
(EV-156).

### 5.4g Player persistence, profile, and campaign meta progression (Phase 15, EV-157/EV-158)

Phase 15 delivers G-06 (save/load, player profile, meta progression) without editing the bundled
game/demo content (`projects/cardforge/` stays human-owned and untouched), without changing duel
rules/state/checksums/replay format, and without adding a dependency or second project mutation
path. Profile/save files are player-local user data outside project documents.

**Optional campaign document (`campaign.json`, format 1).** Loaded/validated by `voyabon-duel`
(`campaign.hpp/.cpp`) in `ProjectSession` against the parsed core project and copied by packages:

```json
{
  "format_version": 1,
  "starting_unlocks": { "cards": ["spark"], "decks": ["starter"] },
  "stages": [
    { "id": "stage-1", "name": "Opening", "opponent_deck": "starter",
      "player_deck": "starter",
      "rewards": { "cards": ["mend"], "decks": ["unlocked"] } }
  ]
}
```

- `starting_unlocks` is optional (`cards`/`decks` arrays, each <= 4096 entries; accepted ids are
  stored sorted; duplicate ids fail `duplicate-id`; all ids must exist; the file is capped at
  4 MiB). `stages` is required, non-empty, bounded to 256; each stage requires a unique safe `id`
  (max 64, schema-constrained), a non-empty single-line `name` (max 128 bytes, schema-constrained),
  and an existing `opponent_deck`; optional `player_deck` and `rewards` (<= 4096 entries) must
  reference existing decks/cards. Unknown references fail `unknown-card`/`unknown-deck`; malformed
  types/versions fail structurally (unsigned values above the integer range are rejected without
  throwing). Authorization is validated cumulatively: each fixed `player_deck` must be unlocked
  and playable from `starting_unlocks` plus earlier-stage rewards, and stages without a fixed deck
  require at least one playable project deck (`unplayable-deck` otherwise). `ProjectSession`
  carries `hasCampaign`/`campaignValid`/`campaignErrors`/`campaign` and includes `campaignValid`
  in `valid`; `voyabon check` reports campaign errors in its validate stage; `voyabon schema
  --kind campaign`, the schema bundle, MCP `get_project_schema`/`voyabon://schema/campaign`, the
  GUI schema browser, and `project.view` (`schema_kind: "campaign"`) include `campaignFile()`
  (`kCampaignFormatVersion = 1`); `campaign.json` is in the service/sealed project-document
  allow-list (`kSealableFiles`) so sealing/unsealing/list/read/view/diff/history cover it (older
  readers that predate EV-158 reject manifests containing it). No campaign file means every
  card/deck is unlocked. `ReplayEntry::fromJSON` is also added for validated save-log parsing.
  `CampaignDefinition`/`CampaignStage::toJSON` emit the canonical full shape (including always
  writing `starting_unlocks`/`rewards` and omitting empty `player_deck`); there is no campaign
  writer API and the loader accepts omitted optional fields (one-way canonicalization).

**Player profile (`PlayerProfile`, format 1).** New `src/player/include/voyabon/player_profile.hpp`
and `src/player/src/player_profile.cpp` in `voyabon-player-core`:

```json
{
  "format_version": 1,
  "project": "CardForge",
  "player_name": "Player",
  "settings": { "quality_tier": 1, "show_hud_hints": true },
  "decks": { "player": "", "opponent": "" },
  "progression": { "completed_stages": [], "matches_played": 0, "matches_won": 0 }
}
```

`completed_stages` is sorted/unique for canonical bytes; names/labels are bounded single-line
strings; counters are non-negative with `matches_won <= matches_played`. `quality_tier` matches
`render2d::QualityTier` (0 Low, 1 Medium, 2 High) without making player-core depend on render2d.
Since Phase 17 (§5.4h), `settings` may carry an optional `opponent_ai` object
(`{"archetype":"midrange|aggro|control","difficulty":"normal|easy|hard",
"personality":"balanced|aggressive|defensive"}` in canonical key order); the legacy-equivalent
default is omitted so existing profile bytes stay unchanged and old profiles without the field
load the default policy. Since Phase 19 (§5.4j), `progression` may carry an optional boolean
`tutorial_completed`; it is omitted at the default `false` so existing profile bytes stay
unchanged, explicit `false` normalizes to the omitted representation, and non-boolean values
fail `invalid-type` with field `progression.tutorial_completed`.
Missing profile files return the default profile (`projectName`, player name `Player`, Medium,
hints on, default AI); malformed/newer/oversized/wrong-project files return structured errors
(`invalid-json`, `unsupported-format-version`, `project-mismatch`, etc.) and are not silently
overwritten by the player (profile writes are disabled after a failed load).

**Match save (`MatchSave`, format 1).** Captures an in-progress match:

```json
{
  "format_version": 1, "slot": "autosave",
  "project": { "name": "CardForge", "version": "1.0.0", "hash": "0x..." },
  "campaign_stage": "stage-1",
  "config": { "...": "DuelConfig.toJSON()" },
  "state": { "...": "DuelState.toJSON()" },
  "state_checksum": "0x...",
  "log": [ { "...": "ReplayEntry.toJSON()" } ]
}
```

`project.hash` is `projectFingerprintHex(project)`: FNV-1a 64 over canonical JSON of project
name/version, match config, sorted cards (`CardDefinition::toJSON`), and sorted decks (main +
sideboard); campaign document content is excluded and stage lock state is revalidated against
the campaign/profile on Continue. `MatchSave::fromJSON` validates shape/version, safe slot,
project hash syntax, config/state consistency (`max_hp`/mana/draw/player count), a bounded
hex `state_checksum` (<= 64 bytes, recomputed with `duel::stateChecksumHex`), and a replay log of
at most `kMaxMatchSaveLogEntries = 100,000` entries numbered `1..tickCount` in order via
`ReplayEntry::fromJSON` (bounded non-negative fields, safe integer parsing; play entries require
`card_id`; save files are capped at 16 MiB). `restoreMatchSave(project, save)` rechecks
config/state consistency and project name/version/fingerprint plus `validateDuelConfig`, rejects
finished matches (`match-finished`), and returns a resumable in-progress `PlayerState`.
`captureMatchSave(state, slot)` requires an active, unfinished match. `isMatchSaveLoadable`
combines parsing/restoration with project compatibility and the current campaign stage
unlock state. Match-save checksum/fingerprint are FNV-1a 64 integrity/identity checks, not
authentication; `PlayerProfile` has no checksum and is structurally validated canonical JSON.

**Store and progression.** `PlayerStore::open(dataRoot, projectName)` canonicalizes the data
root and keys one project under `dataRoot/profiles/<slug>-<fnv64(projectName)>.json` and
`dataRoot/saves/<key>/<slot>.json`; reads/writes reject symlinked components below the data root
and use bounded reads (`1 MiB` profile, `16 MiB` save) with
`platform::writeFileAtomicBounded` (canonical JSON, owner-only paths). Slots are safe filename
ids excluding Windows device names (`con`, `nul`, `com1`, ...). `defaultPlayerDataRoot()` resolves
`<user config>/voyabon/player`; `resolvePlayerDataRoot(projectRoot, dataRoot)` canonicalizes and
rejects roots equal to or inside the project/package tree; the player accepts `--data-dir PATH`. In `voyabon-play-scene` (`play_ui`/`play_scene`), `PlayUiProgress`
(`PlayUiStage`, `PlayUiCollectionEntry`, locked deck ids, has-save/has-campaign, stats, notice)
drives the MainMenu profile summary/Continue/Campaign/Collection buttons, Campaign and
Collection screens (5 stages/page, 8 cards/page), locked-deck rows/guards, and
`PlayUiEffect::{StartCampaignStage, ContinueMatch}`. Default (empty) progress keeps GUI Play and
legacy tests on the original menu.

`resolveUnlocks(project, campaign, profile)` returns sorted unlocked card/deck ids: all project
ids without a campaign, otherwise `starting_unlocks` plus rewards of completed stages (filtered to
project ids). `isDeckPlayable` requires the deck id and every main/sideboard card id to be
unlocked; `isStageUnlocked` is true for a completed stage or when all earlier stages are
completed. `applyMatchOutcome` (called once per finished match by the adapter) saturates and
increments `matches_played`/`matches_won` (player-1 wins), and only for an unlocked first-time
stage win marks the stage completed and reports newly unlocked cards/decks; out-of-order, locked,
or repeated stage wins increment stats only and never re-grant rewards. `voyabon-player` loads
the project (including optional `campaign.json`) and opens `PlayerStore` at the data root,
populates UI progress/collection/locked decks, persists settings/deck selections/opponent AI
policy, creates
campaign/normal matches with locked-deck guards and visible start-failure notices, autosaves the
`autosave` slot after each action/start, keeps the in-progress autosave if a profile save fails
and otherwise deletes it after applying progression/reward notices on match end, shows notices on
Campaign/MainMenu/match-over HUD, restores Continue only when `isMatchSaveLoadable` passes, and
leaves `--smoke` pure/deterministic and project documents read-only. GUI Play keeps default
profile-less progress and session-only settings. Named slots exist in `PlayerStore` but the
windowed player uses only `autosave`. Limits: collection view is read-only (no deck
building/acquisition quantities), no campaign editor, and GUI Play has no profile store.

### 5.4h Deterministic AI opponent depth (Phase 17, G-09, EV-160/EV-161)

Phase 17 delivers G-09 (AI opponent depth: difficulty, personalities, archetypes) without
changing rules, `DuelState`/checksums, replay/project/duel config formats, dependencies, or
bundled game content. The legacy greedy policy remains the default and is byte-identical.

**API (`src/duel/include/voyabon/ai.hpp`, `src/duel/src/ai.cpp`).**
- Closed vocabularies: `AiDifficulty { Easy, Normal, Hard }`, `AiPersonality { Aggressive,
  Balanced, Defensive }`, `AiArchetype { Aggro, Midrange, Control }`; stable lowercase names and
  strict string parsers.
- `AiPolicy { difficulty = Normal, personality = Balanced, archetype = Midrange }` with
  `toJSON()` (canonical object; keys sort as `archetype`/`difficulty`/`personality`) and strict
  `fromJSON()` (structured `invalid-type`/`missing-required-field` errors). `AiPolicy{}` is the
  legacy-equivalent default.
- `chooseAiAction(state, project, policy)` selects the legal action for the acting player
  (main-phase active player or stack priority holder). `chooseAction(state, project)` delegates to
  `chooseAiAction(state, project, AiPolicy{})`.
- `DuelRunOptions { std::array<std::optional<AiPolicy>, 2> aiPolicies }` is an optional trailing
  argument to `runDuel()`; a missing seat policy uses legacy `chooseAction`. Existing callers are
  unchanged.

**Weighted scoring (integer only).** The legacy score components are parameterized by integer
weights: damage 2, self-damage 2, heal 1, enemy-heal 1, draw 1, enemy-draw 1, entity impact 2
(entity damage/destroy/exile), entity heal 1, discard 1, board value 1, low-cost bonus 0.
Archetype sets the base plan: Aggro damage 3 with +2 for play actions costing <= 2; Midrange
unchanged; Control damage 1, heal 2, draw 2, discard 2. Personality then adjusts: Aggressive
damage +1, self-damage -1 (floor 1), heal -1 (floor 0); Defensive damage -1 (floor 1),
self-damage +1, heal +1, entity-heal +1, board-value +1; Balanced unchanged. Condition-nested
effects still score only when their predicate holds; keywords add no score; a play scoring <= 0
is skipped in easy/normal greedy ordering. All arithmetic is exact `int64`; no floats, clocks, or
host randomness are used.

**Difficulty.**
- Normal: legacy greedy ordering (highest score, then lowest cost, mana payment over alternative
  cost, then the existing seeded tie-break hash), with the policy's weights. The default policy is
  byte-for-byte identical to the pre-Phase-17 `chooseAction` (covered by a full-match equivalence
  test and explicit-default `runDuel` comparison).
- Easy: deliberately myopic and deterministic: on ticks where `tickCount % 3 == 0` (including
  tick 0) it yields (`EndTurn`/`PassPriority`); otherwise it chooses the cheapest positive-score
  play (highest score within that cost, mana over alternative cost, seeded tie-break).
- Hard: bounded lookahead over at most the top 16 candidate plays ranked by immediate weighted
  score. For each candidate and for the default no-play action it applies the action through
  `applyAction`, evaluates the resulting position with the policy's integer weights (terminal
  winner ±1e12; HP with heal/damage weights, own board health x board value minus enemy board
  health x entity impact, hand-size difference x draw weight), and applies one deterministic
  legacy-greedy opponent reply when the opponent acts next. Ties fall back to immediate score,
  cost, alternative-cost preference, and the seeded tie-break hash. The candidate cap keeps
  huge hands bounded and deterministic.

**Adapters and player settings.** Standalone `voyabon-player` treats seat 0 as the human and seat 1
as the deterministic AI opponent: `runOpponentAi(state, policy, maxActions=4096)` (in
`voyabon-player-core`) repeatedly calls `duel::chooseAiAction` and applies each action through
`applyPlayerAction` until the human seat is to act, the match ends, or the bound returns
`ai-action-limit`. `render2d_view.cpp` runs it after match start, Continue, and every human
action, accepts Playing input only on the human seat, and autosaves only after the AI finishes
(the log contains human and AI entries; all state changes remain through the rules API; AI
failures surface as a visible Playing notice and do not save a partial AI turn). GUI Play
uses the same seat-1 AI in `applyDuelAction` with `PlayUiSettings.opponentAi` (session-only
settings); `applyDuelAction` rejects finished matches with `match-over`, rejects non-human-turn
actions with `not-human-turn`, and both adapters cap one AI sequence at 4096 actions
(`ai-action-limit`, while `runOpponentAi` also returns `no active match` for an inactive state).
The runtime Settings screen exposes
Difficulty/Personality/Archetype option rows
(`PlayUiControl::{DifficultyOption, PersonalityOption, ArchetypeOption}`); the standalone player
persists the policy as optional profile `settings.opponent_ai` (Phase 15 profile format 1;
omitted at default; validated on load), while GUI Play remains profile-less.
`--smoke`/`runDeterministic`, replay/balance simulation, CLI, and MCP keep the legacy greedy
policy by default; no new API/MCP method or project/schema format was added.

**Limits.** Hard lookahead is bounded to two plies/top 16 candidates (no Monte Carlo/expectimax
and no hidden-information model); easy mistakes are deliberate; the engine still reveals full
state to the AI; AI policy is not part of `DuelConfig`/`duel.json` or match saves (the player uses
the current profile policy on Continue and mid-match Settings changes take effect on the next AI
decision); GUI Play has no profile persistence; simulation/balance/CLI/MCP keep legacy greedy
unless callers use `DuelRunOptions`/`chooseAiAction` directly.

### 5.4i Deterministic meta formats: rules, sideboards, series, limited, tournaments (Phase 18, G-08, EV-162/EV-163)

Phase 18 delivers G-08 (meta formats: best-of-3/series, sideboard, draft/sealed, tournament
rules) as a pure headless module without changing duel rules, `DuelState`/checksums,
replay/project/duel-config formats, dependencies, or bundled content. The typed API and CLI
expose the module, and the service manifest/dispatch exposes the API methods as read/simulate
handlers; player/GUI integration and new MCP tools are out of scope for this bounded phase. All operations are integer-only and deterministic (same project + options ->
byte-identical JSON/game outcomes).

**Module (`src/duel/include/voyabon/formats.hpp`, `src/duel/src/formats.cpp`).**
- **Format rules.** `FormatRules { minMainDeck=0, maxMainDeck=kMaxDeckSize,
  maxCopiesPerCard=kMaxDeckQuantity, maxSideboard=kMaxDeckSize,
  maxSideboardSwaps=kMaxDeckQuantity, bannedCards }` with canonical `toJSON()` (banned cards
  sorted) and strict `fromJSON()` (non-negative integer fields, `min <= max`, banned cards
  non-empty/unique; unknown keys ignored). Defaults are permissive and aligned with core upper
  bounds (max main/sideboard size, per-zone card quantity, and swap total): default
  `maxCopiesPerCard` is `2 * kMaxDeckQuantity` (combined main+sideboard) and default
  `maxSideboardSwaps` is `kMaxDeckSize`; only `minMainDeck = 0` is looser than the loader's
  non-empty main-deck rule.
  `validateDeckForFormat(project, deck, rules)` returns all structured errors in deterministic
  order: duplicate/unknown card references (`duplicate-id`/`unknown-card`), `deck-too-small`,
  `deck-too-large`, `sideboard-too-large`, `banned-card`, and `too-many-copies` (combined main +
  sideboard count per card id).
- **Sideboard plans.** `SideboardSwap { card_out, card_in, quantity=1 }` (strict JSON
  `fromJSON`; `card_out != card_in`, quantity in `[1, kMaxDeckQuantity]`) and
  `SideboardPlan { swaps }`. `applySideboard(deck, plan, rules?)` works on a copy: each swap moves
  `quantity` copies from the main deck to the sideboard and the same quantity from the sideboard
  to the main deck, preserving existing entry order where possible (new ids append in swap
  order); errors are `invalid-swap`, `insufficient-cards` (with card/requested/available
  context), `too-many-swaps`, or the first rule validation error. Plans never mutate project
  decks and are always relative to the registered deck.
- **Best-of-N series.** `runSeries(project, config, SeriesOptions{ bestOf, sideboards[seat][game],
  runOptions, seedHashOverride?, formatRules? })`. `bestOf` is odd in `[1, 9]`; project/config
  must be two-player with two deck ids; supplied sideboard plans are validated up front
  (`sideboards[seat].size() <= bestOf`). Game 0 uses the base seed (`seedHashOverride` or the
  project's canonical deck seed, matching `runDuel`), and game `g > 0` derives
  `SplitMix64(fnv1a64("series-game|" + baseSeed + "|" + g)).next()`. Each game constructs a
  temporary two-deck project from the sideboarded decks and calls `runDuel` with the derived seed
  and `runOptions`. Play stops when a seat reaches `bestOf / 2 + 1` wins or after `bestOf` games
  (non-elimination results are draws and never award a win; a series without a majority is a
  draw with `winnerSeat = -1`). Results record per-game `winner` (registered deck id or "draw"),
  `winnerSeat`, `reason`, `ticks`, `seedHash`, and final state checksum
  (`stateChecksum`), plus series wins/winner. A best-of-1 series without sideboards matches
  `runDuel` seed/result/checksum exactly.
- **Sealed pools.** `generateSealedPools(project, SealedOptions{ seed?, seats, packsPerSeat,
  cardsPerPack, cardCopiesPerPack })`. Bounds: seats `[1, 8]`, packsPerSeat `[1, 16]`,
  cardsPerPack `[1, 64]`, cardCopiesPerPack `[1, 64]`, sheet cap 1,000,000 entries; the pack
  sheet contains every project card `cardCopiesPerPack` times (sorted by card id) and each pack
  draws `cardsPerPack` cards without replacement from a Fisher-Yates shuffle seeded with
  `SplitMix64(fnv1a64("limited-pack|" + seed + "|" + packIndex)).next()` (pack index seat-major:
  `seat * packsPerSeat + packInSeat`). Null seed uses the project seed hash. Pools aggregate
  counts as sorted card-id entries and record the effective seed.
- **Draft.** `runDraft(project, DraftOptions{ seed?, seats, packsPerSeat, cardsPerPack,
  cardCopiesPerPack })` uses the same pack generation. Each round every seat opens one pack;
  for every pick all seats pick from their current pack simultaneously (deterministic pick value
  below), then packs pass to `(seat + 1) % seats`; repeats `cardsPerPack` times. Each seat ends
  with `packsPerSeat * cardsPerPack` cards in a sorted pool. Pick value is an exact integer score:
  `cost * 4 + damage * 3 + heal * 2 + draw * 3 + entityDamage * 3 + entityHeal * 2 + destroy * 5
  + exile * 5 + discard * 3`, plus entity `health`, `+1` for instant timing, `+1` for a non-empty
  alternative cost; ties pick the lexicographically smallest card id.
- **Limited deck builder.** `buildLimitedDeck(project, pool, deckId, mainDeckSize=0, rules?)`
  validates safe deck id/pool references (unknown/duplicate/empty errors), ranks pool cards by
  the same pick value (highest first, card id ascending) and fills up to `mainDeckSize` (0 =
  all pool cards capped by `rules.maxMainDeck`), returning sorted entries with no sideboard;
  `insufficient-pool`, `out-of-range`, and rule validation errors are structured.
- **Tournaments.** `runTournament(project, config, TournamentOptions{ bestOf, deckIds,
  runOptions, seedHashOverride?, formatRules? })`: deckIds empty selects all project decks sorted
  by id; requires `[2, 16]` distinct known decks and optionally validates them with
  `formatRules`. It runs an ordered-pair (double) round-robin: for every ordered pair
  `(deckA seat 0, deckB seat 1)` with `deckA != deckB` it runs a best-of-`bestOf` series with
  pair seed `SplitMix64(fnv1a64("tournament-pair|" + baseSeed + "|" + pairIndex)).next()`.
  Standings track match wins/losses/draws, game wins/losses/draws, and game differential; ranking
  sorts by match wins desc, game differential desc, game wins desc, deck id asc; `champion` is
  the top deck id (deterministic tie-break).

**Adapters and limits.** The typed API adds read-only `Client` methods `validateDeckFormat`,
`previewSideboard`, `runSeries`, `sealedPools`, `draftPools`, `buildLimitedDeck`, and
`runTournament` (`format.*`/`meta.*` entries in the API manifest), and the CLI adds
`format-check`, `series`, `sealed`, `draft`, and `tournament` commands. No project files are
written; no `meta.json`/format document, no new schema kind, no player/GUI sideboard-series UI,
no draft/sealed UI, no new MCP tools (the service manifest/dispatch exposes the API methods as
read/simulate handlers), no game-content edits, and no replay format change are included. `DuelState` still loads sideboards as the never-dealt `sideboard` zone; series
hold prepared decks only for the temporary in-memory game projection.

### 5.4j Player tutorial and onboarding (Phase 19, G-16, EV-166/EV-167)

Phase 19 delivers G-16 (player tutorial/onboarding) as a presentation-only runtime UI flow shared
by GUI Play and `voyabon-player`. It adds no dependency, no project document/schema kind, no
duel/replay/project/duel-config format or checksum change, no new typed API/CLI/MCP method, and no
bundled `projects/` edit. Every match action still goes through the existing rules API
(`duel::createDuel`/`applyAction` via the adapters); tutorial state never enters duel state.

**Headless model and screens (`voyabon-play-scene`).**
- `PlayUiScreen::Tutorial` joins `MainMenu`/`DeckSelect`/`Campaign`/`Collection`/`Settings`/`Playing`.
- `PlayUiTutorial { page=0, completed=false, active=false, step=None }` lives in `PlayUiState`;
  `PlayUiTutorialStep` is `None`/`PlayCard`/`OpponentTurn`/`Finish`.
- Four deterministic lesson pages (`kTutorialPageCount = 4`; `tutorialPageTitle`/`tutorialPageBody`
  clamp page indices past the end): Goal and turn basics, Playing cards and pickers, Priority,
  stack, and turn flow, Practice and progression. `tutorialCoachText(step)` supplies stable coach
  copy (`None` -> empty string).
- Controls: `OpenTutorial` (MainMenu -> Tutorial), `TutorialPrevPage`/`TutorialNextPage` (bounded
  paging on Tutorial), `StartTutorialMatch` (Tutorial, requires a playable deck, emits
  `PlayUiEffect::StartTutorialMatch` without changing the screen), `FinishTutorial` (Tutorial ->
  `completed=true`, clears active/step, returns MainMenu), `TutorialExit` (Playing with active
  practice -> clears active/step, returns Tutorial without completing). `Back` also leaves
  Tutorial; `StartMatch`/`ContinueMatch` clear active practice; `Menu`/`MainMenu` control and
  Escape while Playing clear active practice and return to MainMenu. Wrong-screen/stale controls
  are rejected.
- Helpers: `beginPlayUiTutorialPractice` (active=true, step PlayCard, screen Playing),
  `exitPlayUiTutorialPractice` (active=false, step None, completion unchanged),
  `finishPlayUiTutorialPractice` (active=false, step None, completed=true), and safe transition
  helpers `notePlayUiTutorialCardPlayed` (PlayCard -> OpponentTurn; a main-phase play
  auto-completes its turn once effects resolve), `notePlayUiTutorialEndTurn` (PlayCard ->
  OpponentTurn), `notePlayUiTutorialHumanTurn` (OpponentTurn -> Finish); all are no-ops unless
  practice is active or the transition applies.
- MainMenu adds a `Tutorial` button and, while `tutorial.completed` is false, the onboarding hint
  `"New here? Open Tutorial to learn the basics."` (completed menus show the runtime UI footer).
  Menu button spacing is compact enough for up to 8 rows. The Tutorial screen renders a lesson
  panel with page title/body, page indicator `page N/4`, Back, Prev/Next (disabled at bounds),
  Done, and Start Practice (disabled without an unlocked deck). Playing renders, while a
  practice match is active, a `Tutorial: <coach>` panel with an `Exit` (`TutorialExit`) control in
  the notice region (an active progress notice such as an AI failure takes precedence; the coach
  bar/Exit is suppressed while a mode/target picker overlay is open so modal picker hits never
  overlap); normal notices render unchanged when practice is inactive. Non-Playing screens stay
  `cardsDrawn = 0`, all hits are `RuntimeUi`, and rendering is deterministic.

**Adapters and persistence.**
- GUI Play (`src/gui/src/render_panels.cpp`, `viewport.cpp`): `StartTutorialMatch` calls
  `restart(viewport)` then `beginPlayUiTutorialPractice` on success; `applyDuelAction` advances
  card/end-turn coach steps for human actions, completes onboarding (`finishPlayUiTutorialPractice`)
  when the match ends, and moves `OpponentTurn -> Finish` when control returns for the human main
  phase (stack empty and human active; stack-response priority stays on `OpponentTurn`);
  `restart` resets an active step to PlayCard and preserves `completed`; GUI Play completion is
  session-only (no profile store).
- `voyabon-player` (`src/player/src/render2d_view.cpp`): seeds `uiState.tutorial.completed` from
  `profile.tutorialCompleted`; `StartTutorialMatch` creates a match with the selected decks
  through the existing `beginMatch` path and calls `beginPlayUiTutorialPractice`. Human
  PlayCard/EndTurn actions and `runOpponentAi` turn return feed the same state helpers. Tutorial
  practice never autosaves and never calls `applyMatchOutcome` (no stats/campaign stage/rewards);
  it completes on match end (persisting `tutorialCompleted` and showing `"Tutorial complete"`,
  with a `"progress not saved"` suffix on profile write failure) or via Tutorial screen Done
  (persisting and showing the same notice); TutorialExit/Menu/Escape exit practice without
  completing; R restarts the active tutorial practice (or regular/campaign match otherwise).
  Normal matches and Continue clear any active practice; `--smoke` and project documents remain
  read-only.
- Profile: `PlayerProfile::tutorialCompleted` (default false) serializes as optional
  `progression.tutorial_completed` only when true; `fromJSON` accepts omitted/false/true and
  rejects non-booleans with `invalid-type` (field `progression.tutorial_completed`). Profile
  format stays 1 and default/legacy bytes are unchanged.

**Limits.** Lesson copy is generic English-only text (no per-project tutorial authoring/DSL,
no `tutorial.json`, no hard-coded card/deck ids, no scripted per-card puzzles or rewards); practice
uses the selected decks and the current AI policy; tutorial practice does not save/resume or count
toward stats; GUI Play cannot persist completion; runtime controls remain mouse/touch-only
(Escape/R only keys, key repeat ignored, Android Back not mapped); no localization/accessibility
work (G-07/G-17 remain deferred).

### 5.5 Minimal card DSL (M6b, EV-32; extended EV-40, EV-144, EV-145, EV-146)

The DSL is an optional authoring layer; JSON remains the canonical project format
(the loader ignores `.dsl` files). One `cards/*.dsl` source compiles to one
`cards/<id>.json`:

```
card <id>                          // required, exactly once
name <display name>                // optional, exactly once; defaults to <id>
cost <integer >= 0>                // required, exactly once
timing sorcery|instant             // optional, exactly once; defaults to sorcery
kind spell|entity                  // optional, exactly once; defaults to spell
health <integer >= 1>              // required for kind entity; rejected for spells
effect damage <n> to self|enemy|self_entity|enemy_entity
effect heal   <n> to self|enemy|self_entity|enemy_entity
effect draw   <n> [to self|enemy]  // zero or more; target defaults to self
effect destroy self_entity|enemy_entity
effect exile   self_entity|enemy_entity
effect discard <n> [to self|enemy] // target defaults to enemy
trigger <when> [for self|enemy|any] <effect...>
                                   // zero or more; <when> is card_played, turn_start, or
                                   // damage_taken; nested effect is one immediate player effect
continuous <stat> <+/-n> [to self|enemy|any]
                                   // zero or more; <stat> is damage/heal/draw; scope defaults any
keyword ward <n> | lifesteal | hexproof
                                   // zero or more; static keywords (ward entity-only)
alt_cost life|discard <integer >= 1>
                                   // optional, at most once; card alternative_cost
condition <check> [value] <effect...>
                                   // zero or more; <check> is self_hp_at_most, enemy_hp_at_most,
                                   // self_controls_entity, enemy_controls_entity,
                                   // self_hand_at_least, or enemy_hand_at_least; the trailing
                                   // tokens use the immediate `effect` grammar
```

- Blank lines and `#` comments are ignored; CRLF is accepted.
- `voyabon compile <project>` processes sources in lexicographic filename order,
  validates every source first, and writes nothing if any source is invalid
  (all-or-nothing).
- Output uses `CardDefinition::toJSON().dump(2)` plus a trailing newline, so
  recompiling the same source is byte-identical.
- Every error is a structured `{ code, message, context }` record; `context`
  carries `file`, `line` (1-based) and `directive` where applicable.
- Card ids use the safe filename alphabet (lowercase letters, digits, `-`, `_`,
  `.`; max 64; `.`/`..` rejected).
- Compilation validates DSL grammar and generic int32 token bounds; duel-layer constraints
  (cumulative `kMaxDamage`/`kMaxHp` bounds, keyword kind/duplicate rules, single entity target
  scope, entity kind/health) remain enforced by the loader, `voyabon check`, and the typed API.

`voyabon lsp` (P5.4, `src/lsp/`) reuses this compiler as the diagnostic authority: it compiles the
open buffer with `compileCardSource`, compiles the project with in-memory source overrides for
duplicate-id/cross-file checks, maps structured errors to LSP ranges, and adds hover/completion for
the closed grammar. The Code workspace uses the same project-diagnostic mapping; there is no second
DSL parser.

### 5.5 In-process agent loop (M6c, EV-33)

`voyabon-agent` (`src/agent/`) packages the blueprint's build-play-read-fix
loop as one deterministic call:

```
checkProject(project, { compile = true, simulate = true })
  -> compile cards/*.dsl (all-or-nothing)
  -> load + validate the core project
  -> validate duel.json against the project
  -> run one deterministic headless match
  -> CheckReport { ok, valid, stages, diagnostics, summary }
```

- Stages stop at the first fatal one; each stage reports `{ ran, ok, detail }`.
- Diagnostics are `{ severity, stage, code, message, context }` with
  severities `error` / `warning` / `info` and stages `compile` / `load` /
  `validate` / `simulate`. Errors clear `ok`; warnings and info never do.
- A missing `duel.json` is an error when simulating (and an info when
  simulation is skipped). `max_ticks` / `stalemate` outcomes are warnings;
  elimination is an info.
- The report contains the full `DuelSummary` when a match ran, so an agent can
  read the replay without a second call.
- The viewport renders the same report in its diagnostics pane; `voyabon check`
  is the CLI entry point. Reports are byte-identical across runs.

---

## 6. CLI shape (AI-first)

The CLI is the primary interface for AI agents and humans alike. Machine-readable JSON output by default; human formatting is an optional flag, never the default.

### Subcommands

**Implemented (M1/M2):**

```
voyabon validate <project>
  - Validate project files against the core schema; when the project carries a
    duel.json, validate it too (deck assignment, effect interpretability)
  - Print validation errors as machine-readable JSON records

voyabon init <dir> [--name NAME]
  - Scaffold a minimal valid, playable project (project.json, match_config.json,
    duel.json, cards/strike.json, decks/starter.json) through api::initProject();
    refuses non-empty, non-directory, or symlinked targets

voyabon run <project>
  - Load project + duel config, play the 2-player CardForge duel headlessly
    (deterministic policy, one tick per action), print the replay log + result
    as machine-readable JSON (winner, reason, turn_count, final_hp, replay)

voyabon schema [--kind api|project|card|match_config|deck|effect|asset|template|duel|duel_effect|campaign|all]
  - Export the JSON Schema 2020-12 contract for project files. Default: a
    bundle with every definition under $defs. Tool input schemas are exported
    by MCP tools/list instead.
```

**Implemented (M4, EV-28):**

```
voyabon archive <project> [--log PATH]
  - Run one match, stream its events to an append-only JSONL log (default
    replays.jsonl): match_start (initial state), one action line per applied
    action, a checkpoint line every 8 actions, match_end (winner/reason/tick).
  - Duplicate match ids are refused loudly - the log is append-only and ids
    are seed-derived.

voyabon replay <log> --project <path> --match <id> --to-tick N
  - Seek: load the nearest checkpoint at or below N (or the initial state) and
    apply only the tail actions; print the state at tick N as machine-readable
    JSON. Byte-identical to full replay (tested for every tick).

voyabon simulate <project> --matches N [--jobs J] [--log PATH]
  - Headless mass-simulation: N matches in parallel (std::thread; --jobs 0 =
    hardware_concurrency, --jobs 1 sequential; the service/MCP cap is 64).
    `jobs` is host-dependent scheduling metadata: it is not serialized, so the
    aggregate JSON (winner/reason distributions, total actions, per-match
    hex checksums) is scheduling-independent and byte-identical across
    parallel and sequential runs. Each match derives its seed deterministically
    from (project seed hash, match index). Timing (matches/sec) goes to stderr,
    never stdout.
```

**Implemented (M6b, EV-32):**

```
voyabon compile <project>
  - Compile cards/*.dsl authoring sources into canonical cards/<id>.json.
  - Grammar: card <id> / optional name <text> / cost <n> /
    optional timing sorcery|instant / optional kind spell|entity / health <n> /
    effect damage|heal <n> to self|enemy|self_entity|enemy_entity /
    effect draw|discard <n> [to self|enemy] / effect destroy|exile self_entity|enemy_entity /
    trigger <when> [for self|enemy|any] <effect...> / continuous <stat> <+/-n>
    [to self|enemy|any] (see §5.5). JSON stays the canonical project format.
  - Validates every source before writing (all-or-nothing); prints
    { valid, cards, files, errors } as machine-readable JSON. Recompiling the
    same source is byte-identical.
```

**Implemented (M6c, EV-33):**

```
voyabon check <project> [--no-compile] [--no-simulate]
  - In-process build-play-read-fix loop: compile cards/*.dsl, load/validate
    the project, validate duel.json, run one deterministic match, and print
    { ok, valid, stages, diagnostics, summary } as machine-readable JSON.
  - Stage statuses are { ran, ok, detail }; diagnostics are
    { severity, stage, code, message, context } (error/warning/info).
  - --no-compile skips the DSL stage (read-only diagnosis); --no-simulate
    skips the match. Exit 0 when the requested loop is ok, 1 otherwise.
```

**Post-v1.0 ideas (not implemented; not v1.0 blockers):**

```
voyabon state <project> [--tick N]
  - Print serialized engine state at tick N (JSON)

voyabon run --seed <hash> / --actions <file> / --format text
  - Seeded action scripts + human-readable output (later milestones)
```

### Output format

- **Default:** machine-readable JSON with stable key order
- **Optional `--format text`:** human-friendly formatting for humans who want it
- **Exit codes:** 0 = success, 1 = command/runtime failure, 2 = CLI usage/argument error

### Error handling

- Validation, API, service-client, simulation, replay/eval/balance, and gate failures return
  structured JSON error records (`{ "code", "message", "context" }` or the CLI's structured error
  wrapper) with a non-zero exit code; malformed inputs are reported this way instead of aborting
  (covered by the `voyabon-cli-errors` gate). AI agents can parse and act on these records.
- CLI usage/argument errors (unknown command/option, missing required flag or value, bad `--format`)
  print a plain `error: ...` line and exit with code 2; they are not JSON. Windowed GUI failures may
  be shown in the UI or printed to stderr. Do not treat those human-facing messages as the
  machine-readable error contract.
- Adapter-local export/merge failures outside the service/API error path are also plain
  human-facing `error: ...` lines: `voyabon export` destination/symlink/cap/write failures exit 1,
  and `voyabon merge` local file-read failures exit 2. Service/API failures in those commands still
  return structured JSON errors.

---

## 7. Viewport design (M6, voyabon-gui)

The viewport is a human-facing viewer/editor over the same deterministic core - never a separate system. It reads state from `voyabon-core` and writes changes through the same rules API (`applyAction()`), so AI agents driving via CLI and humans editing in the viewport see identical state at every tick.

### 7.1 Technology

- **Dear ImGui** - immediate-mode GUI library for editor/viewport tools
- **SDL3** - windowing and input handling
- Both are lightweight, widely used, and well-trusted (MIT / zlib license)
- **Phase 8a (activated; M8.0/M8.1, M8.2 Sections A-F, M8.3, M8.4 paper tier, the first M8.5
  mobile slice, and the Android native build/debug APK compile delivered locally; hosted Windows
  DXBC/macOS MSL shader smoke confirmed in EV-151; Windows D3D12 hardware-GPU renderer
  smoke/swapchain/benchmark recorded in EV-152; interactive GUI/player hardware validation
  recorded on Windows D3D12 hardware in EV-155; Linux hardware Vulkan validation pending; iOS
  build and on-device validation
  deferred to a later date, EV-139):**
  the game-content
  viewport moves to
  `voyabon-render2d` with an SDL_GPU backend; ImGui remains the editor UI and uses the pinned
  SDL_GPU3 backend. The M8.0 spike proves the SDL_GPU device/swapchain, an offscreen RGBA8 target,
  the ImGui SDL_GPU3 nearest composite, and pixel readback; M8.1 adds the headless
  draw list/camera/atlas/batcher/`NullDevice` library; M8.2 Checkpoints 1+2 add `CompositeLayout`,
  bitmap font/text batching, committed shader artifacts, the optional SDL_GPU backend, and the
  opt-in lavapipe smoke; Section E adds `voyabon-play-scene` (project image cache,
  `gui::CardRenderPlan` -> `DrawList` adapter, read-only Play scene builder with hit targets) and
  the direct-swapchain player view; Section F adds the 1,000/2,000-sprite draw-call/performance
  budgets, GPU smoke `--expect-format`/`--swapchain`/`--benchmark` modes (local WSL llvmpipe
  swapchain validation), and Windows DXBC/macOS MSL smoke steps wired into hosted CI. M8.3
  (EV-133) moves the GUI to SDL_GPU + ImGui SDL_GPU3 with `GpuDevice`-backed `AssetTextureCache`
  and renders the Play workspace scene through `PlayView` into an offscreen ImGui image; the
  windowed player uses the direct-swapchain render2d view with no SDL_Renderer fallback. M8.4
  (EV-134) adds `paper.hpp` with Low/Medium/High quality tiers, masked/unlit/lit/translucent
  material pipelines (`masked.frag`/`lit.frag`), optional normal maps on Lit sprites, Point/Global
  forward lights capped at 0/4/8 lights, ambient baseline, and deterministic lighting stats. M8.5
  (EV-135) adds the SDL-free mobile presentation core (`mobile.hpp`: profile/resolution, safe-area
  layout, logical/normalized input mapping, lifecycle, ASTC4x4/RGBA8 policy), `GpuDevice` ASTC
  sampled-texture support, `RenderOptions::safeArea`/`Renderer2D::releaseSceneTarget`, platform
  android/ios identity, player lifecycle/touch/safe-area/fullscreen wiring, and Android NDK
  preset/toolchain foundation; EV-136 adds the Android Gradle/SDLActivity wrapper
  (`packaging/android/app/`, `VoyabonActivity` extracts bundled assets to internal storage) and
  APK packaging/staging script (`packaging/android/build-apk.sh`); EV-138 verifies the real
  Android arm64 native build + debug Gradle APK compile locally (Temurin JDK 21, SDK 35, NDK
  r27c, Gradle 8.12/AGP 8.9.1; APK not installed/launched), while the iOS Xcode project/build,
  APK install/launch, and on-device profiling are deferred to a later date after substantial
  project work (EV-139). See
  [`2d-renderer.md`](2d-renderer.md) sections 16-17 and [`mobile.md`](mobile.md).

### 7.2 What it supports

1. **Game view / play mode (M6a, cards in EV-48)** - render current game state (draw-list hand cards with cost/effect/target text, players, boards) so humans can test and play; step through ticks like a debugger
2. **Diagnostics pane (M6c)** - render the `voyabon-agent` check report (stage statuses, match outcome, structured diagnostics) and run the build-play-read-fix loop from the window
3. **Project tree + card/deck editor (Phase 4, EV-49/EV-51)** - sidebar lists cards/decks; the structured editor edits name/cost/effects, creates cards, saves `cards/<id>.json` atomically, and supports bounded undo/redo. Save reloads the project and runs `checkProject(compile=false)`; "Compile + check" is confirmation-gated because it rewrites JSON from DSL. The deck editor adds/removes cards and edits quantities, saves the matching `decks/*.json` atomically, and restarts the duel so an authored card is immediately playable.
4. **Object editor / artist tools (deferred post-M6)** - select scene objects, change position/size/color/luminosity, draw sprites/tiles. Deferred because the core had no scene-node model; M8b.0 now delivers the headless scene/prefab data model (EV-172), while the GUI authoring workspace remains M8b.2 work, not started (active Phase 8b, EV-170).

### 7.3 What it deliberately is NOT

- No 3D renderer, 3D lighting, or general-purpose PBR. The current editor viewport is ImGui draw
  lists; Phase 8a adds a GPU 2D renderer with optional 2D lighting/post tiers (never a 3D renderer).
- No separate simulation system - viewport reads from `voyabon-core` and writes via `applyAction()`
- No raw state mutation behind the engine's back - every change is logged and replayable

### 7.4 Architecture

```
voyabon-gui (executable)
  |-- project_io.*  loads the core project + optional duel.json
  |-- viewport.*    ViewportState + the applyAction() mutation boundary
  |-- render.*      ImGui panels/action log (reads state only)
  |-- card_view.*   draw-list card widget (cost, effects, targets)
  |-- editor_model.* headless card/deck drafts, validation, undo/redo, atomic save
  |-- smoke.*       headless --smoke gate
  |-- window.*      SDL_GPU + Dear ImGui SDL_GPU3 bootstrap (shared SdlGpuDevice, no SDL_Renderer)
  |-- asset_textures.* GpuDevice-backed asset texture cache (native texture ids for ImGui)
  |-- play_view.*   offscreen render2d Play scene target + image/click/hit helpers (M8.3)
  |-- reads DuelState from voyabon-duel (built on voyabon-core)
  |-- writes changes via applyAction() rules API
  |-- renders editor UI via Dear ImGui + SDL_GPU
  |-- Phase 8a (activated; M8.0/M8.1, M8.2 Sections A-F, and M8.3 delivered locally; hosted DXBC/MSL shader smoke confirmed EV-151; Windows D3D12 hardware-GPU renderer validation recorded EV-152; interactive GUI/player hardware validation recorded on Windows D3D12 EV-155; Linux hardware validation pending): game content via voyabon-render2d + SDL_GPU (ImGui stays editor UI)
  |-- runs voyabon-agent checkProject() for the diagnostics pane
  |-- never touches internal state directly
```

The D-08 split (EV-42) replaces the former single `main.cpp`; EV-48 adds the
`card_view.*` draw-list widget. Post-v1.0 Phase 2 (EV-60) replaces the fixed
window with a docking shell: Home/Art/Design/Code/AI Ops/Play workspaces,
document tabs over `voyabon-editor::DocumentSession`, and dockable Project,
Preview, Inspector, Diagnostics, Console, Assets, AI Ops, and Duel panels.
`render.*` still reads state and requests actions; `viewport.*`/`editor_model.*`
own mutations, and card/deck saves now go through `voyabon-api`. The layout is
persisted per user outside the repo; the deterministic boundary is unchanged.

### 7.5 Player and build/deploy boundary (Phase 10, P10.1 delivered EV-123)

`voyabon-player` is a separate lightweight executable over `voyabon-player-core` (duel/replay/
platform only; no service, vault, MCP, or ImGui). It loads a project directory or a packaged
`build/<project>/` directory (auto-detected through `build-manifest.json`), requires a valid
`duel.json`/optional `campaign.json` and referenced assets/templates, and starts a duel through
`duel::createDuel()`. The windowed SDL3 play view reads state and routes every action through
`duel::getLegalActions()` -> `duel::applyAction()`; it never edits project documents. Phase 15
(EV-158) adds player-local persistence: `PlayerStore` profile/saves under the per-user data root
(`--data-dir`), campaign progression/unlocks/collection, autosave/Continue, and runtime UI
profile/campaign/collection screens; `--smoke` remains pure and deterministic (no profile/save
reads or writes). `--smoke` runs the existing deterministic
fixed-step loop with the fixed match-0 seed (`deriveMatchSeed(projectSeedHash(project), 0)`) and
prints JSON whose match checksum is the same `fnv1a64(DuelSummary JSON)` checksum as
`voyabon simulate`/`replay::runSimulation`. `voyabon-gui --play` is a convenience flag that opens
the GUI directly in the Play workspace. M8.2 Section E (EV-131) adds the opt-in
`voyabon-player --render2d` path: it captures a read-only `PlaySceneSnapshot` from the project +
duel state, builds `render2d::DrawList` records through `voyabon-play-scene` (project image assets
via `ImageTextureCache`, composed card templates or built-in fallback cards, hit targets), and
presents through `SdlGpuDevice` + `Renderer2D` on the window swapchain; clicks route through
`legalActions()`/`applyPlayerAction()`. Since M8.3 (EV-133) this direct-swapchain view is the only
windowed player view (`--render2d` remains an accepted compatibility flag); GPU/window/swapchain
failure or an SDLGPU-OFF build prints a clear error and exits 1 (no SDL_Renderer fallback). The
windowed player and GUI Play workspace were launch-smoked on WSL X11/llvmpipe in EV-133 (liveness
only); Windows D3D12 hardware-GPU renderer validation and interactive GUI/player hardware
validation are recorded in EV-152 and EV-155, while Linux hardware Vulkan validation remains
pending and is not claimed.

`voyabon-api` `initProject(directory, name)` (CLI: `voyabon init <dir> [--name NAME]`) scaffolds a
minimal playable project through the typed API and validates it before returning; existing
non-empty directories are rejected with structured errors. `voyabon-api` `Client::buildPackage()`
(CLI adapter: `voyabon build <project-path> [--player PATH]`)
writes only `build/<project>/` and never edits project documents: `bin/<player>`, `project/` with
the root project documents (including optional `campaign.json`) plus `cards/`, `decks/`,
`assets/` (excluding derived `.cache/`), and `templates/`, and a deterministic
`build-manifest.json` with `format_version`, `engine_version`,
project name/version/content hash (FNV-1a 64 over sorted relative path, size, and per-file FNV-1a 64
lines), target platform/arch, fixed match-0 seed, duel config, and layout paths. The manifest has no
wall-clock timestamp. Packaging validates the duel config/campaign document, asset
sidecars/binaries, template/card references, and the player binary, and requires the output root
to be resolved/canonicalized as a directory named `build` (non-symlink) and never the project
directory itself. The full standalone runtime and scene/player systems remain Phase 8b
(active by EV-170; M8b.0 complete EV-172, M8b.1 complete EV-173; scene/authoring milestones
M8b.2-M8b.3 not started, with the standalone runtime in M8b.3); Phase 8a M8.2 Sections A-F (headless pixel/text boundary, committed shader artifacts, optional
SDL_GPU backend, opt-in lavapipe smoke, `voyabon-play-scene` asset cache/card adapter/read-only
Play scene builder, opt-in `voyabon-player --render2d` preview, 1,000/2,000-sprite
draw-call/performance budgets, GPU smoke `--expect-format`/`--swapchain`/`--benchmark`, local
WSL llvmpipe swapchain validation, and hosted Windows DXBC/macOS MSL smoke steps confirmed in
EV-151) are delivered locally (EV-129..EV-132), M8.3 editor integration (SDL_GPU + ImGui
SDL_GPU3 GUI, GPU `AssetTextureCache`, offscreen `PlayView` in ImGui, direct-swapchain player) is
delivered locally in EV-133, and M8.4 paper tier (materials, optional normal maps, Point/Global
forward lights capped at 0/4/8 by Low/Medium/High tiers, paper shaders/smoke/tests) is delivered
locally in EV-134, and the first M8.5 mobile slice (mobile profile/safe-area/touch/lifecycle/ASTC
policy, platform identity, player wiring, Android preset foundation) is delivered locally in
EV-135, the Android Gradle/SDLActivity wrapper + APK packaging/staging script in EV-136, and
the real Android arm64 native build + debug Gradle APK compile in EV-138; hosted Windows/macOS
builds and DXBC/MSL shader smoke are confirmed green (EV-151), and Windows D3D12 hardware-GPU
renderer smoke/swapchain/benchmark is recorded (EV-152) and interactive GUI/player hardware
validation is recorded on Windows D3D12 hardware (EV-155); Linux hardware Vulkan validation and
tier-2 lightmaps/shadows/post remain pending (not scheduled; not claimed), while the iOS Xcode project/build and
remaining M8.5 on-device validation are deferred
to a later date after substantial project work (EV-139).

---

## 8. Testing strategy (GoogleTest)

### Determinism tests (M3)

Implemented 2026-12-04 (EV-26). After post-v1.0 Phases 1-5 P5.6, Q-18/Q-19, the Phase 6
vault/service/object/sealed-project work, Phase 7.1/7.2/7.3/7.4, the Phase 9 P9.0/P9.1/P9.2
platform work, the Phase 10 P10.1 (EV-123), the EV-124 P1 hardening, the EV-125 P10.2/P10.3
gates, the EV-129..EV-132 render2d/play-scene tests/gates, the EV-133 play-view test, the EV-134
paper-tier tests, the EV-135 mobile/platform tests, the EV-136 Android packaging staging gate, and
the EV-144 interaction-model, EV-145 board/targeting/zones, and EV-146 expressiveness tests.
Current totals and the focused render2d/mobile/platform/fuzz counts live in [`status.md`](status.md);
the per-suite breakdown is available from the built GoogleTest binaries and ctest registration.
Counts include gates where the gate is a GoogleTest binary; ctest also includes .cmake
determinism/transport/LSP-stdio/skills-eval/code-CLI/merge-CLI/history-CLI/handoff-CLI, the
render2d shader-hash check (`voyabon-render2d-shaders`; the opt-in `voyabon-render2d-gpu-smoke` is
labeled `gpu` and runs only with `-DVOYABON_RENDER2D_GPU_TESTS=ON`), the Git LFS asset check
(`voyabon-lfs-assets`, `cmake/verify-lfs.cmake`, EV-168/EV-169), the
player package gate, the CLI init gate (`voyabon-init-cli`), and the design-to-deploy acceptance
eval gate (`voyabon-acceptance-eval`).

- Same seed + same action list -> byte-identical serialized state (31 core cases at v1.0)
- `advance(N)` == N single-tick advances
- JSON round-trip: serialize -> deserialize -> re-serialize = identical bytes
- Malformed projects rejected by validation (clear error records)
- CLI end-to-end gate: `voyabon validate`, `schema`, `run`, `index`, `merge`, `history`, `archive`, `simulate`, `balance`, `sensitivity`, `matchup`, `replay`, `replay-verify`, and `replay-diff` each invoked twice against `projects/cardforge` - exit code 0, byte-identical stdout/reports, `"valid": true` where applicable (`voyabon-cli-determinism`, `tests/cli_determinism.cmake`). `ctest` is the single gate before any feature work.
- Replay backend (M4, `voyabon-replay`, 36 cases; format v7 in EV-146): JSONL archive shape + cadence, duplicate-match refusal, checkpoint+tail seeking for every tick (incl. 0), seek error paths, scheduling-independent aggregates (jobs 1 vs 3, `jobs` omitted from reports), seed-override determinism, per-tick checksums/divergence, v2/v3/v4 numeric-seed/legacy compatibility, v4 hex `seed_hash`/64-bit checksums, v5 `pass` actions + mid-stack checkpoints/seek/checksum verification, v6 board/zone/`target_id` archive/seek/checksum/list coverage with v5 legacy readability and version-gated board/target rejection, v7 `alternative_cost` archive/seek/checksum/list/compare coverage with v6 legacy readability and preflighted v7-vocabulary rejection (listMatches, tick-0 seek, compare), per-match log events.
- DSL compiler (M6b, `voyabon-dsl`, 38 cases): minimal/optional-name cards, comments + CRLF, multiple effects, missing/duplicate directives, invalid ids/costs/damage, unsupported effects, timing (`sorcery`/`instant`), `kind`/`health`, entity targets, `destroy`/`exile`/`discard`, trigger/continuous directives with canonical defaults, conditions/alternative costs/keywords with canonical defaults and malformed rejection, invalid UTF-8, error file/line context, all-or-nothing writes, duplicate ids, canonical bytes, core-loader round-trip, missing paths, and read-only in-memory project compiles with unsaved-source overrides. `voyabon-dsl-determinism` compiles a copied CardForge project twice and asserts byte-identical stdout + generated `cards/*.json`, then validates the result.
- Schema export (EV-44, `voyabon-schema`, 7 cases): dialect, required fields, bounds, card `kind`/`health`/`alternative_cost`, deck `sideboard`, immediate damage/heal/draw/destroy/exile/discard branches, trigger/continuous/condition/keyword effect shapes, timing, and the complete `$defs` bundle.
- Runtime/scene core (M8b.0, EV-172, `voyabon-runtime` + `voyabon-runtime-render2d`, `voyabon-runtime-tests`, 31 cases): fixed-point trig/checked arithmetic and decimal rounding/round-trip, entity/component world with monotonic non-recycled IDs/keys/sparse-set sorted queries/caps/parent-depth/cycle validation, transform hierarchy composition/negative scale/cache invalidation/overflow, scene/prefab format 1 canonical byte round-trips/defaults/override canonicalization, structured validation code matrix and deterministic error ordering, prefab reference/lookup-once validation, expansion order/overrides/runtime build/early entity-cap rejection/depth cap, programmatic input frame/action-map validation, digital edges, axis deadzone/scaling/combination/order independence, step/advance batching invariance, atomic failed-tick rollback, seed/RNG/checksum sensitivity incl. entity-ID allocator and action-map definitions, pinned golden checksum + `NullDevice` vertex/index hashes, snapshot immutability/order/zero-scale bridge skip, 2,000-entity guardrail, programmatic mutators, and malformed-document mutation loop.
- Fuzz gate (Q-02, EV-47; expanded EV-124/EV-144/EV-145/EV-146/EV-158/EV-172, `voyabon-fuzz`, 22 cases): deterministic mutation (fixed seed, 300 iterations per target) over the card/effect/duel/duel-state (including board/zone/`target_id` and condition/keyword/alternative-cost corpus fields)/asset/template JSON loaders, `compileCardSource`, `McpServer::handleLine`, a one-file-mutated `loadProject` tree, the HTTP request parser and service response interpreter, replay logs (seeded with entities/sideboards/entity targeting plus condition/keyword/alternative_cost vocabulary), eval suites/transcripts, the skills parser, the vault key-envelope/recovery parsers, sealed-object bytes, the sealed-project manifest parser, the code-like object view, and runtime scene/prefab documents (`Fuzz.RuntimeSceneAndPrefabDocuments`, including `validateSceneReferences`/`expandScene`/`SceneRuntime::fromScene` with an in-memory prefab lookup on accepted documents). Runs under the sanitizer builds; it is mutation-based, not coverage-guided (see `fuzzing.md`).
- IDE editors (Phase 4, EV-49/EV-51; EV-144 timing/interaction safety, EV-145 entity/zone/sideboard safety, EV-146 expressive-card safety, `voyabon-editor`, 20 cases): card dirty tracking, bounded undo/redo, effect default/bounds, type-aware timing/trigger/continuous/entity/zone handling, kind/health/alternative-cost edits and condition/keyword validation, canonical atomic save + reload, invalid-draft no-write, new-card save/duplicate refusal, concurrent-update ETag rejection, and discard; deck add/increment/edit/discard with sideboard preservation/validation, atomic save + reload, invalid-deck no-write, concurrent-update ETag rejection, and source lookup by deck id. The windowed sidebar/editor interaction itself is manual; the 2026-12-06 pass covered create card -> add to deck -> play (Q-09).
- Typed API (post-v1.0 Phase 1, EV-59; Q-19, EV-78; EV-113/EV-114, EV-145/EV-146, EV-162/EV-163, `voyabon-api`, 23 cases): inspect/list ETags, card create/update/add-effect/delete including entity `kind`/`health` and expressive-field validation, duplicate/invalid rejection, deck update by id with ETag checks and sideboard round-trip/reference validation, project check/run/simulate, sensitivity, project index duplicate/missing-reference/rename coverage, meta-format API methods (`format.validateDeck`, `format.sideboardPreview`, `meta.series`, `meta.sealed`, `meta.draft`, `meta.buildLimitedDeck`, `meta.tournament`), schema bundle/API manifest, missing project path.
- Meta formats (Phase 18, G-08, EV-162/EV-163, `voyabon-duel-tests` + API tests): `FormatRules` canonical JSON/strict parsing, deck bound/copy/banned/unknown/duplicate validation, sideboard plan parsing/application/rules caps/insufficient cards, best-of-N series early stop/deterministic seeds/sideboard-per-game plans/draw bounds/Bo1 equivalence with `runDuel`, sealed and draft deterministic pools/pack bounds/card-value picks, limited deck builder ranking/caps/validation errors, ordered-pair tournament pair counts/standings sums/champion determinism/validation errors, typed API wrappers (`voyabon-api`), and service dispatch handlers (`voyabon-service`); CLI commands have manual smoke evidence in EV-163 (no automated CLI test yet).
- Player and build/deploy (Phase 10 P10.1, EV-123; EV-144 priority/pass; Phase 15/EV-158; Phase 17/EV-161; Phase 19/EV-167: `voyabon-player` 18 cases, `voyabon-package` 5 cases, `voyabon-play-scene` 23 cases, `voyabon-project-seal` 11 cases, `voyabon-agent` 12 cases, fuzz 23 targets, `voyabon-player-package` CLI gate): project/package loading, structured missing-duel and missing-asset errors, rules-API play state, fixed-seed checksum equality with CLI simulation, deterministic manifest contents (engine version, content/seed hashes, target platform/arch, config, no timestamp), asset copying without `.cache`/`.voyabon` and optional `campaign.json` copying, project-document immutability, package player smoke, package output-root/player validation; profile store canonical persistence/missing-default/structured corrupt/newer/wrong-project errors/invalid slots, campaign validation/progression/unlocks/collection/stage guards, match-save round-trip/resume determinism/tamper checksum/config/log errors/project fingerprint binding, runtime UI profile/campaign/collection/locked-deck/Continue screens, `No Deck` stage guards, match-over notices, opponent-AI profile defaults/validation and deterministic `runOpponentAi` turns/bounds, tutorial lesson/onboarding/coach routing and Tutorial/practice deterministic rendering, profile tutorial-completion defaults/validation, symlink/project-boundary rejection (assets/templates/package layout/output root/data-root/save components), sealed campaign document coverage, schema adapters (API/MCP/service/GUI/object view), and campaign/player-persistence fuzz mutation. `voyabon-play-scene-tests` also covers default profile-less GUI compatibility and AI Settings controls.
- Three-way JSON merge (Phase 7.1, EV-90, `voyabon-json-merge`, 13 cases): non-overlapping object edits, identical changes, scalar/type/array conflicts, both-added, delete/unchanged, delete/modify, JSON Pointer escaping, depth limits, conflict caps, and root-scalar conflicts.
- Service merge preview (Phase 7.1, EV-90, `voyabon-service-merge`, 4 cases): clean preview without writing, local+remote field merge, conflict pointers, and required base/local fields. `voyabon-merge-cli` exercises local clean/conflict and service-backed CLI modes.
- MCP (P5.3/EV-124/EV-144/EV-145/EV-146, `voyabon-mcp` 61 cases; `voyabon-mcp-http` 23 cases): strict `jsonrpc:"2.0"` envelope validation; legacy and modern tool/resource/prompt suites; malformed/oversized framing; `run_simulation` boundaries with the fixed `jobs` cap 64; skills tools enforce permission flags; dynamic `write_when` metadata present in `describe()`/search/SDK; `create_card` timing/kind/health/alternative-cost (including service-backed forwarding/approval), entity-target/zone/condition/keyword effects, and trigger/continuous/expressive `add_effect` validation.
- Service transport and MCP HTTP timeouts (EV-115/EV-124, `voyabon-service-security`, `voyabon-mcp-http`): client read/request deadlines return structured `request-timeout`; authenticated idle connections close and free `maxConnections` slots; the bounded MCP HTTP worker pool keeps a stalled client from blocking concurrent requests, returns 408 for stalled uploads, and returns 408 `request-timeout` for slow upstream calls and long simulations; locally handled `list_skills`/`get_skill` enforce the read scope.
- Service dispatch and approval concurrency (EV-124, `voyabon-service` 12 cases, `voyabon-service-approval` 18 cases): simultaneous writers serialize with one success and one `version-mismatch`; simultaneous approvals serialize with one execution and one `approval-stale`; stale previews, exactly-once decisions, dynamic write scopes, and preview coverage remain green.
- Asset reservations (Phase 7.2, EV-90, `voyabon-asset-locks`, 4 cases): acquire/status/enforce/release, admin force-unlock, stale-owner takeover after revocation, queue-mode lock immediacy, preview rejection for another owner's lock, and approval execution using the submitting token identity.
- Document history (Phase 7.3, EV-91, `voyabon-document-history`, 8 cases): card create/update/delete timeline with actor/role and etag chain, project-wide compile timeline, pending approval plus executed write sharing the approval id, pending asset import preview target, denied-write target capture, asset import/update filtering and `limit`/`before` paging, code-mode write coverage, and invalid target/limit rejection. `voyabon-history-cli` exercises local JSON/text output, the etag chain, asset filtering, missing logs, and mutual exclusion.
- Balance analysis (Phase 4, EV-65/EV-66; Q-18, EV-78; EV-145/EV-146, `voyabon-balance`, 23 cases): deck analysis (mana curve/effect totals including condition-nested declared output, format v2 entity count/health and entity/zone totals), deterministic reports (format v4 entity/zone totals while v1-v3 remain readable) and signed deltas, Wilson 95% win-rate intervals, low-sample warnings, leave-one-card-out sensitivity variants (explicit selection, bounds, determinism), seat-balanced matchup matrix, and report round-trip/version rejection.
- Vault primitives and persistence (Phase 6 foundation, EV-79/EV-80/EV-83/EV-84/EV-85/EV-87, `voyabon-vault`, 22 cases): Argon2id derivation stability/salt binding, project-KEK wrap/unwrap with master/project context binding, empty and multi-chunk object round-trips, wrong key/path/version rejection, header and stream tamper detection, chunk reordering, truncation/trailing data, unsupported version/algorithm, KDF bounds, crypto-shredding by key reset, key `mlock`/move/reset, key-envelope JSON validation/unlock/wrong-passphrase/project/tamper rejection, recovery wrap/code round-trip, project-bound checksum rejection, one-shot/re-minted recovery, private directory creation, 0600/0700 envelope and sealed-object files, atomic replacement without temp leftovers, bounded reads, invalid-target errors, master-key rotation that keeps sealed objects readable, and project-KEK header rewrap with key-id/header introspection.
- Service vault and objects (Phase 6, EV-82/EV-83/EV-84/EV-85/EV-87, `voyabon-vault-service`, 21 cases): service-held key create/unlock/lock, idle auto-lock and countdown refresh, sealed list/write/read/delete and ciphertext-absence, binary content and path policy, scopes/audit passphrase redaction, queue-mode approval before mutation, bounded revision history and retention, read-by-etag, text/JSON/binary diffs, locked-vault and scope gating, forced re-key shredding, nested-parent history isolation, recovery create/consume/re-mint, passphrase rotation without re-encrypting objects, code-like object views with schema diagnostics, project-KEK rotation, rotation-journal completion/rollback recovery, and legacy path-derived id migration.
- Sealed projects (Phase 6, EV-86/EV-87/EV-124, `voyabon-project-seal`, 11 cases): manifest method/scoping, seal -> API edit -> lock/unlock -> unseal lifecycle with ciphertext-absence and plaintext restoration, queue-mode write preview/reseal after approval, tampered ciphertext refusal (unlock and unseal), `vault.create` refusal while sealed, idle-lock working-tree removal plus re-materialization, startup removal of a stale working tree, project document list/read/view/diff, project-KEK rotation with manifest rehashing and recovery-code replacement, and persistent project id across v1-manifest refresh/move/clone.
- Document/command foundation (post-v1.0 Phase 1, EV-59, `voyabon-editor-core`, 6 cases): document tabs/selection/dirty/close, open-existing activation, command apply/undo/redo, failed apply, bounded history, redo clearing.
- Editor-shell workspace presets (post-v1.0 Phase 2, EV-60, `voyabon-gui-shell`, 12 cases): stable workspace names and panel visibility for Art, Design, Play, AI Ops, and Code; the Code preset shows the Code panel instead of the card editor.
- LSP (P5.4/EV-144/EV-145/EV-146, `voyabon-lsp`, 16 cases): compiler-backed diagnostics incl. unsaved overrides and duplicate ids, hover, context-aware completion (including timing/kind/health/trigger/continuous, entity targets/destroy/exile/discard, and condition/alt_cost/keyword), URI round-trip, Content-Length framing and malformed/oversized rejection, initialize gating, hover/completion responses, and shutdown/exit. `voyabon-lsp-stdio` drives the real CLI through a framed initialize/didOpen/hover/completion/shutdown/exit session.
- Agent Skills (P5.5, `voyabon-skills`, 9 cases): shipped catalog, frontmatter metadata/references, first-root-wins overrides, missing/mismatched frontmatter, traversal rejection, size caps, and folded descriptions/tool lists.
- Evals (P5.5, `voyabon-eval`, 11 cases): focused JSON Schema validation, disallowed/unknown tools, required-tool coverage, check expectation, turn/token budgets (including missing token data), held-out gate, duplicate suite ids, and the shipped baseline. `voyabon-skills-eval` drives the real CLI through `skills validate|get` and `eval run`.
- Code workspace (P5.4, `voyabon-code-workspace`, 9 cases): project tree/filter/selection, DSL diagnostics and relative paths, API manifest/schema explorer, background simulation aggregates, bounded check/log state, external-editor quoting/substitution, and curated gate commands.
- AI Ops (P5.5, `voyabon-ai-ops`, 7 cases): service connect/status/scopes with token clearing, approval list/detail/approve/reject through the real service, stale-preview re-review, non-admin explanation, bounded audit tail with malformed-line skipping, skill/reference containment, and eval suite discovery/held-out gate failure. `voyabon-gui-interaction` +2 cover AI Ops panel lazy-loading without a service and every connected tab (overview/approvals/audit/skills/evals) with real service data.
- Code mode library (P5.6, EV-77, `voyabon-code`, 18 cases): SDK/TypeScript generation from `describe()`, deterministic method/schema/docs search with limits and docs containment, JSON evaluation, generated host-function routing, local argument validation, service-error propagation and catch, no ambient `std`/`os`/`require`/`process`/`fetch`, call/time/memory/output/script-size caps, and repeated-run determinism.
- Code mode service (P5.6, `voyabon-service-code`, 9 cases): manifest/docs search over the service surface, read-only script execution with nested audit, denied unscoped writes with no mutation, queue-mode write preview/enqueue plus admin approval/execution, auto-approved writes, call caps and service/approval-method refusal, timeout/output caps, and manifest/SDK separation. `voyabon-code-cli` drives `code sdk|search` for determinism and docs discovery; cross-build determinism compares the same commands at `-O0`/`-O2`.
- Performance budgets (Phase 5, EV-54; load budget raised in EV-148, `voyabon-performance`, 2 cases): 200 project loads under 4000 ms (1000 ms originally; raised after hosted `windows-2025` runners measured ~1.1-1.2 s; measured after copying the showcase to the temp filesystem to exclude WSL 9p noise) and 64 mass-simulation matches over 2 jobs under 2000 ms; measured values are GoogleTest properties.
- Agent loop (M6c/EV-144, `voyabon-agent`, 12 cases): full loop on a valid project, DSL compile before validation, interaction DSL (instant timing/trigger/continuous) compile+simulate checkpoint, compile/load/duel-validation errors stopping the loop, missing duel config with and without simulation, undecided-match warnings, deterministic reports, missing project path. `voyabon-check-determinism` copies CardForge, removes the generated JSON, runs the full loop twice and asserts byte-identical reports + generated `cards/fireball.json` + `ok`/`valid` + an eliminated showcase match (`reason: "eliminated"`, player winner, no `undecided-match` warning or `timeout` winner).
- Cross-build determinism (Q-03, EV-41): `verify-determinism.sh` builds the CLI at `-O0` (Debug) and `-O2` (RelWithDebInfo) and compares `validate`, `schema`, `run`, `check --no-compile`, `simulate`, `balance`, `sensitivity`, `matchup`, `index`, `code sdk`, `code search`, `merge`, `history`, `archive` (stdout + JSONL log bytes), `replay`, `replay-verify`, and `replay-diff` output byte-for-byte. It also compares g++ vs clang++ when clang is on PATH, and an external binary via `VOYABON_SECOND_CLI_BIN`. Cross-architecture determinism is hosted-green in the manifest gate (Linux x86_64 vs macOS arm64, Phase 16/EV-159; EV-165: 47 outputs identical); big-endian remains unproven.

### Test framework

GoogleTest via FetchContent (pinned tag v1.15.2, BSD-2-Clause license) - standard C++ test framework, widely used and trusted.

---

## 9. Milestones (restated for C++23)

| Milestone | Goal | Key deliverables |
|---|---|---|
| M0 | Foundation & tooling | CMake workspace, three targets, docs rewritten for C++23 - **done 2026-12-03** |
| M1 | Deterministic engine core | Integer game state, reserved Q16.16 `Fixed` utility, seeded RNG + hash, data-oriented state model, rules API (`getLegalActions()` -> `applyAction()`), JSON loader + validation, fixed-step loop - **done 2026-12-03** |
| M2 | CardForge showcase game + headless runner | `projects/cardforge/` JSON project, 2-player duel, `voyabon run` CLI - **implemented and ratified 2026-12-04** (EV-24/EV-25) |
| M3 | Determinism & verification suite | GoogleTest determinism tests, tick-alignment tests, JSON round-trip and validation tests, CLI determinism gate - **done 2026-12-04** (EV-26) |
| M4 | Replay & simulation backend | Action logging (JSONL archival), checkpointing (every 8 actions), headless mass-sim runner (std::thread) - **done 2026-12-04** (EV-28) |
| M5 | MCP server (IDE integration layer) | MCP 2025-06-18 subset server with native `tools/list` + `tools/call`, allowlisted security harness, audit log - **done 2026-12-04** (EV-29/EV-30); subset documented in `mcp-conformance.md` (EV-46) |
| M6 | Viewport + declarative rules + agent loop | Viewport (Dear ImGui + SDL3), minimal card DSL, in-process agent loop, voyabon-gui target - **M6a viewport done + ratified 2026-12-05** (EV-31); **M6b DSL done + ratified 2026-12-05** (EV-32); **M6c agent loop done + ratified 2026-12-05** (EV-33/EV-34). M6 itself did not deliver an IDE shell; Phase 4 later added the project tree, card editor, and deck editor (EV-49/EV-51). The artist scene editor remains deferred. |
| Phase 1 | Hardening | Sanitizer gate, race/overflow fixes, MCP caps, format versions, shared project session - **done 2026-12-05** (EV-37) |
| Phase 2a | Resource economy | Per-turn mana ramp + cap, cost-gated legal actions, replay v2 - **done 2026-12-05** (EV-38) |
| Phase 2b | Effect system | `damage`/`heal`/`draw`, self/enemy targets, shared resolver, effect-aware policy, Mend/Insight/Siphon - **done 2026-12-05** (EV-40) |
| Phase 2c | Ownership decision | `voyabon-duel` declared the current game engine; `voyabon-core` is a deterministic library; docs and code comments aligned - **done 2026-12-05** (EV-43) |
| Phase 1 follow-up | Cross-build determinism | `-O0` vs `-O2` byte-identical gate (+ optional clang/external binary) - **done 2026-12-05** (EV-41); cross-architecture manifest gate hosted-green (Phase 16/EV-159; EV-165: 47 outputs identical Linux x86_64 vs macOS arm64); big-endian untested |
| Phase 4a | Visual cards | GUI split into project_io/viewport/render/card_view/smoke/window (EV-42); draw-list CardView with cost badge, effect/target lines, status footer, hover tooltip (EV-48) - **done 2026-12-05** |
| Phase 4 | IDE shell | project sidebar, structured card editor, new-card flow, deck membership editing, atomic JSON save/reload, bounded undo/redo, post-save diagnostics (EV-49/EV-51) - **done 2026-12-06**, manual click-through passed |
| Phase 5a | Supply chain | SHA256 `URL_HASH` on every `FetchContent` archive (EV-50) - **done 2026-12-06** |
| Phase 5b | Style + distribution | `.clang-format`/`.clang-tidy`/`.editorconfig`, whole-tree format, optional `format`/`format-check` (EV-52); runtime install, CPack TGZ + checksum, license aggregation, `verify-install.sh` (EV-53) - **done 2026-12-06** |
| Phase 5c | Performance + release | ctest `voyabon-performance` (200 loads / 1000 ms at EV-54, raised to 4000 ms EV-148; 64 mass-sim matches / 2000 ms), v1.0.0 metadata, final docs (EV-54) - **done 2026-12-06** |
| Phase 3a | Schema export | JSON Schema 2020-12 for project files, `voyabon schema`, MCP `get_project_schema` - **done 2026-12-05** (EV-44) |
| Phase 3b | MCP compile/check tools | write-gated `compile_project`, read-only `check_project` - **done 2026-12-05** (EV-45) |
| Phase 3c | MCP conformance & trust boundary | 1 MiB line cap, documented subset/boundary, TypeScript SDK 1.32.2 run - **done 2026-12-05** (EV-46); re-run on SDK 2.x (client/core 2.5.0, 19 tools) **2026-12-17** (EV-125) |
| Phase 3d | Fuzz gate (Q-02) | Deterministic mutation over JSON loaders, DSL parser, MCP framing, and project loader; fixed seed/budget + sanitizer runs - **done 2026-12-05** (EV-47) |
| Post-v1.0 Phase 1 | Typed API + documents | `voyabon-api` services/ETags/schema, `voyabon-editor` document/command foundation, MCP/CLI adapters - **done 2026-12-06** (EV-59) |
| Post-v1.0 Phase 2 | Editor shell | ImGui docking branch, role workspaces, document tabs, panels, API-backed saves - **done 2026-12-06** (EV-60) |
| Post-v1.0 Phase 3 | Art/assets/card visuals | asset pipeline + Art browser, card visual templates/editor/previews, full overrides, MCP/CLI adapters, headless ImGui interaction gate - **done 2026-12-06** (EV-61..EV-64) |
| Post-v1.0 Phase 4 | Design/balance | `voyabon-balance` deck analysis/reports/deltas/matchups, Design deck builder + Balance panel, replay viewer with comparison, `voyabon balance`/`matchup`, deterministic exports - **done 2026-12-06** (EV-65/EV-66) |

---

## 10. Post-v1.0 target architecture

The post-v1.0 program (EV-55/EV-56/EV-57; future-only phase plan in `roadmap.md`) adds the typed
API, multi-workspace editor, asset/card-visual model, design/balance analysis, and (planned) secure
object store without changing the deterministic simulation. Phase 1 (EV-59) implemented 10.1; Phase
4 (EV-65/EV-66) implemented 10.4; Phase 5 P5.1/P5.2 (EV-67/EV-69) implemented 10.5. The 2026
research review (EV-70/EV-71/EV-72) adds the dual-era MCP plan, the AI teaching/context layer, the
vault key hierarchy/cipher, and renderer corrections.

### 10.1 Typed API (`voyabon-api`) - implemented Phase 1

- `api::Client` services for project, card, deck, simulation, authoring, and check operations.
- Typed `ApiError`/`Result`, `ProjectSummary`, `CardView`/`DeckView`, content-hash ETags, atomic
  writes, and a `describe()` API manifest.
- `voyabon-api` links core/duel/replay/balance/dsl/agent; CLI and MCP depend on it and no longer own
  the mutation logic. The GUI uses it for card/deck/template saves and balance/matchup runs.
- Headless `voyabon-editor` document/command models sit above the API for the editor shell.

### 10.2 Multi-workspace editor - implemented Phase 2

- Dear ImGui docking branch `5635ee04` (pinned commit + SHA256), document tabs, dockable panels,
  saved layouts in `~/.config/voyabon/editor.ini`.
- Role workspaces over one project: Home, Art, Design, Code, AI Ops, Play.
- Implemented shell panels: Project, Editor tabs, Preview, Inspector, Diagnostics, Console, Assets,
  Balance, Replay, Code, AI Ops, Duel.
- Design uses card/deck documents, preview, the deck builder (search/filter + mana curve), the
  Balance panel (background reports, deltas, matchup matrix), and the Replay panel; Play uses the
  duel view plus replay. Card/deck saves go through the typed API. Workspace presets only change
  visible panels, not project state.
- Art workspace: the asset browser/inspector lists a filterable catalog with thumbnails, imports
  images/fonts, previews art, edits metadata, reimports, deletes with reference guards, and reports
  missing references (EV-62). Card visual templates open as document tabs, expose canvas/layer
  editing, assign template/art to cards, and render live composed previews with runtime fonts,
  nine-slice, full per-card overrides, and diagnostics (EV-63/EV-64). Composed template cards also
  render in the duel hand. Asset/template MCP and CLI adapters are implemented.
- AI Ops: a control plane over sessions/clients, token scopes, audit, approvals, diffs, Skills, and
  code-mode session status. Implemented as a headless `AiOpsConsole` plus the AI Ops panel: it
  connects to the authenticated service, reviews approvals with structured diffs and stale
  re-review, follows the audit tail, reads skills/references, and runs transcript evals with the
  held-out gate. It never executes agent code, embeds a model, displays secrets, or adds another
  mutation path. Code-mode execution stays out of the AI Ops panel (P5.6 delivers it through the
  service/CLI).
- Async collaboration first (versions, locks, semantic diffs); real-time editing remains deferred.

### 10.3 Asset and card-visual model

- Implemented asset foundation (EV-61): binaries live under `assets/images|fonts/<id>.<ext>` next to
  an authoritative `<file>.meta.json` sidecar (format version, stable id, kind, project-relative
  path, FNV-1a content hash, bytes, image dimensions/channels, source, license, tags). Imports are
  deterministic and atomic; reimport replaces content; delete refuses card/template references
  unless forced. Thumbnails are deterministic PNGs in Git-ignored `assets/.cache/`.
- Cards carry optional `visual.template`, `visual.art`, and object `visual.overrides`; empty visuals
  are omitted so gameplay JSON is unchanged. Cards/templates reference asset IDs, not paths.
- Implemented template model (EV-63): `templates/<id>.json` has a fixed canvas/background and ordered
  art/frame/image/title/cost/effects/footer layers with rects, colors, fonts, fit, corner radius,
  line limits/spacing, and nine-slice. The API validates layer ids/kinds/rects, singleton layers,
  asset/font existence and kind, ETags, and card/template reference guards. `composeCard` turns a
  template + real card + asset resolver into a deterministic draw plan, applies per-card overrides by
  layer id/kind, and emits missing-art/font/image and text-overflow diagnostics.
- The API/CLI are the mutation path (`asset.*`, `voyabon asset ...`); image probing and thumbnails
  use pinned stb headers. The Art browser/inspector is a view over the headless `AssetBrowser` model
  (EV-62); SDL textures are cached by path + mtime and imported fonts load into ImGui's dynamic font
  atlas. Template editor/documents, anchors, live composed editor/duel-hand previews, and full
  per-card overrides are implemented. Asset/template MCP tools and CLI template commands are
  implemented in EV-64.
- The first asset scope is card art, frames, icons, and fonts; sprite sheets/audio wait for the 2D
  phase. EV-156 decided to adopt Git LFS for binary assets (content-addressed store not chosen);
  EV-168/EV-169 delivered it in Phase 20: `.gitattributes` routes binary media extensions
  (images/audio/fonts) to Git LFS, the nine current tracked PNG assets are stored as LFS objects
  via a forward-only conversion (no history rewrite; historical blobs remain in Git history),
  CI checkouts fetch LFS objects (`git lfs install --local` + `git lfs pull`), and the portable
  `voyabon-lfs-assets` ctest gate (`cmake/verify-lfs.cmake`) verifies rules and rejects unresolved
  pointer files without needing git/git-lfs installed. Compiled render2d shader artifacts stay in
  plain Git because they are tiny generated hash-pinned build inputs that must check out
  byte-for-byte even without Git LFS; SVG stays plain text.

### 10.4 Design and balance analysis

- Implemented Phase 4 (EV-65/EV-66). `voyabon-balance` is headless and depends on core/duel/replay;
  it never renders and is the single analysis layer for CLI, API, and GUI clients.
- `analyzeDeck` reports a quantity-weighted mana curve, integer average cost, declared enemy
  damage/heal/draw totals, entity count/health and entity/zone effect totals (`entity_damage`,
  `entity_heal`, `destroy`, `exile`, `discard`; deck analysis format version 2), and missing-card
  diagnostics. `buildBalanceReport`/`runBalance` aggregate `replay::SimulationResult` into
  deterministic winner/reason distributions, per-player and per-card stats (including the new
  entity/zone totals; report format version 4, with v1-v3 readable and missing fields defaulting
  to zero), average ticks, failures, and a compact text summary; `compareBalance` emits signed
  deltas, including dedicated player/card entity-damage, entity-heal, destroy, exile, and discard
  delta maps for the P12.3 totals (per-player/card heal and draw totals remain report-only).
- Q-18 adds integer Wilson 95% intervals per player (`win_rate_milli`/`win_rate_low_milli`/
  `win_rate_high_milli`), `low_sample` and a report-level `low_sample_size` warning below 400
  matches (introduced in report format version 2; older reports upgrade on read).
  `runCardSensitivity` runs one baseline
  plus one leave-one-card-out variant per (card, deck) pair, removing a single copy and comparing
  that deck's win rate; results are deterministic integer deltas with low-sample flags.
- Q-19 adds `api::Client::projectIndex`: a tolerant raw-file scan of cards/decks/assets/templates
  and `duel.json` that reports duplicate ids, resolved/unresolved references, and malformed files.
  It succeeds on invalid projects so copy/move/rename mistakes can be diagnosed and repaired.
- `runMatchupMatrix` runs every unordered deck pair in both seat orientations with pair-specific
  FNV-derived seeds, optional mirrors, a deck subset, and a total-match cap. Mirrors are excluded from
  per-deck rates. Reports are derived artifacts with format versions and atomic JSON writes.
- GUI models `BalanceDashboard` and `ReplayViewer` are ImGui/SDL-free; the panels are views. Runs use
  a background future so the frame loop does not block. Replay navigation uses the same
  `readLog`/`listMatches`/`seekTo` backend and is read-only.
- `api::Client` exposes `balance`, `sensitivity`, `matchup`, `projectIndex`, and `replayMatches`;
  CLI adds `voyabon balance`, `voyabon sensitivity`, `voyabon matchup`, and `voyabon index`; the
  service adds `simulation.sensitivity` and `project.index`. MCP remains a curated compatibility
  adapter and does not expose these as legacy tools.

### 10.5 Authenticated local service and approvals (P5.1/P5.2)

- `voyabon-service` binds one canonical project to a newline-delimited JSON-RPC 2.0 endpoint:
  a `0600` Unix socket by default, or opt-in loopback TCP. The first request is `service.hello`
  with a per-project token; every later request is authenticated and scope-checked against the
  latest token store, so revocation is immediate.
- Tokens carry independent `read`, `write`, `simulate`, and `admin` scopes. Role presets (Artist,
  Designer, Coder, AI Agent, Admin) map to scopes and a write-approval default. Agent tokens default
  to `approval: queue`; queued writes are previewed read-only, persisted, and decided exactly once.
- Dynamic write checks close indirect write paths: `check.run` requires `write` when it compiles, and
  `simulation.massSimulate`/`simulation.balance` require `write` when given a `logPath`.
- The approval store lives at `<project>/.voyabon/approvals.json` (`0600`, atomic writes, `flock`
  lock file). Entries carry the requester, method, raw execution params, a deterministic structured
  diff, and a precondition (target ETag, compile file-hash tree, or source hash). `approval.list`
  and decisions require `admin`; the submitting token may `approval.get` its own entry.
- Previews snapshot the target state. If it changed while pending, `approval.approve` returns
  `approval-stale`, refreshes the diff/snapshot, and requires a second approval. Executions use the
  snapshot ETag; an interrupted `executing` entry becomes `failed` on restart and is never retried.
  Decisions are exactly-once (`approval-decided` on a repeat), and a revoked owner cannot execute.
- Tokens are random, stored `0600` under the user config directory keyed by project hash, and shown
  once. Every allowed/denied call appends one canonical JSONL audit record with a monotonic
  sequence, client identity, token id/name, method, required scopes, decision, outcome, error code,
  params hash, and `approval_id` (empty for ordinary calls). There are no timestamps or secrets, so
  fixed sequences stay byte-deterministic.
- Path parameters are project-confined (or under explicit import roots); `..`, absolute escapes,
  and symlink escapes are rejected. Request/response, simulation, job, connection, handshake,
  authenticated connection idle, client request, and pending-approval/retention caps are enforced
  before dispatch. The modern MCP HTTP listener runs a bounded worker pool (default 4) whose total
  request deadline (default 5 s) covers request read, authentication, and the upstream service call.
- The service is a policy/audit boundary, not an OS sandbox. Same-user processes can read the token
  store or edit the approval store; strong isolation requires a separate user/container (Phase 6).
  See `documents/service-security.md`.
- Project mutations serialize behind one process-wide recursive mutation guard; approval execution
  holds it across the precondition recheck and dispatch so concurrent clients and approvals cannot
  interleave read-modify-write updates or race the approval snapshot. MCP JSON-RPC envelopes must
  carry `"jsonrpc":"2.0"` on both the stdio core and the HTTP service surface, and locally handled
  skill tools require the `read` scope. The API manifest advertises dynamic `write_when` rules
  (`check.run` on `compile`; mass-simulate/balance on `logPath`) to the SDK/search view.
- P5.3 (implemented): the legacy `2025-06-18` stdio MCP path remains; a local modern `2026-07-28`
  dual-era surface runs over loopback Streamable HTTP (`voyabon-service --mcp-http`) with
  `server/discover`, per-request `_meta`, `resultType`, header/Origin validation, resources, and
  prompts. Bearer tokens map to service scopes/approvals/audit; external internet-facing OAuth/CIMD
  is P5.7 (deferred). MCP tools remain workflow-oriented, not REST wrappers. P5.5 delivered Agent
  Skills, evals, and the AI Ops control plane; P5.6 delivered server-side code mode
  (`code.search`/`code.execute`, `voyabon-code`).

### 10.6 Secure object store (Phase 6; service-held key and object APIs delivered EV-79/EV-80/EV-82/EV-83)

- `voyabon-vault` implements the crypto and file-persistence boundary. `MasterKey` is
  Argon2id-derived (or random), wraps a `ProjectKey` KEK, which wraps a per-object DEK; key ids are
  derived from key material. Objects are sealed with XChaCha20-Poly1305 secretstream in 64 KiB
  chunks. The versioned header binds project id, canonical object path, object version, key id,
  stream header, plaintext size, and chunk size through the DEK-wrapping AAD. Keys are move-only,
  zeroized on destruction/reset, and never serialized in plaintext. `KeyEnvelope` persists the
  salt/KDF parameters, master key id, and wrapped project KEK as canonical JSON;
  `createKeyEnvelope`/`unlockProjectKey` create and unlock it, and `rewrapKeyEnvelope` rotates the
  master key while keeping the project KEK. Files are written atomically to a `mkstemp` 0600
  temporary, fsync-ed, and renamed (missing parent directories are 0700); reads are bounded,
  `O_NOFOLLOW`, and regular-file only. Tests cover tamper/truncation/reordering/context mismatch,
  crypto-shredding, envelope validation/unlock, rotation, permissions, atomic replacement, and file
  caps.
- The service owns the unlocked key (`VaultKeyHolder`, zeroized on lock/exit) and exposes admin
  `vault.create|unlock|recover|recovery|rotate|rotateProject|lock|status` plus scoped
  `object.list|read|view|write|delete|history|diff`. Object writes seal before touching disk; reads
  authenticate; deletes shred every revision. Writes keep a bounded 20-revision sealed history under
  `.voyabon/history`; `object.diff` returns deterministic text-line and JSON-Pointer changes.
  `object.view` returns the code-like pretty JSON text, canonical JSON, inferred project-file
  schema, and parse/schema diagnostics with line/column locations. Recovery uses an optional second
  KEK wrap under a random 256-bit code; `vault.recover` consumes it and `vault.recovery` re-mints.
  Keys are held with best-effort page-level `mlock`; service start disables core dumps, and an idle
  watchdog zeroizes the key after the configured timeout. EV-86 adds
  `project.sealStatus|seal|unseal`: documents migrate to `sealed/objects` with a canonical manifest,
  the typed API is served from `.voyabon/worktree` while unlocked, writes reseal changed files, and
  lock/idle/shutdown/start remove the tree. EV-87 adds `vault.rotateProject` (new project KEK,
  header-only rewrap of objects/history/sealed documents, manifest rehash, journal-backed completion
  or rollback, and a fresh recovery code), `project.list|read|view|diff` (4 MiB inline cap; 1 MiB
  offset/length chunks for larger documents), and the `voyabon diff`/`export --plaintext`
  adapters. EV-88 adds `vault.recoveryShamir`/`recoveryMode:"shares"` (3 shares, any 2 reconstruct,
  one-time consumption, rotation-preserving), plus the isolated-service guidance and metadata-leakage
  policy in [`service-security.md`](service-security.md) sections 13-14.
- The project id is persistent (`project.json` `project_id`, mirrored in `sealed/manifest.json`
  format v2; v1 manifests remain readable) instead of path-derived, so moving, cloning, or checking
  out a sealed project at another path keeps the manifest and object AAD valid. Legacy path-derived
  envelope ids migrate into `project.json` on first unlock/create. The key envelope's default
  location is `<project>/.voyabon/key-envelope.json` (Git-ignored service state; see
  `service-security.md` section 14).
- libsodium 1.0.22 is pinned by URL + SHA256 and built as a private static library through an
  autotools `ExternalProject` (no CMake upstream); it is not instrumented by the sanitizer builds.
- Sealed projects store documents encrypted at rest under `sealed/` and expose them only through
  an authenticated local API service; while unlocked, the service-owned `.voyabon/worktree` is the
  live plaintext copy and is removed on lock/idle/shutdown/start.
- Envelope encryption: master key (Argon2id-derived passphrase or random platform key) -> per-project
  KEK -> per-object DEK -> ciphertext. Per-object DEKs enable crypto-shredding; key IDs/versions are
  in the header.
- Cipher: XChaCha20-Poly1305 secretstream via libsodium by default; XAES-256-GCM if AES is required.
  Plain AES-256-GCM with random 96-bit nonces is not the default for long-lived project keys. Chunk
  large objects; bind project id, canonical path, version/ETag, header version, and key id as AAD.
- Passphrase unlock with Argon2id (`m=64 MiB, t=2, p=1` interactive baseline); optional OS
  keyring/TPM where available. On WSL (no TPM/Secret Service), passphrase + service-held key is the
  default. Zeroization, page-level `mlock`, core-dump suppression, and idle auto-lock are delivered.
- The service holds the unlocked key; clients receive scoped tokens. Raw files are ciphertext.
- Recovery: one-time, project-bound `VYB1-...` recovery code wrapping the project KEK under a random
  256-bit key; `vault.recover` consumes it, `vault.recovery` re-mints, and `vault.rotate` preserves
  it. Optional 2-of-3 Shamir recovery shares (`VYS1-...`) split the same recovery key so any two
  shares reconstruct it; `vault.recover` accepts either form, and rotation re-mints in the envelope's
  mode (EV-88). Deletion is crypto-shredding
  (destroy the per-object DEK or project KEK) plus service removal of the sealed object and its
  history; overwriting is unreliable on SSDs/CoW.
- API object paths support list/read/view/write/delete/diff/history (delivered); the code-like text
  view, canonical JSON, inferred schema, and line/column diagnostics are returned by `object.view`.
- Future 2D actors/prefabs/node trees default to sealed storage; card projects opt in through
  `project.seal` (EV-86).
- Git stores ciphertext for sealed projects; semantic diff/export goes through the API. `voyabon
  diff` supports object revision history and two project documents; `voyabon export --plaintext`
  writes project documents or object-store content to a directory (EV-87).
- Honest limit: root/key theft, same-UID malware, and backup retention are out of scope; strong
  isolation needs a separate service user or container ([`service-security.md`](service-security.md)
  section 13). Paths/sizes/timestamps and the plaintext sealed-project manifest leak by design; the
  Phase 6 metadata policy accepts this for Git review and documents it (section 14), and the
  unlocked working tree is same-UID readable.

### 10.7 Collaboration primitives (Phase 7 complete)

Phase 7 adds collaboration primitives without adding a second mutation path.

- **Three-way JSON merge.** `api::mergeJsonDocuments(base, local, remote)` is a deterministic,
  headless helper. Objects merge per key; arrays are atomic (one side wins only when the other is
  unchanged); scalar clashes, add/add clashes, delete/modify clashes, type mismatches, and differing
  array edits become conflicts with JSON Pointer paths and base/local/remote values. The merged
  value is best-effort on conflicts and prefers the local side, so callers must check `clean`.
  `project.mergePreview` (read) applies it to the current sealed or plaintext project document, and
  `voyabon merge` exposes local `--remote FILE` and service `--path PATH` modes. Applying a clean
  merge still goes through the typed API with `expectedEtag`.
- **Asset reservations.** `asset.lock|unlock|lockStatus` are service methods backed by
  `<project>/.voyabon/asset-locks.json` (0600, atomic replacement, 4 MiB cap, at most 4096 entries)
  and a sibling `asset-locks.lock` for cross-process advisory locking. Entries carry the asset id,
  owner token id/name/role, optional note, and a monotonic sequence (no timestamps). A revoked or
  missing owner is `stale` and can be taken over; an admin can break an active lock with
  `force: true`. Enforcement runs on `asset.update|reimport|delete` before a queued preview and
  again at dispatch, with the submitting token's identity used when an admin executes a queued
  approval. Lock operations are metadata and are never queued. Locks are advisory: embedded API and
  same-UID access bypass them.
- **Document history.** Document-affecting audit records carry content-free change metadata:
  `change` (create/update/delete/import/reimport/compile/seal/unseal, plus `handoff` for
  coordination events), the project-relative
  `document` or `asset` id, the resulting `etag`, the token role, and the approval id. The new
  read-only `project.history` method returns a bounded, newest-first timeline for one document, one
  asset, or the whole project, with `limit` (1..500), `before` paging, `truncated`, malformed-line
  skipping, and a computed `previous_etag` chain. `voyabon history` exposes local mode (reads the
  audit log directly, with optional `--audit-log`) and service mode (`--token`). No document
  content is stored or returned, so sealed projects keep plaintext out of history and the view
  still works while the vault is locked. Content diffs remain in `project.diff`, sealed
  `object.diff`/history, and approval previews linked by `approval_id`.
- **Role handoffs.** `handoff.create|list|get|accept|decline|complete|cancel` are service methods
  backed by `<project>/.voyabon/handoffs.json` (0600, atomic replacement, 4 MiB cap, at most 4096
  entries) and a sibling `handoffs.lock`. A handoff targets one card/deck/template/asset by
  kind/id, records the source token, `to_role`, optional note and etag snapshot, state, assignee,
  closer, and short transition notes, and uses monotonic `hnd_<n>` ids with no timestamps. Any token
  with the target role may accept/decline; the assignee completes; the creator cancels pending;
  admins cancel any open handoff and may use `force: true` to cross roles. One open handoff per
  target; terminal entries are pruned oldest-first at the cap. Handoffs are advisory and never lock
  assets or bypass approvals. Mutation audit lines carry `change: "handoff"` plus the target
  document/asset and `handoff_id`, appear in `project.history`, and are excluded from the content
  etag chain. The methods do not require project data, so they work sealed/locked. `voyabon
  handoff` is the CLI adapter.
- **Review guide (EV-94).** [`collaboration.md`](collaboration.md) is the Git-plus-API review
  reference: ETag write discipline, merge preview and apply workflow, asset reservations,
  history/diffs, approvals, role handoffs, sealed-project review, and the advisory limits. It adds
  no code, authority, or mutation path.
- **Phase 7 completion:** the review guide closes Phase 7. Sealed projects continue to use the same
  service paths.

### 10.8 General 2D engine (Phase 8a delivered; Phase 8b active)

The earlier general 2D plan (entity/component world, sprites/atlas, camera/layers, physics/audio,
tilemaps, scene editor) is preserved as Phase 8. Phase 8a (renderer foundation) was activated by
EV-95; Phase 8b (runtime, scene, authoring, including G-10 hot-reload and G-11 profiler) is
active by EV-170 (milestones M8b.0-M8b.5; M8b.0 complete EV-172, M8b.1 complete EV-173, M8b.2-M8b.5 not started; EV-156 had scheduled it for
1.1 and EV-157 deferred it before EV-170 activated it). It reuses the same API, editor
shell, asset pipeline, permissions, and secure object store.

Phase 8b's locked boundaries (EV-170; full plan in [`2d-renderer.md`](2d-renderer.md) section 19,
M8b.0/M8b.1 implementation records and later system research in [`2d-runtime.md`](2d-runtime.md)
EV-171/EV-172/EV-173, and [`roadmap.md`](roadmap.md)) put deterministic scene/runtime state in a new
SDL-free
`voyabon-runtime` library (integer/fixed-point math, seeded SplitMix64 RNG, fixed-step ticks,
tick-batching invariance; floats only in read-only presentation snapshots, interpolation, editor
chrome, and timing). `voyabon-render2d` stays presentation-only and consumes snapshots/`DrawList`s;
Dear ImGui stays the editor UI and the runtime UI toolkit stays game-content UI. Scene/prefab and
2D asset documents (`scenes/`, `prefabs/`, `sprites/`, `atlases/`, `animations/`, canonical
plaintext JSON format 1) are added additively through the typed API with schema, ETags, atomic
writes, reference guards, package/sealed support, and CLI/MCP/service/GUI adapters; existing
card/replay/duel formats stay unchanged. No new dependency is scheduled (SDL3 3.4.22 is already
pinned); deterministic 2D physics and the audio command boundary are implemented in-project.

**Delivered M8b.0 (EV-172):** `voyabon-runtime` provides the headless deterministic scene model and fixed-step runtime: Q16.16 `core::Fixed` state with decimal-string canonical JSON, committed integer-turn trig, sparse-set `transform`/`quad` components over stable non-recycled `EntityId`s with ascending-ID queries, single-parent transform hierarchy (depth 64, cycle/overflow validation, dirty cache), scene/prefab format 1 canonical JSON load/save/validation and deterministic prefab expansion/overrides (bounded entities/instances/overrides/expanded total), programmatic input `ActionMap`/`ActionState` with digital/axis deadzones and edges, 60 Hz `SceneRuntime` tick order + seeded SplitMix64 RNG + FNV-1a 64 state checksum + `FixedStepAccumulator`, and read-only `SceneSnapshot`. The separate SDL-free `voyabon-runtime-render2d` bridge converts snapshot quads to `render2d::DrawList` at the presentation boundary (unrotated quads only in M8b.0). Full contract/deltas: [`2d-runtime.md`](2d-runtime.md) §4.11 and EV-172.

**Delivered M8b.1 (EV-173):** additive scene/prefab format 1 components `collider`/`body`/`sprite`/`animation`/`tilemap`/`particles`/`audio_source`; action-event dispatch; deterministic fixed-point 2D physics `PhysicsWorld` (box/OBB/circle, static/kinematic/dynamic bodies, sweep-and-prune broadphase, SAT/circle narrowphase, sequential-impulse solver with fixed iterations/substeps and warm start, layers/masks, overlap/raycast queries, root-local transform contract, structured bounds errors and atomic failed-tick rollback); typed `SpriteDocument`/`AtlasDocument`/`AnimationDocument` format 1 canonical JSON with strict validation, deterministic order-independent atlas packing and `assets/.cache/atlases/<atlas-id>/<hash>.json` cache-path derivation (file/page writing deferred to the M8b.2 project API), reference guards (`validateAtlasReferences`, `validateAnimationReferences`, `validateSceneAssetReferences`, `fromScene` checks); tick-based animation playback (`once`/`loop`/`ping_pong`, boundary events); tilemap component/snapshot/bridge output (embedded, no new document directories; flip flags snapshot-only because render2d `SpriteDraw` has no flip field); CPU particles with per-emitter seeded streams, global/per-emitter caps, lifetime/size/color ramps and checksummed state; ordered audio command boundary (`AudioCommand`, `NullAudioBackend`, optional SDL3 `SdlAudioBackend` with WAV loading, no new dependency; audio excluded from state/checksums); extended `SceneSnapshot`/`buildDrawList` overload for resolved `SpriteDraw`s at the presentation boundary (legacy 3-arg quad bridge unchanged). `voyabon-runtime` stays SDL-free and links `voyabon-core` only. Full contract/limits: [`2d-runtime.md`](2d-runtime.md) §4.12 and EV-173; 49 runtime tests and 23 fuzz targets (870 GoogleTest cases). M8b.2-M8b.5 remain not started.

The detailed plan is [`2d-renderer.md`](2d-renderer.md). M8.0's spike
(`voyabon-render2d-spike`, `src/render2d/src/spike_main.cpp`) proves the SDL_GPU device/swapchain, offscreen target, ImGui
SDL_GPU3 nearest composite, and a windowless pixel-readback verify. M8.1 adds the SDL-free
`voyabon-render2d` library:

- `voyabon-render2d` is presentation-only: it consumes a read-only render snapshot and a flat
  `DrawList`, never mutates core/duel state, and remains headless-testable.
- M8.1 implements `Vec2`/`Rect`/`Color`/`Mat3`, `Camera2D` (virtual viewport, zoom, rotation,
  pixel-perfect snap, world AABB), atlas page/region metadata with half-texel UV inset, stable
  painter's-order sorting and camera/AABB culling, a CPU quad batcher, a `NullDevice` frame capture
  with deterministic hashes, and a `Renderer2D` facade. M8.2 Checkpoint 1 (EV-129) adds
  `CompositeLayout`, camera/sprite/text pixel snapping, an embedded deterministic bitmap font, and
  text glyph batching; lights remain for the later light pass.
- M8.2 Checkpoint 2 (EV-130) adds committed HLSL-derived shader artifacts (SPIR-V, DXBC, DXIL,
  MSL) with a SHA256 manifest and offline SDL_shadercross generation script, the optional SDL-linked
  `voyabon-render2d-sdlgpu` backend (device/swapchain helper, RGBA8 uploads/targets, nearest
  sampler, cached blend pipelines, cycled buffers, offscreen/swapchain composite), and the opt-in
  `voyabon-render2d-gpu-smoke` (verified on llvmpipe SPIR-V). The core `voyabon-render2d` and its
  public headers stay SDL-free.
- M8.2 Section E (EV-131) adds `voyabon-gui-visuals` (shared headless `gui::CardRenderPlan`/
  `composeCard` in `src/gui/include/voyabon/gui/card_composer.hpp`) and the SDL-free
  `voyabon-play-scene` library: `ImageTextureCache` (stb_image decode + `GpuDevice` upload with
  mtime invalidation), `appendCardPlan` (background/rects, cover/contain and 3x3 nine-slice
  images, wrapped/aligned embedded-font text, missing-texture outline diagnostics),
  `capturePlayScene(project, duel)` (read-only snapshot with legal-action playability and outcome),
  and `buildPlayScene` (640x360 design layout, player panels/HP/mana bars, current hand via
  template plans or fallback cards, playable dim/highlight overlays, End Turn button, and card/
  EndTurn hit targets). `voyabon-player` uses it with `SdlGpuDevice` + `Renderer2D` on a direct
  swapchain as its only windowed view (M8.3, EV-133); the GUI Play workspace renders it into an
  offscreen texture shown by ImGui through `PlayView`. Custom font
  assets use the embedded fallback and `cornerRadius`/circular badges draw square in M8.2.
- M8.2 Section F (EV-132) adds headless 1,000/2,000-sprite draw-call/performance budgets (4
  typical draws < 20; 40-layer worst case 40 < 50; 42 render2d tests at EV-132, 50 after EV-134 with
  pinned 2,000-sprite and paper-scene snapshots and a 60-frame CPU budget) and extends
  `voyabon-render2d-gpu-smoke` with
  `--expect-format` (Windows DXBC/macOS MSL CI assertions), `--swapchain` (hidden-window
  swapchain smoke, validated on WSL X11/llvmpipe), and `--benchmark` (1,000/2,000-sprite
  offscreen scenes at 1280x720 with informational local timing). The hosted `windows-full` and
  `macos-arm64` jobs add explicit DXBC/MSL smoke steps, confirmed green in hosted runs
  51924710136/51924710118 at `39fa580` (EV-151); a Windows D3D12 hardware-GPU run on AMD Radeon
  8050S is recorded in EV-152 (smoke/swapchain/offscreen benchmark, 0.28-0.48 ms/frame for
  1,000-2,000 sprites), and interactive GUI/player hardware validation is recorded on Windows
  D3D12 hardware in EV-155, while Linux hardware Vulkan validation remains pending (not claimed).
- M8.4 paper tier (EV-134) adds `paper.hpp`/`paper.cpp` (`QualityTier` Low/Medium/High with
  forward-light caps 0/4/8, `LightingSettings`, `ForwardLight`, `LightingDesc`, `LightingStats`,
  `prepareLighting`), `SpriteDraw::normalTexture` (shared albedo UVs, flat-normal fallback),
  `Batch::normalTexture`, `ScenePassDesc::lighting`, `RenderOptions::lighting`,
  `RenderStats::lighting`, and the committed `masked.frag`/`lit.frag` shader artifacts (manifest 30
  files). Materials: Unlit/Translucent share `sprite.frag`, Masked discards below 0.5 alpha,
  Lit applies ambient + Point/Global forward lights (Spot/Sprite/Freeform ignored and counted).
  Paper smoke checks (masked discard, translucent blend, point falloff, normal direction, global/
  ambient, Low tier) run in the default `voyabon-render2d-gpu-smoke` on llvmpipe SPIR-V. M8.5's
  first mobile slice (EV-135) adds the SDL-free mobile presentation core, ASTC4x4/RGBA8 texture
  policy, platform mobile identity, player wiring, and Android preset foundation; EV-136 adds the
  Android Gradle/SDLActivity wrapper and APK packaging/staging script; EV-138 verifies the real
  Android arm64 native build + debug Gradle APK compile locally (Temurin JDK 21, SDK 35, NDK
  r27c, Gradle 8.12/AGP 8.9.1; APK not installed/launched), while the iOS Xcode project/build,
  APK install/launch, and on-device validation are deferred to a later date after substantial
  project work (EV-139; not implemented/claimed). Tier-2
  lightmaps/shadows/post remain unimplemented.
- The sort key is `(layer, order, ySortDepth)`; texture, normalTexture (for Lit), material, blend
  are batch-break keys, not reordering keys, so overlapping sprites keep authored order. Stable ties
  preserve insertion order. M8.4's optional depth/y-sort is this existing painter's-order path; no
  depth attachment or extra pass is added.
- First backend is SDL_GPU (Vulkan/D3D12/Metal) behind a small `GpuDevice` boundary, with a
  `NullDevice` for tests. The pinned ImGui commit has the SDL_GPU3 backend
  (`ImGui_ImplSDLGPU3_*`; `ImTextureID` is `SDL_GPUTexture*` since 1.92.2). SDL 3.4.22 is current;
  SDL_shadercross (Zlib, commit `2397ead4`) generated the committed M8.2 shader artifacts and is
  not a runtime dependency. Section E's Play scene producer and direct-swapchain player view are
  delivered (EV-131/EV-133), Section F adds the draw-call/performance budgets, local hidden-window
  swapchain validation on WSL llvmpipe, and Windows DXBC/macOS MSL smoke steps in hosted CI
  (EV-132, confirmed green in hosted runs 51924710136/51924710118 at `39fa580`, EV-151), and M8.3 editor integration (EV-133) moves the GUI to
  SDL_GPU/ImGui SDL_GPU3 with GPU asset textures and an offscreen render2d PlayView; M8.4 paper
  tier (EV-134) delivers masked/unlit/lit/translucent materials, optional normal maps, Point/Global
  forward lights capped at 0/4/8 by Low/Medium/High tiers, and committed paper shader artifacts;
  a Windows D3D12 hardware-GPU renderer run is recorded in EV-152 (smoke/swapchain/benchmark),
  and interactive GUI/player runtime validation is recorded on Windows D3D12 hardware in EV-155;
  Linux hardware Vulkan validation remains pending.
- Pixel art uses a low-resolution RGBA8 target (480x270/640x360) with nearest filtering, integer
  scaling/letterboxing, and a nearest composite. Paper2D-ish rendering is a profile with
  masked/unlit/lit/translucent materials, optional normal maps, Point/Global forward 2D lights
  (Spot/Sprite/Freeform and tier-2 screen-space lightmap/shadow/post remain future work), and
  Low/Medium/High quality tiers.
- MVP batching is CPU quad batching with deterministic sorting and atlas pages; vertex pulling is
  the planned high-count path. No compute-first batching. Godot 4.6's 2D batching overhaul
  (1.1x-7x GPU-bound) supports this.
- Phase 8b adds the scene/actor model, fixed-step runtime, input, physics, audio, animation,
  particles, tilemaps, authoring, standalone runtime, G-10 hot-reload, and G-11 profiler; it is
  active (EV-170; milestones M8b.0-M8b.5; M8b.0 complete EV-172, M8b.1 complete EV-173, M8b.2-M8b.5 not started; EV-156 had scheduled it for
  1.1 and EV-157 deferred it). Phase 10 adds only the minimal player/build-deploy path for a finished card
  project; it is not a general runtime.
- Mobile is a first-class target with quality tiers. SDL_GPU is Vulkan-only on Android; Vulkan is
  broad on modern devices (>85% active, 81.5% VP2025, nearly all Android 14+), but feature profiles
  and low-end drivers vary. SDL_GPU has no WebGPU backend; broad low-end/web coverage needs a later
  GLES3 or bgfx decision. M8.0 ran on WSL llvmpipe software Vulkan; the M8.2 GPU smoke/swapchain/
  benchmark ran on Windows D3D12 hardware (EV-152), while Linux hardware Vulkan remains pending.

Phase 8a is activated (EV-95) and delivered locally (Linux hardware Vulkan validation pending).
M8.0/M8.1, M8.2 Sections A-F, M8.3 editor integration, M8.4 paper
tier, the first M8.5 mobile slice, the Android Gradle/SDLActivity wrapper + APK packaging/
staging script, and the real Android arm64 native build + debug Gradle APK compile are delivered
locally (EV-129..EV-136, EV-138; hosted Windows DXBC/macOS MSL shader smoke is confirmed green in
EV-151, Windows D3D12 hardware-GPU renderer validation is recorded in EV-152, and interactive
GUI/player hardware validation is recorded on Windows D3D12 hardware in EV-155, while Linux
hardware Vulkan validation remains pending; tier-2
lightmaps/shadows/post, the iOS Xcode project/build, and
on-device mobile validation remain pending/deferred by EV-139 to a later date and are not
claimed);
M8b.2-M8b.5 Phase 8b systems (typed API/authoring/editor integration, standalone runtime, G-10/G-11)
are not implemented yet (Phase 8b is active by EV-170; milestones M8b.0-M8b.5; M8b.0 complete
EV-172, M8b.1 complete EV-173). Phase 9 cross-platform builds
and distribution is complete
(EV-122: P9.0-P9.3 and
P9.5-P9.8 delivered, with hosted confirmation green in EV-120/EV-121 and SteamOS hardware/display
plus actual Googlebook OS Terminal VM/device validation deferred as best-effort external checks);
Phase 10 (1.0 completion and release, EV-111) is complete (EV-127: P10.1 EV-123; P10.2/P10.3
EV-125; P10.4/P10.5 EV-127);
Phase 11 documentation/onboarding is complete (EV-147; README rewrite, real screenshots, canonical
status source; EV-93 recorded the original plan; EV-97 renumbered it Phase 11 and scheduled Phase
9; EV-70 records 2026 corrections; EV-95 activates Phase 8a; EV-96 delivers M8.1; EV-98 starts
P9.0; EV-122 closes Phase 9; EV-142 prioritized Phase 11/AUD-P2-04 and activated Phase 12
playable card-game depth; P12.1 showcase termination was delivered in EV-143, P12.2 delivered in
EV-144; P12.3 delivered in EV-145; P12.4 delivered in EV-146; Phase 13 P13.1 delivered the bounded
G-05 play-interaction slice in EV-153; Phase 14 delivered the remaining G-05 runtime UI (custom
runtime UI toolkit, menus, HUD, settings, deck select) in EV-154; EV-156 recorded all gap-register
decisions; EV-157 deferred Phase 8b beyond the 1.1 schedule, and G-06 was delivered in Phase 15
(EV-157/EV-158); EV-159 activated G-22/Q-08 cross-architecture determinism as bounded Phase 16,
and EV-164/EV-165 fixed the macOS temp-root test mismatch and recorded the hosted confirmation
(Linux x86_64 vs macOS arm64, 47 outputs identical; big-endian untested); EV-160/EV-161 activated
and delivered G-09 AI opponent
depth in bounded Phase 17 (deterministic difficulty/personality/archetype policies, seat-1 AI
auto-play in GUI Play and `voyabon-player`, Settings controls, optional profile
`settings.opponent_ai`); EV-162/EV-163 delivered G-08 meta formats in bounded Phase 18 (§5.4i);
EV-166/EV-167 delivered G-16 player tutorial/onboarding in bounded Phase 19 (§5.4j);
EV-168/EV-169 delivered G-24 Git LFS asset storage migration in bounded Phase 20 (§10.3);
EV-170 activated Phase 8b (runtime, scene, authoring, including G-10/G-11; milestones
M8b.0-M8b.5; M8b.0 complete EV-172, M8b.1 complete EV-173, M8b.2-M8b.5 not started)). Current
status/counts live in
[`status.md`](status.md).

### 10.9 AI context/teaching layer (P5.3 resources/prompts; P5.5 skills/evals/AI Ops)

- The API/MCP is the teaching surface, not a fine-tuned model. `describe()` carries each method's
  name, permission, description, typed params, and dynamic `write_when` rules, plus a shared `$defs`
  bundle of parameter/view JSON Schemas (`CardDefinition`, `DeckDefinition`, `EffectRecord`,
  `SeedHash`, `AssetMetadataPatch`, `CardTemplate`, and the project/card/deck/asset/template view
  schemas, with `required` arrays where applicable). Per-method entries do not declare output
  schemas, required-input markers, examples, or the error taxonomy inline; `project.schema` exports
  project-file schemas (returning `describe()` for `kind: "api"`), scopes/roles live in
  `service.manifest`, and the error taxonomy in the collaboration/ai-context docs. MCP resources
  cover manifest/schema/docs/examples/project/reports/
  skills, and prompts cover author-card, tune-deck, debug-replay, review-change,
  explain-architecture, onboard-contributor; workflow tools rather than REST wrappers.
- P5.5 `voyabon-skills` discovers `skills/<name>/SKILL.md` in project > docs > cwd > install order
  (first root wins), validates frontmatter, loads contained `references/*.md`, and exposes metadata
  through `list_skills`/`get_skill` and `voyabon://skills/...` resources. Five shipped skills cover
  card design, deck tuning, replay debugging, project conventions, and architecture review.
  `allowed-tools` is a hint, not authority; scopes/approvals/path policy/audit remain authoritative.
- P5.5 `voyabon-eval` is a deterministic transcript harness: it validates tool arguments against the
  MCP input schemas, checks tool selection/required tools, check pass, turn/token budgets, and skill
  presence, and reports held-out tasks separately. `evals/` ships the baseline suite and fixtures;
  `voyabon eval list|run` is the CLI adapter.
- Diagnostics and simulation are the feedback loop. The P5.5 AI Ops panel is the human review
  surface over service status, approvals/diffs, audit, skills, and evals; it is not a chat panel and
  never executes agent code. Repository context: `AGENTS.md`, `llms.txt`,
  `AIHelper.md`; detail in [`ai-context.md`](ai-context.md). No fine-tuning/training is planned
  (EV-71).

### 10.10 Code mode (P5.6)

- `voyabon-code` turns `api::Client::describe()` into a frozen JavaScript SDK
  (`voyabon.<namespace>.<method>(params)`) and TypeScript declarations for the API methods only
  (service/approval/vault/object/sealed-lifecycle administration is never generated into the SDK).
  The generated prelude validates parameter names/types locally and calls one injected bridge,
  `__voyabon_host(method, paramsJson)`; it is not a second schema source. The TypeScript
  declarations and search results carry access and dynamic `write_when` metadata.
- `Catalog` also performs deterministic scored search over API methods, `$defs` schemas, the service
  method surface (for discovery), and Markdown docs under a configured root. Search is read-only and
  bounded; discovery of a service method does not make it callable from `code.execute`.
- `CodeRuntime` is the interpreter boundary. The QuickJS-ng implementation creates a fresh context
  per run with no module loader, filesystem, network, process, `std`/`os`, or timers, and enforces
  script/output/call/time/memory/stack caps. The interpreter is not the security boundary; the
  exposed host functions are.
- The service's `code.execute` re-enters the normal dispatch table for every host call, so scopes,
  dynamic write checks, nested audit, and queue-mode approval previews/enqueue apply exactly as for
  direct calls. `service.*`, `approval.*`, recursive `code.*`, `vault.*`, `object.*`, and
  `project.seal*`/`project.unseal` are refused (`method-not-allowed`).
- Exposure: `code.search`/`code.execute` on the service (JSON-RPC and modern MCP `search`/`execute`);
  `voyabon code search|sdk|run` in the CLI. Legacy stdio MCP has no `execute`. A WASM/Wasmtime or
  Deno runtime can replace QuickJS behind `CodeRuntime` without changing the service or SDK.

---

## 11. What stays unchanged from the blueprint

- Three pillars: deterministic core -> headless backend -> typed API + editor shell
- Determinism everywhere; design target is bitwise-identical results across machines (same-architecture
  cross-OS proven in Phase 9; cross-architecture manifest comparison hosted-green in Phase
  16/EV-159, EV-165: 47 outputs identical Linux x86_64 vs macOS arm64; big-endian untested)
- Headless-first; the editor is a client of the same engine
- Rules-engine-first: legal actions then apply move
- Plain-text JSON for card projects; sealed projects are opt-in
- Apache-2.0 license for everything
