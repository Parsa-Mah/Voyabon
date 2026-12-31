# Gap Register (decisions recorded EV-156; EV-157/EV-158/EV-159/EV-160/EV-161/EV-162/EV-163/EV-165/EV-166/EV-167/EV-168/EV-169/EV-170/EV-171/EV-172/EV-173 updates; Phase 12 card depth, Phases 13-14 G-05 runtime UI, Phase 15 G-06, Phase 16 G-22 cross-architecture determinism, Phase 17 G-09 AI opponent depth, Phase 18 G-08 meta formats, Phase 19 G-16 tutorial/onboarding, and Phase 20 G-24 Git LFS asset storage delivered; Phase 8b active with G-10/G-11, M8b.0 complete EV-172, M8b.1 complete EV-173, M8b.2-M8b.5 not started; no other gap work active or scheduled)

**Status:** decision aid only; **not a roadmap**; only the Phase 8b plan in roadmap (including
G-10/G-11, active by EV-170) is scheduled, and no other gap item here is scheduled for
implementation. Current
phase state, counts, and deferred checks live in [`status.md`](status.md). Phases 1-7, 9, 10, 11
(EV-147), 12 (EV-146), 13 P13.1 (EV-153), 14 G-05 runtime UI (EV-154), 15 G-06
save/load/player profile/meta progression (EV-157/EV-158), 16 G-22 cross-architecture determinism
(EV-159; EV-165 hosted confirmation), 17 G-09 AI opponent depth
(EV-160/EV-161), 18 G-08 meta formats (EV-162/EV-163), 19 G-16 player tutorial/onboarding
(EV-166/EV-167), and 20 G-24 Git LFS asset storage migration (EV-168/EV-169) are complete; Phase 8a renderer/mobile
slices are delivered locally with deferred validation listed in `status.md`; Phase 8b (including
G-10/G-11) is active (EV-170, 2026-12-31; milestones M8b.0-M8b.5; M8b.0 complete EV-172, M8b.1 complete EV-173;
M8b.2-M8b.5 not started; previously deferred beyond the 1.1 schedule by EV-157; EV-156 had
scheduled it for 1.1); `v1`
remains the current line. Platform breadth is
frozen (EV-142) except web export (G-21), which is in scope (EV-156). EV-156 answered all
activation questions and recorded a disposition for every gap: G-20 (opt-in
telemetry/crash reporting) and G-21 web export remain in scope but unscheduled; G-16 (tutorial)
was prioritized and is delivered in Phase 19 (EV-166/EV-167); G-08 (meta
formats) was in scope and is delivered in Phase 18 (EV-162/EV-163); G-09 (AI opponent depth) was
a next-phase candidate and is delivered in Phase 17 (EV-160/EV-161); G-07 is deferred with
localization planned on activation; G-24 adopted Git LFS and is delivered in Phase 20 (EV-168/EV-169); G-13 is deferred; G-01/G-12/G-15/G-18
are out of scope for now; the remaining gaps are deferred or trigger-based. EV-157/EV-158
delivered G-06 in Phase 15 and deferred Phase 8b beyond the 1.1 schedule until all scheduled gaps
are done; EV-159 activated G-22 (triggered once the hosted macOS arm64 runner made a second
architecture available) as the bounded Phase 16 cross-architecture determinism proof, and
EV-164/EV-165 fixed the macOS temp-root test mismatch and recorded the hosted green confirmation
(Linux x86_64 vs macOS arm64, 47 outputs identical; big-endian untested); EV-160/EV-161 activated
and delivered G-09 in bounded Phase 17
(deterministic AI difficulty/personality/archetype policies, wired into GUI Play and
`voyabon-player`); EV-162/EV-163 activated and delivered G-08 in bounded Phase 18 (format rules,
sideboard plans, best-of-N series, sealed/draft pools, limited deck builder, ordered-pair
tournaments; headless engine/API/CLI plus service read/simulate handlers, no player/GUI meta UI);
EV-166/EV-167 activated and delivered G-16 in bounded Phase 19 (shared runtime UI Tutorial screen
with four lesson pages, first-run MainMenu hint, guided practice coach with Exit, GUI Play/
`voyabon-player` wiring, optional profile `progression.tutorial_completed`; no bundled content
or format changes); EV-168/EV-169 activated and delivered G-24 in bounded Phase 20 (`.gitattributes` Git LFS rules for binary media assets, forward-only conversion of nine tracked PNGs, CI `git lfs install --local`/`git lfs pull`, portable `voyabon-lfs-assets` ctest gate; no history rewrite, compiled shader artifacts stay plain Git); EV-170 activated Phase 8b (runtime/scene/authoring, including G-10/G-11) with fixed exit criteria and milestones M8b.0-M8b.5 (M8b.0 complete EV-172, M8b.1 complete
EV-173; M8b.2-M8b.5 not
started); G-23 remains trigger-based. All
EV-142 Phase 12 card-depth gaps (G-02/G-03/G-04), G-05 (play-interaction slice EV-153 + runtime
UI EV-154), G-16 (Phase 19/EV-167), G-06 (Phase 15/EV-158), G-09 (Phase 17/EV-161), G-08
(Phase 18/EV-163), G-22
(Phase 16/EV-159/EV-165), and G-24 (Phase 20/EV-168/EV-169) are
delivered and remain listed in §3 only for traceability; only Phase 8b (with G-10/G-11) is active,
and no other gap work is scheduled.

