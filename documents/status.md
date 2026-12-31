<!-- Generated from documents/status.json by cmake/verify-status.cmake; do not edit by hand. -->
# Voyabon status

Phase 8b (runtime, scene, authoring, including G-10 live hot-reload/tuning and G-11 runtime profiler/frame debugger) is active (EV-170 activation, 2026-12-31; milestones M8b.0-M8b.5, fixed exit criteria in roadmap.md); M8b.0 (headless scene model and fixed-step runtime) is complete (EV-172): SDL-free `voyabon-runtime` entity/component world, transform hierarchy, scene/prefab format 1 canonical JSON load/save/validation/expansion, deterministic input actions, fixed-step loop/seeded RNG/state checksums, integer fixed-step accumulator, and the separate `voyabon-runtime-render2d` snapshot bridge are delivered with headless tests and fuzz coverage. M8b.1 (runtime systems and 2D asset documents) is complete (EV-173): action-event dispatch, deterministic fixed-point 2D collision/physics, typed sprite/atlas/animation format 1 documents with deterministic atlas packing and cache-path derivation, animation playback/events, tilemap component/snapshot bridge, CPU particles, audio command boundary (`NullAudioBackend` plus optional SDL3 adapter), and reference guards are delivered with 49 runtime tests and a second runtime fuzz target; M8b.2 is next and M8b.2-M8b.5 are not started. Phase 8b research is recorded in EV-171 (documents/2d-runtime.md and documents/ai-first-research.md): later runtime-system surveys, papers/open-source project licenses, creator-AI communication, and token-efficiency priorities. Phase 20 (G-24 asset storage: Git LFS migration) is complete (EV-168/EV-169): binary media assets (images/audio/fonts) are tracked in Git LFS via .gitattributes, the nine current PNG assets are converted forward-only (no history rewrite; compiled render2d shader artifacts stay plain Git), all CI checkouts fetch LFS objects, and the portable voyabon-lfs-assets ctest gate verifies rules and pointer files. Phase 19 (G-16 player tutorial/onboarding) is complete (EV-166/EV-167): the shared runtime UI adds a Tutorial screen with four deterministic lesson pages, a first-run MainMenu onboarding hint, and a guided practice coach with Exit, wired into GUI Play and voyabon-player (practice skips autosave/match stats; the standalone player persists optional profile progression.tutorial_completed, omitted at default). Phase 18 (G-08 meta formats) is complete (EV-162/EV-163): deterministic FormatRules deck legality, sideboard plans, best-of-N series, sealed/draft limited pools, limited deck builder, and ordered-pair round-robin tournaments live in voyabon-duel with typed API and CLI adapters. Phase 17 (G-09 AI opponent depth) is complete (EV-160/EV-161): deterministic difficulty/personality/archetype policies are wired into GUI Play and voyabon-player as the seat-1 AI opponent, with runtime Settings controls and optional profile settings.opponent_ai. Phase 16 (G-22/Q-08 cross-architecture determinism) is complete (EV-159 activation; EV-164 test fix; EV-165 hosted confirmation): the hosted cross-OS manifest gate compares Linux x86_64 vs macOS arm64 (47 outputs identical) independently of the Linux x86_64 vs Windows x64 gate; big-endian remains untested. Phase 15 (G-06 save/load, player profile, meta progression) is complete (EV-157/EV-158). v1 remains the current line. Phase 11 (documentation and onboarding), Phase 12 (playable card-game depth), Phase 13 P13.1 (bounded G-05 play-interaction slice), and Phase 14 G-05 runtime UI (custom runtime UI toolkit, menus, HUD, settings, deck select) are complete. v1.0.0 remains the tagged development-environment/toolchain release. Platform breadth is frozen (EV-142) except web export (G-21), which is in scope (EV-156). All gap-register decisions are recorded (EV-156); G-06 is delivered; G-09 is delivered (Phase 17, EV-161); G-08 is delivered (Phase 18, EV-163); G-22 is delivered (Phase 16, EV-159/EV-165); G-16 is delivered (Phase 19, EV-167); G-24 is delivered (Phase 20, EV-168/EV-169); only Phase 8b (with G-10/G-11) is active and no other gap work is scheduled.

This file is the human-readable view of the canonical machine-readable status
source [`status.json`](status.json). Current-status documents link here instead of
repeating status paragraphs and test counts.

