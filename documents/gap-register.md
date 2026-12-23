# Gap Register (all gaps unscheduled; Phase 12 card-depth gaps delivered)

**Status:** decision aid only, 2026-12-08 (scope note updated 2026-12-14 for Phase 9 P9.0-P9.3 and
P9.5 completion, Phase 10 1.0 completion, Phase 11 documentation/onboarding, the completed Phase 7,
and Phase 8a M8.0/M8.1 delivery; updated 2026-12-17 for Phase 9 completion, EV-122, and Phase 10
completion, EV-127; updated 2026-12-18 for M8.2 Sections A-F delivery, EV-129..EV-132, M8.3
editor integration delivery, EV-133, M8.4 paper tier delivery, EV-134, the first M8.5
mobile-path slice, EV-135, and the Android Gradle/SDLActivity wrapper + APK staging script,
EV-136; updated 2026-12-21 for the real Android arm64 native build + debug APK compile
verification, EV-138, and for EV-139 deferring remaining Android/mobile on-device validation and
the iOS build to a later date after substantial project work; updated 2026-12-21 for EV-142
activating G-02/G-03/G-04 under the new bounded Phase 12 playable card-game depth phase, confirming
v1.0.0 as the development-environment/toolchain release, and freezing platform breadth; updated
2026-12-21 for EV-143 delivering Phase 12 P12.1 showcase termination; updated 2026-12-23 for
EV-144 delivering Phase 12 P12.2 (effect queue/ordering contract and interaction model, G-02),
EV-145 delivering P12.3 (board/card entities, targeting, and zones, G-03), and EV-146 delivering
P12.4 (conditions, alternative costs, and keywords, G-04; Phase 12 complete). This is **not a
roadmap** and **no item here is scheduled**: all EV-142 Phase 12 card-depth gaps (G-02/G-03/G-04)
are delivered.
**Scope:** gaps that are **not already planned** in [`roadmap.md`](roadmap.md). Planned Phase 6,
Phase 7, Phase 8, Phase 9, Phase 10, Phase 11, Phase 12 (G-02/G-03/G-04 all delivered; Phase 12
complete), and P5.7 work is excluded; the exclusion list in §2 keeps the boundary honest.
G-02/G-03/G-04 are listed in §3 only for traceability as the EV-142 Phase 12 exceptions, not as part
of the unscheduled set.
**Priority rule:** Phase 6 and Phase 7 (asynchronous collaboration) are complete. Phase 8a is
activated (EV-95) with M8.0/M8.1 and M8.2 Sections A-F delivered (EV-129..EV-132: `CompositeLayout`,
bitmap font/text batching, committed SPIR-V/DXBC/DXIL/MSL shaders, optional SDL_GPU backend, opt-in
lavapipe smoke, `voyabon-play-scene` asset cache/card adapter/read-only Play scene builder,
`voyabon-player --render2d` preview, 1,000/2,000-sprite draw-call/performance budgets, GPU smoke
`--expect-format`/`--swapchain`/`--benchmark`, local WSL llvmpipe swapchain validation, and hosted
Windows DXBC/macOS MSL smoke steps pending confirmation), M8.3 editor integration delivered locally
(EV-133: SDL_GPU/ImGui SDL_GPU3 GUI, GPU `AssetTextureCache`, offscreen render2d `PlayView` shown
in ImGui, direct-swapchain player), M8.4 paper tier delivered locally (EV-134: `paper.hpp`
materials/normal maps/Point+Global forward lights/quality tiers, paper shader artifacts, headless
tests, GPU paper smoke; tier-2 lightmaps/shadows/post remain), the first M8.5 mobile-path slice
delivered locally (EV-135: SDL-free mobile profile/safe-area/touch/lifecycle and ASTC4x4/RGBA8
policy, platform mobile identity, player wiring, Android NDK preset/toolchain foundation), the
Android Gradle/SDLActivity wrapper + APK packaging/staging script delivered locally (EV-136:
`packaging/android/`, `VoyabonActivity` asset extraction, `build-apk.sh`, staging gate), and the
real Android arm64 native build + debug Gradle APK compile verified locally (EV-138: Temurin JDK
21, SDK 35, NDK r27c, Gradle 8.12/AGP 8.9.1; APK not installed/launched); the iOS Xcode
project/build and APK install/on-device validation/profiling are deferred to a later date after
substantial project work by user decision EV-139 (2026-12-21), see
[`mobile.md`](mobile.md)); while
Phase 8b remains paused/ordered; Phase 9 cross-platform builds and distribution is complete (EV-122: P9.0-P9.3 and P9.5-P9.8
delivered, with SteamOS hardware/display and actual Googlebook OS Terminal VM/device validation
deferred as best-effort external checks); Phase 10 (1.0 completion and release, EV-111) is complete
(EV-127; v1.0.0 released); Phase 11 documentation/onboarding is queued (EV-93); Phase 12 playable
card-game depth is activated by EV-142 with only G-02/G-03/G-04 in scope (P12.1 showcase
termination delivered by EV-143; P12.2 interaction model/G-02 delivered by EV-144; P12.3 delivered EV-145; P12.4/G-04 delivered EV-146; Phase 12 complete; v1.0.0 confirmed as the development-environment/toolchain release; platform breadth
frozen). No other work from this
register starts without a user decision, an `EV` entry in
[`AIWorkflow.md`](AIWorkflow.md), a roadmap phase with exit criteria, and a roadmap update.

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
| Runtime, entity/component scene model, prefabs, input actions, collision/physics, audio, animation, particles, tilemaps | Phase 8b |
| Scene hierarchy, inspector, viewport/gizmos, play-in-editor, standalone runtime | Phase 8b |
| Object storage, sealed projects, project-KEK rotation, code-like views, diff/export, isolated-service guidance, metadata policy, Shamir recovery | Phase 6 (delivered) |
| Async collaboration, merge guidance, binary locks, history/semantic diffs | Phase 7 (delivered, EV-90/EV-91/EV-92/EV-94) |
| Cross-platform builds/distribution (Windows, SteamOS/SLR4, macOS, major Linux, Googlebook OS Terminal) | Phase 9 (complete, EV-122; P9.0-P9.3 and P9.5-P9.8 delivered, hardware/display validation deferred; EV-97/EV-98/EV-101/EV-103/EV-104/EV-110/EV-116/EV-117/EV-118/EV-119/EV-120/EV-121/EV-122) |
| Minimal player/build-deploy for a finished project, `voyabon init`, real-agent acceptance, minimal release | Phase 10 (complete, EV-127; EV-111) |
| Documentation/onboarding and project presentation | Phase 11 (queued; originally EV-93) |
| Playable card-game depth: card interaction model, zones/targeting, expressive cards (G-02/G-03/G-04) | Phase 12 (complete: activated EV-142; P12.1 showcase termination delivered EV-143; P12.2 interaction model/G-02 delivered EV-144; P12.3 entities/targeting/zones/G-03 delivered EV-145; P12.4 expressive cards/G-04 delivered EV-146) |
| External remote MCP with OAuth 2.1/CIMD/TLS | P5.7 |
| Per-document undo/redo, compound commands, reviewable agent change sets | Phase 5 cross-cutting |
| Effect queue/ordering **contract** before triggered/continuous effects | Delivered (Phase 12 P12.2, EV-144; `engine-design.md` §5.4c) |
| LSP, Agent Skills, evals, code mode, AI Ops, MCP resources/prompts, balance/replay analysis | Delivered |

