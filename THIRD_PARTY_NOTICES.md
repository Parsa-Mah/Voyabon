# Third-party notices

Voyabon itself is licensed under the Apache License 2.0; see [LICENSE](LICENSE).
This file lists the third-party components fetched by CMake, pinned
build-time-only tools whose generated artifacts are committed, vendored
developer-only agent tooling, and the licenses that cover them. The full license
texts are in [LICENSES/](LICENSES/) and are installed with binary packages under
`share/doc/voyabon/licenses/`.

| Component | Version | License | Copyright | Use |
|---|---|---|---|---|
| [nlohmann/json](https://github.com/nlohmann/json) | 3.11.3 | MIT | Copyright (c) 2013-2022 Niels Lohmann | JSON parsing and serialization |
| [GoogleTest](https://github.com/google/googletest) | 1.15.2 | BSD-2-Clause | Copyright 2008 Google Inc. | Tests only; not part of the installed runtime binaries |
| [Dear ImGui](https://github.com/ocornut/imgui) | docking branch commit `5635ee04` | MIT | Copyright (c) 2014-2026 Omar Cornut | Viewport and editor GUI (docking) |
| [SDL3](https://github.com/libsdl-org/SDL) | release-3.4.22 | zlib | Copyright (C) 1997-2026 Sam Lantinga | Window, input, and rendering backend (statically linked into the GUI) |
| [stb](https://github.com/nothings/stb) | commit `6b5799ba` (`stb_image`, `stb_image_write`) | public domain / MIT | Copyright (c) 2017 Sean Barrett | Asset pipeline image probing and thumbnail encoding |
| [QuickJS-ng](https://github.com/quickjs-ng/quickjs) | v0.18.0 | MIT | Copyright (c) 2017-2026 Fabrice Bellard, Charlie Gordon, Ben Noordhuis, and Saúl Ibarra Corretgé | Server-side code-mode JavaScript runtime (capability-bound, no ambient std/os modules) |
| [libsodium](https://github.com/jedisct1/libsodium) | 1.0.22 | ISC | Copyright (c) 2013-2026 Frank Denis | Phase 6 vault primitives: XChaCha20-Poly1305, Argon2id, secure zeroization (statically linked) |
| [SDL_shadercross](https://github.com/libsdl-org/SDL_shadercross) | commit `2397ead4` | Zlib | Copyright (C) 2024 Sam Lantinga | Build-time-only offline shader cross-compilation for M8.2; generated SPIR-V/DXBC/DXIL/MSL artifacts are committed and no runtime dependency is linked |
| [AppImage appimagetool](https://github.com/AppImage/appimagetool) | 1.9.1 | MIT | Copyright (c) 2004-25 Simon Peter and the AppImage Team | Build-time Linux AppImage tool (pinned URL + SHA256, downloaded at build time) |
| [AppImage type2-runtime](https://github.com/AppImage/type2-runtime) | 20251108 | MIT | Copyright (c) 2004-23 probonopd | AppImage runtime embedded in Linux AppImage artifacts (pinned URL + SHA256) |
| [docs-sync-audit](https://github.com/github/awesome-copilot/tree/main/skills/docs-sync-audit) | commit `004b97df` | MIT | Copyright GitHub, Inc. (original author Furkan Reha) | Developer-only read-only documentation-drift skill and helper script under `.opencode/skills/`; not linked or installed |

The license texts under `LICENSES/` are copied verbatim from the pinned
upstream sources. When a dependency version changes, update the version,
copyright line, and license text in the same commit as the `URL_HASH` change.
