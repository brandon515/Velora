## Source layout

Each `src/binaries/<binary>/` is a self-contained sub-project that holds every file for that binary, headers included. Library headers go in `src/common/` (enforced by the `header-layout` meson test) and never include OS headers (`common-os-headers` test, ADR 0003).

## Workflow

Before editing a source file, run `tools/open_issues_for.sh <path>...` and read the issues that name it.

After touching the renderer, platform, entry or game, run `tools/smoke_game.sh`: it runs the game headless with Vulkan validation.

## Agent skills

### Issue tracker

Issues are tracked in GitHub Issues for `brandon515/Velora`. Read `docs/agents/issue-tracker.md` before any `gh` issue or PR call (read, comment, file).

Filing a bug: one issue per failing test, with Expected and Actual sections, and the test marked `RUN_TEST_KNOWN_BUG`. See `docs/agents/issue-tracker.md#filing-a-bug`.

CI failure logs: `tools/ci_failures.sh [pr]` prints the error lines of each failed job, even mid-run, and unresolved review comments. Run it on green PRs too: CodeQL findings don't fail a check.

### Triage labels

Uses the five default labels: `needs-triage`, `needs-info`, `ready-for-agent`, `ready-for-human`, `wontfix`. See `docs/agents/triage-labels.md`.

### Domain docs

Single-context: one `GLOSSARY.md` and `docs/adr/` at the repo root. See `docs/agents/domain.md`.
