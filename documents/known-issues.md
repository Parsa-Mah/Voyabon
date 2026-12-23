# Known Issues & Recorded Reality

This document records the **actual** state of the project, separated from what the milestone names
suggest. It exists so the gap between "named" and "done" is visible, and so defects can be fixed one
by one.

> **Judge audit backlog (2026-12-15, EV-112):** An independent judge audit of the docs, source,
> local gates, and targeted reproductions recorded its findings and prioritized TODO list in
> **section 6** below. Phase 9 is complete (EV-122): its in-repo and hosted scope finished, and
> SteamOS hardware/display and actual Googlebook OS Terminal VM/device validation are deferred as
> best-effort external validation, not exit gates (P9.6/P9.7/P9.8 complete; P9.7 retargeted from
> ChromeOS to Googlebook OS in EV-118). EV-113 cleared AUD-P0-01..04, EV-114 cleared
> AUD-P0-05..08, and EV-115 cleared AUD-P0-09; all Phase 9 P0 output-quality gates are cleared.
> **P1** post-Phase-9 hardening AUD-P1-01..10 is completed locally in EV-124; EV-125 fixed its
> first hosted `linux-quality` run (clang-18/std::expected, manylinux quoting) and EV-126 records
> hosted green (run 50091534283 at `3e98304`). EV-125 also delivers Phase 10 P10.2 `voyabon init`
> and P10.3 real-agent acceptance, builds the Flatpak manifest locally, re-runs MCP legacy
> conformance, and adds hosted `windows-clangcl` (green in run 50091533998). EV-127 completes
> Phase 10 with P10.4 release hygiene (annotated `v1.0.0` tag, release notes, clean-checkout quick
> start, real Play screenshot, root release docs) and P10.5 local verification.
> **P2** follows the ordering rule in section 6.1. **P3** decisions were recorded in EV-142
> (AUD-P3-01..03 resolved): Phase 12 playable card-game depth is activated, v1.0.0 is confirmed as
> the development-environment/toolchain release, and status/doc consolidation plus focused scope
> are prioritized. EV-143 delivers Phase 12 P12.1: the default CardForge showcase match now ends
> with `reason: "eliminated"` at tick 16 (no `max_ticks`/`undecided-match` warning) after
> rebalancing the two decks, with check/simulate regression gates. EV-144 delivers Phase 12 P12.2
> (G-02): the effect queue/ordering contract, priority/stack with instant timing, deterministic
> triggered/continuous effects, replay format v5 with v2-v4 readability, and DSL/schema/LSP/MCP/
> skills/evals/tests updates. EV-145 delivers Phase 12 P12.3 (G-03): card `kind`/`health`, board
> entities, explicit entity targeting and fizzle, graveyard/exile/discard/sideboard zones, deck
> `sideboard` loaders/schema/API, replay format v6 with v2-v5 readability, balance formats v2/v4,
> and DSL/LSP/GUI/player/MCP/skills/evals/tests updates. EV-146 delivers Phase 12 P12.4 (G-04):
> conditions over six closed checks, card-level `alternative_cost` (`life`/`discard`), static
> keywords `ward`/`hexproof`/`lifesteal`, replay format v7 with v2-v6 readability, DSL/schema/LSP/
> GUI/player/MCP/skills/evals/tests updates, and six showcase cards; the default CardForge match
> ends by elimination at tick 19 (`player-2`). Phase 12 is complete.

Last verified: 2026-12-23 (**v1.0.0 released (Phase 10 complete, EV-127; Git tag v1.0.0 cut);
post-v1.0 Phases 1-4 complete; Phase 5
P5.1-P5.6 complete; Phase 6 complete with 2-of-3 Shamir recovery, isolated-service guidance, and
the metadata policy; Phase 7 (asynchronous collaboration) is complete with 7.1 JSON merge preview,
7.2 asset reservations, 7.3 document history, 7.4 role handoffs, and the Git-plus-API review
guide; Phase 8a is activated (EV-95) with M8.0/M8.1 and M8.2 Sections A-F delivered
(SDL_GPU/ImGui spike on WSL software Vulkan; hardware-GPU run pending; `voyabon-render2d` headless
library with draw list, camera, atlas metadata, CPU batcher, and `NullDevice`; EV-129/EV-130 add
`CompositeLayout`, bitmap font/text batching, committed SPIR-V/DXBC/DXIL/MSL shader artifacts with
checked hashes, optional SDL_GPU backend, opt-in lavapipe scene smoke; EV-131 adds
`voyabon-play-scene` image cache/card adapter/read-only Play scene builder and the opt-in
`voyabon-player --render2d` direct-swapchain preview; 6 headless play-scene tests; EV-132 adds
42 headless render2d tests with 1,000/2,000-sprite draw-call/performance budgets, pinned
2,000-sprite snapshots, GPU smoke `--expect-format`/`--swapchain`/`--benchmark` modes, local
WSL llvmpipe hidden-window swapchain validation, and Windows DXBC/macOS MSL smoke steps in hosted
CI; EV-133 delivers M8.3 editor integration locally: GUI SDL_GPU + ImGui SDL_GPU3, `GpuDevice`-backed
`AssetTextureCache`, offscreen render2d `PlayView` shown by ImGui, and direct-swapchain
`voyabon-player` as its only windowed view, with a 2-case `voyabon-gui-play-view` test and local
WSL X11/llvmpipe launch smoke; EV-134 delivers M8.4 paper tier locally: `paper.hpp`/`paper.cpp`
with `QualityTier`/`LightingSettings`/`prepareLighting`, masked/unlit/lit/translucent material
paths, optional normal maps on Lit sprites, Point/Global forward lights capped at 0/4/8 by
Low/Medium/High tiers, new `masked.frag`/`lit.frag` artifacts (30-entry shader manifest), 8 new
headless tests for 50 render2d cases total, and default GPU-smoke paper checks verified on WSL
llvmpipe SPIR-V; tier-2 lightmaps/shadows/post remain future); EV-135 delivers the first M8.5
mobile-path slice locally: SDL-free mobile profile/safe-area layout/touch mapping/lifecycle and
ASTC4x4/RGBA8 texture policy in `voyabon-render2d`, `targetPlatform()` android/ios +
`isMobilePlatform()`, `voyabon-player` lifecycle/touch/safe-area/fullscreen/Android `libmain.so`
wiring, `android-arm64-release` NDK preset/toolchain foundation, 8 mobile + 1 platform test cases,
and `documents/mobile.md`; EV-136 delivers the Android Gradle/SDLActivity wrapper + APK
packaging/staging script locally (`packaging/android/`, `VoyabonActivity`, `build-apk.sh`, and the
`voyabon-android-packaging` staging gate; 70/70 ctest, 757 GoogleTest cases); EV-138 verifies the
real Android arm64 native build and debug Gradle APK compile locally (Temurin JDK 21, Android SDK
35, NDK r27c, Gradle 8.12/AGP 8.9.1; arm64 `libSDL3.so`/`libmain.so` + `VoyabonActivity` in a
53 MB debug APK; `platform_posix.cpp` uses `/dev/urandom` on Android API 26), EV-141 verifies
the Android arm64 native + debug APK build offline from cached official archives with network
disabled, while the iOS Xcode project/build, APK install/launch, and on-device profiling/60 FPS
validation are deferred to a later date after substantial project work by user decision EV-139
(2026-12-21; not claimed);
hosted DXBC/MSL and Windows/macOS build confirmation, hardware-GPU validation, and later
milestones (M8.5 on-device work deferred by EV-139, Phase 8b) remain;
Phase 9 cross-platform builds and distribution is complete (EV-97/EV-122; SteamOS hardware/display
and actual Googlebook OS Terminal VM/device validation deferred as best-effort external checks);
P9.0 is delivered (EV-98), P9.1 is complete (EV-99/EV-100/EV-101: native and hosted Windows engine/MCP
gates), P9.2 is complete (EV-102/EV-103: Windows vault and service with pinned libsodium, owner-only
ACLs, and AF_UNIX/TCP), and P9.3 is complete (EV-104/EV-105: full Windows CLI/GUI build, 54/54 native
and 55/55 hosted tests, release PDBs, ZIP+NSIS, green in hosted run 49247597561); P9.5 is complete
(EV-110: macOS 26 arm64 builds `Voyabon.app` + CLI, passes 59/59 tests, signs ad-hoc, and verifies
TGZ + DMG in run 49271131063); P9.4's pinned SteamRT4 SDK container gate is green in hosted run
49176511654 (58/58) with SteamOS Deck/Machine verification deferred (EV-122); P9.6 Linux packaging is complete
(EV-116/EV-117: locally and hosted green in runs 49642468803 at `2da9ca4` and 49650429872 at
`5bfb2d2`, including `googlebook-debian-12`); P9.7 is documented and
decided for Googlebook OS via its Terminal app Debian Linux VM (EV-118; ChromeOS/Crostini dropped,
actual Googlebook OS VM/device validation deferred, EV-122); P9.8's in-repo verification and decisions are
implemented in EV-119 (35-check cross-OS manifest adding deterministic service manifest + GUI
smoke; earlier 33/33 was green in hosted run 49247597561 at `81c4eec`) and hosted-confirmed in
EV-120 (35/35 identical in run 49669949707 at `efdc8ff`, SteamRT4 install smoke in run
49669949774, docs/CI link check in run 49669949645); EV-121 resolves the EV-120 NSIS caveat,
retries transient Windows reads during atomic replace (`2ebdfae`), and hardens the manylinux EPEL
mirror (`228a479`), re-verifying all four workflows at `4e5f19b`/`228a479` (35/35 identical,
Windows full 55/55 + ZIP+NSIS, manylinux 60/60 + five distro smokes); Phase 10 (1.0 completion
and release, EV-111) is complete (EV-127: P10.1 EV-123; P10.2/P10.3 EV-125; P10.4/P10.5 EV-127;
Phase 9 complete, EV-122); Phase 11 documentation/onboarding is queued
(EV-93); Phase 12 playable card-game depth is complete (activated EV-142; P12.1 showcase
termination delivered EV-143; P12.2 interaction model delivered EV-144; P12.3 delivered EV-145;
P12.4 delivered EV-146);
2026 research review applied**). The
v1.0 card engine, MCP, DSL, agent loop, GUI editor,
and release hardening are complete and verified. Post-v1.0 Phase 1 added the typed `voyabon-api`
service layer and the headless `voyabon-editor` document/command foundation; MCP and CLI are
adapters. Phase 2 added the dockable role-workspace shell. Phase 3 added the asset pipeline, Art
browser/inspector, and card visual templates. Phase 4 added balance/replay analysis and the Design
workspace. Phase 5 P5.1 added `voyabon-service` (authenticated local JSON-RPC, scoped tokens, audit,
path/cap policy); P5.2 added the persistent approval queue with structured previews, stale re-review,
and exactly-once decisions.

P5.3 adds a **local dual-era MCP** surface: legacy stdio remains, and
`voyabon-service --mcp-http` hosts modern `2026-07-28` discovery, tools, resources, and
prompts over loopback HTTP with Bearer→scope/approval/audit mapping. External remote MCP
with OAuth 2.1/CIMD is still P5.7 (deferred). P5.4 adds the Code workspace (external
editors, project tree, DSL diagnostics, schema/API explorer, simulation controls, logs,
gate shortcuts) and `voyabon lsp` over stdio for DSL diagnostics/hover/completion. P5.5 adds the
five shipped Agent Skills, MCP `list_skills`/`get_skill`, `voyabon://skills/...` resources, the
`voyabon skills` CLI, the transcript-based `voyabon eval` harness with a held-out gate, and the AI
Ops control-plane panel. P5.6 adds server-side code mode (`code.search`/`code.execute`, generated
SDK, capability-bound QuickJS-ng, nested scope/audit/approval handling). Q-18 adds Wilson win-rate
intervals, low-sample warnings, and leave-one-card-out sensitivity to balance analysis; Q-19 adds a
tolerant project-wide ID index with duplicate/broken-reference findings and rename coverage. Phase 6
has started: the pinned-libsodium `voyabon-vault` library implements Argon2id master keys,
project-KEK wrapping, per-object DEKs, secretstream object encryption, versioned context-bound
headers, and crypto-shredding (EV-79); EV-80 adds canonical key-envelope JSON with passphrase
unlock and atomic `0600`/`0700` sealed-object file I/O. EV-82 adds the service-held key and
`vault.*`/`object.*` APIs; EV-83 adds bounded sealed history, text/JSON diff, delete-shredding, and
master-key rotation; EV-84 adds one-time project-bound recovery codes; EV-85 adds page-level key
`mlock`, core-dump suppression, and idle auto-lock; EV-86 adds opt-in sealed projects with
Git-visible ciphertext, a service-owned working tree while unlocked, and `project.sealStatus|seal|unseal`;
EV-87 adds project-KEK rotation, the code-like object/project view, service-mediated
`project.list|read|diff`, and `voyabon diff`/`export --plaintext`. EV-88 completes Phase 6 with
optional 2-of-3 Shamir recovery shares, isolated-service deployment guidance, and the explicit
metadata-leakage policy; same-UID access and plaintext manifest metadata are documented limits, not
open Phase 6 work. WSL has no TPM/Secret Service,
so passphrase + service-held key is the default. Phase 7 (asynchronous collaboration) is
complete: 7.1 JSON merge preview, 7.2 asset reservations, 7.3 document history, 7.4 role
handoffs, and the Git-plus-API review guide
([`collaboration.md`](collaboration.md)). Phase 8a is activated (EV-95): M8.0's SDL_GPU/ImGui
spike, M8.1's headless `voyabon-render2d` library, M8.2 Checkpoints 1+2 (EV-129/EV-130:
`CompositeLayout`, bitmap font/text batching, committed shader artifacts, optional SDL_GPU backend,
opt-in lavapipe smoke), Section E (EV-131: `voyabon-play-scene` asset cache/card adapter/
read-only Play scene builder, shared `voyabon-gui-visuals` card composer, opt-in
`voyabon-player --render2d` preview with SDL_Renderer fallback), Section F (EV-132:
headless 1,000/2,000-sprite draw-call/performance budgets, pinned 2,000-sprite snapshots, GPU
smoke `--expect-format`/`--swapchain`/`--benchmark`, local WSL llvmpipe swapchain validation, and
hosted Windows DXBC/macOS MSL smoke steps pending confirmation), M8.3 editor integration
(EV-133: GUI SDL_GPU + ImGui SDL_GPU3, GPU `AssetTextureCache`, offscreen render2d `PlayView`
with click hit routing, direct-swapchain `voyabon-player` as its only windowed view), and M8.4
paper tier (EV-134: `paper.hpp` profile, masked/unlit/lit/translucent materials, optional normal
maps, Point/Global forward lights capped at 0/4/8 by quality tier, `masked.frag`/`lit.frag`
shader artifacts, 50 render2d tests total, default GPU-smoke paper checks), the first M8.5 mobile
slice (EV-135: mobile profile/safe-area/touch/lifecycle/ASTC policy, platform mobile identity,
player wiring, Android preset foundation), the Android Gradle/SDLActivity wrapper + APK
packaging/staging script (EV-136: `packaging/android/`, `VoyabonActivity` asset extraction,
`build-apk.sh`, `voyabon-android-packaging` staging gate), and the real Android arm64 native
build + debug Gradle APK compile (EV-138: Temurin JDK 21, SDK 35, NDK r27c, Gradle 8.12/AGP
8.9.1; APK not installed/launched) are delivered locally;
70/70 ctest, 757 GoogleTest cases; remaining iOS build and M8.5 on-device validation are deferred
to a later date after substantial project work (EV-139, 2026-12-21), while tier-2
lightmaps/shadows/post and later milestones remain (hardware-GPU validation and hosted
Windows/macOS build confirmation pending);
Phase 10 is complete (EV-127). Phase 9 cross-platform
builds and distribution is complete (EV-122: P9.0-P9.3, P9.5-P9.8 delivered); Phase 10 (1.0
completion and release, EV-111) is complete (EV-127; P10.1 EV-123; P10.2/P10.3 EV-125;
P10.4/P10.5 EV-127); Phase 11 documentation/onboarding is queued (EV-93); Phase 12 playable
card-game depth is complete (EV-142; P12.1 showcase termination delivered EV-143; P12.2
interaction model delivered EV-144; P12.3 delivered EV-145; P12.4 delivered EV-146).
EV-70 corrected SDL/ImGui/shader/Android assumptions and recorded
the WSL GPU probe. The direction (EV-55/EV-56/EV-57) is unchanged: card-first, typed API, MCP curated
compatibility, multi-workspace editor, asset/card-visual pipeline, secure object store, general 2D
deferred.