**Scope:** gaps that are **not already planned** in [`roadmap.md`](roadmap.md). Planned Phase 6,
Phase 7, Phase 8 (including Phase 8b, active by EV-170 with G-10/G-11; scheduled for 1.1 by
EV-156 and previously deferred beyond 1.1 by EV-157), Phase 9, Phase 10, Phase 11, Phase 12, Phase 13 P13.1 (the bounded EV-153 G-05 slice),
Phase 14 (the bounded EV-154 G-05 runtime UI), Phase 15 (the bounded EV-158 G-06 delivery),
Phase 16 (the bounded EV-159 G-22 cross-architecture determinism proof), Phase 17 (the bounded
EV-160/EV-161 G-09 AI opponent depth delivery), Phase 18 (the bounded EV-162/EV-163 G-08 meta
formats delivery), Phase 19 (the bounded EV-166/EV-167 G-16 tutorial/onboarding delivery), Phase 20 (the bounded EV-168/EV-169 G-24 Git LFS asset storage migration), and
P5.7 work is excluded; the exclusion list in §2 keeps the boundary honest.
G-02/G-03/G-04 are listed in §3 only as the EV-142 Phase 12 exceptions, G-05 (EV-153/EV-154),
G-06 (EV-158), G-09 (EV-161), G-08 (EV-163), G-16 (EV-167), G-22 (EV-159/EV-165), and G-24 (EV-168/EV-169) only as
bounded delivered exceptions, and G-10/G-11 as part of the active Phase 8b
work (EV-170), not as part of the unscheduled set.

**Priority rule:** no gap implementation starts without a user decision, an `EV` entry in
[`AIWorkflow.md`](AIWorkflow.md), a roadmap phase with exit criteria, and a roadmap update. EV-156
recorded product decisions for every gap (in scope but unscheduled, next-phase candidate,
deferred/plan-on-activation, policy decided, out of scope for now, or trigger-based); EV-157/EV-158
deferred Phase 8b beyond 1.1 and activated/delivered G-06 in Phase 15; EV-159 activated G-22 as
bounded Phase 16 after its second-architecture trigger appeared, and EV-164/EV-165 delivered the
hosted confirmation (47 outputs identical Linux x86_64 vs macOS arm64; big-endian untested);
EV-160/EV-161 activated and delivered G-09 in bounded Phase 17; EV-162/EV-163 activated and
delivered G-08 in bounded Phase 18; EV-166/EV-167 activated and delivered G-16 in bounded Phase
19; EV-168/EV-169 activated and delivered G-24 in bounded Phase 20; EV-170 activated Phase 8b
(runtime/scene/authoring, including G-10/G-11); starting any in-scope or remaining candidate gap still requires a new roadmap phase, exit
criteria, and `EV` entry.
Existing deferred external checks are tracked in `status.md` and
[`known-issues.md`](known-issues.md).

---

## 1. Why this exists

The 2026-12 research review compared Voyabon with Unity, Unreal, and Godot and recorded the gaps
that remain after excluding planned work. The register exists so those gaps are not rediscovered,
not silently treated as roadmap commitments, and not allowed to displace the must-haves.

The evidence is a snapshot, not a specification:

- Godot: open proposals sorted by GitHub reactions (top 100). The top requests are language/editor
  refinements (structs 1,096; nullable types 1,049; global plugins 524; Mask2D 488), not missing
  audio/animation/UI.
- Unreal: forum Feedback & Requests sorted by votes (performance 225; custom shading 157; viewport
  lock 90). Again, refinement of systems that already exist.
- Unity: Unity 7 roadmap (faster creation/CoreCLR, open ecosystem, graphics, monetization) and the
  2026 Unity Game Development Report (83% ship online multiplayer; 72% cross-play; 50% use MCP,
  90% of that for engine/editor connectivity). Unity does not expose public feature-vote totals.
- GDC 2026: PC 81%; Unreal 35%; Unity 28%; proprietary 23%; Godot 11% among indie studios.

The key reading: **vote data measures marginal demand in engines that already have the table
stakes.** A capability's absence from a vote list is not evidence it is optional. For Voyabon, the
missing layer is still the runtime/presentation/shipping tier, plus the card-game depth that the
current duel does not model.

Voyabon is already ahead on determinism, replay checksums/divergence, balance/sensitivity, the
typed API, MCP/code mode/skills/evals, and card visual templates. This register is not a deficit
list; it records the next layer after the current must-haves.

---

## 2. Excluded because the roadmap already plans it

These are **not** gaps in this register. They are listed only to prevent double-counting.

