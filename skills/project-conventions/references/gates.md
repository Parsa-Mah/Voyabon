# Gates and evidence

Run the smallest relevant test while iterating, then the full gate before claiming completion.

```sh
./verify.sh
ctest --test-dir build --output-on-failure
./verify-sanitizers.sh
./verify-determinism.sh
./verify-install.sh
./verify-steamrt4.sh
./verify-manylinux.sh
git diff --check
```

## What each gate proves

- `verify.sh`: configure, build, the CTest suite, and the docs/CI link check.
- `ctest`: unit, integration, CLI, MCP, service, GUI smoke, and determinism tests.
- `verify-sanitizers.sh`: ASan+UBSan and TSan builds/tests.
- `verify-determinism.sh`: `-O0` versus `-O2` byte identity for the machine-readable CLI commands.
- `verify-install.sh`: install and package smoke, including installed docs/CLI/service/MCP.
- `verify-steamrt4.sh`: optional pinned SteamRT4 SDK container build/test/install smoke.
- `verify-manylinux.sh`: optional manylinux packages and distro-matrix smoke.
- `git diff --check`: no whitespace errors.

## Change checklist

- Behavior change has a test (unit, integration, CLI, or protocol).
- New tool/resource/skill has an eval task or a documented reason.
- New dependency has a pinned URL + SHA256, license/notice update, and a decision entry.
- Schema/format change has a version or migration story.
- Security-sensitive change has scope/approval/audit coverage and path/cap tests.
- Docs updated: `AIHelper.md`, `engine-design.md`, `known-issues.md`, `roadmap.md`, `AIWorkflow.md`.
- No commit or push unless the user asks.

## Evidence to report

State the exact commands and results. Do not say "tests pass" without the suite and case counts, and
do not claim a sanitizer/determinism/install gate you did not run.