Manual windowed pass: card -> deck -> play (2026-12-06); Art/Play and Design/Play layouts were
launch-smoked under WSLg. The automated `voyabon-gui-interaction` gate covers the card override/save
workflow, the Code workspace refresh path, and AI Ops panel initialization; Balance/Replay controls
are covered by headless model tests. `ctest` = 70/70 green on Linux (757 GoogleTest cases in the
suite + gates, including the render2d shader-hash check, render2d draw-call/performance budgets,
paper material/lighting tests, M8.5 mobile tests, the Android packaging staging gate, play-scene
tests, and the M8.3 play-view tests; the last hosted Windows full run was 55/55 before P10.1,
with the POSIX-only shell gates skipped);
`verify-determinism.sh` green (`-O0` vs `-O2` byte-identical, including `schema`, `balance`,
`matchup`, `merge`, `history`, `code sdk`, `code search`, `replay-verify`, and `replay-diff`);
ASan+UBSan and
TSan suites green;
`verify-install.sh` includes the installed modern MCP discover and docs/skill-resource checks.
clang-format is not installed in the current environment, so Phase 4/5/P5.5 files were checked
manually against the 100-column/4-space rules.

---

## 1. What is actually implemented (verified against source)

| Area | Reality |
|---|---|
| `src/core/` | Reserved Q16.16 fixed-point utility (`Fixed`; duel state is plain integers), FNV-1a + SplitMix64 RNG, flat state structs with JSON round-trip, project loader/validator (cards including optional generic `kind`/`health`/`alternative_cost`, decks including optional `sideboard`), card `visual` bindings (template/art ids + overrides), exported JSON Schema 2020-12 for project files, a rules API whose only core action is `advance`. |
| `src/duel/` | The **real** current game engine: 2-player duel, HP, per-turn mana ramp with a cap, hand/deck/played plus the EV-145 board/zone model (entity cards with `kind`/`health`, explicit entity targeting with `target_id` and fizzle, `destroy`/`exile`/`discard`, per-player `board`/`graveyard`/`exile`/`discard`/`sideboard`; `engine-design.md` §5.4d), immediate `damage`/`heal`/`draw` effects plus the EV-144 interaction model (card `timing`, priority/stack with instant timing and explicit/implicit pass, deterministic triggered/continuous effects active from played pile or board, documented ordering contract in `engine-design.md` §5.4c; EV-146 adds `condition` immediate batches over six closed state checks, card-level `alternative_cost` (`life`/`discard`) with alternative play actions, and static `ward`/`hexproof`/`lifesteal` keywords, `engine-design.md` §5.4e), a shared effect parser/resolver, cost/timing/target-gated legal actions, target-aware greedy deterministic policy, run loop, exported `duel.json`/effect schemas; legacy projects keep their exact behavior/checksums. |
| `src/replay/` | JSONL archive writer/reader (format v7 with per-tick state checksums, explicit `pass` actions, stack/priority state on non-empty-stack snapshots, board/graveyard/exile/discard/sideboard plus `target_id` fields, and the optional `alternative_cost` play-action marker; v2-v6 readable with version-gated vocabulary), checkpoint + tail seek with checksum verification, deterministic match listing (`listMatches` with old/new format rejection), replay verification/divergence reports, `std::thread` mass-simulation. |
| `src/balance/` | Headless deck analysis (quantity-weighted mana curve, average cost, declared effect totals, entity count/health and entity/zone effect totals; format v2), deterministic balance reports with Wilson win-rate intervals, low-sample warnings, and entity/zone per-player/card totals (format v4; v1-v3 readable), signed run deltas, one-card leave-out sensitivity, seat-balanced matchup matrix with optional mirrors, atomic JSON report writers. |
| `src/vault/` | Phase 6 crypto and persistence primitives: Argon2id master keys with derived key IDs, project-KEK wrap/unwrap bound to project context, per-object DEKs, XChaCha20-Poly1305 secretstream in 64 KiB chunks, versioned header binding project/path/version/key ID/stream/size, move-only zeroized keys and crypto-shredding, canonical key-envelope JSON with passphrase unlock and optional recovery wraps, one-time project-bound recovery codes (Crockford base32 + checksum) and 2-of-3 Shamir recovery shares (project-bound `VYS1-...` shares with threshold/index metadata), atomic 0600/0700 sealed-object file I/O, master-key rotation (`rewrapKeyEnvelope`), and project-KEK header rewrap (`rewrapObject`) with sealed-object header/key-id introspection. The service owns the runtime key and object APIs. EV-86 adds opt-in sealed projects on top; EV-87 adds journal-backed project-KEK rotation; EV-88 adds Shamir shares. An isolated key service remains guidance, not a separate process. |
| `src/mcp/` | Hand-rolled dual-era server: legacy `2025-06-18` stdio (`initialize`, `ping`, `tools/*`) plus modern `2026-07-28` `server/discover`, `_meta`, `resultType`, resources, and prompts. Nineteen tools cover cards, build/check/simulation, schema, assets, templates, replay diagnosis, and skills. Allowlist, write gating, audit log, 1 MiB line cap. The service hosts the modern HTTP transport (P5.3); external remote MCP is P5.7. |
| `src/dsl/` | Card DSL compiler (card `timing`, `kind`, `health`, `alt_cost life|discard`; immediate `damage`/`heal` with player/entity targets, `draw`, `destroy`, `exile`, `discard`; `trigger`, `continuous`, `condition`, and `keyword` directives), all-or-nothing writes, deterministic re-compile, and read-only in-memory project compiles with unsaved-buffer overrides for the LSP/GUI. |
| `src/lsp/` | Card DSL language server: Content-Length JSON-RPC over stdio, initialize/shutdown/exit, full-sync document lifecycle, compiler-backed publishDiagnostics, hover, and context-aware completion; project resolution from `--project`, initialization options, rootUri/workspaceFolders, or cwd. |
| `src/skills/` | Agent Skills parser/discovery: validated `skills/<name>/SKILL.md` frontmatter, `references/*.md` with containment/size caps, project > docs > cwd > install precedence, metadata JSON. Five shipped skills. |
| `src/eval/` | Transcript-based eval harness: focused JSON Schema validation, tool selection/required tools, check pass, turn/token budgets, skill presence, held-out aggregate; `evals/` suite + fixtures. |
| `src/code/` | Generated SDK/TypeScript from `describe()`, deterministic manifest/schema/docs search, `CodeRuntime` boundary, capability-bound QuickJS-ng runtime with script/output/call/time/memory caps, no ambient FS/network/process/std/os/timers. |
| `src/agent/` | `checkProject()` build-play-read-fix loop: compile -> load -> validate -> one match -> diagnostics. |
| `src/api/` | Typed `voyabon-api` client: project/card/deck/asset/template/simulation/authoring/check services, content-hash ETags, atomic writes, structured errors, schema manifest; MCP and CLI adapters. Asset services import images/fonts into `assets/` with authoritative `.meta.json` sidecars, FNV content hashes, tags/license/source, deterministic image probing, cached PNG thumbnails (pinned stb), reimport/delete reference guards, and schema export. Template services persist `templates/*.json` (canvas/layers/fonts/colors/nine-slice), validate asset references, guard card references, and export schema. Phase 4 adds `balance`, `matchup`, and `replayMatches` over the balance/replay libraries; Q-18 adds `sensitivity`, and Q-19 adds the tolerant `projectIndex` scan (duplicate ids, unresolved references, renamed files); Phase 7.1 adds the `mergeJsonDocuments` three-way merge/conflict helper. |
| `src/editor/` | Headless document tabs/selection/dirty state and bounded apply/undo/redo command stack; consumed by the Phase 2 editor shell. |
| `src/cli/` | `validate`, `schema`, `compile`, `lsp`, `check`, `run`, `archive`, `replay`, `simulate`, `balance`, `matchup`, `index`, `asset list|get|import|update|reimport|delete|references|thumbnail`, `template list|get|create|update|delete|references`, `skills list|get|validate`, `eval list|run`, `merge`, `history`, `handoff list|get|create|accept|decline|complete|cancel`, `diff`, `export --plaintext`, `approval list|get|approve|reject`, `code search|sdk|run`, and `token`/`service` commands; project operations go over the typed API, service-backed commands use `voyabon-service`. |
| `src/service/` | Authenticated local JSON-RPC service: `0600` UDS or loopback TCP, `service.hello` token handshake, `read`/`write`/`simulate`/`admin` scopes, role presets, immediate revocation, append-only deterministic audit, project-confined import/replay/report paths, request/response/simulation/job/connection/handshake/idle-timeout caps, client request deadlines, a bounded modern MCP HTTP worker pool with a total request deadline, synchronous client, and a persistent approval queue with read-only structured previews, stale re-review, exactly-once decisions, owner-revocation handling, and restart-safe `executing -> failed` recovery. P5.6 adds `code.search`/`code.execute` with nested scope/write checks, audit, and approval queuing. EV-82/EV-83/EV-84/EV-85 add the service-held vault key, sealed `object.*` APIs with history/diff, master-key rotation, recovery codes, key hardening, and idle lock; EV-86 adds `project.sealStatus|seal|unseal`, the Git-visible `sealed/` store, and the service-owned working tree; EV-87 adds `vault.rotateProject`, `object.view`, `project.list|read|view|diff`, and the CLI diff/export adapters; EV-88 adds `vault.recoveryShamir`, share-based `vault.recover`, `recoveryMode: "shares"` creation, and rotation-preserved share sets; Phase 7 adds the read-only `project.mergePreview`, advisory `asset.lock|unlock|lockStatus` reservations enforced on asset writes (EV-90), the content-free audit-backed `project.history` view with actor/role, action, target, etag chain, and approval links (EV-91), and the service-only advisory `handoff.*` role queue with `handoff_id` history links (EV-92). |
| `src/gui/` | Dockable editor shell on the ImGui docking branch (pinned `5635ee04`): Home/Art/Design/Code/AI Ops/Play workspaces, document tabs, project/preview/inspector/diagnostics/console/balance/replay panels, draw-list hand cards, structured card/deck editors, undo/redo, API-backed atomic saves, post-save diagnostics, Art asset browser/inspector (catalog/filter/import, thumbnails/art preview, metadata editing, reimport, reference-guarded delete, missing-asset/template diagnostics), card visual template documents with canvas/layer editing, card visual bindings, runtime fonts, nine-slice, composed editor/duel-hand previews, a full per-card override editor, a deck builder with search/mana curve, a background balance dashboard with report/delta export, a matchup matrix table, a replay viewer with tick stepping/two-run comparison, a Code workspace (external-editor launch, project tree, DSL diagnostics, schema/API explorer, deterministic simulation controls, activity log, clipboard gate shortcuts), and an AI Ops control plane (service/token status, approvals with structured diffs and stale re-review, audit tail, Agent Skills/references, transcript evals). There is no embedded code editor, code-mode runtime, or artist scene editor yet. |
| `src/render2d/`, `src/play/` | `voyabon-render2d` (SDL-free headless core: `DrawList`, `Camera2D`, atlas metadata, CPU batcher with bitmap text, `NullDevice`, `Renderer2D`, `paper.hpp` materials/lighting/quality tiers) plus optional `voyabon-render2d-sdlgpu` backend (committed SPIR-V/DXBC/DXIL/MSL sprite/masked/lit/composite shader artifacts with SHA256 manifest, RGBA8 targets, nearest sampling, cached pipelines, offscreen/swapchain composite); `voyabon-play-scene` image cache/card-plan adapter/read-only Play snapshot scene; `voyabon-render2d-gpu-smoke` opt-in scene + paper material/lighting smoke (`--expect-format`/`--swapchain`/`--benchmark`). M8.4 tier 1 supports masked/unlit/lit/translucent materials, normal maps on Lit sprites, Point/Global forward lights capped at 0/4/8 by Low/Medium/High tiers; tier-2 shaped lights/shadows/lightmaps/post are not implemented; GPU validation is local llvmpipe SPIR-V only (hardware/hosted pending). |
| `tests/` | GoogleTest suites plus the deterministic gates: asset import/sidecar/reference/thumbnail tests, asset browser/texture tests, template model/editor/composer tests, deck analysis/balance report/matchup tests, balance dashboard model tests, replay viewer navigation tests, LSP document/server/framing tests and the `voyabon-lsp-stdio` CLI gate, Code workspace and AI Ops model tests, skills/eval tests and the `voyabon-skills-eval` CLI gate, asset/template/skill MCP tests, a CLI template gate, JSON merge/service merge/asset-lock/document-history/handoff tests plus the local/service `voyabon-merge-cli`, `voyabon-history-cli`, and `voyabon-handoff-cli` gates, and a headless ImGui interaction test; fuzz (`voyabon-fuzz`) over the JSON loaders, DSL parser, MCP framing, and project loader; CLI/MCP/DSL/check/MCP-transport determinism gates (now including `balance`/`matchup`/`history`); performance budgets (`voyabon-performance`); GUI smoke. All run under the sanitizer builds. |

