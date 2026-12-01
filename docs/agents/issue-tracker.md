# Issue tracker: GitHub

Issues and specs for this repo live as GitHub issues. Use the `gh` CLI for all operations.

## Conventions

- **Create an issue**: `gh issue create --title "..." --body "..."`. Use a heredoc for multi-line bodies.
- **Read an issue**: `gh issue view <number> --json number,title,body,labels,comments`.
- **List issues**: `gh issue list --state open --json number,title,body,labels,comments --jq '[.[] | {number, title, body, labels: [.labels[].name], comments: [.comments[].body]}]'` with appropriate `--label` and `--state` filters.
- **Make an issue a sub-issue of a parent**: `gh issue create --parent <parent> ...`, or `gh issue edit <parent> --add-sub-issue <child>` afterwards (`gh` 2.94+). Older `gh`: `gh api --method POST repos/<owner>/<repo>/issues/<parent>/sub_issues -F sub_issue_id=<child-db-id>` (database id, as in **Blocking** below). Without sub-issues, put `Part of #<parent>` at the top of the child body.
- **Comment on an issue**: `gh issue comment <number> --body "..."`
- **Apply / remove labels**: `gh issue edit <number> --add-label "..."` / `--remove-label "..."`
- **Close**: `gh issue close <number> --comment "..."`

Infer the repo from `git remote -v`; `gh` does this automatically when run inside a clone.

## Filing a bug

GitHub issues are the only place bugs are tracked. Don't keep bug lists or bug reports in files in the repo, and don't refer to bugs by anything other than their issue number (in code comments, write `Issue #42:`).

**When.** File a bug you confirmed but didn't fix in this branch before its PR opens, or before the session ends if there is no PR, and list the issue numbers in the PR body. Check `tools/open_issues_for.sh <path>` first, so a known bug isn't filed twice.

**One issue per failing test.** If a bug review turns up several problems, even in the same function, file one issue for each. If one fix needs several tests, file the issue for one test and list the others as related issues.

Every bug issue body has these sections:

- **Where**: the tier (see `triage-labels.md`) and the file and line.
- **Expected**: what the code should do, written so it can be checked: the exact return value, output, memory state or behaviour. Quote the relevant code, or the header or spec it should match.
- **Actual**: what the code does now and why, with the exact values the test sees (for example `vinttostr(INT64_MIN)` returns `"-"`). Say what goes wrong for a caller in normal use.
- **Test**: the one test that fails, as `suite / test_name` in `src/binaries/testing/<suite>_test.c`, and how to run it (`velora_tests --failures <suite>`). Say if it only fails under the ASan/UBSan build. If no unit test can reach the code (a window or GPU is needed), give numbered manual steps that end in one check, and state the expected and current result of that check.

After filing, register the test with `RUN_TEST_KNOWN_BUG(test_name, <issue>)`, or `RUN_TEST_KNOWN_BUG_WITH(..., KNOWN_BUG_SANITIZER_ONLY)` if only ASan/UBSan sees it. CI stays green while the bug is open. The fix turns the test into an XPASS failure, so the fixing PR switches it to `RUN_TEST` and closes the issue (`.github/scripts/check-known-bugs.sh` fails CI for markers on closed issues).

Labels: `bug`, `needs-triage`, one `tier-*` label and the `lib: *` label of the library the code is in.

## Pull requests as a triage surface

**PRs as a request surface: no.** _(Set to `yes` if this repo treats external PRs as feature requests; `/triage` reads this flag.)_

When set to `yes`, PRs run through the same labels and states as issues, using the `gh pr` equivalents:

- **Read a PR**: `gh pr view <number> --comments` and `gh pr diff <number>` for the diff.
- **List external PRs for triage**: `gh api --paginate 'repos/{owner}/{repo}/pulls?state=open' --jq '.[] | select(.author_association | IN("OWNER","MEMBER","COLLABORATOR") | not) | {number, title, author: .user.login, author_association, labels: [.labels[].name]}'`.
- **Comment / label / close**: `gh pr comment`, `gh pr edit --add-label`/`--remove-label`, `gh pr close`.

GitHub shares one number space across issues and PRs, so a bare `#42` may be either: resolve with `gh pr view 42` and fall back to `gh issue view 42`.

## When a skill says "publish to the issue tracker"

Create a GitHub issue.

## When a skill says "fetch the relevant ticket"

Read it as in **Read an issue** above.

## Wayfinding operations

Used by `/wayfinder`. The **map** is a single issue with **child** issues as tickets.

- **Map**: a single issue labelled `wayfinder:map`, holding the Notes / Decisions-so-far / Fog body. `gh issue create --label wayfinder:map`.
- **Child ticket**: an issue linked to the map as a GitHub sub-issue (see **Make an issue a sub-issue of a parent**). Where sub-issues aren't enabled, add the child to a task list in the map body and put `Part of #<map>` at the top of the child body. Labels: `wayfinder:<type>` (`research`/`prototype`/`grilling`/`task`). Once claimed, the ticket is assigned to the driving dev.
- **Blocking**: GitHub's **native issue dependencies**, the canonical, UI-visible representation. Add an edge with `gh api --method POST repos/<owner>/<repo>/issues/<child>/dependencies/blocked_by -F issue_id=<blocker-db-id>`, where `<blocker-db-id>` is the blocker's numeric **database id** (`gh api repos/<owner>/<repo>/issues/<n> --jq .id`, _not_ the `#number` or `node_id`). GitHub reports `issue_dependencies_summary.blocked_by` (open blockers only, the live gate). Where dependencies aren't available, fall back to a `Blocked by: #<n>, #<n>` line at the top of the child body. A ticket is unblocked when every blocker is closed.
- **Frontier query**: list the map's open children (`gh issue list --state open`, scoped to the map's sub-issues / task list), drop any with an open blocker (`issue_dependencies_summary.blocked_by > 0`, or an open issue in the `Blocked by` line) or an assignee; first in map order wins.
- **Claim**: `gh issue edit <n> --add-assignee @me`, the session's first write.
- **Resolve**: `gh issue comment <n> --body "<answer>"`, then `gh issue close <n>`, then append a context pointer (gist + link) to the map's Decisions-so-far.
