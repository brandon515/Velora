#!/usr/bin/env bash
# Runs the game in a virtual X server on a software Vulkan driver (lavapipe)
# with the validation layer on. Resizes, hides, shows and closes the window.
#
#   tools/smoke_game.sh [build-dir]   (default: builddir; the engine must be built)
#
# Fails if the game crashes, hangs, exits non-zero, or logs an ERROR or FATAL
# line (validation errors are logged as ERROR).
# Exits 77 (skipped) when a tool it needs is missing, 1 if VELORA_SMOKE_REQUIRED
# is set. No window manager runs, so minimizing is tested as unmapping.
# VELORA_LVP_ICD overrides where the lavapipe driver manifest is looked up.
set -uo pipefail

root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
build=$(realpath "${1:-$root/builddir}")
engine=$build/src/binaries/game/engine
shaders=$build/src/libraries/vulkan_render/shaders
x11=$root/tools/x11_window.py
step_timeout=20

missing() {
  echo "skipped: $*"
  [[ -n "${VELORA_SMOKE_REQUIRED:-}" ]] && exit 1
  exit 77
}
for tool in Xvfb python3 stdbuf; do
  command -v "$tool" >/dev/null || missing "$tool not found (see tools/apt-packages.txt)"
done
[[ -x "$engine" ]] || missing "$engine is not built"
icd=${VELORA_LVP_ICD:-}
for f in /usr/share/vulkan/icd.d/lvp_icd*.json; do
  [[ -z "$icd" && -e "$f" ]] && icd=$f
done
[[ -e "$icd" ]] || missing "no lavapipe driver (apt: mesa-vulkan-drivers)"

work=$(mktemp -d)
log=$work/game.log
game_pid='' xvfb_pid=''
cleanup() {
  [[ -n "$game_pid" ]] && kill -KILL "$game_pid" 2>/dev/null
  [[ -n "$xvfb_pid" ]] && kill "$xvfb_pid" 2>/dev/null
  wait 2>/dev/null
  rm -rf "$work"
}
trap cleanup EXIT
fail() {
  echo "FAIL: $*"
  echo "--- errors and warnings in the game's log"
  grep -E '\[(FATAL|ERROR|WARN)\]' "$log" 2>/dev/null | cut -c1-1500 | tail -n 20
  echo "--- its last lines"
  tail -n 8 "$log" 2>/dev/null | cut -c1-500
  exit 1
}

Xvfb -displayfd 3 -screen 0 1600x1200x24 -nolisten tcp 3>"$work/display" >"$work/xvfb.log" 2>&1 &
xvfb_pid=$!
for _ in {1..100}; do [[ -s "$work/display" ]] && break; sleep 0.1; done
[[ -s "$work/display" ]] || { cat "$work/xvfb.log"; echo "FAIL: Xvfb did not start"; exit 1; }
DISPLAY=:$(<"$work/display")
export DISPLAY VK_DRIVER_FILES=$icd
layers=${VULKAN_SDK:-}/share/vulkan/explicit_layer.d
[[ -d "$layers" ]] && export VK_ADD_LAYER_PATH=$layers

# The engine loads its assets and shaders from its working directory.
mkdir "$work/run"
cp "$root"/assets/* "$shaders"/*.spv "$work/run/" || fail "could not copy the assets"
cd "$work/run" || exit 1
# Line-buffered, so the log is complete even if the game is killed.
stdbuf -oL -eL "$engine" >"$log" 2>&1 &
game_pid=$!

alive() { kill -0 "$game_pid" 2>/dev/null; }
step() {
  echo "step: $1"
  shift
  timeout "$step_timeout" "$@"
  local result=$?
  sleep 1
  alive || { wait "$game_pid"; fail "the game exited with status $?"; }
  (( result == 0 )) || fail "command failed: $*"
}

window=''
for ((i = 0; i < step_timeout * 10; i++)); do
  window=$("$x11" find 2>/dev/null) && break
  alive || { wait "$game_pid"; fail "the game exited with status $? before opening a window"; }
  sleep 0.1
done
[[ -n "$window" ]] || fail "no window after $step_timeout seconds"

# The loader prints the library of each layer it put in the call chain, but
# only once vkCreateInstance has loaded the driver. The window opens before
# that, and loading lavapipe (and LLVM with it) can take seconds on a cold CI
# runner, so wait for the line instead of checking after a fixed delay.
layer_loaded='Library: .*VkLayer_khronos_validation'
for ((i = 0; i < step_timeout * 10; i++)); do
  grep -qE "$layer_loaded" "$log" && break
  alive || { wait "$game_pid"; fail "the game exited with status $? while starting Vulkan"; }
  sleep 0.1
done
grep -qE "$layer_loaded" "$log" || fail "the validation layer was not loaded within $step_timeout seconds"
step "first frames" sleep 2
step "grow" "$x11" resize "$window" 1200 900
step "shrink" "$x11" resize "$window" 320 240
step "one pixel wide" "$x11" resize "$window" 1 240
step "restore size" "$x11" resize "$window" 800 600
step "hide" "$x11" unmap "$window"
step "show" "$x11" map "$window"
echo "step: close"
"$x11" close "$window" || fail "could not ask the window to close"
for ((i = 0; i < step_timeout * 10; i++)); do alive || break; sleep 0.1; done
alive && fail "the game hung: still running $step_timeout seconds after being asked to close"
wait "$game_pid"
status=$?
game_pid=''
(( status == 0 )) || fail "the game exited with status $status"

grep -E '\[(ERROR|FATAL)\]' "$log" >"$work/errors"
if [[ -s "$work/errors" ]]; then
  echo "FAIL: unexpected errors (count, text):"
  sed 's/0x[0-9a-f]*/0x_/g' "$work/errors" | sort | uniq -c | sort -rn | cut -c1-1500 | head -n 20
  exit 1
fi
echo "ok: started, resized, hidden, shown and closed without unexpected errors"