## 2. Where the documentation overstates the reality

- **"M6 - IDE shell"**: M6 itself did not deliver an IDE shell (it delivered a viewport, a DSL, and
  a check loop). The v1.0 Phase 4 added a basic IDE shell, and post-v1.0 Phase 3 added the card
  asset model, Art browser/inspector, and template editor. There is still no general scene/actor
  editor (Phase 8);
  windowed interaction is now covered by the headless ImGui gate for the override/save path (Q-09),
  with the remaining dialogs covered by model tests and smoke runs.
- **"core is the rules engine"**: resolved by EV-43. `voyabon-duel` is the current game engine;
  `core` is the deterministic library (integer game state, reserved Q16.16 `Fixed` utility, RNG, JSON, tick clock, flat state).
  `core::getLegalActions()` intentionally exposes only `advance`; the duel layer implements the
  real rules API used by every caller.
- **"cost"**: resolved in EV-38. Mana now ramps per turn (`starting_mana` + `mana_per_turn`, capped
  by `mana_cap`); `getLegalActions(state, project)` returns only affordable plays, and `applyAction`
  rejects unaffordable plays with `insufficient-mana`.
- **"targeting"**: resolved for player targets in EV-40 (`damage`/`heal`/`draw`, each to `self` or
  `enemy`) and for board/card entities in EV-145 (`kind`/`health`, `self_entity`/`enemy_entity`
  targets with explicit `target_id` on play actions/stack, deterministic fizzle, `destroy`/`exile`/
  `discard`; engine-design §5.4d).
- **"security harness"**: MCP covers authorization, input validation, resource limits (EV-37), a
  1 MiB transport line cap, a recorded conformance run against the TypeScript MCP SDK (EV-46), and a
  deterministic fuzz gate over framing, loaders, the HTTP parser, and the DSL (EV-47/EV-73). P5.1
  adds a separate service boundary with token scopes, path policy, audit, and caps; P5.3 adds the
  opt-in loopback modern MCP HTTP endpoint with `_meta`/header/Origin/Bearer checks and service
  scopes/approvals. Neither is an OS sandbox (same-user token theft remains out of scope). The fuzz
  gate is mutation-based
  with a fixed seed/budget, not a coverage-guided campaign; see [`fuzzing.md`](fuzzing.md). There is
  no wall-clock rate limiter: the stdio server is single-threaded and the modern HTTP listener uses
  a bounded worker pool with a bounded queue; every request is bounded by caps and a request
  deadline, but a client can issue many bounded requests; this is documented in
  [`mcp-conformance.md`](mcp-conformance.md), not hidden.
- **"MCP 2026-07-28"**: the modern subset is implemented locally (P5.3): stdio supports the
  `server/discover` probe and modern `_meta` requests, and `voyabon-service --mcp-http` serves
  stateless `server/discover`/tools/resources/prompts over loopback HTTP with JSON responses.
  Sessions, GET streams, SSE/subscriptions, MRTR, and tasks are not implemented. P5.7 external
  remote MCP/OAuth is deferred. Do not claim remote MCP.
- **"AI teaching layer"**: the P5.3 resources/prompts surface exists (`voyabon://manifest`, schema,
  docs, examples, project objects, reports; six prompts). P5.4 ships `voyabon lsp` and the Code
  workspace. P5.5 ships five `SKILL.md` skills with references, MCP `list_skills`/`get_skill`,
  `voyabon://skills/...` resources, the transcript-based `voyabon eval` harness, and the AI Ops
  control-plane panel. No fine-tuning is planned. `AGENTS.md`/`llms.txt` are documentation-only.
- **"General 2D engine"**: Phase 8a is activated (EV-95), the M8.0 SDL_GPU/ImGui spike exists, and
  M8.1-M8.4 are delivered locally: headless `voyabon-render2d` core, committed shader toolchain,
  SDL_GPU backend, pixel/Play scene producer, editor SDL_GPU migration, and paper-tier materials/
  forward lighting/quality tiers. The M8.5 mobile slices exist locally (EV-135: SDL-free mobile
  profile/safe-area/touch/lifecycle and ASTC4x4/RGBA8 policy, platform android/ios identity, player
  wiring, Android NDK preset/toolchain foundation; EV-136: Android Gradle/SDLActivity wrapper +
  APK packaging/staging script; EV-138 verifies the real Android arm64 native build + debug
  Gradle APK compile locally; see [`mobile.md`](mobile.md)), but no iOS build/Xcode project,
  APK install/run, or on-device validation exists; those remaining mobile items are deferred to a
  later date after substantial project work (EV-139); tier-2 lightmaps/
  shadows/post, hardware-GPU validation, and the Phase 8b runtime/scene systems do not exist. No `src/runtime/`,
  `src/physics2d/`, or `src/audio/` code exists; `src/player/` is the lightweight presentation
  player, not a Phase 8b runtime. Do not claim renderer support beyond what the local llvmpipe
  smoke and the shipped sources show.

## 3. Known defects (code)

Ordered by severity. Paths identify the affected area; line numbers are historical and may drift
after formatting.

| ID | Defect | Location | Impact | Status |
|---|---|---|---|---|
| D-01 | **Data race in mass-simulation**: workers write `result.allOk` and `result.totalActions` on a shared object with no lock/atomic. | `src/replay/src/replay.cpp:423-437` | UB under TSan; output happens to be stable because writes are commutative, but it is still undefined behavior. | **Closed** (EV-37) - per-worker partials reduced after join; TSan clean; `ReplaySim.ParallelAggregateMatchesSequentialWithUnevenDistribution`. |
| D-02 | **Signed integer overflow in damage resolution**: `totalDamage += static_cast<int32_t>(amount)` sums arbitrary effect amounts; then `hp - totalDamage`. | `src/duel/src/duel_state.cpp:421,426` (also `:344-350`) | UB; breaks determinism across optimization levels. Reachable via MCP `create_card` / `add_effect`. | **Closed** (EV-37) - `int64` accumulation + `[1, kMaxDamage]` validation; `DuelConfigLoader.RejectsSingleDamageAboveBound`, `RejectsDamageSumAboveBound`, `DuelRules.ApplyActionRejectsDamageSumAboveBound`. |
| D-03 | **`hp` truncation**: parsed as `int64 >= 1` with no upper bound, then cast to `uint32` and `int32`. | `src/duel/src/duel_config.cpp:93`, `src/duel/src/duel_state.cpp:282` | `hp > INT32_MAX` wraps negative. | **Closed** (EV-37) - `hp`/`starting_hand`/`draw_per_turn` bounded; `DuelConfigLoader.RejectsHpAboveBound`, `DuelState.CreateDuelRejectsOutOfRangeConfig`. |
| D-04 | **MCP has no resource limits**: `run_simulation` accepts unbounded `matches`/`jobs`; `create_card` accepts unbounded effects. | `src/mcp/src/tools.cpp:272-311`, `:140-215` | Denial-of-service by a connected client. | **Closed** (EV-37) - caps on `matches`, `jobs`, effects, and cost; `McpServer.RunSimulationRejectsOverLimitMatches`, `...OverLimitJobs`, `...AcceptsBoundaryJobs`, `CreateCardRejectsTooManyEffects`, `AddEffectRejectsWhenAtLimit`. |
| D-05 | **No project/replay format versioning**: JSON project files and JSONL logs carry no version field. | `src/core`, `src/replay` | Any format change silently breaks old projects/logs. | **Closed** (EV-37) - `format_version` in `project.json` and replay `match_start` (missing = 1, newer rejected); `ProjectLoader.MissingFormatVersionDefaultsToOne`, `ProjectLoader.FutureFormatVersionRejected`, `ReplaySeek.MissingFormatVersionRejectedAsPreMana`, `ReplaySeek.FutureFormatVersionRejected`. Replay is now v7 (EV-146 adds the `alternative_cost` play-action marker; EV-145 v6 adds board/zone fields and `target_id`; EV-144 v5 adds `pass` actions and stack/priority state; v4 EV-124 hex-encodes 64-bit hashes; v3 added per-tick checksums in EV-73): v6/v5/v4/v3/v2 remain readable (v6/v5/v4/v3 checksums verify; v2 has no checksums); v1 predates mana and is rejected rather than reinterpreted. |
| D-06 | **Parallel JSONL interleaving comment is wrong**: says per-match lines are contiguous; workers actually interleave lines (content still correct, `seekTo` filters by `match_id`). | `src/replay/src/replay.cpp:408-411` | Misleading invariant; a future line-contiguity assumption would break. | **Closed** (EV-37) - comment corrected to document interleaving. |
| D-07 | **`loadAndValidate` triplicated** across CLI, MCP, and agent. | `src/cli/src/main.cpp:48-65`, `src/mcp/src/tools.cpp:35-58`, `src/agent/src/agent.cpp:149-203` | Drift risk. | **Closed** (EV-37) - one `duel::loadProjectSession` used by CLI, MCP, agent, and viewport. |
| D-08 | **GUI is one 600-line `main.cpp`** mixing UI state and rendering. | `src/gui/src/main.cpp` | Will rot first if the IDE shell grows. | **Closed** (EV-42) - split into project_io/viewport/render/smoke/window; behavior unchanged, `voyabon-gui-smoke` green. |
| D-09 | **`FetchContent` pins tags but not content hashes** (no `URL_HASH`). | `CMakeLists.txt:37-78` | Supply-chain / reproducibility gap. | **Closed** (EV-50) - every dependency URL carries a SHA256 `URL_HASH`; a fresh configure verifies all four archives. |

## 4. Quality gaps (verification)