| Planned item | Where |
|---|---|
| 2D renderer, SDL_GPU backend, pixel-art/Paper2D tiers, editor SDL_GPU migration | Phase 8a (M8.0-M8.4 delivered locally; M8.5 first slice delivered locally, Android build/APK compile verified EV-138, iOS/on-device validation deferred to a later date by EV-139) |
| Mobile build path, touch/lifecycle, resolution scaling, on-device profiling | Phase 8a M8.5 (first slice delivered locally EV-135; Android Gradle/SDLActivity wrapper + APK staging script delivered locally EV-136; Android arm64 native build + debug APK compile verified locally EV-138; iOS build, APK install/on-device profiling, 60 FPS/coverage deferred to a later date after substantial project work by EV-139) |
| Runtime, entity/component scene model, prefabs, input actions, collision/physics, audio, animation, particles, tilemaps | Phase 8b (active by EV-170, milestones M8b.0-M8b.5; M8b.0 complete EV-172, M8b.1 complete EV-173, M8b.2-M8b.5 not started) |
| Scene hierarchy, inspector, viewport/gizmos, play-in-editor, standalone runtime | Phase 8b (active by EV-170, milestones M8b.0-M8b.5; M8b.0 complete EV-172, M8b.1 complete EV-173, M8b.2-M8b.5 not started) |
| Object storage, sealed projects, project-KEK rotation, code-like views, diff/export, isolated-service guidance, metadata policy, Shamir recovery | Phase 6 (delivered) |
| Async collaboration, merge guidance, binary locks, history/semantic diffs | Phase 7 (delivered, EV-90/EV-91/EV-92/EV-94) |
| Cross-platform builds/distribution (Windows, SteamOS/SLR4, macOS, major Linux, Googlebook OS Terminal) | Phase 9 (complete, EV-122; P9.0-P9.3, P9.4 container gate, and P9.5-P9.8 delivered, hardware/display validation deferred; EV-97/EV-98/EV-101/EV-103/EV-104/EV-106/EV-107/EV-110/EV-116/EV-117/EV-118/EV-119/EV-120/EV-121/EV-122) |
| Minimal player/build-deploy for a finished project, `voyabon init`, real-agent acceptance, minimal release | Phase 10 (complete, EV-127; EV-111) |
| Documentation/onboarding and project presentation | Phase 11 (complete, EV-147; originally EV-93) |
| Playable card-game depth: card interaction model, zones/targeting, expressive cards (G-02/G-03/G-04) | Phase 12 (complete: activated EV-142; P12.1 showcase termination delivered EV-143; P12.2 interaction model/G-02 delivered EV-144; P12.3 entities/targeting/zones/G-03 delivered EV-145; P12.4 expressive cards/G-04 delivered EV-146) |
| G-05 play-interaction slice: GUI Play/player mode/target pickers and selectable board entity cards | Phase 13 P13.1 (complete, EV-153) |
| G-05 runtime UI: custom runtime UI toolkit, main menu, HUD, settings, deck select | Phase 14 (complete, EV-154; Phase 15 adds profile/campaign/collection extensions in EV-158) |
| G-06 save/load, player profile, meta progression (collection/unlocks/campaign) | Phase 15 (complete, EV-157/EV-158) |
| External remote MCP with OAuth 2.1/CIMD/TLS | P5.7 |
| Per-document undo/redo, compound commands, reviewable agent change sets | Phase 5 cross-cutting |
| Effect queue/ordering **contract** before triggered/continuous effects | Delivered (Phase 12 P12.2, EV-144; `engine-design.md` §5.4c) |
| LSP, Agent Skills, evals, code mode, AI Ops, MCP resources/prompts, balance/replay analysis | Delivered |

Out of scope by product direction, not listed as gaps: 3D, terrain, general-purpose physics
engines (active Phase 8b covers only in-project deterministic 2D collision/physics, EV-170),
visual scripting, real-time collaborative editing. Hosted CI for public-repo build/test gates is now part of
Phase 9 (EV-97), not a gap.

---

## 3. Ranked gaps

**Impact:** 1-5 (5 blocks a card-game product). **Effort:** S < 2 weeks, M 2-6 weeks, L 6-12 weeks,
XL 3+ months for a focused implementer. **Priority:** P0 = not credible as a card-game engine;
P1 = needed to ship a commercial card game; P2 = differentiation/production need; P3 = polish,
ecosystem, long tail.

