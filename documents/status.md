<!-- Generated from documents/status.json by cmake/verify-status.cmake; do not edit by hand. -->
# Voyabon status

Phase 18 (G-08 meta formats) is complete (EV-162/EV-163): deterministic FormatRules deck legality, sideboard plans, best-of-N series, sealed/draft limited pools, limited deck builder, and ordered-pair round-robin tournaments live in voyabon-duel with typed API and CLI adapters. Phase 17 (G-09 AI opponent depth) is complete (EV-160/EV-161): deterministic difficulty/personality/archetype policies are wired into GUI Play and voyabon-player as the seat-1 AI opponent, with runtime Settings controls and optional profile settings.opponent_ai. Phase 16 (G-22/Q-08 cross-architecture determinism) is active (EV-159): the hosted cross-OS manifest gate adds an independent Linux x86_64 vs macOS arm64 comparison alongside the existing Linux x86_64 vs Windows x64 gate, with hosted confirmation pending. Phase 15 (G-06 save/load, player profile, meta progression) is complete (EV-157/EV-158). Phase 8b (runtime, scene, authoring) is deferred beyond the 1.1 schedule until all scheduled gaps are done (EV-157; not started); v1 remains the current line. Phase 11 (documentation and onboarding), Phase 12 (playable card-game depth), Phase 13 P13.1 (bounded G-05 play-interaction slice), and Phase 14 G-05 runtime UI (custom runtime UI toolkit, menus, HUD, settings, deck select) are complete. v1.0.0 remains the tagged development-environment/toolchain release. Platform breadth is frozen (EV-142) except web export (G-21), which is in scope (EV-156). All gap-register decisions are recorded (EV-156); G-06 is delivered; G-09 is delivered (Phase 17, EV-161); G-08 is delivered (Phase 18, EV-163); G-22 is the only active gap work (Phase 16, EV-159); no other gap work is scheduled.

This file is the human-readable view of the canonical machine-readable status
source [`status.json`](status.json). Current-status documents link here instead of
repeating status paragraphs and test counts.

| Field | Current value |
|---|---|
| Release | v1.0.0 (development-environment/toolchain release) |
| Active phase | Phase 16 (G-22/Q-08 cross-architecture determinism) is active (EV-159; hosted confirmation pending); Phase 17 (G-09 AI opponent depth) complete (EV-160/EV-161); Phase 18 (G-08 meta formats) complete (EV-162/EV-163); Phase 8b deferred; v1 line current |
| Latest decision | EV-163 |
| Platform breadth | frozen (EV-142); web export (G-21) in scope (EV-156), console deferred |

## Phases

| Phase | Status |
|---|---|
| 1-7 | complete |
| 8a | delivered locally; hosted Windows DXBC/macOS MSL shader smoke confirmed (EV-151); Windows D3D12 hardware-GPU renderer smoke/swapchain/offscreen benchmark recorded (EV-152); interactive GUI/player hardware validation recorded on Windows D3D12 hardware (EV-155); Linux hardware Vulkan validation pending |
| 8b | deferred beyond the 1.1 schedule until all scheduled gaps are done (EV-157; not started) |
| 9 | complete; SteamOS hardware/display and Googlebook OS VM/device validation deferred |
| 10 | complete |
| 11 | complete (EV-147) |
| 12 | complete (EV-146) |
| 13 (G-05 play-interaction slice) | complete (EV-153); remaining G-05 runtime UI completed in Phase 14 (EV-154) |
| 14 (G-05 runtime UI) | complete (EV-154) |
| 15 (G-06 save/load, player profile, meta progression) | complete (EV-157 activation; EV-158 delivery) |
| 16 (G-22/Q-08 cross-architecture determinism) | active (EV-159): independent Linux x86_64 vs macOS arm64 manifest comparison wired in hosted CI; hosted confirmation pending; big-endian untested |
| 17 (G-09 AI opponent depth) | complete (EV-160 activation; EV-161 delivery) |
| 18 (G-08 meta formats) | complete (EV-162 activation; EV-163 delivery) |

## Tests and artifacts

| Metric | Value |
|---|---|
| ctest tests (default Linux full build) | 70 |
| GoogleTest cases | 813 |
| render2d tests | 50 |
| mobile tests | 8 |
| platform tests | 23 |
| fuzz targets | 21 |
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
- Hosted macOS arm64 cross-architecture manifest confirmation (EV-159; Phase 16)

## Related

- [Roadmap](roadmap.md) - future-only phase plan and exit criteria
- [Known issues](known-issues.md) - verified state, limits, and audit backlog
- [Platforms](platforms.md) - support matrix, toolchains, and distribution
- [Release notes](../RELEASE_NOTES.md) - v1.0.0 release record
- [AI workflow log](AIWorkflow.md) - append-only decisions and evidence