Out of scope by product direction, not listed as gaps: 3D, terrain, general physics, visual
scripting, real-time collaborative editing. Hosted CI for public-repo build/test gates is now part of
Phase 9 (EV-97), not a gap.

---

## 3. Ranked gaps

**Impact:** 1-5 (5 blocks a card-game product). **Effort:** S < 2 weeks, M 2-6 weeks, L 6-12 weeks,
XL 3+ months for a focused implementer. **Priority:** P0 = not credible as a card-game engine;
P1 = needed to ship a commercial card game; P2 = differentiation/production need; P3 = polish,
ecosystem, long tail.

| ID | Gap | Priority | Impact | Effort | Disposition |
|---|---|---|---|---|---|
| G-01 | Online multiplayer, cross-play, matchmaking | **P0** | 5 | XL | Decision required; out of scope for Phase 12 (EV-142) |
| G-02 | Card-game interaction model: priority/stack, instant timing, triggered/continuous effects | **P0** | 5 | L/XL | **Delivered Phase 12 P12.2 (EV-144):** ordering contract, priority/stack, instant timing, deterministic triggered/continuous effects |
| G-03 | Board/card entities, targeting, and zones (graveyard/exile/discard/sideboard) | **P0** | 5 | L | **Delivered Phase 12 P12.3 (EV-145):** card `kind`/health, board entities, explicit target selection/fizzle, graveyard/exile/discard/sideboard zones, deck sideboard loader/schema, replay v6 |
| G-04 | Card expressiveness: conditions, alternative costs, keywords/abilities | **P1** | 4 | M/L | **Delivered Phase 12 P12.4 (EV-146):** `condition` over six closed state checks, card-level `alternative_cost` (`life`/`discard`), static keywords `ward N`/`hexproof`/`lifesteal`, DSL/schema/adapters, showcase cards, replay v7 |
| G-05 | Runtime game UI: menus, HUD, settings, deck select | **P1** | 4 | M | Defer; not part of Phase 8b or Phase 12 (EV-142) |
| G-06 | Save/load, player profile, meta progression (collection/unlocks/campaign) | **P1** | 4 | M | Defer; not part of Phase 12 (EV-142) |
| G-07 | Localization: card text, UI, editor; CJK/RTL fonts | **P1** | 4 | M | Defer until a shipping decision |
| G-08 | Meta formats: best-of-3, sideboard, draft/sealed, tournament rules | **P1** | 4 | L | Defer; depends on Phase 12 card depth, then needs its own decision |
| G-09 | AI opponent depth: difficulty, personalities, archetypes | **P2** | 3 | M | Defer; current policy is a deterministic greedy test harness |
| G-10 | Live hot-reload and tuning loop for running matches | **P2** | 3 | M | Defer until the runtime exists; play-in-editor is planned separately |
| G-11 | Runtime profiler/frame debugger | **P2** | 3 | M | Defer until the renderer/runtime exists |
| G-12 | Plugin/extension API for editor and runtime | **P2** | 3 | L | Defer; needs demonstrated demand and a security model |
| G-13 | Store/distribution pipeline: Steam/itch/mobile, signing, achievements, cloud saves | **P2** | 3 | M/L | Defer until the standalone player exists; store work is not planned |
| G-14 | Deck legality, formats, rotation, set metadata | **P2** | 3 | S/M | Defer until formats/sets exist |
| G-15 | Replay sharing and spectator mode | **P2** | 2 | S/M | Defer; cheap, not a must-have |
| G-16 | Player tutorial/onboarding | **P3** | 2 | M | Defer |
| G-17 | Accessibility: text scaling, colorblind, remapping, screen reader | **P3** | 2 | M | Defer |
| G-18 | Mod/UGC support and marketplace | **P3** | 2 | L | Defer |
| G-19 | Editor ergonomics: multi-monitor, bulk operations, layout presets | **P3** | 2 | S/M | Defer; dockable shell already exists |
| G-20 | Telemetry, crash reporting, analytics | **P3** | 2 | M | Decision required (privacy); not planned |
| G-21 | Web and console export | **P3** | 2 | XL | Decision required (platform); web backend is undecided |
| G-22 | Cross-architecture determinism proof (Q-08) | **P3** | 2 | S | Trigger-based verification; do only when a second architecture is available |
| G-23 | Code-mode runtime hardening (Q-20) | **P3** | 2 | L | Trigger-based; only if the code-mode threat model grows |
| G-24 | Asset storage: Git LFS/content-addressed store | **P3** | 2 | S/M | Trigger-based policy; decide before asset volume grows |
| G-25 | Consented gameplay dataset pipeline (opt-in; train-ready JSONL) | **P3** | 2 | XL | Candidate after Phase 8 and all meaningful features; not scheduled |