| ID | Gap | Priority | Impact | Effort | Disposition / decision (EV-156) |
|---|---|---|---|---|---|
| G-01 | Online multiplayer, cross-play, matchmaking | **P0** | 5 | XL | **Out of scope for now (EV-156):** unscheduled; no online multiplayer, matchmaking, or cross-play planned now |
| G-02 | Card-game interaction model: priority/stack, instant timing, triggered/continuous effects | **P0** | 5 | L/XL | **Delivered Phase 12 P12.2 (EV-144):** ordering contract, priority/stack, instant timing, deterministic triggered/continuous effects |
| G-03 | Board/card entities, targeting, and zones (graveyard/exile/discard/sideboard) | **P0** | 5 | L | **Delivered Phase 12 P12.3 (EV-145):** card `kind`/health, board entities, explicit target selection/fizzle, graveyard/exile/discard/sideboard zones, deck sideboard loader/schema, replay v6 |
| G-04 | Card expressiveness: conditions, alternative costs, keywords/abilities | **P1** | 4 | M/L | **Delivered Phase 12 P12.4 (EV-146):** `condition` over six closed state checks, card-level `alternative_cost` (`life`/`discard`), static keywords `ward N`/`hexproof`/`lifesteal`, DSL/schema/adapters, showcase cards, replay v7 |
| G-05 | Runtime game UI: menus, HUD, settings, deck select | **P1** | 4 | M | **Delivered Phase 13 P13.1 (EV-153) and Phase 14 (EV-154):** interactive cost-mode/target pickers and selectable board entity cards in GUI Play and `voyabon-player` (EV-153), plus a custom runtime UI toolkit with main menu, in-match HUD, settings, and deck select in GUI Play and `voyabon-player` (EV-154). Limits: runtime controls mouse/touch-only, settings session-only in GUI Play (the standalone player persists settings and opponent_ai via the profile, Phase 15/17), deck select covers the first two deck slots |
| G-06 | Save/load, player profile, meta progression (collection/unlocks/campaign) | **P1** | 4 | M | **Delivered Phase 15 (EV-157/EV-158):** per-project player profile/settings/deck selections/stats/completed stages, versioned match save/autosave + Continue (project fingerprint/checksum/log validation; in-progress only; 16 MiB/100k log caps), optional campaign.json format 1 with ordered stages/unlocks/rewards (schema/sealed/package-aware; cumulative deck-playability validation), unlock/collection resolution, locked-deck/stage guards, runtime UI Campaign/Collection/profile screens, `voyabon-player --data-dir`; limits: one UI autosave slot (named slots API only), collection read-only, no campaign means all unlocked, match-save FNV-1a 64 checks are integrity not authentication (profiles have no checksum), GUI Play profile-less; no game/demo content edits |
| G-07 | Localization: card text, UI, editor; CJK/RTL fonts | **P1** | 4 | M | **Deferred; plan on activation (EV-156):** English-only for now; localization is planned work when a shipping/localization phase activates |
| G-08 | Meta formats: best-of-3, sideboard, draft/sealed, tournament rules | **P1** | 4 | L | **Delivered Phase 18 (EV-162/EV-163):** deterministic `FormatRules` legality (main/sideboard bounds, copy cap, banned list), `SideboardSwap`/`SideboardPlan` + `applySideboard`, `runSeries` best-of-N with per-game sideboards/derived seeds/draw bounds, `generateSealedPools`/`runDraft` with deterministic pack sheets and integer pick values, `buildLimitedDeck`, ordered-pair round-robin `runTournament` with deterministic standings/champion; typed API (`format.*`/`meta.*`) and CLI (`format-check`, `series`, `sealed`, `draft`, `tournament`); limits: headless engine/API/CLI with service read/simulate handlers, no player/GUI sideboard-series or limited-format UI, no project-document format/tournament persistence, no new MCP tools, no duel-state/replay/project format changes, no bundled content edits |
| G-09 | AI opponent depth: difficulty, personalities, archetypes | **P2** | 3 | M | **Delivered Phase 17 (EV-160/EV-161):** deterministic `voyabon-duel` AI policies (`chooseAiAction`, `DuelRunOptions`): difficulty easy/normal/hard (normal = legacy-equivalent greedy; easy deterministic mistakes; hard bounded 2-ply lookahead), personality aggressive/balanced/defensive, archetype aggro/midrange/control; seat-1 AI auto-play in GUI Play and `voyabon-player`, runtime Settings option rows, optional profile `settings.opponent_ai`; limits: bounded lookahead, simulation/balance/CLI/MCP keep legacy greedy unless using the duel API directly, GUI Play profile-less, no bundled content edits |
| G-10 | Live hot-reload and tuning loop for running matches | **P2** | 3 | M | **Active with Phase 8b (EV-170; M8b.0 complete EV-172, G-10/G-11 in M8b.4 not started; research recorded EV-171 in `2d-runtime.md` §5.7):** M8b.4 work item for validated live hot-reload/tuning of running matches/scenes in play-in-editor and the standalone dev loop; alongside play-in-editor in M8b.2/M8b.3; no corruption of deterministic state/checksums |
| G-11 | Runtime profiler/frame debugger | **P2** | 3 | M | **Active with Phase 8b (EV-170; M8b.0 complete EV-172, G-10/G-11 in M8b.4 not started; research recorded EV-171 in `2d-runtime.md` §5.8):** M8b.4 work item for bounded tick/frame timing, system/draw-call/batch/entity counters, deterministic headless profile snapshots, and an editor profiler/frame-debugger panel; timing never enters game state/checksums |
| G-12 | Plugin/extension API for editor and runtime | **P2** | 3 | L | **Out of scope for now (EV-156):** unscheduled; extension model is skills/MCP/code mode and the typed API only |
| G-13 | Store/distribution pipeline: Steam/itch/mobile, signing, achievements, cloud saves | **P2** | 3 | M/L | **Deferred (EV-156):** not in scope now; web is the only shipping target in scope and existing platform package/install recipes remain |
| G-14 | Deck legality, formats, rotation, set metadata | **P2** | 3 | S/M | **Deferred (EV-156):** not selected; unscheduled, needs its own phase decision |
| G-15 | Replay sharing and spectator mode | **P2** | 2 | S/M | **Out of scope for now (EV-156):** unscheduled; replay JSONL files remain manually shareable |
| G-16 | Player tutorial/onboarding | **P3** | 2 | M | **Delivered Phase 19 (EV-166/EV-167):** shared `voyabon-play-scene` runtime UI `Tutorial` screen with 4 deterministic lesson pages (Prev/Next/Done/Start Practice/Back), MainMenu Tutorial button + first-run onboarding hint, guided practice coach steps (`PlayCard`/`OpponentTurn`/`Finish`) with Exit bar, GUI Play (`applyDuelAction`) and `voyabon-player` wiring (practice skips autosave/match stats; player persists optional `progression.tutorial_completed` in profile format 1, omitted at default so legacy bytes stay unchanged); limits: generic English copy, uses selected decks/ordinary AI policy, manual practice not scripted per-card lessons, GUI Play completion session-only, mouse/touch-only controls, no tutorial authoring/project document/rewards, no bundled content edits |
| G-17 | Accessibility: text scaling, colorblind, remapping, screen reader | **P3** | 2 | M | **Deferred (EV-156):** unscheduled; needs its own later decision |
| G-18 | Mod/UGC support and marketplace | **P3** | 2 | L | **Out of scope for now (EV-156):** unscheduled; no mod/UGC support or marketplace |
| G-19 | Editor ergonomics: multi-monitor, bulk operations, layout presets | **P3** | 2 | S/M | **Deferred (EV-156):** unscheduled; dockable shell already exists |
| G-20 | Telemetry, crash reporting, analytics | **P3** | 2 | M | **In scope, opt-in only (EV-156):** opt-in telemetry and opt-in crash reporting are both in scope; no default collection; unscheduled, needs a roadmap phase and EV entry |
| G-21 | Web and console export | **P3** | 2 | XL | **Web only in scope (EV-156):** web export in scope but unscheduled (web backend undecided; SDL_GPU has no web backend); console export deferred |
| G-22 | Cross-architecture determinism proof (Q-08) | **P3** | 2 | S | **Delivered - Phase 16 (EV-159; EV-165 hosted confirmation):** trigger appeared with the hosted macOS arm64 runner; cross-architecture manifest comparison (Linux x86_64 vs macOS arm64, plus Windows x64) hosted-green with 47 outputs identical; big-endian remains untested |
| G-23 | Code-mode runtime hardening (Q-20) | **P3** | 2 | L | **Trigger-based (EV-156):** only if the code-mode threat model grows |
| G-24 | Asset storage: Git LFS/content-addressed store | **P3** | 2 | S/M | **Delivered Phase 20 (EV-168/EV-169):** `.gitattributes` tracks binary media assets (images/audio/fonts) in Git LFS; nine current PNGs converted forward-only in the index (no history rewrite; historical blobs remain; compiled render2d shader artifacts stay plain Git by design); CI checkouts run `git lfs install --local`/`git lfs pull`; portable `voyabon-lfs-assets` ctest gate checks rules/pointers; content-addressed store not chosen |
| G-25 | Consented gameplay dataset pipeline (opt-in; train-ready JSONL) | **P3** | 2 | XL | **Unscheduled (EV-156):** keep as a late candidate needing its own consent/design phase |

