# Contributing to Voyabon

Thanks for your interest in Voyabon. This is a small, source-first project; contributions are
welcome when they respect the recorded scope, architecture boundaries, and deterministic/headless
testing rules.

## Before you start

- Read [README.md](README.md), [documents/status.md](documents/status.md),
  [documents/roadmap.md](documents/roadmap.md), and
  [documents/known-issues.md](documents/known-issues.md) to understand what is implemented and what
  is planned or deferred. [`documents/gap-register.md`](documents/gap-register.md) records EV-156
  decisions and is a decision aid, not scope (G-02/G-03/G-04 were delivered in the bounded Phase
  12 by EV-144/EV-145/EV-146; the bounded Phase 13 P13.1 G-05 play-interaction slice was delivered
  by EV-153, Phase 14 G-05 runtime UI by EV-154, Phase 15 G-06 save/load/player profile/meta
  progression by EV-157/EV-158, bounded Phase 16 G-22/Q-08 cross-architecture determinism by
  EV-159 and hosted confirmation EV-165, Phase 17 G-09 AI opponent depth by EV-160/EV-161,
  Phase 18 G-08 meta formats by EV-162/EV-163, Phase 19 G-16 player tutorial/onboarding by
  EV-166/EV-167, and Phase 20 G-24 Git LFS asset storage migration by EV-168/EV-169; Phase 8b
  (runtime, scene, authoring, including G-10/G-11) is active by EV-170 with fixed exit criteria
  and milestones M8b.0-M8b.5; M8b.0 complete (EV-172), M8b.1 complete (EV-173), M8b.2-M8b.5 not started; G-23 remains
  trigger-based; G-20 and web
  export remain in-scope unscheduled gaps and no other gap work is
  scheduled); do not start any other gap work without an
  explicit user decision, a new roadmap phase with exit criteria, and an `EV` entry.

> **Hard rule - do not edit the bundled game/demo content inside the engine:** Voyabon is an
> AI-first, human-second game engine; the bundled game/demo content (`projects/`, especially
> `projects/cardforge/`) is human-owned. Do not edit, add, delete, rename, regenerate, or reformat
> files under `projects/` unless the user explicitly requests that exact game-content change; use
> temporary fixture projects in tests for engine behavior.
- For larger features or behavior changes, open an issue first so the scope and phase ordering can
  be agreed before implementation.
- Use the WSL Linux environment as the primary development environment. The repository builds on
  other platforms as recorded in [documents/platforms.md](documents/platforms.md), but the local
  Linux gate is authoritative for day-to-day work.
- Install Git LFS 2.12+ (for this SHA-256 repository; verified with 3.8.1) and run `git lfs
  install` once per machine before cloning (`git lfs install --local` + `git lfs pull` in an
  existing clone) before building: binary media assets
  (images/audio/fonts matched by `.gitattributes`) are tracked in Git LFS, and the
  `voyabon-lfs-assets` gate fails if working-tree files are unresolved LFS pointers. Compiled
  render2d shader artifacts stay in plain Git (hash-pinned build inputs).

## Development workflow

```sh
./verify.sh                                  # configure + build + ctest + docs/status/CI checks
./verify-sanitizers.sh                       # ASan+UBSan / TSan
./verify-determinism.sh                      # -O0 vs -O2 byte identity
./verify-install.sh                          # install/package + player smoke
cmake -P cmake/verify-status.cmake           # canonical status/test-count check
cmake -P cmake/verify-lfs.cmake              # Git LFS rules/pointer check
./verify-steamrt4.sh                         # SteamRT4 SDK container gate (optional, Docker/Podman)
./verify-manylinux.sh                        # manylinux packages + distro matrix (optional)
```

Run the smallest relevant test while iterating, then the full `./verify.sh` gate before claiming
completion. Windows package verification uses `cmake/verify-windows-package.cmake`; platform recipes
and presets are in [documents/platforms.md](documents/platforms.md) and `CMakePresets.json`.

## Code and documentation conventions

- C++23, 4-space indentation, 100-column limit, left-aligned pointers/references (`.clang-format`);
  PascalCase types, camelCase functions, snake_case files, lowercase namespaces.
- No floating point in game state; use fixed-point/integer state, seeded RNG only, and canonical JSON
  (stable key order).
- Player profiles and match saves are player-local user data under the player data root
  (`voyabon-player --data-dir`), never project documents; optional `campaign.json` is a format-1
  project document validated by `ProjectSession` and exported as schema kind `campaign`.
- Keep the typed `voyabon-api` as the single mutation path. CLI, GUI, MCP, and code mode are adapters
  and must not become a second mutation path. Keep platform-specific code in the internal
  `voyabon-platform` layer and keep headless modules testable without a display.
- `voyabon-core` defines only `advance`; the duel layer owns `getLegalActions`/`applyAction`. Do not
  turn core into a rules layer.
- Service, vault, and sealed-project boundaries are security-relevant; read
  [documents/service-security.md](documents/service-security.md) before changing them. Code mode is
  capability-bound, not a sandbox; the service is a policy/audit boundary, not an OS sandbox.
- Add or update tests for behavior changes. Update affected docs (and `AIHelper.md` when durable
  knowledge changes via the `maintain-aihelper` workflow).
- Record decisions and implementation/verification results in
  [documents/AIWorkflow.md](documents/AIWorkflow.md) as a new append-only `EV-NN` entry when a task
  changes the project, a decision is made, or a blocker is found.
- New third-party dependencies require a pinned URL + SHA256 `URL_HASH` and updates to
  `THIRD_PARTY_NOTICES.md` and `LICENSES/`.
- Binary media assets (PNG/JPEG/JPG/GIF/WebP/BMP/TGA/PSD, WAV/OGG/MP3/FLAC, TTF/OTF/WOFF/WOFF2) are
  stored through Git LFS; add them normally and commit the resulting LFS pointer entry. Do not
  move compiled `src/render2d/shaders/compiled/**` artifacts or `.svg` files to LFS, and do not
  rewrite published history for LFS migrations (conversions are forward-only).

## Submitting changes

- Keep changes focused and consistent with surrounding patterns; do not refactor unrelated code or
  rewrite history.
- Make sure `git diff --check` is clean and the relevant gates are green. Do not commit build output,
  local `.voyabon/` state, generated caches, credentials, tokens, key envelopes, or unrelated files.
- In your pull request or patch description, state what changed, why, the tests/gates you ran, and
  any platform or verification you could not run. Be honest about deferred or external checks.
- Contributions are accepted under the repository's Apache-2.0 license (see [LICENSE](LICENSE)).

## Security

Do not report suspected vulnerabilities in public issues. Follow [SECURITY.md](SECURITY.md) for
private reporting and scope details.

## Questions and support

See [SUPPORT.md](SUPPORT.md) for where to look first and what to include in a bug report. Response
and review are best-effort with no SLA.