---

## 4. What "now" means

**No item in this register is scheduled; the EV-142 Phase 12 card-depth exception is complete
(G-02 delivered by EV-144, G-03 by EV-145, G-04 by EV-146).** Every
remaining P0/P1 gap is either
runtime-dependent (it needs Phase 8b) or a product-scope decision (multiplayer, meta formats,
runtime UI). The cheap items are verification/policy (G-22/G-24), and neither makes the current
engine more shippable. Scheduling them now would extend the must-haves without improving the
half-built engine.

The current order remains:

1. Phase 6 is complete (EV-88): service-held key, sealed object APIs, bounded history, text/JSON
   diff, master-key and project-KEK rotation, recovery codes and 2-of-3 Shamir shares, key/idle
   hardening, sealed-project opt-in/migration, code-like views, diff/export, isolated-service
   guidance, and the metadata policy are delivered (EV-82/EV-83/EV-84/EV-85/EV-86/EV-87/EV-88).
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
   DXBC/MSL confirmation, hardware-GPU validation, and tier-2 lightmaps/shadows/post remaining
   pending; remaining Android/mobile on-device validation and the iOS build are deferred to a
   later date after substantial project work by user decision EV-139); Phase 8b remains deferred
   pending Phase 8a completion.
5. Phase 11 documentation/onboarding after Phase 8a M8.3/M8.4 with a presentable
   GUI/viewport (EV-93); EV-142 prioritizes it alongside AUD-P2-04 status-prose consolidation.