| ID | Gap | Why it matters | Status |
|---|---|---|---|
| Q-01 | No sanitizer configuration (ASan/UBSan/TSan) in the gate. | Would catch D-01 and D-02 immediately. Highest-leverage gap. | **Closed** (EV-37) - `VOYABON_SANITIZE` + `verify-sanitizers.sh`; both builds green. |
| Q-02 | No fuzzing for JSON loaders, DSL parser, or JSON-RPC framing. | These are the adversarial surfaces (especially MCP). | **Closed** (EV-47) - deterministic mutation gate `voyabon-fuzz` (fixed seed/budget, runs under sanitizers). Found and fixed the DSL invalid-UTF-8 error path; scope/limits in `fuzzing.md`. |
| Q-03 | Cross-platform determinism is untested. | The stated goal is bitwise-identical across machines; only one compiler/arch is exercised. No `-O0` vs `-O2` test, no big-endian check. | **Closed for cross-optimization + second compiler** (EV-41) - `verify-determinism.sh` compares `-O0` vs `-O2` and g++ vs clang++ when available. Cross-architecture remains Q-08. |
| Q-04 | No `.clang-format` / `.clang-tidy` / `.editorconfig`. | Style is consistent by hand but unenforced. | **Closed** (EV-52) - configs added, whole C++ tree formatted, `format-check` target green; clang-tidy is opt-in. Phase 4 files were checked manually because clang-format is not installed in the current environment. |
| Q-05 | No `install()` / packaging / third-party license aggregation. | Not distributable. | **Closed** (EV-53) - runtime install rules, CPack TGZ + SHA256, and `LICENSES/` + `THIRD_PARTY_NOTICES.md`; `verify-install.sh` green. |
| Q-06 | No full CI matrix yet (Windows, macOS, and CLI/MCP cross-OS gates only). | A red commit is possible outside the covered subset; acceptable only while the discipline holds. | **Closed for the Windows engine/MCP gate** (EV-101) - the promoted `windows-engine.yml` runs on `main` pushes and pull requests and passed 29/29 on `windows-2025-vs2026` (commit `2898a7b`). The first run exposed an `actions/checkout` SHA-256 incompatibility, worked around with a plain clone. P9.8 adds `linux-cross-os` (full-product release build, EV-119) and `cross-os-determinism` to the same workflow, green in run 49247597561 (33-check CLI/MCP) and run 49917062206 at `228a479` (35/35 identical, EV-121); EV-119 expands the manifest to 35 checks, green (35/35 identical) in run 49669949707 at `efdc8ff` (EV-120). P9.5 adds `.github/workflows/macos-arm64.yml`, green in run 49271131063 (59/59, signed `.app` + DMG), run 49669949699 (60/60, EV-120), and run 49917062141 (60/60, EV-121). EV-116/EV-117 add `.github/workflows/linux-manylinux.yml` (P9.6 manylinux packaging + distro matrix; green in run 49642468803 at `2da9ca4`, run 49650429872, run 49669949645 at `efdc8ff` with the EV-119 docs/CI link check, and run 49917062318 at `228a479` after the EV-121 EPEL mirror hardening). EV-124 defines the hosted `linux-quality.yml` workflow; its first run failed at clang-18/std::expected and a manylinux quoting bug, both fixed in EV-125, and EV-126 records it green in run 50091534283 at `3e98304`. EV-125 adds the hosted `windows-clangcl` engine cross-build job, also green in run 50091533998 (EV-126), and the Flatpak manifest was built locally in EV-125; the hosted Linux quality gates (`linux-quality.yml`) are green in run 50091534283 (EV-126), while SteamOS hardware/display and Googlebook device validation remain deferred best-effort external checks (EV-122). |
| Q-07 | README/roadmap/AIHelper duplicated status prose. | Drift; mitigated by this restructure (single source per topic). | Mitigated. |
| Q-08 | Cross-architecture / big-endian determinism is untested. | The stated goal is bitwise-identical across machines; only x86-64 is exercised. | Open - Phase 9's same-architecture cross-OS gate (Windows x64 vs Linux x86_64; macOS arm64 separately) is automated for 35 outputs (CLI, deterministic service manifest, MCP stdio/audit, GUI `--smoke`) by `tests/cross_os_determinism.cmake` + `tests/compare_cross_os_manifests.cmake` and the `linux-cross-os`/`cross-os-determinism` jobs (EV-119; hosted 35/35 identical in runs 49669949707 at `efdc8ff` and 49917062206 at `228a479`, EV-120/EV-121; the earlier 33-check CLI/MCP version was green in hosted run 49247597561 at `81c4eec`). Live service transport is excluded by decision (random tokens; no deterministic fixture) and covered by platform service suites. The MCP `jobs.maximum` is a fixed cap of 64 on every runner (EV-124), so runner-size parity is no longer required for the schema. Cross-architecture remains open; macOS arm64 is now available, so run `verify-determinism.sh` with `VOYABON_SECOND_CLI_BIN` against it when the gate is scheduled. |
| Q-09 | No automated GUI interaction test. | Editor model, persistence, and save/reload are headless-tested, but the windowed sidebar/editor/dialogs were exercised only by launch smoke and manual click-through. The first manual pass found that new cards could not be played because decks were read-only; fixed by the EV-51 deck editor. | **Closed** (EV-64/EV-74) - `voyabon-gui-interaction` draws the real panels in a backend-free ImGui context and drives pointer events against instrumented widgets through the per-card override/save workflow and the Code workspace refresh callback. Dialogs outside those paths are still covered by smoke/headless model tests. |
| Q-10 | No typed API; card/deck/simulation mutation logic is repeated across MCP handlers, CLI commands, and the GUI editor models. | Duplicate logic can drift, and every new client adds another mutation path. | **Closed** (EV-59/EV-60) - `voyabon-api` services, typed results, ETags, schema, headless tests; MCP, CLI, and GUI card/deck saves use the API. |
| Q-11 | The GUI lacked a document model, docking, role workspaces, asset pipeline, and card visual templates. | Artists/designers/coders could not work in role-specific workflows. | **Closed** (EV-60/EV-61/EV-62/EV-63/EV-64) - dockable shell, workspaces, asset pipeline/browser, card visual template model/API/editor, runtime fonts, composed previews, full per-card overrides, MCP/CLI asset/template adapters, and automated interaction coverage. |
| Q-12 | Sealed-project storage exists but is opt-in and service-only; plaintext projects remain readable by any process with filesystem access, and the unlocked sealed working tree is same-UID plaintext. | The desired "API-only object access" model is only enforceable for a sealed project while the working tree is absent (locked); same-UID access remains outside the boundary. | **Closed** (EV-88) - Phase 6 delivered the authenticated service, vault crypto, service-held key, scoped `object.*`/`vault.*`, master-key/project-KEK rotation, recovery codes and Shamir shares, key hardening, sealed-project migration, code-like views, and diff/export. Same-UID access to an unlocked service/working tree and plaintext metadata are documented limits ([`service-security.md`](service-security.md) sections 13-14), not open Phase 6 work. Card JSON stays plaintext by default. |
| Q-13 | No general 2D runtime, scene/actor editor, physics, or audio; the GUI Play workspace now renders game content through `voyabon-render2d` into an offscreen ImGui image and `voyabon-player` uses the direct-swapchain SDL_GPU view (no SDL_Renderer game view since M8.3). | Voyabon cannot render general 2D scenes or run a 2D game outside the card-specific UI. | Phase 8a activated (EV-95); M8.0 spike, M8.1 headless `voyabon-render2d` library, M8.2 Sections A-F (EV-129..EV-132: `CompositeLayout`, bitmap font/text batching, committed SPIR-V/DXBC/DXIL/MSL shaders, optional SDL_GPU backend, opt-in lavapipe smoke, `voyabon-play-scene` asset cache/card adapter/read-only Play scene builder, opt-in `voyabon-player --render2d` preview, draw-call/performance budgets for 1,000-2,000-sprite scenes, `--expect-format`/`--swapchain`/`--benchmark` GPU smoke modes, local WSL llvmpipe swapchain validation, and hosted Windows DXBC/macOS MSL smoke steps pending confirmation) and M8.3 editor integration (EV-133: GUI SDL_GPU + ImGui SDL_GPU3, GPU asset textures, render2d PlayView embedded in ImGui, direct-swapchain player), M8.4 paper tier (EV-134: materials/normal maps/forward lights/quality tiers), the first M8.5 mobile slice (EV-135: mobile profile/safe-area/touch/lifecycle/ASTC policy, player wiring, Android preset foundation), the Android Gradle/SDLActivity wrapper + APK packaging/staging script (EV-136), and the real Android arm64 native build + debug Gradle APK compile (EV-138: Temurin JDK 21, SDK 35, NDK r27c, Gradle 8.12/AGP 8.9.1; APK not installed/launched) are delivered locally. Hosted Windows/macOS confirmation, hardware-GPU validation, iOS Xcode project/build, remaining on-device M8.5 validation, and all runtime/scene systems remain; the remaining mobile on-device/iOS validation is deferred to a later date after substantial project work (EV-139); Phase 10 is complete (EV-127). |
| Q-14 | No per-tick simulation state checksum or replay divergence report. | Desync/regression diagnosis relies on checkpoints and logs; the first divergent tick is not identified automatically. | **Closed** - replay format v3 added initial/action/checkpoint/final checksums, v4 (EV-124) hex-encodes 64-bit hashes, v5 (EV-144) adds explicit `pass` actions and stack/priority state, and v6 (EV-145) adds board/zone state and `target_id`; `verifyReplayChecksums`/`compareReplays`, `voyabon replay-verify|replay-diff`, and MCP `diagnose_replay` report the first divergent tick. |
| Q-15 | AI Ops control-plane workflows and UI are missing. | The teaching surface has resources/prompts, a working LSP, five skills, and an eval harness, but sessions/tokens/audit/approvals/skills would not be surfaced in one AI Ops panel. | **Closed** (EV-76) - the AI Ops workspace adds a headless `AiOpsConsole` and panel over service/token status, approvals/diffs with stale re-review, audit tail, Agent Skills/references, and transcript evals. Token creation/revocation remains in `voyabon token`; code mode is delivered separately (Q-20). |
| Q-16 | External remote MCP `2026-07-28` (OAuth/CIMD/TLS) is not implemented. | Internet-facing MCP/auth is unavailable; local clients use stdio or loopback HTTP. | Partially closed - local modern dual-era MCP is implemented (stdio probe + `voyabon-service --mcp-http`); P5.7 external OAuth/CIMD remains deferred. |
| Q-17 | Sealed-project opt-in and project-KEK rotation exist; whole-project storage is the service working tree plus `sealed/` ciphertext. | Project files are ciphertext at rest for sealed projects and the project KEK can be rotated, but same-UID readers can access the unlocked working tree and the manifest metadata remains plaintext. | **Closed** (EV-88) - `voyabon-vault` delivers Argon2id master keys, KEK/DEK envelope encryption, XChaCha20-Poly1305 secretstream, context-bound headers, crypto-shredding, envelope persistence/passphrase unlock, one-time recovery codes and 2-of-3 Shamir shares, atomic `0600`/`0700` sealed-object I/O, master-key and project-KEK rotation, and page-level key `mlock`; the service holds the key, disables core dumps, idle-locks, and exposes admin `vault.*` plus scoped `object.*`, sealed projects, views, and diff/export. The unlocked working tree is same-UID plaintext and the manifest is plaintext by design; both are documented limits ([`service-security.md`](service-security.md) sections 13-14). |
| Q-18 | Balance reports lack confidence intervals, sample-size warnings, and sensitivity analysis. | Deterministic point estimates can overstate confidence; small runs may mislead. | **Closed** (EV-78) - integer Wilson 95% intervals per player, `low_sample_size` warnings below 400 matches, and `voyabon sensitivity`/`api::Client::sensitivity` leave-one-card-out variants. Sensitivity is a deterministic paired experiment, not causal proof. |
| Q-19 | Asset/template ID robustness is incomplete: no duplicate-ID detection, move/rename reference tests, or project-wide ID index. | Copy/move mistakes can break references, the classic Unity/Godot failure mode. | **Closed** (EV-78) - `api::Client::projectIndex`/`voyabon index` scan cards/decks/assets/templates, report duplicate ids and unresolved card/asset/template/deck/duel references, and tolerate malformed files; tests cover card/deck/template/asset-sidecar renames and duplicate ids. |
| Q-20 | Code mode is a QuickJS-ng prototype, not a sandbox; there is no hardened WASM/Deno runtime, and the legacy stdio MCP server does not expose `execute`. | A language-runtime escape would be a real vulnerability; the current boundary is the exposed host function list plus service scopes/approvals/audit, not process isolation. | Accepted for P5.6 (EV-77): no ambient FS/network/process/std/os/timers, per-call scopes/audit, caps, queue-mode writes previewed/enqueued. QuickJS-in-WASM/Wasmtime or a Deno subprocess remains the hardening path. Code-mode MCP tools are service-only, so the stdio eval catalog has no code-mode task; `voyabon-service-code`/`voyabon-mcp-http` cover it until a recorded transcript exists. |
| Q-21 | Cross-platform builds are complete at the build/package/proxy level; SteamOS hardware/display and actual Googlebook OS Terminal VM/device validation are deferred best-effort external checks. | The project builds/packages Windows, macOS, WSL Linux, and manylinux Linux artifacts (locally and hosted), and its SteamRT4 container and Googlebook Debian 12 proxy gates are green, but SteamOS runtime/display and actual Googlebook OS Terminal VM/device behavior are unverified; ChromeOS/Crostini was dropped in EV-118. | **Closed for Phase 9 exit (EV-122)** (Phase 9, EV-97/EV-98/EV-99/EV-100/EV-101/EV-102/EV-103/EV-104/EV-109/EV-110/EV-116/EV-117/EV-119/EV-120/EV-121/EV-122): `voyabon-platform` exists with tested POSIX and Windows file/lock/random/process/argv/spawn/socket/directory primitives; vault storage and the service file stores/locks use it; CMake presets, the pinned libsodium MSVC archive, portable CMake gates, engine-only component options, and a portable Wilson interval exist. The native MSVC 14.52 + Ninja engine/MCP subset and the promoted hosted `windows-2025` engine/MCP workflow both pass 29/29 tests, the fixed-seed MCP output matches Linux x86_64, and the clang-cl 20 + xwin cross-build is green. P9.2 adds the Windows vault and the full service transport (AF_UNIX/TCP, MCP HTTP, owner-only ACLs, audit appender, reparse containment): `windows-vault-msvc-release` passes 30/30 and `windows-service-msvc-release` passes 44/44 natively, and both hosted jobs are green. P9.3 adds the full Windows CLI/GUI build (GUI-subsystem SDL_main, shared DPI/long-path/UTF-8 manifest, release PDBs, ZIP+NSIS package gate): `windows-msvc-release` passes 54/54 natively (four POSIX-only CLI shell gates skipped) and 55/55 in hosted run 49247597561 at `81c4eec`; the hosted `windows-full` job was first green in run 49165253187 at `f5d968b` (EV-105). P9.4 adds a pinned SteamRT4 SDK container gate (`verify-steamrt4.sh`, `linux-steamrt4.yml`); it is green in hosted run 49176511654 (58/58) with SDL Wayland/X11/Vulkan asserted, with 60/60 + install smoke in runs 49669949774/49917062527, while SteamOS Deck/Machine verification is deferred (EV-122). P9.5 adds the hosted `macos-26` arm64 gate: 59/59 tests, `Voyabon.app` + CLI, ad-hoc signed TGZ + DragNDrop DMG, green in run 49271131063 at `f8daf1d` (EV-110); notarization remains a follow-up. P9.8 adds the cross-OS manifest gate: `tests/cross_os_determinism.cmake` was green at 33 CLI/MCP outputs in hosted run 49247597561 at `81c4eec`; EV-119 expands it to 35 checks (adds deterministic `service manifest` + `voyabon-gui --smoke`, with GUI built in `linux-cross-os` via console SDL), decides the service/GUI scope (live service transport excluded, no deterministic fixture) and defers Windows ASan (static `/MT` vs MSVC dynamic CRT), adds the SteamRT4 install smoke, and adds the docs/CI link check (`cmake/verify-docs-links.cmake`). EV-120 records the hosted confirmation: run 49669949707 at `efdc8ff` (all six cross-platform jobs green; 35/35 identical manifest; Windows full 55/55 + 35-check manifest + ZIP package gate, NSIS skipped because `makensis` was not found on PATH), SteamRT4 run 49669949774 (60/60 + install smoke), macOS run 49669949699 (60/60), and manylinux run 49669949645 (60/60 + docs/CI link check + five distro smokes). EV-121 fixes the NSIS PATH issue (`4e5f19b`), retries transient Windows read sharing errors during atomic replace (`2ebdfae`), and hardens the manylinux EPEL mirror with dnf retries (`228a479`); hosted re-verification is green at `4e5f19b` (cross-platform 49911023222: Windows full 55/55 + ZIP+NSIS package gate, 35/35 identical; macOS 49911022789; SteamRT4 49911022696) and at `228a479` (cross-platform 49917062206: 35/35 identical, Windows full 55/55 + ZIP+NSIS; macOS 49917062141; SteamRT4 49917062527; manylinux 49917062318: 60/60 + docs/CI link check + five distro smokes). P9.6 adds pinned manylinux_2_28 distro packaging: `verify-manylinux.sh` builds/tests in the derived container (60/60 ctest, glibc 2.28 baseline, static libstdc++/libgcc) and produces TGZ/DEB/RPM/AppImage with SHA256 sidecars plus a Flatpak manifest; the Ubuntu 24.04/Debian 12/Fedora 43/Arch/Googlebook-Terminal-Debian-12 userland container matrix is green locally and hosted in `linux-manylinux.yml` runs 49642468803 at `2da9ca4`, 49650429872 at `5bfb2d2`, 49669949645 at `efdc8ff`, and 49917062318 at `228a479` (EV-116/EV-117/EV-118/EV-120/EV-121; the Debian 12 proxy job was renamed `googlebook` and passed). P9.7 Googlebook OS Terminal install/test documentation and the native-Android-APK decision are recorded in EV-118 (`documents/googlebook.md`, `packaging/linux/googlebook-verify.sh`; ChromeOS/Crostini dropped); actual Googlebook OS Terminal VM/device validation is deferred (EV-122). Phase 9 is complete (EV-122): the P9.4 hardware/display check and Googlebook OS Terminal VM/device validation remain best-effort external work and are not claimed verified; the hosted Linux quality gates (`linux-quality.yml`: sanitizers, determinism, install/package, docs/CI link check) are green in run 50091534283 (EV-126). |
| Q-22 | Platform-specific limits: Windows AF_UNIX paths are short and core-dump suppression is best-effort, macOS notarization is pending, SteamOS is immutable, and the Googlebook OS Terminal Linux VM has variable GPU acceleration. | A naive port would overstate security or break distribution. | Phase 9 records these limits in [`platforms.md`](platforms.md) and [`service-security.md`](service-security.md); do not claim parity beyond the recorded status. P9.0 provides the platform boundary; P9.2 adds protected owner-only DACLs (files, directories, lock files, sockets), the AF_UNIX/TCP service and MCP HTTP transport, case-insensitive reparse-safe containment, `LockFileEx`/`MoveFileEx`, and WER no-UI best-effort hardening, with the service-backed suites green on Windows (EV-102/EV-103). Windows core dumps remain system policy (`dump_policy_best_effort`). P9.5 implements the macOS `SO_NOSIGPIPE`/`sun_len`/`_NSGetExecutablePath` fixes and the ad-hoc signed app/DMG package smoke; macOS notarization remains a follow-up. P9.4's pinned SteamRT4 SDK build gate is green natively and hosted, while SteamOS Deck/Machine and display/gamescope/Vulkan verification are deferred best-effort external validation (EV-122; not claimed verified). EV-118 dropped ChromeOS/Crostini as a target and documented Googlebook OS Terminal limits ([`googlebook.md`](googlebook.md)); actual Googlebook OS VM/device validation is deferred (EV-122; not claimed verified). EV-119 documents that Windows ASan is intentionally not in Phase 9 (MSVC ASan requires dynamic CRT vs static `/MT` release line/libsodium). |
| Q-23 | No player/build-deploy path: AI can design, make, test, and compile project content, but the GUI Play view is editor-only and no packaged runnable game exists. | The 1.0 definition requires AI to design, make, test, build, and deploy; without a player/export path the loop stops before deploy. | **Partially closed (EV-123, Phase 10 P10.1):** `voyabon-player` (headless smoke + minimal SDL3 play view), `voyabon-gui --play`, and `voyabon build`/`Client::buildPackage()` produce deterministic `build/<project>/` packages with `build-manifest.json`; tests cover missing asset/duel errors, package smoke, and fixed-seed checksum equality with CLI simulation, and platform package smokes include the player package. **EV-125 adds P10.2 `voyabon init` scaffolding and P10.3's recorded real-agent design -> deploy acceptance run** (`evals/design-to-deploy.json` + transcript, `voyabon-acceptance-eval` gate); **EV-127 closes Q-23** with the annotated `v1.0.0` release tag, release notes/quick start/screenshot/root release docs (P10.4), and full local Linux verification plus install/player smoke, cross-OS manifest, and docs/CI link check (P10.5). |

