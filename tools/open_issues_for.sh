#!/usr/bin/env bash
# Lists the open issues about the given source files.
#
#   tools/open_issues_for.sh <path>...
#
# First the issues that name a file, in full; then the titles of the others
# labelled with the same library, since some don't name a file.
set -euo pipefail
(( $# )) || { sed -n '2,7p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; exit 2; }

names=() labels=()
for path in "$@"; do
  stem=$(basename "$path"); stem=${stem%.*}
  names+=("$stem")
  if [[ "$path" =~ src/(libraries|common)/([^/]+)/ ]]; then labels+=("lib: ${BASH_REMATCH[2]}"); fi
done
# A header in src/common/render is shared by the frontend and the backend.
[[ " $* " == *src/common/render/* ]] && labels+=("lib: vulkan_render")

gh issue list --state open --limit 500 --json number,title,body,labels \
  | python3 -c '
import json, re, sys
split = sys.argv.index("--")
names, labels = sys.argv[1:split], set(sys.argv[split + 1:])
pattern = re.compile(r"(?<![A-Za-z0-9_])(" + "|".join(map(re.escape, names)) + r")(?![A-Za-z0-9_])")
named, others = [], []
for issue in json.load(sys.stdin):
    own = [l["name"] for l in issue["labels"]]
    if pattern.search(issue["title"] + "\n" + issue["body"]):
        named.append((issue, own))
    elif labels & set(own):
        others.append((issue, own))
for issue, own in named:
    print("=== #%d %s [%s]\n%s\n" % (issue["number"], issue["title"], ", ".join(own), issue["body"].strip()))
if others:
    print("=== Same library, file not named (gh issue view <number>):")
for issue, own in others:
    print("#%d %s [%s]" % (issue["number"], issue["title"], ", ".join(own)))
if not named and not others:
    print("no open issues")
' "${names[@]}" -- ${labels[@]+"${labels[@]}"}
