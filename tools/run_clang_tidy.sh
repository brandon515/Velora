#!/usr/bin/env bash
# Runs clang-tidy on every first-party C file; any finding fails.
#
#   tools/run_clang_tidy.sh [build-dir]   (default: builddir)
#
# CI runs this with Ubuntu 24.04's clang-tidy 18. CLANG_TIDY overrides the binary.
set -uo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.." || exit 1
build=${1:-builddir}
tidy=${CLANG_TIDY:-clang-tidy}
command -v "$tidy" >/dev/null || { echo "$tidy not found (apt: clang-tidy)"; exit 1; }
[[ -f "$build/compile_commands.json" ]] || { echo "no $build/compile_commands.json: run meson setup $build"; exit 1; }

# clang-tidy ignores the whole config, and carries on, if it can't parse it.
config=$("$tidy" --dump-config -p "$build" src/libraries/core/event.c 2>&1)
if ! grep -q 'bugprone-\*' <<<"$config"; then
  echo "clang-tidy did not load .clang-tidy:"
  head -n 5 <<<"$config"
  exit 1
fi

log=$(mktemp)
trap 'rm -f "$log"' EXIT
git ls-files 'src/*.c' | grep -v stb_image \
  | xargs -P "$(nproc)" -n1 "$tidy" -p "$build" --quiet >"$log" 2>&1
status=$?
findings=$(grep -E '^[^ ]+:[0-9]+:[0-9]+: (warning|error):' "$log" | sed -E "s#^$PWD/##" | sort -u)
if [[ -n "$findings" ]]; then
  echo "$findings"
  if [[ -n "${GITHUB_ACTIONS:-}" ]]; then
    sed -E 's#^([^:]+):([0-9]+):([0-9]+): (warning|error): (.*)$#::error file=\1,line=\2,col=\3::\5#' <<<"$findings"
  fi
  exit 1
fi
if (( status != 0 )); then
  cat "$log"
  exit 1
fi
echo "clang-tidy: no findings"