---

## 4. What "now" means

**Only Phase 8b (including G-10/G-11) is active (EV-170; milestones M8b.0-M8b.5; M8b.0 complete EV-172, M8b.1 complete EV-173, M8b.2-M8b.5 not started); no other gap
work is scheduled. G-22 is delivered in bounded Phase 16 (EV-159; EV-165 hosted confirmation),
G-16 is delivered in bounded Phase 19 (EV-166/EV-167), G-24 is delivered in bounded
Phase 20 (EV-168/EV-169), and EV-156/EV-157/EV-158/EV-159/EV-160/EV-161/EV-162/EV-163/EV-165/
EV-166/EV-167/EV-168/EV-169/EV-170 answer the
product-scope decisions.** The EV-142 Phase 12 card-depth exception is complete (G-02 EV-144, G-03
EV-145, G-04 EV-146), G-05 is complete across the bounded Phase 13 P13.1 play-interaction slice
(EV-153) and Phase 14 runtime UI (EV-154), G-06 is complete in Phase 15 (EV-157/EV-158:
save/load, player profile, campaign unlocks/collection), G-22 is complete in Phase 16 (EV-159;
EV-165 hosted confirmation: Linux x86_64 vs macOS arm64 47 outputs identical, big-endian
untested), G-09 is complete in Phase 17 (EV-160/EV-161: deterministic
AI difficulty/personality/archetype opponent with player/GUI integration and profile settings),
G-08 is complete in Phase 18 (EV-162/EV-163: deterministic format rules, sideboard plans,
best-of-N series, sealed/draft pools, limited deck builder, ordered-pair tournaments; headless
engine/API/CLI plus service read/simulate handlers), G-16 is complete in Phase 19
(EV-166/EV-167: runtime UI Tutorial screen, first-run onboarding hint, guided practice coach,
GUI/player integration, optional profile tutorial completion), and G-24 is complete in Phase 20
(EV-168/EV-169: Git LFS binary media asset tracking, forward-only PNG migration, CI fetch,
portable `voyabon-lfs-assets` ctest gate; no history rewrite). EV-156 scheduled Phase 8b
(runtime/scene/authoring, including G-10/G-11) for the
**1.1 release** after v1.0.0 and marked G-09 (AI opponent depth) as a **next-phase candidate**;
EV-157 deferred Phase 8b beyond the 1.1 schedule until all scheduled gaps are done and kept `v1`
as the current line; EV-158 delivered G-06; EV-160/EV-161 delivered G-09; EV-162/EV-163 delivered
G-08; EV-164/EV-165 hosted-confirmed G-22; EV-166/EV-167 delivered G-16; EV-168/EV-169 delivered
G-24; EV-170 activated Phase 8b (runtime/scene/authoring, including G-10/G-11) with fixed exit
criteria and milestones M8b.0-M8b.5; M8b.0 was delivered in EV-172, M8b.1 in EV-173, and M8b.2-M8b.5 are not
started. EV-156 also kept G-20
(opt-in telemetry and opt-in crash
reporting) and G-21 **web export** in scope but unscheduled, and prioritized G-16
(tutorial/onboarding); decided G-24 (adopt **Git LFS**; later delivered in Phase 20, EV-168/EV-169);
deferred G-07 with localization **planned on activation**; and kept G-01/G-12/G-15/G-18 out of
scope for now, G-13/G-14/G-17/G-19 deferred, G-23 trigger-based, G-22 triggered and delivered in
bounded Phase 16 (EV-159/EV-165), and G-25 unscheduled. Starting any
in-scope or candidate gap still requires a new roadmap phase with exit criteria and a new EV
entry.

