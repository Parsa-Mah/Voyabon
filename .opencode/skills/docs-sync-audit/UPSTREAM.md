# Upstream source

- Skill: `docs-sync-audit`
- Source repository: <https://github.com/github/awesome-copilot>
- Source path: `skills/docs-sync-audit/`
- Pinned commit: `004b97dff6f1eaf29af0dbccaf6cc6bcabcadebc` (2026-12-14)
- Original author: Furkan Reha (`specialone0007`), merged via pull requests
  [#2951](https://github.com/github/awesome-copilot/pull/2951) and
  [#2976](https://github.com/github/awesome-copilot/pull/2976), with later script fixes.
- License: MIT (see `LICENSE`, copyright GitHub, Inc., also copied to
  `LICENSES/docs-sync-audit.txt` and listed in `THIRD_PARTY_NOTICES.md`).

## Pinned upstream hashes (SHA256)

- `skills/docs-sync-audit/SKILL.md`:
  `c21b20dcc59ac43449ef02ed7f69bfa222a241cdf46b870675ac10aac736a203`
- `skills/docs-sync-audit/scripts/docs_drift.py`:
  `362860a6db9622ffd05fe87dafc235ce67d46d69322a0af4e413fc35669d7569`
- `LICENSE`:
  `e32449d23085399adc1222f7a17408b730550258e51627c153cb108ca9955823`

## Local files and changes

- `scripts/docs_drift.py` (local SHA256
  `854d606d3a3e950ba826416e3d25caa94db7391bdbe493114d65acb871d2bc99`):
  real `.env` files are skipped entirely; only sample/example/template/dist env
  files are parsed, so credential values are never read.
- `SKILL.md` (local SHA256
  `e235987d0d14e82c2b7206e2dc19617a2f2dd8efab20be8ccc90b1eba632b8f4`):
  clarified that `test-gap-audit` belongs to the upstream review-skills
  repository, not this project.
- `LICENSE` is unchanged from upstream.

## Provenance check

- At review time the upstream repository had about 42k GitHub stars, the skill
  was reviewed and merged into GitHub's `awesome-copilot` repository, is MIT
  licensed, and has a separate security-scan grade A listing.
- The script is standard-library-only and read-only (Git/filesystem inspection);
  it was inspected and syntax/filter-tested locally. The author is a senior
  engineer with a small personal following, so acceptance rests on the upstream
  repository review and our own inspection.
