#!/usr/bin/env bash
# Checks (and optionally installs) everything needed to build and test Velora
# on Linux, then creates the local build directories.
#
#   tools/setup_dev.sh             report what is present or missing
#   tools/setup_dev.sh --install   also apt-install the missing packages (sudo)
#   tools/setup_dev.sh --no-build-dirs   skip creating build directories
#   tools/setup_dev.sh --list build      print one group's apt packages (CI uses this)
#
# Packages come from tools/apt-packages.txt, the same list CI installs.
# Exits non-zero while anything required is still missing.
set -uo pipefail

root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
install=0
build_dirs=1
if [[ "${1:-}" == "--list" ]]; then
  awk -v group="${2:?--list needs a group}" '!/^#/ && $3 == group {print $1}' "$root/tools/apt-packages.txt"
  exit 0
fi
for arg in "$@"; do
  case "$arg" in
    --install) install=1 ;;
    --no-build-dirs) build_dirs=0 ;;
    -h|--help) sed -n '2,11p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; exit 0 ;;
    *) echo "unknown option: $arg" >&2; exit 2 ;;
  esac
done

ok()   { printf '  \033[32mok\033[0m       %s\n' "$*"; }
miss() { printf '  \033[31mmissing\033[0m  %s\n' "$*"; }
warn() { printf '  \033[33mwarning\033[0m  %s\n' "$*"; }

present() {
  case "$1" in
    cmd:*)  command -v "${1#cmd:}" >/dev/null 2>&1 ;;
    file:*) [[ -e "${1#file:}" ]] ;;
    *)      return 1 ;;
  esac
}

missing_required=()
missing_dev=()

echo "Packages (tools/apt-packages.txt):"
while read -r pkg check group; do
  [[ -z "$pkg" || "$pkg" == \#* ]] && continue
  if present "$check"; then
    ok "$pkg"
  elif [[ "$group" == "build" ]]; then
    miss "$pkg ($check)"
    missing_required+=("$pkg")
  else
    miss "$pkg ($check, optional: $group)"
    missing_dev+=("$pkg")
  fi
done < "$root/tools/apt-packages.txt"

to_install=("${missing_required[@]}" "${missing_dev[@]}")
if (( ${#to_install[@]} )); then
  if (( install )); then
    if command -v apt-get >/dev/null 2>&1; then
      echo "Installing: ${to_install[*]}"
      sudo apt-get update && sudo apt-get install -y --no-install-recommends "${to_install[@]}" \
        && missing_required=() && missing_dev=()
    else
      warn "no apt-get; install these with your package manager: ${to_install[*]}"
    fi
  else
    echo "  -> sudo apt-get install ${to_install[*]}   (or rerun with --install)"
  fi
fi

echo "Vulkan SDK (1.4, from LunarG):"
vk_version=$(pkg-config --modversion vulkan 2>/dev/null || true)
if [[ -z "${VULKAN_SDK:-}" ]]; then
  miss "VULKAN_SDK is not set"
  missing_required+=("vulkan-sdk")
elif [[ -z "$vk_version" ]]; then
  miss "pkg-config cannot find vulkan (VULKAN_SDK=$VULKAN_SDK)"
  missing_required+=("vulkan-sdk")
elif [[ "$(printf '%s\n' 1.4 "$vk_version" | sort -V | head -n1)" != "1.4" ]]; then
  miss "vulkan $vk_version found, need 1.4 or newer"
  missing_required+=("vulkan-sdk")
else
  ok "vulkan $vk_version ($VULKAN_SDK)"
fi
if [[ " ${missing_required[*]} " == *" vulkan-sdk "* ]]; then
  cat <<'EOF'
  -> download the Linux tarball from https://vulkan.lunarg.com/sdk/home#linux,
     extract it, and add to your shell profile (adjust the version):
       export VULKAN_SDK="$HOME/VulkanSDK/<version>/x86_64"
       export PATH="$VULKAN_SDK/bin:$PATH"
       export LD_LIBRARY_PATH="$VULKAN_SDK/lib:${LD_LIBRARY_PATH:-}"
       export PKG_CONFIG_PATH="$VULKAN_SDK/lib/pkgconfig:${PKG_CONFIG_PATH:-}"
EOF
fi

if (( ${#missing_required[@]} )); then
  echo "Required pieces are missing: ${missing_required[*]}"
  echo "Skipping build directories until they are installed."
  exit 1
fi

if (( build_dirs )); then
  echo "Build directories (clang, as in CI):"
  setup_dir() {
    local dir=$1; shift
    if [[ -f "$root/$dir/build.ninja" ]]; then
      ok "$dir (already configured)"
    elif (cd "$root" && CC=clang CXX=clang++ meson setup "$dir" "$@" >"/tmp/velora-setup-$dir.log" 2>&1); then
      ok "$dir ${*:-(debug)}"
    else
      miss "$dir: meson setup failed, see /tmp/velora-setup-$dir.log"
      return 1
    fi
  }
  setup_dir builddir || exit 1
  setup_dir build-asan -Dbuildtype=debug -Db_sanitize=address,undefined -Db_lundef=false || exit 1
  setup_dir build-release -Dbuildtype=release || exit 1
fi

if (( ${#missing_dev[@]} )); then
  echo "Done. Optional tools missing: ${missing_dev[*]} (their checks skip or are unavailable)."
else
  echo "Done. Build with: meson compile -C builddir && meson test -C builddir"
fi