The current order remains:

1. Phase 6 is complete (EV-88): service-held key, sealed object APIs, bounded history, text/JSON
   diff, master-key and project-KEK rotation, recovery codes and 2-of-3 Shamir shares, key/idle
   hardening, sealed-project opt-in/migration, code-like views, diff/export, isolated-service
   guidance, and the metadata policy are delivered (EV-82..EV-88).
2. Phase 7 is complete (EV-89/EV-90/EV-91/EV-92/EV-94): conflict detection/merge preview, binary
   asset reservations, audit-backed document history, durable role handoffs, and the Git-plus-API
   review guide ([`collaboration.md`](collaboration.md)) are delivered.
3. Phase 9 cross-platform builds and distribution is complete (EV-122); Phase 10's 1.0 completion
   (player/build-deploy, `voyabon init`, real-agent acceptance, tagged v1.0.0 release) is complete
   (EV-127; EV-111).
4. Phase 8a/8b: renderer, runtime, scene/authoring, audio, animation. Phase 8a is activated (EV-95;
   M8.0/M8.1 delivered; M8.2 Sections A-F delivered in EV-129..EV-132, M8.3 editor integration
   delivered locally in EV-133, M8.4 paper tier delivered locally in EV-134, the first M8.5
   mobile slice delivered locally in EV-135, the Android Gradle/SDLActivity wrapper + APK
   staging script delivered locally in EV-136, and the real Android arm64 native build + debug
   Gradle APK compile verified locally in EV-138 (APK not installed/launched), with hosted
   Windows DXBC/macOS MSL shader smoke confirmed in EV-151, Windows D3D12 hardware-GPU renderer
   validation recorded in EV-152, and interactive GUI/player hardware validation recorded in
   EV-155, while Linux hardware Vulkan validation and tier-2 lightmaps/shadows/post remain
   pending; remaining Android/mobile on-device validation and the iOS build are deferred to a
   later date after substantial project work by user decision EV-139); **Phase 8b is active
   (EV-170; milestones M8b.0-M8b.5; M8b.0 complete EV-172, M8b.1 complete EV-173, M8b.2-M8b.5 not started)**, including G-10/G-11; it was
   previously deferred beyond the 1.1 schedule by EV-157 and scheduled for 1.1 by EV-156.
5. Phase 11 documentation/onboarding is complete (EV-147: README rewrite, real
   renderer/workspace/Paper2D screenshots, canonical status source, AUD-P2-04 fixed).
6. Phase 12 playable card-game depth is complete (EV-142; P12.1 showcase termination delivered
   EV-143; P12.2 interaction model/G-02 delivered EV-144; P12.3 entities/targeting/zones/G-03
   delivered EV-145; P12.4 expressive cards/G-04 delivered EV-146), bounded to the CardForge
   showcase and G-02/G-03/G-04. Phase 13 P13.1 delivered the bounded EV-153 G-05 play-interaction
   slice (interactive mode/target pickers and selectable board entity cards in GUI Play and
   `voyabon-player`); Phase 14 delivered the bounded EV-154 remaining G-05 runtime UI (custom
   runtime UI toolkit, main menu, in-match HUD, settings, deck select shared by GUI Play and
   `voyabon-player`); Phase 15 delivered the bounded EV-157/EV-158 G-06 save/load/player
   profile/meta progression (optional `campaign.json`, player profile/save store, autosave/Continue,
   campaign unlocks/collection, runtime UI screens, `--data-dir`); Phase 17 delivered G-09 AI
   opponent depth (EV-160/EV-161: deterministic difficulty/personality/archetype policies,
   seat-1 AI auto-play in GUI Play and `voyabon-player`, Settings controls, optional profile
   `opponent_ai`); Phase 18 delivered G-08 meta formats (EV-162/EV-163: deterministic format
   rules, sideboard plans, best-of-N series, sealed/draft pools, limited deck builder,
   ordered-pair tournaments, typed API + CLI adapters); Phase 19 delivered G-16 tutorial/onboarding
   (EV-166/EV-167: runtime UI Tutorial screen, first-run onboarding hint, guided practice coach,
   GUI/player integration, optional profile tutorial completion).
7. P5.7, Q-20 as their triggers appear; Q-08's trigger (a second architecture, macOS arm64)
   appeared and G-22 was delivered in bounded Phase 16 (EV-159; EV-165 hosted confirmation). All
   gap-register decisions are recorded (EV-156); G-06 is delivered (EV-158); G-09 is delivered
   (EV-161); G-08 is delivered (EV-163); G-22 is delivered (EV-165); G-16 is delivered (EV-167);
   G-24 is delivered (EV-169); Phase 8b is active (EV-170; milestones M8b.0-M8b.5; M8b.0 complete
   EV-172, M8b.1 complete EV-173, M8b.2-M8b.5 not started, including G-10/G-11); platform breadth is frozen (EV-142) except web
   export in scope (EV-156); only Phase 8b is active, and no other gap work is scheduled.

If a later phase is opened, evaluate the remaining gaps by product priority rather than by vote
count alone:

