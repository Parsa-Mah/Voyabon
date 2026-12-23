# Support

Voyabon is a small, source-first project. Support is community/best-effort with no SLA or commercial
support contract; see [CONTRIBUTING.md](CONTRIBUTING.md) if you want to help improve it.

## Where to look first

- [README.md](README.md) - quick start, build/test commands, install/package, and workspace layout.
- [documents/status.md](documents/status.md) - canonical current phase state, test/artifact
  counts, open audit items, and deferred external checks.
- [RELEASE_NOTES.md](RELEASE_NOTES.md) - v1.0.0 release highlights, platform status, and limits.
- [documents/platforms.md](documents/platforms.md) - platform support matrix, toolchains, and build
  recipes.
- [documents/known-issues.md](documents/known-issues.md) - verified current state, known limits,
  and the judge audit backlog.
- [AIHelper.md](AIHelper.md) and [documents/engine-design.md](documents/engine-design.md) - compact
  project knowledge base and architecture details.
- Built-in help: `voyabon --help`, `voyabon <command> --help`, and the per-command help lines.
- For agents working on a card project, start from [documents/ai-context.md](documents/ai-context.md).

## Asking a question or reporting a bug

Use GitHub Issues for reproducible bugs, documentation problems, and feature proposals. Include:

- Voyabon version/commit (`git rev-parse --short HEAD` when building from source) and whether you
  built from source or used a package;
- platform, architecture, compiler/CMake/Ninja versions, and whether you are in WSL, native Linux,
  Windows, macOS, SteamRT4, or the Googlebook Debian userland;
- the exact command or UI steps, expected behavior, and actual behavior (command output with
  structured JSON errors and exit codes is most useful);
- whether the project is plaintext or sealed, and whether you used the local CLI/API, MCP, GUI, or
  the authenticated service;
- a minimal reproduction, for example a project created with `voyabon init <dir>` plus a short
  command sequence.

Remove secrets before posting: passphrases, key envelopes, recovery codes/shares, service tokens,
`.voyabon/` state, and private project content. Never include vulnerability details in a public
issue; follow [SECURITY.md](SECURITY.md) instead.

## Scope and expectations

- Supported platforms and deferred external checks are recorded in
  [documents/platforms.md](documents/platforms.md) and updated in
  [documents/known-issues.md](documents/known-issues.md). WSL Linux is the fully supported
  day-to-day development environment; SteamOS hardware/display and actual Googlebook OS Terminal
  VM/device validation are deferred best-effort checks.
- Planned, deferred, and unscheduled items are labeled in
  [documents/roadmap.md](documents/roadmap.md) and
  [documents/gap-register.md](documents/gap-register.md). Feature requests outside the recorded
  direction are not guaranteed to be scheduled.
- The local `build/<project>/` package is a self-contained local directory, not a Steam/store
  submission or notarized installer.
- Response times and fix timelines vary; well-scoped reports with reproductions and test results are
  the easiest to act on.
