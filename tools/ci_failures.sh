#!/usr/bin/env bash
# Prints the error lines of every failed CI job on a pull request.
#
#   tools/ci_failures.sh [pr]     (default: the current branch's PR)
#
# Works while the run is still in progress: it reads each finished job's log
# through the jobs API, which `gh run view --log-failed` refuses to do until
# the whole run ends. Pass -v to print each failed job's last 60 lines instead.
set -euo pipefail

verbose=0
if [[ "${1:-}" == "-v" ]]; then verbose=1; shift; fi
pr="${1:-}"

repo=$(gh repo view --json nameWithOwner -q .nameWithOwner)
failed=$(gh pr checks ${pr:+"$pr"} --json name,bucket,link \
  -q '.[] | select(.bucket == "fail") | "\(.link)\t\(.name)"' || true)

if [[ -z "$failed" ]]; then
  echo "no failed checks"
  gh pr checks ${pr:+"$pr"} 2>/dev/null | awk -F'\t' '$2 != "pass" {print "  " $2 "\t" $1}' || true
  exit 0
fi

while IFS=$'\t' read -r link name; do
  job=${link##*/job/}
  echo "=== $name ($link)"
  if [[ "$job" == "$link" ]]; then
    echo "  (not a GitHub Actions job; open the link)"
    continue
  fi
  # Strip colour codes and the timestamp column.
  log=$(gh api "repos/$repo/actions/jobs/$job/logs" --allow-escape-sequences 2>&1 \
    | sed -E 's/\x1b\[[0-9;]*[mK]//g; s/^[0-9T:.-]+Z //')
  if (( verbose )); then
    tail -n 60 <<<"$log"
  else
    grep -E 'error:|FAILED|FAIL |Error:|##\[error\]|undefined reference' <<<"$log" \
      | grep -v '^\s*$' | head -n 40 || tail -n 20 <<<"$log"
  fi
done <<<"$failed"