1. **Product decisions first (answered EV-156):** G-01/G-15 social are out of scope for now;
   web export (G-21 web) is the only shipping target in scope, with console and G-13 stores
   deferred; G-20 opt-in telemetry/crash reporting is in scope; extension model stays
   skills/MCP/code mode only (G-12/G-18 out of scope for now); G-24 adopts Git LFS (delivered in
   Phase 20, EV-168/EV-169). EV-154 decided
   game UI and EV-142/EV-154 decided card depth; EV-157/EV-158 decided and delivered G-06.
2. **Active next:** Phase 8b (runtime, scene, authoring, including G-10 hot-reload and G-11
   profiler) is active (EV-170; milestones M8b.0-M8b.5; M8b.0 complete EV-172, M8b.1 complete EV-173, M8b.2-M8b.5 not started). Phase 8a
   limits stay recorded and deferred external checks stay deferred.
3. **Card depth:** G-02/G-03/G-04 are delivered (Phase 12 complete). G-08 meta formats are
   delivered in Phase 18 (EV-162/EV-163: format rules, sideboard plans, best-of-N series,
   sealed/draft pools, limited deck builder, ordered-pair tournaments); G-14 deck
   legality/formats remains deferred.
4. **Shipping layer (card game):** G-06 save/profile/meta progression is delivered
   (Phase 15, EV-157/EV-158); G-07 localization is deferred with localization planned on
   activation; G-05 runtime UI is delivered (EV-153/EV-154); G-01 is out of scope for now.
5. **Differentiation/polish:** G-09 AI opponent depth is delivered (Phase 17, EV-160/EV-161);
   G-16 tutorial/onboarding is delivered in Phase 19 (EV-166/EV-167); G-17/G-19/G-25 are
   deferred/unscheduled; G-20 opt-in telemetry/crash reporting and G-21 web export are in scope
   but unscheduled; G-22 is delivered in bounded Phase 16 (EV-159; EV-165 hosted confirmation);
   G-23 is trigger-based.

The only near-term actions allowed by this register are:

- Keep the register and its decisions current when research or product direction changes.
- Keep the audit backlog closed: AUD-P2-04 was fixed in EV-147 and AUD-P2-03 in EV-149 (Phase 11,
  Phase 12, Phase 13 P13.1, Phase 14 G-05 runtime UI, Phase 15 G-06, Phase 16 G-22, Phase 17
  G-09, Phase 18 G-08, Phase 19 G-16, and Phase 20 G-24 are complete).
- All §5 activation questions are answered: EV-95 answered the renderer scope, EV-142 the card
  depth, EV-154 the game UI strategy, and EV-156 the remaining product-scope questions.
- Do trigger-based work (G-23) **only if its trigger appears**; G-22's trigger (a second
  architecture) appeared and EV-159 activated it as bounded Phase 16, with hosted confirmation
  delivered in EV-165 (47 outputs identical Linux x86_64 vs macOS arm64; big-endian untested);
  G-24's policy is delivered (Phase 20, EV-168/EV-169: Git LFS binary media tracking,
  forward-only PNG migration, CI fetch, portable gate). None of these adds a feature or displaces Phase 8b. G-06 was activated by
  EV-157 and delivered by EV-158 under its own bounded phase; G-09 was activated by EV-160 and
  delivered by EV-161 in bounded Phase 17; G-08 was activated by EV-162 and delivered by EV-163
  in bounded Phase 18; G-16 was activated by EV-166 and delivered by EV-167 in bounded Phase 19;
  G-22 was delivered in bounded Phase 16 (EV-159/EV-165); Phase 8b (including G-10/G-11) was
  activated by EV-170 with fixed exit criteria and milestones M8b.0-M8b.5.

Any other gap that is accepted later needs its own phase, exit criteria, tests, and `EV` entry. It
must not be folded into Phase 8 as an unplanned scope expansion.

---

## 5. Activation questions (not work items)

Phase 8a activation (EV-95) answered the renderer-scope questions (game-content renderer, desktop/
WSL first, tier 0/1 lighting, offscreen-to-ImGui first), and EV-156 answered the remaining product
questions. All questions are closed; they remain recorded here as decisions, not work items.

1. **Multiplayer (answered EV-156):** out of scope for now; online multiplayer, cross-play,
   matchmaking, replay sharing, and spectator mode (G-01/G-15) are unscheduled and no netcode
   architecture is committed.
2. **Card depth (answered EV-142; Phase 12 complete):** G-02/G-03/G-04 were delivered in Phase 12
   (EV-144/EV-145/EV-146). Meta formats G-08 are delivered in Phase 18 (EV-162/EV-163:
   format rules, sideboard plans, best-of-N series, sealed/draft pools, limited deck builder,
   ordered-pair tournaments; headless engine/API/CLI plus service read/simulate handlers); G-14
   deck legality/formats/rotation/set
   metadata remain deferred.
3. **Shipping (answered EV-156):** web export is the only shipping target in scope (G-21 web;
   unscheduled, web backend undecided because SDL_GPU has no web backend); console export and the
   G-13 store/distribution pipeline are deferred; existing platform packages
   are unchanged. G-07 localization is deferred with localization planned on activation.
4. **Game UI (answered EV-154):** the product uses a custom runtime UI toolkit for game content
   in `voyabon-play-scene`/`voyabon-render2d`, shared by GUI Play and `voyabon-player`; Dear ImGui
   remains the editor UI. This delivered the remaining G-05 runtime UI (main menu, HUD, settings,
   deck select); G-17 accessibility remains deferred (EV-156).