## 5. Release history and remaining open items

Phase 1 (hardening) is complete (EV-37): Q-01 and D-01..D-07 are closed with regression tests, and
the normal + sanitizer gates are green. See [`AIWorkflow.md`](AIWorkflow.md) EV-36/EV-37 for the
decisions and bounds.

Phase 2 (engine depth) is complete: the mana economy landed in EV-38 (cost gates playability,
per-turn ramp with a cap, replay format v2), the effect system landed in EV-40 (damage/heal/draw
with self/enemy targets, shared resolver, Mend/Insight/Siphon, control deck), and the core-vs-duel
ownership decision landed in EV-43 (the duel layer is the engine; `core` is a deterministic
library). Card/board entities, targeting, and zones were later delivered in EV-145 (engine-design
§5.4d).

Phase 1 follow-up Q-03 landed in EV-41: `verify-determinism.sh` proves `-O0` vs `-O2` byte
identity and supports a second compiler/external binary. D-08 landed in EV-42 (GUI split).

Phase 3 is complete: EV-44 exports JSON Schema for project files, EV-45 adds the MCP
compile/check/schema tools, EV-46 records the TypeScript SDK conformance run plus the trust
boundary and 1 MiB transport cap, and EV-47 closes Q-02 with the deterministic fuzz gate. See
[`fuzzing.md`](fuzzing.md) for the gate's scope and limits.

Phase 4a added the CardView widget (EV-48). Phase 4 is complete (EV-49/EV-51): project sidebar,
structured card editor, new-card flow, deck editor, atomic JSON save/reload, bounded undo/redo, and
post-save diagnostics. The first manual pass found the deck-membership gap; EV-51 added deck editing
so a new card can be added to a deck and played, and the manual pass completed on 2026-12-06. Q-09
was later closed by EV-64's headless ImGui pointer-interaction gate.

Post-v1.0 direction is recorded in EV-55/EV-56/EV-57: the card-game engine remains primary; the
typed API, multi-workspace editor, asset/card-visual pipeline, permissions/AI Ops, secure object
store, and async collaboration are planned in `roadmap.md`. P5.1 delivered the service/token/audit
foundation; P5.2 added the approval queue and structured diffs; P5.3 added local dual-era MCP; P5.4
added the Code workspace and `voyabon lsp`; P5.5 added Agent Skills, evals, and the AI Ops control
plane. The general 2D engine is deferred, not cancelled.

Phase 3 foundation (EV-61) adds the headless asset pipeline: deterministic image/font import into
`assets/` with authoritative `.meta.json` sidecars, FNV content hashes, tags/license/source,
image probing via pinned stb, cached nearest-neighbor PNG thumbnails under `assets/.cache/`, ETag
metadata updates, reimport, card/template reference guards, JSON Schema, CLI commands, and optional
card `visual.template`/`visual.art` ids. EV-62 adds the Art workspace asset browser/inspector over a
headless `AssetBrowser` model: filter, import, thumbnail/art preview with an SDL texture cache,
metadata editing, reimport, reference-guarded delete, and missing-asset/template diagnostics. EV-63
adds the card visual template model/API, template documents/editor, card visual bindings, runtime
font loading, nine-slice, composed editor/duel-hand previews, and text-overflow diagnostics. EV-64
completes Phase 3 with the full per-card override editor/validation, asset/template MCP tools, CLI
template commands, and the headless ImGui interaction gate. Asset binaries are stored in Git
unchanged; LFS or a content-addressed store remains a future decision.

Post-v1.0 Phase 4 is complete (EV-65/EV-66): `voyabon-balance` deck analysis, deterministic balance
reports/deltas, the Design workspace deck builder and background balance dashboard, the seat-balanced
matchup matrix, the replay viewer with two-run comparison, `voyabon balance`/`voyabon matchup`, and
headless/API/CLI coverage. Reports are derived artifacts under Git-ignored `reports/`; matrix runs are
sequential per deck pair with deterministic jobs inside each pair and have no cancellation.

Post-v1.0 Phase 5 P5.1/P5.2/P5.3/P5.4/P5.5 is implemented: `voyabon-service` with UDS/loopback TCP
JSON-RPC, per-project tokens and `read`/`write`/`simulate`/`admin` scopes, role presets,
deterministic audit, path policy, caps, and the persistent approval queue. P5.3 adds the
opt-in modern MCP `2026-07-28` loopback HTTP surface with Bearer→scope/approval mapping,
teaching resources/prompts, and Q-14 replay checksums/divergence. P5.4 adds the Code
workspace (external-editor launch, project tree, DSL diagnostics, schema/API explorer,
deterministic simulation controls, activity log, clipboard gate shortcuts) and
`voyabon lsp` over stdio (compiler-backed diagnostics, hover, completion). P5.5 adds the
Agent Skills/eval harness and the AI Ops control plane (token scopes, approvals/diffs,
audit, skills, evals). The service is
a policy/audit boundary, not an OS sandbox; see [`service-security.md`](service-security.md).
Queued-agent writes are previewed, persisted, and decided exactly once by an admin; stale
previews require re-review. Code mode is delivered (P5.6); external remote MCP remains deferred;
Phase 6 is complete (EV-88) and Phase 7 is complete (EV-89/EV-90/EV-91/EV-92/EV-94).

Post-Phase 5 quality items are complete (EV-78): balance reports expose per-player Wilson 95%
win-rate intervals and a `low_sample_size` warning below 400 matches; `voyabon sensitivity` runs
one leave-one-card-out variant per (card, deck) pair with integer-only deltas; and `voyabon index`
scans the whole project for duplicate ids, unresolved card/asset/template/deck/duel references,
and malformed files while remaining tolerant of invalid projects.

Phase 6 is complete (EV-79/EV-80/EV-82/EV-83/EV-84/EV-85/EV-86/EV-87/EV-88). The `voyabon-vault`
static library (pinned
libsodium 1.0.22 via an autotools `ExternalProject`) implements Argon2id passphrase master keys with
derived key IDs, project-KEK wrap/unwrap bound to project context, per-object DEKs,
XChaCha20-Poly1305 secretstream in 64 KiB chunks, versioned object headers bound to
project/path/version/key ID/stream/size, and move-only zeroized keys with crypto-shredding. EV-80
adds canonical key-envelope JSON (salt/KDF params, master key id, wrapped project KEK),
`createKeyEnvelope`/`unlockProjectKey`, private atomic file writes (`mkstemp` 0600, fsync, rename;
missing directories 0700), and `writeSealedObject`/`readSealedObject` with bounded reads and
file-context errors. EV-82 adds the service-held `VaultKeyHolder` and admin `vault.*` lifecycle plus
scoped `object.list|read|write|delete`; EV-83 adds bounded sealed-history, read-by-etag,
text/JSON diff, delete-shredding, forced re-key cleanup, and `vault.rotate` (rewrap the project KEK
under a new passphrase); EV-84 adds one-time project-bound recovery codes (create/recover/re-mint);
EV-85 adds page-level key `mlock`, core-dump suppression, and idle auto-lock; EV-86 adds sealed
projects; EV-87 adds project-KEK rotation, the code-like object/project view, and CLI diff/export;
EV-88 adds 2-of-3 Shamir recovery shares (`vault.create` `recoveryMode:"shares"`,
`vault.recoveryShamir`, share-based `vault.recover`, rotation preservation), isolated-service
deployment guidance, and the metadata-leakage policy. The 22 `voyabon-vault`, 20
`voyabon-vault-service`, and 9 `voyabon-project-seal` tests cover the
crypto boundary, persistence, recovery codes and Shamir shares/checksum/project binding, history/diff,
master-key and project-KEK rotation (including journal recovery), key locking, scope gating, audit
redaction, object/project view diagnostics, sealed-project migration/reseal/tamper/idle cleanup, and
unseal. The deterministic fuzz gate adds envelope-parser (with recovery), recovery-code,
recovery-share, sealed-object, and sealed-project manifest mutation targets.

Phase 7 is complete (EV-90/EV-91/EV-92/EV-94). 7.1 adds a deterministic three-way JSON merge
(`mergeJsonDocuments`), a read-only `project.mergePreview` service method with JSON Pointer
conflicts, and local/service `voyabon merge` adapters; applying a merged document still goes
through the typed API with `expectedEtag`. 7.2 adds persistent advisory asset reservations
(`asset.lock|unlock|lockStatus`) under `.voyabon/asset-locks.json` (0600, flock-guarded,
stale-owner takeover, admin force-unlock), enforced before queued previews and again at dispatch;
lock operations themselves are not queued. 7.3 adds an audit-backed, content-free document history
view: change metadata (actor/role, action, document or asset, etag chain, approval link) is written
to the existing append-only audit log, `project.history` returns a bounded newest-first timeline,
and `voyabon history` exposes local and service modes. It works for sealed projects and while the
vault is locked because it never stores or returns document content. 7.4 adds durable role
handoffs (`handoff.create|list|get|accept|decline|complete|cancel`) under
`.voyabon/handoffs.json` (0600, flock-guarded, 4096-entry cap): a card/deck/template/asset is
targeted at a role, accepted by a matching-role token, and completed or closed with admin force;
handoffs are advisory and never lock assets, grant scopes, or bypass approvals. Events are linked
into `project.history` with `handoff_id`. It works sealed/locked. EV-94 closes Phase 7 with the
Git-plus-API review guide in [`collaboration.md`](collaboration.md), covering ETag write
discipline, merge previews and applying clean results, asset reservations, history/diffs,
approvals, role handoffs, sealed-project review, and the advisory limits.

Remaining, in order:

1. **Phase 9** - cross-platform builds and distribution (EV-97): P9.0 delivered (EV-98), P9.1
   complete (EV-101: native + hosted engine/MCP gate), P9.2 complete (EV-102/EV-103:
   Windows vault and service), P9.3 complete (EV-104/EV-105: full Windows CLI/GUI build, 54/54
   native and 55/55 hosted tests, PDBs, ZIP+NSIS; hosted full job green), and P9.5 complete
   (EV-110: macOS 26 arm64, 59/59 tests, ad-hoc signed `Voyabon.app` + TGZ/DMG, run 49271131063).
   P9.4's pinned SteamRT4 SDK container gate is green in hosted run 49176511654 (58/58, SDL
   Wayland/X11/Vulkan asserted) and in runs 49669949774/49917062527 (60/60 + install smoke);
   Deck/Machine runtime/display verification is deferred (EV-122). P9.6 Linux packaging is
   complete (EV-116/EV-117: manylinux_2_28 build/ctest 60/60, glibc 2.28 baseline,
   TGZ/DEB/RPM/AppImage, Flatpak manifest, five-container distro matrix, hosted runs 49642468803
   at `2da9ca4` and 49650429872 at `5bfb2d2`). P9.7 is complete for Phase 9 exit (EV-118/EV-122) for
   Googlebook OS through its Terminal app Debian Linux VM (ChromeOS/Crostini dropped); actual
   Terminal VM/device validation is deferred. P9.8's
   in-repo verification and decisions are implemented in EV-119 (35-check cross-OS manifest adding
   deterministic service manifest + GUI smoke, service/GUI scope decision, Windows ASan deferral,
   SteamRT4 install smoke, docs/CI link check); hosted confirmation is green in EV-120 (run
   49669949707 at `efdc8ff` 35/35 identical, SteamRT4 run 49669949774, macOS run 49669949699,
   manylinux run 49669949645) and re-verified in EV-121 at `228a479` (runs 49917062206/49917062141/
   49917062527/49917062318 after the Windows read-retry, NSIS PATH, and EPEL mirror fixes). Phase 9
   is complete (EV-122) with SteamOS hardware/display and actual Googlebook OS Terminal VM/device
   validation deferred as best-effort external checks; additional platform targets remain future
   while the recorded hosted workflows (`linux-quality.yml`, `windows-clangcl`, etc.) are defined
   and green as recorded, with hosted `windows-clangcl` added in EV-125 and the Flatpak manifest
   built locally in EV-125. Target matrix and recipes are in [`platforms.md`](platforms.md).