| Field | Current value |
|---|---|
| Release | v1.0.0 (development-environment/toolchain release) |
| Active phase | Phase 8b (runtime, scene, authoring, including G-10/G-11) active (EV-170; milestones M8b.0-M8b.5, fixed exit criteria); M8b.0 complete (EV-172), M8b.1 complete (EV-173); M8b.2 next, M8b.2-M8b.5 not started; Phase 16-20 complete; v1 line current |
| Latest decision | EV-173 |
| Platform breadth | frozen (EV-142); web export (G-21) in scope (EV-156), console deferred |

## Phases

| Phase | Status |
|---|---|
| 1-7 | complete |
| 8a | delivered locally; hosted Windows DXBC/macOS MSL shader smoke confirmed (EV-151); Windows D3D12 hardware-GPU renderer smoke/swapchain/offscreen benchmark recorded (EV-152); interactive GUI/player hardware validation recorded on Windows D3D12 hardware (EV-155); Linux hardware Vulkan validation pending |
| 8b (runtime, scene, authoring; G-10/G-11) | active (EV-170 activation, 2026-12-31; milestones M8b.0-M8b.5, fixed exit criteria in roadmap.md); M8b.0 complete (EV-172): voyabon-runtime + voyabon-runtime-render2d, 31 runtime tests, runtime scene/prefab fuzz target; M8b.1 complete (EV-173): action-event dispatch, fixed-point 2D physics, typed sprite/atlas/animation documents with deterministic atlas packing/cache-path derivation, animation playback/events, tilemap component, CPU particles, audio command boundary (NullAudioBackend + optional SDL3 adapter), reference guards, 49 runtime tests, second runtime fuzz target; M8b.2 next and M8b.2-M8b.5 not started; Phase 8b research recorded in EV-171 (documents/2d-runtime.md, documents/ai-first-research.md); M8b.0/M8b.1 implementation records in §4.11/§4.12 (EV-172/EV-173) |
| 9 | complete; SteamOS hardware/display and Googlebook OS VM/device validation deferred |
| 10 | complete |
| 11 | complete (EV-147) |
| 12 | complete (EV-146) |
| 13 (G-05 play-interaction slice) | complete (EV-153); remaining G-05 runtime UI completed in Phase 14 (EV-154) |
| 14 (G-05 runtime UI) | complete (EV-154) |
| 15 (G-06 save/load, player profile, meta progression) | complete (EV-157 activation; EV-158 delivery) |
| 16 (G-22/Q-08 cross-architecture determinism) | complete (EV-159 activation; EV-164 test fix; EV-165 hosted confirmation): Linux x86_64 vs macOS arm64 47 outputs identical; big-endian untested |
| 17 (G-09 AI opponent depth) | complete (EV-160 activation; EV-161 delivery) |
| 18 (G-08 meta formats) | complete (EV-162 activation; EV-163 delivery) |
| 19 (G-16 player tutorial/onboarding) | complete (EV-166 activation; EV-167 delivery) |
| 20 (G-24 asset storage: Git LFS migration) | complete (EV-168 activation; EV-169 delivery) |

## Tests and artifacts

| Metric | Value |
|---|---|
| ctest tests (default Linux full build) | 72 |
| GoogleTest cases | 870 |
| render2d tests | 50 |
| mobile tests | 8 |
| platform tests | 23 |
| fuzz targets | 23 |
| shader artifacts | 30 |
| shipped Agent Skills | 5 |
| CardForge baseline eval tasks | 8 |
| replay format | 7 |
| project format | 1 |
| cross-OS manifest outputs (with GUI smoke) | 47 |

## Open audit items

- None

## Deferred external checks

- SteamOS hardware/display validation
- Googlebook OS Terminal VM/device validation
- Android APK install/launch and on-device profiling/60 FPS validation
- iOS Xcode build and on-device validation
- Linux hardware-GPU Vulkan validation
- macOS notarization

## Related

- [Roadmap](roadmap.md) - future-only phase plan and exit criteria
- [Known issues](known-issues.md) - verified state, limits, and audit backlog
- [Platforms](platforms.md) - support matrix, toolchains, and distribution
- [Release notes](../RELEASE_NOTES.md) - v1.0.0 release record
- [AI workflow log](AIWorkflow.md) - append-only decisions and evidence