5. **Privacy (answered EV-156):** both opt-in telemetry and opt-in crash reporting are in scope
   (no default collection); scheduling requires a roadmap phase, EV entry, and consent design.
6. **Extension model (answered EV-156):** skills/MCP/code mode and the typed API only for now;
   G-12 plugin API and G-18 mod/UGC marketplace are out of scope for now.
7. **Assets (answered EV-156; delivered EV-168/EV-169):** adopt **Git LFS** for binary assets
   (G-24; Phase 20); no content-addressed store; forward-only conversion of current PNGs without
   history rewrite, compiled shader artifacts stay plain Git, CI fetch + portable `voyabon-lfs-assets`
   gate. Also answered EV-156: Phase 8b scheduled for the 1.1
   release (later deferred beyond 1.1 by EV-157 and activated by EV-170 with fixed exit criteria
   and milestones M8b.0-M8b.5), G-06/G-09 were next-phase candidates (both
   delivered: G-06 in Phase 15 by EV-157/EV-158, G-09 in Phase 17 by EV-160/EV-161; G-08 was in
   scope and delivered in Phase 18 by EV-162/EV-163), G-16 tutorial/onboarding prioritized and
   delivered in Phase 19 by EV-166/EV-167, G-24 Git LFS asset storage migration delivered in
   Phase 20 by EV-168/EV-169, and G-22/G-23 trigger-based (G-22's trigger appeared
   with the macOS arm64 runner and is delivered in bounded Phase 16, EV-159/EV-165; G-23 remains
   trigger-based).
8. **Game content boundary (EV-157/EV-158):** the bundled game/demo content under `projects/`
   (including `projects/cardforge/`) is human-owned; engine/agent work must not edit it unless the
   user explicitly requests that exact game-content change. See `AGENTS.md`.

---

## 6. Candidate: consented gameplay dataset pipeline (G-25)

This is recorded as a **late candidate**, not a commitment. It reuses the deterministic replay
format and should be implemented only after Phase 8 and the meaningful card-game features are
tested.

**Research baseline:**

- LoRA/QLoRA are training methods, not data formats. SFT trainers consume JSONL/Parquet:
  TRL `messages`/`prompt`+`completion`, Axolotl conversation/instruction, LLaMA-Factory
  Alpaca/ShareGPT. Parquet is the scalable HF `datasets` format.
- Croissant and Hugging Face dataset cards are the metadata/governance standard; RLDS is the
  episode format for RL trajectories.
- Prior art: UrzaGPT (LoRA on MTG draft logs) and the HF gameplay-dataset collection show that
  card-game logs to SFT is viable.
- Consent must be opt-in, specific, informed, unambiguous, and withdrawable (ICO; Belgian DPA
  video-game guidance). Unity Analytics provides a concrete `EndUserConsent`/data-deletion API
  precedent. Trained models cannot be un-trained reliably; deletion applies to raw/unshipped data.

**Design constraints if activated:**

- Local-first: the player's PC writes a bundle to disk; upload is a separate explicit action.
- Granular consent per purpose, off by default, with preview/withdrawal/deletion and a consent
  receipt. No names, emails, IPs, chat, or free text; pseudonymous IDs and k-anonymity.
- Replays are the source; validate checksums, replay deterministically to each decision tick, and
  emit only causal observations (no future draws or opponent hidden information).
- Output: canonical JSONL in a TRL/Axolotl/LLaMA-Factory schema, plus manifest, dataset card,
  Croissant metadata, stats, splits, and checksums. Optional Parquet/RLDS via a Python converter;
  no training stack on the player's PC.
- Deterministic, byte-stable dataset builds; split by player/match to prevent leakage; dedupe;
  report consent/bias/quality limits.
- No new mutation path and no model training inside the engine; the typed API remains the mutation
  boundary and sealed projects must not leak plaintext (the unlocked `.voyabon/worktree` is same-UID
plaintext and is documented as a limit).

---

## 7. Evidence snapshot

- Godot proposals: <https://github.com/godotengine/godot-proposals/issues> (open, reactions).
- Unreal feedback: <https://forums.unrealengine.com/c/general/feedback-requests/50> (votes).
- Unity 7 roadmap: <https://unity.com/news/unity-7-roadmap-revealed-at-unite-seoul>.
- Unity 2026 report: <https://unity.com/blog/2026-unity-game-development-report-trends>.
- GDC 2026: <https://gdconf.com/state-of-the-game-industry-november-2026/>.
- Formats: <https://huggingface.co/docs/trl/dataset_formats>,
  <https://docs.axolotl.ai/docs/dataset-formats/>,
  <https://llamafactory.readthedocs.io/en/latest/getting_started/data_preparation.html>.
- Metadata: <https://docs.mlcommons.org/croissant/docs/croissant-spec.html>,
  <https://huggingface.co/docs/hub/datasets-cards>.
- Consent: <https://ico.org.uk/for-organisations/uk-gdpr-guidance-and-resources/lawful-basis/consent/>,
  Belgian DPA video-game guidance (June 2026),
  <https://docs.unity.com/en-us/analytics/privacy-and-consent/manage-data-privacy>.
- Card-game AI prior art: <https://arxiv.org/html/2508.08382v1> (UrzaGPT).

The citations are snapshots; the linked sources are authoritative. This register does not claim
that any named project endorses Voyabon.