2. **Phase 10** - 1.0 completion and release (EV-111): complete (EV-127). P10.1 delivered (EV-123):
   lightweight `voyabon-player`, `voyabon-gui --play`, deterministic `build/<project>/` packaging,
   and package smoke coverage; the MCP `jobs.maximum` host-dependence was fixed to the constant cap
   64 in EV-124. P10.2/P10.3 delivered (EV-125): `voyabon init` scaffolding and a recorded real-agent
   design -> deploy acceptance run. P10.4/P10.5 delivered (EV-127): annotated `v1.0.0` release tag,
   release notes, clean-checkout quick start, real Play screenshot, root release docs, and full
   local 1.0 verification; Q-23 is closed. The viewport (M8.2/M8.3/M8.4) is 1.1, not 1.0.
3. **Phase 8a M8.2/M8.3/M8.4/M8.5** - the 1.1 viewport: pixel renderer, editor SDL_GPU migration,
   Play viewport, paper tier, mobile path, hardware-GPU validation. M8.2 Sections A-F are delivered
   (EV-129..EV-132), M8.3 editor integration is delivered locally (EV-133: SDL_GPU/ImGui SDL_GPU3
   GUI, GPU asset textures, offscreen render2d PlayView, direct-swapchain player), M8.4 paper
   tier is delivered locally (EV-134: masked/unlit/lit/translucent materials, optional normal maps,
   Point/Global forward lights capped at 0/4/8 by Low/Medium/High tiers, paper shaders/smoke/tests;
   tier-2 lightmaps/shadows/post remain future), the first M8.5 mobile slice is delivered locally
   (EV-135: SDL-free mobile profile/safe-area/touch/lifecycle/ASTC policy, platform mobile
   identity, player wiring, Android NDK preset/toolchain foundation, 8 mobile + 1 platform tests;
   `documents/mobile.md`), the Android Gradle/SDLActivity wrapper + APK packaging/staging
   script is delivered locally (EV-136: `packaging/android/`, `VoyabonActivity` asset extraction,
   `build-apk.sh`, `voyabon-android-packaging` staging gate), and the real Android arm64 native
   build + debug Gradle APK compile are verified locally (EV-138: Temurin JDK 21, SDK 35, NDK
   r27c, Gradle 8.12/AGP 8.9.1; APK not installed/launched); the iOS Xcode project/build, APK
   install/launch, and on-device profiling/60 FPS validation are deferred to a later date after
   substantial project work by user decision EV-139 (2026-12-21; not claimed); local
   validation is on WSL llvmpipe SPIR-V, while hosted Windows/macOS build confirmation and
   hardware-GPU validation remain pending. Phase 10 is complete (EV-127); remaining M8.5 on-device
   validation is deferred (EV-139), and every Phase 8b runtime/scene system follows later.
4. **Phase 11** - documentation, onboarding, and project presentation: queued after Phase 10 and
   Phase 8a M8.3/M8.4 with a presentable GUI/viewport (EV-93); the README rewrite uses real
   renderer-era screenshots, a Godot-style quick start/visual layer, and Unreal-style
   source-build/platform/branch/licensing detail, with contribution/security/support docs.
   EV-142 prioritizes AUD-P2-04 canonical status/count consolidation alongside this rewrite.
5. **Phase 12** - playable card-game depth: complete (activated by EV-142, AUD-P3-01; P12.1
   delivered EV-143; P12.2 delivered EV-144; P12.3 delivered EV-145; P12.4 delivered EV-146).
   Activated G-02/G-03/G-04 incrementally:
   make the CardForge showcase terminate and be playable (done in EV-143: the default showcase
   match ends by elimination at tick 16 with rebalanced decks and check/simulate regression gates),
   document/enforce the effect queue/ordering contract, add priority/stack/timing and
   triggered/continuous effects (done in EV-144: `engine-design.md` §5.4c contract, priority/
   stack, instant timing, deterministic triggered/continuous effects, replay v5), then board
   entities/targeting/zones (done in EV-145: `engine-design.md` §5.4d entities, explicit target
   ids, graveyard/exile/discard/sideboard zones, deck sideboards, replay v6, balance formats
   v2/v4), then expressive cards (done in EV-146: `engine-design.md` §5.4e conditions,
   alternative costs, keywords/abilities, showcase cards, replay v7); online multiplayer, meta formats, and other
   gap-register items stay unscheduled. EV-142 also freezes platform breadth and orders Phase 11/
   Phase 12 ahead of further platform/tooling expansion.

**P12.3 follow-ups and checks to continue (2026-12-23; `Fuzz.ReplayLogs` corpus note updated by EV-146):** EV-145 was implemented and
`./verify.sh` (now 70/70 ctest; 757 GoogleTest cases after EV-146), `./verify-determinism.sh`, and
`./verify-install.sh` were green before the final review-response edits (discard default text,
CardView entity line, GUI sideboard controls/analysis text, action-log summary formatting, editor
destroy/exile guard, play-scene accents, and two new composer/editor tests); re-run the full gates
in the next session after any follow-up. Findings recorded for the next session:

- **Code review (no blocking findings):**
  - Medium: match stalemate/over checks (`bothPlayersEmpty` in `duel_state.cpp` and duplicates in
    GUI viewport/player/play-scene) ignore board entities and board `turn_start` triggers; an
    empty-hand/deck board with a `turn_start` entity can end prematurely as `stalemate`. Add a
    duel-owned pending-trigger/match-outcome helper, use it in all adapters, and add an engine +
    Play-scene test.
  - Low: `BoardEntity::fromJSON` accepts `instance_id == 0` and duplicate IDs across boards; reject
    them and add malformed-state loader tests.
  - Low: self-discard policy scoring counts the card being played (uses pre-play hand size); score
    against the post-play hand count and add a policy test.
  - Low: `destroy`/`exile` have no cumulative/count bound in `parseCardEffects` (loader does not
    enforce the 64-effect cap); enforce the effect cap or count bounds and add a negative test.
  - Low: `BalanceDelta`/`compareBalance` omit the new entity/zone metrics; extend deltas or
    document them as excluded and add a delta test.
  - Low: HTTP MCP approval previews skip whole-card duel validation that stdio MCP performs
    (`create_card`/`add_effect` with duel config); align preview/forwarding validation and add an
    HTTP approval-queue test for mixed entity targets.
- **Renderer/UI review (fixed in working tree, verify in new session):** discard default target
  text in composer/CardView/editor, CardView entity kind/health line, action-log entity/zone
  summaries, GUI sideboard display/controls and analysis totals, play-scene fallback accents for
  destroy/exile/discard, and `CardEditor::setEffectAmount` guard for destroy/exile; added composer
  and editor tests.
- **Known limitation:** GUI Play and `voyabon-player` still auto-pick the first legal entity target
  when multiple targets exist and render board counts rather than selectable entity cards (explicit
  target ids work through the rules API/replay/policy; a picker/entity rendering is deferred with
  G-05 runtime UI).
- **Data-format review (no blocking findings):**
  - Medium: v5 interaction-model logs are no longer tested as readable (the old v5 pass/stack log
    now asserts v6), and v5 checkpoint/stack-target rejection plus malformed v6 `target_id`
    bounds/non-play rejection are untested; add those replay compatibility tests.
  - Low (addressed in EV-146): `Fuzz.ReplayLogs` now seeds an entity/sideboard/entity-target
    project carrying condition, keyword, and `alternative_cost` vocabulary so replay fuzzing
    exercises v6 board/zone/`target_id` and v7 expressive play-action markers.
  - Low: GUI replay viewer casts `target_id` without core uint32/type range checks (display-only
    asymmetry); validate consistently.
  - Low: balance backward-read tests cover only a relabeled v3 report; add minimal v1/v2 fixtures
    (missing v2/v3/v4 fields, recomputed derived stats, defaulted new totals).
  - Residual notes: no frozen historical v2-v5 replay fixtures exist (chronology is relabeled);
    older builds silently drop `sideboard` (only `kind`/`health` ignore is documented);
    `DeckAnalysis` v2 has no in-tree deserializer.
- **Still pending:** add headless action-log summary and optional Play-scene/player multi-target
  tests; both review subagents have now reported (findings above).

**P12.4 known limitations (2026-12-23):** GUI Play and `voyabon-player` click handlers auto-pick
the first legal `PlayCard` action (mana mode before alternative-cost mode) and the first legal
entity target; interactive payment/target pickers remain deferred with G-05. The GUI editor
displays/removes alternative costs and structured condition/keyword records and can add a default
life-2 alternative cost, while full condition/keyword/alternative-cost authoring stays JSON/DSL-first
(like trigger/continuous). DSL compilation checks grammar and generic token bounds; duel-layer
constraints (cumulative damage/HP bounds, keyword kind/duplicates, single entity target scope,
entity kind/health) remain enforced by the loader, `voyabon check`, and the typed API.

Open quality items, not phase gates: **Q-08** cross-architecture/big-endian determinism is now
testable with the macOS arm64 gate and `VOYABON_SECOND_CLI_BIN` when a second architecture is
available; **Q-20** code-mode hardening (WASM/Wasmtime or Deno) applies only if the threat model
requires process isolation.

Unplanned, non-defect gaps (multiplayer/cross-play, runtime game UI, save/meta progression,
localization, meta formats, plugin/store ecosystem, and consented datasets) are recorded in
[`gap-register.md`](gap-register.md). They are **not scheduled** and do not change the order above.
The card-depth gaps G-02/G-03/G-04 were delivered in the bounded Phase 12 (G-02 EV-144, G-03
EV-145, G-04 EV-146); no other gap work starts without a user decision, an EV entry, and a
roadmap phase.

The pre-audit defect tracker has no open P0/P1 entries, D-09/Q-04/Q-05 are closed, and the v1.0
milestone phases are complete; the 2026-12-15 judge audit (section 6) records new open findings and
TODO gates. The engine milestone is labeled v1.0.0 and the development-environment/toolchain 1.0
release is tagged `v1.0.0` (Phase 10 complete, EV-127; framing confirmed EV-142; P10.4 release
hygiene and P10.5 local verification delivered in EV-127);
post-v1.0 Phases 1-4 and Phase 5 P5.1-P5.6 are complete; Phase 6 and
Phase 7 (asynchronous collaboration, including the Git-plus-API review guide) are complete.
Phase 8a is activated (EV-95) with M8.0/M8.1, M8.2 Sections A-F (EV-129..EV-132), M8.3 editor
integration (EV-133), M8.4 paper tier (EV-134), the first M8.5 mobile slice (EV-135), and the
real Android arm64 native build + debug Gradle APK compile (EV-138; APK not installed/launched)
delivered locally (hosted DXBC/MSL confirmation and hardware-GPU validation pending), with
remaining M8.5 iOS/on-device validation deferred to a later date after substantial project work
(EV-139, 2026-12-21; not claimed).
Phase 9 cross-platform builds and distribution is complete
(EV-122: P9.0-P9.3 and P9.5-P9.8 delivered; SteamOS hardware/display and actual Googlebook OS
Terminal VM/device validation deferred best-effort external checks, not claimed verified).
Phase 10 (1.0 completion and release, EV-111) is complete (EV-127: P10.1 EV-123;
P10.2/P10.3 EV-125; P10.4/P10.5 EV-127); Phase 8a M8.2 (EV-129..EV-132), M8.3 editor integration
(EV-133), M8.4 paper tier (EV-134), the first M8.5 mobile slice (EV-135), and the real Android
arm64 native build + debug Gradle APK compile (EV-138; APK not installed/launched) are delivered
locally; remaining M8.5 iOS/on-device validation is deferred to a later date after substantial
project work (EV-139) and is not the next item; Phase 11 documentation/onboarding is
queued (EV-93); Phase 12 playable card-game depth is complete (EV-142; P12.1 delivered EV-143;
P12.2 interaction model delivered EV-144; P12.3 delivered EV-145; P12.4 delivered EV-146).
Q-12/Q-14/
Q-15/Q-17/Q-18/Q-19 are closed; Q-16 is partially addressed (local modern MCP
exists; external OAuth is deferred). Q-21 is closed for Phase 9 exit with SteamOS/Googlebook
hardware validation deferred; Q-22's limits are documented with the same two deferred checks.
Q-13/Q-20 record the remaining open work; Q-23 is closed by EV-127.

---

## 6. Judge audit findings and TODO backlog (2026-12-15, EV-112)

**Source and status:** independent judge audit of the documentation, source, local test gate, and
targeted reproductions at the repository state `0b7f590` plus the EV-112 audit documentation. This
section is an **open TODO backlog**, not a roadmap phase; EV-112 only recorded the findings and the
ordering rule below. No fixes are included in that documentation change. The audit ran the local
`ctest --test-dir build --output-on-failure` gate (59/59 passed in 77.9 s); it did **not** rerun
`verify-sanitizers.sh`, `verify-determinism.sh`, `verify-install.sh`, or hosted CI, so those remain
recorded claims until re-verified.

### 6.1 Ordering rule (user decision, EV-112; Phase 9 closure updated by EV-122)

1. **Phase 9 is complete (EV-122).** P9.4 hardware/display verification and P9.7 actual Googlebook
   OS Terminal VM/device validation are deferred as best-effort external checks, not exit gates;
   do not reorder or reopen Phase 9 workstreams or add new platform scope because of this backlog.
   Phase 10 is complete (EV-127: P10.1 EV-123; P10.2/P10.3 EV-125; P10.4/P10.5 EV-127); M8.2
   Sections A-F are delivered (EV-129..EV-132; hosted DXBC/MSL confirmation and hardware-GPU
   validation pending), M8.3 editor integration (EV-133), M8.4 paper tier (EV-134), and the first
   M8.5 mobile slice (EV-135) are delivered locally, and the real Android arm64 native build +
   debug Gradle APK compile are verified locally (EV-138; APK not installed/launched); remaining
   M8.5 iOS/on-device validation is deferred to a later date after substantial project work
   (EV-139).