6. Phase 12 playable card-game depth is complete (EV-142; P12.1 showcase termination delivered
   EV-143; P12.2 interaction model/G-02 delivered EV-144; P12.3 entities/targeting/zones/G-03
   delivered EV-145; P12.4 expressive cards/G-04 delivered EV-146), bounded to the CardForge
   showcase and G-02/G-03/G-04, ahead of further platform/tooling expansion.
7. P5.7, Q-08, Q-20 as their triggers appear.

If a later phase is opened, evaluate the gaps in this order rather than by vote count alone:

1. **Product decisions first:** multiplayer scope, duel vs full TCG, shipping platforms, game UI
   strategy, privacy.
2. **Card depth:** G-02 was delivered in Phase 12 P12.2 (EV-144), G-03 in P12.3 (EV-145), and
   G-04 in P12.4 (EV-146); Phase 12 is complete. G-08/G-14 (meta formats) remain deferred until a
   later user decision.
3. **Shipping layer after the runtime:** G-05/G-06/G-07; G-01 if multiplayer is in scope.
4. **Differentiation:** G-09/G-10/G-11/G-15.
5. **Ecosystem/polish:** G-12/G-13/G-16-G-25.

The only near-term actions allowed by this register are:

- Keep the register and its decisions current when research or product direction changes.
- Carry AUD-P2-04/Phase 11 priorities forward (G-02 delivered EV-144, G-03 EV-145, G-04 EV-146;
  Phase 12 complete).
- Answer the remaining §5 questions when the relevant milestone activates; Phase 8a's renderer
  scope questions were answered by EV-95 and the card-depth question was partly answered by EV-142.
- Do trigger-based verification/policy work (G-22, G-24) **only if it blocks current work**; neither
  adds a feature or displaces Phase 6/8.

Any gap that is accepted later needs its own phase, exit criteria, tests, and `EV` entry. It must
not be folded into Phase 8 as an unplanned scope expansion.

---

## 5. Activation questions (not work items)

Phase 8a activation (EV-95) answered the renderer-scope questions (game-content renderer, desktop/
WSL first, tier 0/1 lighting, offscreen-to-ImGui first); the product questions below remain open
and do not block M8.2-M8.5 unless they change the renderer's constraints.

1. **Multiplayer:** is online multiplayer/cross-play in product scope? If yes, it changes the
   player/UI/netcode architecture and must be designed before the player layer.
2. **Card depth (answered EV-142; Phase 12 complete):** the target is playable card depth in the
   CardForge showcase through Phase 12 (G-02 delivered EV-144; G-03 delivered EV-145; G-04
   delivered EV-146); online multiplayer (G-01) and meta formats (G-08/G-14) remain unscheduled
   and need a later decision.
3. **Shipping:** which platforms and stores? This decides G-13/G-21 and affects G-07/G-17.
4. **Game UI:** custom runtime UI toolkit or a themed ImGui layer? This decides G-05/G-17.
5. **Privacy:** is production telemetry/crash reporting opt-in, or excluded? This decides G-20.
6. **Extension model:** skills/MCP/code mode only, or a real plugin API? This decides G-12/G-18.
7. **Assets:** Git or LFS/content-addressed storage? This decides G-24.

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