2. **P0 - Phase 9 output-quality gates (cleared).** EV-113 cleared AUD-P0-01..04, EV-114 cleared
   AUD-P0-05..08, and EV-115 cleared AUD-P0-09 before Phase 9 exit sign-off (EV-122). Keep them
   cleared; do not use P0 to expand Phase 9 scope.
3. **P1 - Post-Phase-9 hardening before the Phase 10 1.0 release.** All AUD-P1-01..10 items
   completed locally in EV-124, including the hosted `linux-quality.yml` workflow definition; the
   first hosted run exposed clang-18/std::expected and manylinux quoting bugs fixed in EV-125;
   EV-126 records hosted green in run 50091534283. No waiver is needed; P2 follows item 4.
4. **P2 - Architecture, maintainability, test, and documentation cleanup.** Phase 10 is complete;
   AUD-P2-04 is prioritized alongside the queued Phase 11 onboarding rewrite (EV-142); AUD-P2-03
   stays open and non-blocking.
5. **P3 - Product/strategy decisions (decided EV-142).** AUD-P3-01 invests in a bounded Phase 12
   playable card-depth phase (G-02/G-03/G-04), AUD-P3-02 confirms the tagged v1.0.0
   development-environment/toolchain release gates as-is (no waiver), and AUD-P3-03 prioritizes
   AUD-P2-04/Phase 11/product work while freezing platform breadth.

This backlog does not authorize any item in [`gap-register.md`](gap-register.md) and does not
change the EV-111 phase order. The EV-142 P3 decisions are separate user decisions and activate
only G-02/G-03/G-04 under Phase 12.

### 6.2 Audit evidence snapshot

- `ctest --test-dir build --output-on-failure`: **59/59 passed** (2026-12-15, local Linux).
- `voyabon service call ... --method project.validate` printed `"valid": true` alongside
  validation errors after a forced card delete; `voyabon validate` on the same project printed
  `"valid": false` and exited 1.
- Deleting a card whose ID was `"../pwn"` or `"../../pwn2"` removed `project/pwn.json` or a file
  in the project's parent directory respectively, leaving `cards/evil.json` behind.
- `voyabon replay-verify` on a log with a non-numeric `match_index` aborted with `SIGABRT`
  (`rc=134`, uncaught `nlohmann::json::type_error`); `voyabon eval list` on a suite with a
  non-integer `format_version` aborted the same way.
- `voyabon simulate`/`balance`/`sensitivity` with `--jobs 1` vs `--jobs 3` differed in stdout only
  in the `jobs` field; default `simulate --matches 8` reported `"jobs": 8` on this machine.
- `voyabon check projects/cardforge` ended in `timeout`/`max_ticks` after 32 ticks and emitted the
  `undecided-match` warning (pre-EV-143; the showcase now ends eliminated at tick 16).
- The local repository has no tags, and `git ls-remote --tags origin` returned zero tags, while
  status prose says v1.0.0 shipped (roadmap EV-111 already handles the tag boundary for Phase 10).
- `documents/platforms.md` lists `linux-gcc`, `linux-manylinux`, and `windows-clangcl` CI jobs that
  are not defined in `.github/workflows/` (only `windows-engine.yml`, `macos-arm64.yml`, and
  `linux-steamrt4.yml` exist).

Post-fix local state (EV-115, updated EV-123/EV-124/EV-125/EV-130..EV-146):
the audit snapshot above is historical; on Linux the current local suite is **70/70 ctest** and
**757 GoogleTest cases** (all passing; EV-144 added 42 interaction-model/UI/replay/DSL/LSP/agent/
MCP/service/fuzz cases; EV-145 added 28 board/entity/targeting/zone/sideboard/composer/editor
cases across core, duel, replay, DSL, API, MCP, MCP-HTTP, LSP, editor, template-editor,
play-scene and balance; EV-146 adds 27 condition/alternative-cost/keyword/replay-v7/preflight/viewer/play-scene/DSL/schema/
loader/API/MCP/HTTP/LSP/editor/composer/balance cases;
EV-130 adds the render2d shader-hash ctest and opt-in
`gpu`-labeled smoke; EV-131 adds the 6-case `voyabon-play-scene` suite; EV-132 extends
`voyabon-render2d` to 42 cases with draw-call/performance budgets; EV-133 adds the 2-case
`voyabon-gui-play-view` suite; EV-134 adds 8 paper-tier render2d cases for 50 render2d total;
EV-135 adds the 8-case `voyabon-mobile` suite and 1 platform target-identity case; EV-136 adds the
`voyabon-android-packaging` bash staging gate; EV-137 extends the docs/CI link scan to
`.opencode` docs; EV-138 adds the real Android arm64 native build + debug APK compile verification
and the Android API 26 random-bytes fix; EV-139 defers remaining Android/mobile on-device
validation and the iOS project/build to a later date; EV-141 verifies the Android native + debug
APK build offline with cached official archives and network disabled);
EV-125 adds
the hosted `windows-clangcl` job (no longer a planned row) and fixes the
first hosted `linux-quality`/manylinux failures; EV-126 records `linux-quality` and cross-platform
(including `windows-clangcl`) hosted green; the section 4 CI matrix now uses actual workflow/job ids
and every listed job is defined in `.github/workflows/` (EV-140); EV-116/EV-117 define the
`linux-manylinux` packaging job and its hosted run 49642468803 is green. EV-114 cleared AUD-P0-05
through AUD-P0-08 and EV-115 cleared AUD-P0-09; all Phase 9 P0 output-quality gates are cleared.
Phase 9 is complete (EV-122): the deferred items are the external P9.4 SteamOS hardware/display
and P9.7 actual Googlebook OS Terminal VM/device validation (documentation/decision done in
EV-118), which are best-effort external checks, not exit gates, and are not claimed verified; the
P9.8 verification implemented/decided in EV-119 is hosted-confirmed in EV-120 (runs 49669949707,
49669949774, 49669949699, 49669949645 at `efdc8ff`) and re-verified in EV-121 at `228a479` (runs
49917062206, 49917062141, 49917062527, 49917062318; NSIS PATH, Windows read retry, EPEL mirror
fixes).

### 6.3 P0 - Phase 9 output-quality gates (cleared, EV-113..EV-115)

- [x] **AUD-P0-01 - `voyabon service call` overwrites the result's `valid` field.**
  **Evidence:** `src/cli/src/main.cpp:1045` sets `output["valid"] = true` after receiving the
  service result; a `project.validate` result with errors was reported valid. **Required fix and
  acceptance:** separate command success from payload validity (do not overwrite an existing
  `valid` key; choose a distinct envelope field if needed), add a CLI gate regression using a
  validation result with `valid: false`, and verify existing service CLI tests.
- [x] **AUD-P0-02 - Card ID/filename invariant and path traversal in card operations.**
  **Evidence:** `src/core/src/loader.cpp` accepts arbitrary card IDs; `src/api/src/cards.cpp`
  (`cardPath`, `deleteCard`, `updateCard`) trusts the ID as a filename. A crafted project with
  `cards/evil.json` and `"id": "../pwn"` passed validation, and `card.delete` removed a file outside
  `cards/` (and with `../../` a file outside the project). **Required fix and acceptance:** enforce
  a safe card ID alphabet and filename/ID consistency in the loader (or reject unsafe/mismatched
  files); defensively validate IDs in every API path including `deleteCard`; use scanned actual
  file paths like deck lookup; add regression tests for traversal, mismatched filenames, and
  duplicate IDs.
- [x] **AUD-P0-03 - Forced card delete silently invalidates the project.**
  **Evidence:** `src/api/src/cards.cpp:288` removes the file after `force: true` without updating
  decks or post-validating; after deleting `spark`, `voyabon validate` reports
  `unresolvable-reference` from `decks/fireball-main-1.json` and normal API operations fail.
  **Required fix and acceptance:** choose and implement one explicit contract (refuse forcing
  referenced cards, cascade-remove references, or return a structured invalid-project error with
  the mutation clearly reported), add a regression test that asserts project validity or the
  documented error contract, and update the deletion docs/API description.
- [x] **AUD-P0-04 - Malformed replay/eval inputs abort the CLI instead of returning structured
  errors.** **Evidence:** uncaught type errors at `src/replay/src/replay.cpp:277` and
  `src/eval/src/eval.cpp:350,429` (`rc=134`; see section 6.2). **Required fix and acceptance:**
  replace unsafe `.value()`/`.get<T>()` parsing with typed checks and field-specific structured
  errors for replay logs, eval suites/transcripts, and similarly exposed parsers; add a top-level
  CLI error boundary that emits a structured JSON error and nonzero exit instead of aborting; add
  malformed-input regression tests and run them under sanitizers. Also review service internal-error
  messages for raw `what()` leakage while touching error boundaries.
- [x] **AUD-P0-05 - Make the typed-API write primitive genuinely safe and unified.** **Evidence:**
  `src/api/src/internal.cpp:186-213` uses a predictable `<path>.tmp` with plain `ofstream`, no
  unique create, no `fsync`, no owner-only permissions, and no concurrency guard; `src/dsl/src/dsl.cpp:461-474`
  writes compiled cards with raw `ofstream` and can leave partial output or overwrite a JSON-only
  card sharing a new `.dsl` ID. **Required fix and acceptance:** route API writes (cards, decks,
  assets, templates, sealed worktree) and DSL compilation through one secure helper based on
  `platform::writeFileAtomic`/equivalent (unique temp file, owner-only permissions, fsync, atomic
  replace, bounded content, structured error), reject/warn on duplicate IDs against existing JSON
  cards before writing, and add permission/durability/concurrent-writer tests.
- [x] **AUD-P0-06 - Token-store read-modify-write race can resurrect a revoked token.**
  **Evidence:** `src/service/src/server.cpp:474-477` calls `markUsed` on a token store loaded
  earlier; `TokenStore::save()` rewrites the whole store (`src/service/src/tokens.cpp`), and
  create/revoke have no cross-process lock. A concurrent `voyabon token revoke` can be overwritten
  by hello's stale store copy. **Required fix and acceptance:** use a sibling lock file and atomic
  read-modify-write for all token-store mutations (including approver token loads), avoid whole-store
  clobbering for `lastUsedSeq`, and add a concurrent hello/revoke regression test.
- [x] **AUD-P0-07 - Path containment and sealed-export write hardening.** **Evidence:**
  `src/service/src/project_objects.cpp` checks only the final component's symlink status for
  `project.read`/`diff`, so intermediate symlinks can escape; the core loader follows symlinks and
  has no file-size cap; `src/skills/src/skills.cpp` follows symlinked skill directories/reference
  files while loading metadata; CLI `export` (`src/cli/src/main.cpp`, around line 1796) writes with
  default-permission `ofstream`, applies `0600` only after closing, ignores permission errors, and
  follows existing symlink targets. **Required fix and acceptance:** centralize project-file reads
  in a bounded no-follow containment helper (and cover loader/API/skills), write export files
  directly with private exclusive permissions/atomic write, verify permission success, add symlink
  escape and export-permission regression tests, and document same-UID limits honestly.
- [x] **AUD-P0-08 - Phase 9 CI matrix and verification claims must match actual jobs.** **Evidence:**
  `documents/platforms.md` section 4 lists `linux-gcc`, `linux-manylinux`, and `windows-clangcl`
  jobs that are absent from `.github/workflows/`; no hosted job runs the normal Linux
  sanitizer/determinism/install gate (Q-06 partially records this but the matrix presents the jobs
  as existing). **Required fix and acceptance:** either implement the planned hosted gates as part
  of the existing Phase 9/Q-06 decision or clearly mark them planned/not present in the matrix; never
  cite nonexistent jobs as green evidence; reconcile stale test/fuzz counts and status claims
  touched by the audit; keep the Phase 9 workstream order unchanged. Re-verify any affected Phase 9
  target after fixes.
- [x] **AUD-P0-09 - Service transport timeouts and single-threaded MCP HTTP behavior.**
  **Evidence:** `src/service/src/client.cpp` `readLine()` has no read deadline;
  `src/service/src/mcp_http.cpp:1846-1858` handles each HTTP client synchronously on the accept
  loop and the documented 5 s request timeout covers only reading the request, not the upstream
  service call; authenticated service connections have no idle deadline after handshake, so 32
  idle connections can exhaust `maxConnections`. **Required fix and acceptance:** add client
  read/request deadlines and enforce them through MCP HTTP, bound/parallelize MCP HTTP connection
  handling (or move to a bounded worker pool), add authenticated connection idle timeout, add
  regression tests for stalled clients/long simulation, and update the documented timeout/cap
  claims. **Fixed (EV-115):** `ClientOptions::requestTimeoutMs` plus
  `Client::setRequestDeadline` bound client requests with structured `request-timeout` errors; the
  modern MCP HTTP listener runs a bounded worker pool (default 4, `--mcp-http-workers`) with a
  total request deadline (default 5 s, `--mcp-http-timeout-ms`) covering request read,
  authentication, and the upstream call (HTTP 408); authenticated connections idle out after
  5 min (`--connection-idle-timeout-ms`); regression tests cover stalled HTTP clients, slow calls,
  long simulations, client timeouts, and idle-connection slot recovery; docs record the caps.

### 6.4 P1 - Post-Phase-9 hardening before the Phase 10 1.0 release

- [x] **AUD-P1-01 - Sealed-project IDs must not be derived from the project path.** (Fixed EV-124:
  persistent random `proj_<32 hex>` id in `project.json` and `sealed/manifest.json` format v2; v1
  manifests remain readable and legacy path-derived envelope ids migrate into `project.json`;
  move/clone/v1 tests in `project_seal_test`/`vault_service_test`; security/collaboration docs updated.)
  `projectVaultId()` hashes the canonical project path (`src/service/src/vault_store.cpp:637`), so
  moving/renaming breaks the store and two Git checkouts at different paths cannot share sealed
  ciphertext. Introduce a persistent random project ID in `project.json`/the sealed manifest with a
  format version and migration path; add move/clone/checkout tests and update collaboration/security
  docs.
- [x] **AUD-P1-02 - Reconcile key-envelope storage policy and implementation.** (Fixed EV-124:
  policy is project-local Git-ignored `<project>/.voyabon/key-envelope.json`, project-confined
  `envelopePath`; docs/backups/policy aligned in `service-security.md`/`collaboration.md` and tests
  assert the default path.)
  `defaultVaultEnvelopePath()` puts the envelope at `<project>/.voyabon/key-envelope.json` and
  `envelopePathFor` confines paths to the project, while `service-security.md` section 14 says the
  key envelope is service state stored outside the repository. Decide one policy, support an external
  state path if that is the contract, and align docs/backups/tests.
- [x] **AUD-P1-03 - Tighten KDF parameter bounds from untrusted envelopes.** (Fixed EV-124: shared
  `vault.hpp` bounds `ops_limit` 1..16 and `mem_limit_bytes` 8 MiB..1 GiB; explicit structured
  errors and `vault_test` boundary/tamper coverage.)
  `KeyEnvelope::fromJSON`/`deriveMasterKey` accept up to 1000 ops and 4 GiB memory, allowing a
  tampered envelope to make admin unlock hang/OOM. Enforce realistic unlocked-envelope caps with
  explicit errors and tests.
- [x] **AUD-P1-04 - Make 64-bit JSON values interoperable for agents and cross-language clients.**
  (Fixed EV-124: replay format v4 writes hex `seed_hash` in `match_start` and state snapshots;
  `SimulationResult.match_checksums`, `ReplayMatchInfo.seed_hash`, and `PackageResult.seed_hash` are
  hex strings; `seedHash`/`seedHashOverride` inputs accept hex strings or non-negative integers;
  v2/v3 numeric seed_hash logs stay readable with unchanged state checksums; balance report v3 and
  sensitivity v2 bump the report formats; tests/docs updated.)
  `SimulationResult::toJSON` emits `match_checksums` as bare `uint64` numbers and replay states emit
  `seed_hash` as bare unsigned numbers (observed seed exceeds JavaScript's safe-integer range);
  serialize these as hex/decimal strings or another defined safe representation, bump the affected
  format versions with migration/read compatibility, and update CLI/MCP/replay goldens and the
  cross-OS manifest.
- [x] **AUD-P1-05 - Separate deterministic aggregates from host-dependent `jobs` metadata.**
  (Fixed EV-124: `jobs` omitted from `SimulationResult`, `BalanceReport`, and `SensitivityReport`
  JSON, with legacy balance-report `jobs` accepted on read; engine-design claim corrected to say
  `jobs` is scheduling-only/host-dependent and un-serialized; MCP `jobs.maximum` fixed at 64 for
  every runner; tests cover `--jobs 1` vs `3` byte identity.)
  `src/replay/src/replay.cpp:951,998` includes `jobs` in results; tests erase it before comparison
  (`tests/replay_test.cpp:222-227`), and `--jobs 0` resolves to host hardware concurrency. Remove or
  separate `jobs` from deterministic reports, correct the engine-design byte-identical claim, and
  document the host dependence; keep the Phase 10 `jobs.maximum` fix aligned with EV-111.
- [x] **AUD-P1-06 - GUI card/deck saves must participate in ETag discipline.** (Fixed EV-124:
  `CardEditor`/`DeckEditor` retain the loaded document ETag, pass `expectedEtag`, and surface
  `version-mismatch`; `editor_test` concurrent-update tests; collaboration surface table updated.)
  `src/gui/src/editor_model.cpp:291-293,413` saves cards/decks without `expectedEtag`, so the GUI can
  silently overwrite concurrent edits despite the collaboration guide's ETag rule. Pass the loaded
  ETag, surface `version-mismatch`, add GUI/model tests, and update the collaboration doc.
- [x] **AUD-P1-07 - MCP protocol, SDK manifest, and scope fidelity.** (Fixed EV-124:
  `McpServer::handleMessage` validates `"jsonrpc":"2.0"` with `-32600`; HTTP `list_skills`/`get_skill`
  enforce the read scope; `describe()` publishes `write_when` dynamic-write rules and `SeedHash`
  input definition and the generated SDK/search view carries them; `ai-context.md` narrowed to the
  actual manifest while schemas/scopes/errors point to their focused surfaces; conformance notes
  refreshed; tests added.)
  `McpServer::handleMessage` does not validate the JSON-RPC `jsonrpc` field; locally handled HTTP
  tools such as `list_skills`/`get_skill` lack the resource-style `read` check; `api::Client::describe()`
  carries only name/permission/description/params while `ai-context.md` describes schemas, required
  fields, examples, invariants, and error taxonomy, and dynamic write rules (`check.run`,
  simulation log paths) are absent from the generated SDK view. Add validation, align scopes and
  dynamic write metadata, implement or narrow the teaching-layer claims, refresh conformance notes,
  and test.
- [x] **AUD-P1-08 - Serialize/guard concurrent project mutations and approval preconditions.**
  (Fixed EV-124: process-wide recursive `projectMutationMutex` held by every write dispatch and by
  approval queue previews; `approveApproval` holds it across the precondition recheck and dispatch;
  simultaneous writer and simultaneous approval tests cover version-mismatch and approval-stale.)
  The service has no project-wide write serialization; concurrent clients can race in the API and
  on temp files, and approval precheck vs dispatch for non-ETag operations (compile/import) is a
  TOCTOU window. Add a project-level mutation guard or enforced optimistic concurrency, make
  approval execution atomic against preconditions, and add simultaneous-writer/approval tests.
- [x] **AUD-P1-09 - Expand fuzz, regression, concurrency, and hosted raw-gate coverage.**
  (Fixed EV-124: fuzz gate expanded from 13 to 18 targets with replay logs, eval suites/transcripts,
  skills, asset/template/sidecar JSON, and service response JSON; EV-144 adds `Fuzz.DuelStateJson`
  for 19 targets; fixed non-UTF-8 skill content and
  empty service-response error codes surfaced by the new targets; `performance_test` uses a unique
  temp path; concurrency/approval race tests added; forced-delete invariant assertion retained;
  hosted `linux-quality.yml` workflow defined for sanitizer/determinism/install/docs-link gates —
  first hosted run failed at clang-18/std::expected and a manylinux quoting bug, both fixed in
  EV-125; hosted green in run 50091534283, EV-126.)
  Add deterministic fuzz targets/corpus cases for replay logs, eval suites/transcripts, skills,
  asset/template/sidecar parsing, and service/client response JSON; add concurrency/race tests; fix
  the fixed temp path in `tests/performance_test.cpp`; keep invariant assertions in tests such as
  the forced-delete test; and implement hosted Linux sanitizer/determinism/install coverage if
  AUD-P0-08 records those as required Q-06 gates.
- [x] **AUD-P1-10 - Release/tag bookkeeping and audit-claim truthfulness.** (Fixed EV-124: status
  prose aligned to EV-111's tag-boundary decision and records that no `v1.0.0` Git tag exists yet;
  the tag is a Phase 10 P10.4 release-cut action. EV-124 records only local validation evidence;
  hosted claims remain limited to the recorded runs, and the new `linux-quality` workflow is marked
  pending until a hosted run is recorded; EV-125 fixes the first hosted run's failures and adds
  hosted `windows-clangcl`; EV-126 records both hosted green; EV-127 cuts the annotated `v1.0.0`
  release tag in P10.4.)
  At audit time no local or remote `v1.0.0` tag existed despite "v1.0.0 shipped" status prose;
  the narrative now matches EV-111's tag-boundary decision and the tag was confirmed at the Phase
  10 release cut (EV-127), with status/test/hosted-run claims backed by recorded evidence.

### 6.5 P2 - Architecture, maintainability, and documentation cleanup

- [x] **AUD-P2-01 - Split the service client from server/vault/code-mode dependencies.** (Fixed
  EV-140: added lightweight `voyabon-service-client` (JSON-RPC client, scopes/roles/token store,
  default paths/path policy, history reader, method metadata/manifest, shared validation helpers);
  `voyabon-service` links it, and `voyabon-gui`/`voyabon-cli` link the client instead of the full
  service; `serviceManifest()` metadata moved to `manifest.cpp` with `dispatch.cpp` pairing
  handlers by name and failing fast on drift; GUI/CLI symbol checks show no vault/libsodium/MCP
  HTTP/QuickJS runtime objects resolve into GUI/CLI binaries (the CMake graph still links
  `voyabon-code` in the CLI and `voyabon-eval`/`voyabon-mcp` protocol core in GUI/CLI); full ctest
  and `verify-install.sh` package smoke green.)
- [x] **AUD-P2-02 - Gate SDL3/ImGui/render2d-spike behind GUI/renderer options.** (Fixed EV-140:
  ImGui is fetched only for the GUI; SDL3 only for GUI/player/SDL_GPU-consumer builds; the SDL_GPU
  option is shadow-disabled when no GUI/player/GPU-test consumer exists; `voyabon-render2d-spike`
  requires both GUI and SDL_GPU options; the GUI interaction and Android packaging tests are gated
  on their ImGui/SDL3 consumers; headless presets set `VOYABON_BUILD_RENDER2D_SDLGPU=OFF`; a fresh
  engine-only configure/build had no SDL3/ImGui sources fetched and passed 33/33 ctest. Full
  70/70 ctest and `verify-install.sh` green; EV-146 rerun green with 757 GoogleTest cases.)
- [ ] **AUD-P2-03 - Break up large translation units and deduplicate shared helpers.** `render.cpp`
  (~3,888 lines), CLI `main.cpp` (~2,964), `vault_store.cpp` (~2,141), `mcp_http.cpp` (~1,899), and
  `vault.cpp` (~1,355) plus duplicated UTF-8 validators, JSON field helpers, path normalization, and
  write helpers should be split/consolidated; keep clang-format/tidy coverage current.
- [ ] **AUD-P2-04 - Consolidate duplicated documentation/status prose.** Establish one canonical
  status/test-count source (generate or check in CI), reduce repeated status paragraphs across
  `AIHelper.md`, `AGENTS.md`, `README.md`, `roadmap.md`, `known-issues.md`, `engine-design.md`,
  `gap-register.md`, and `AIWorkflow.md`, and correct stale claims (for example stale ctest or
  GoogleTest counts, fuzz case counts, "all errors structured JSON", `Fixed` details). Phase 11
  still owns the README onboarding rewrite; EV-142 prioritizes AUD-P2-04 alongside it.
- [x] **AUD-P2-05 - Decide the disposition of the unused fixed-point layer.** (Fixed EV-140:
  `Fixed` is documented as a reserved deterministic utility, not used by the plain-integer duel
  state; corrected "fixed-point pillar" claims in engine-design/README/known-issues/ai-context/
  2d-renderer/RELEASE_NOTES; header now distinguishes `fromDecimal` nearest rounding with digit
  truncation from `mul`/`div`/`toString` truncation toward zero; added fixed-point tests for both.)
- [x] **AUD-P2-06 - Clarify content-hash and ETag security scope.** (Fixed EV-140: documented
  FNV-1a 64 as a fast non-cryptographic identifier for ETags, asset/project content hashes,
  replay checksums, manifest hashes, and audit `params_hash` in engine-design §3.2,
  collaboration §3, service-security §5, and hash/API/service header comments; no format change;
  SHA-256 recommended where collision resistance is needed.)
- [x] **AUD-P2-07 - Audit/verify the remaining consistency claims.** (Fixed EV-140: verified
  export permissions/key-envelope guidance against source and clarified `read` scope for
  diff/export where `admin` alone is insufficient; added vault/object/project.seal* refusals to
  code-mode docs; corrected error-guarantee wording (structured JSON failures vs plain CLI
  usage errors); corrected `describe()`/`$defs`/generated-SDK descriptions in ai-context/
  engine-design; CI matrix now uses actual workflow/job ids and stale "planned" claims in Q-06/
  Q-21 were corrected. The portable docs/CI link check remains green in `./verify.sh`.)

### 6.6 P3 - Product and strategy decisions (resolved EV-142)

- [x] **AUD-P3-01 - Decide whether Voyabon is a card-game product or a tooling showcase before
  expanding Phase 10/platform scope.** The duel is a 3-effect, 2-player, greedy-policy demo whose
  default showcase `check` ended in `max_ticks`/`undecided-match` (fixed by EV-143: the default
  match now ends eliminated; currently tick 19 after EV-146 deck updates); `gap-register.md` still marks
  card interaction depth, targeting/zones, and expressive effects as P0 gaps. Either invest in card
  depth and a genuinely playable showcase or narrow the product claims and revise the 1.0
  definition. This requires an explicit user decision and EV entry. **(Decided EV-142: invest in
  playable card depth. New bounded roadmap Phase 12 activates G-02/G-03/G-04 incrementally — first
  a terminating/credible CardForge showcase match and the effect queue/ordering contract, then
  priority/stack/timing and triggered/continuous effects, card entities/targeting/zones, and
  expressive cards. Online multiplayer, meta formats, runtime UI/save/localization, Phase 8b, and
  other register items stay unscheduled; v1.0.0 is framed as the development-environment/toolchain
  milestone rather than a card-game-completeness claim.)**
- [x] **AUD-P3-02 - Confirm Phase 10 entry/release gates in light of the audit.** Decide whether the
  P1 hardening items are required Phase 10 entry/1.0 release blockers or explicitly waived, and
  whether a player/build-deploy acceptance run is meaningful with the current card-depth scope;
  do not close this implicitly during Phase 9. **(Decided EV-142: confirm v1.0.0 as-is. P1
  hardening AUD-P1-01..10 was completed locally in EV-124 before release, so no waiver is needed;
  the Phase 10 release gates stand unchanged and the tagged v1.0.0 release is confirmed as the
  development-environment/toolchain release. Playable card-game completeness becomes a Phase 12
  gate, not a retroactive blocker for the tagged release.)**
- [x] **AUD-P3-03 - Review roadmap/process and platform breadth against value.** The repository
  carries ~7.8k lines of documents with duplicated status prose and a large multi-platform matrix
  around a small card-game demo; revisit how much packaging/platform work should follow Phase 9
  before deeper product/game depth, while preserving EV-111's freeze of Phase 9 and keeping
  `gap-register.md` unscheduled until explicitly activated. **(Decided EV-142: consolidate and
  focus. Prioritize AUD-P2-04 canonical status/test-count consolidation and the Phase 11 onboarding
  rewrite; freeze the platform matrix at current evidence with no new platform scope, keeping
  existing deferred external checks deferred; order Phase 11 documentation and Phase 12 card-depth
  work ahead of further platform/tooling expansion. AUD-P2-03 stays open and non-blocking; only
  G-02/G-03/G-04 are accepted into Phase 12, and other gaps remain unscheduled until explicitly
  activated.)**

---

Each item should land with a test where practical, and a decision entry in
[`AIWorkflow.md`](AIWorkflow.md) where it changes project knowledge.
