#!/usr/bin/env python3
"""Syntax-check the Win32 sources on Linux with clang and the mingw-w64 headers.

CI builds these files on Windows with clang; this catches compile errors in
them (an undeclared variable, a missing include) before a push. Every .c file
under src/ that includes windows.h is checked with -fsyntax-only, so nothing is
linked and no Windows SDK is needed.

Skips (exit 77, meson's skip code) when clang or the mingw-w64 headers are
missing (apt: mingw-w64-x86-64-dev; see tools/setup_dev.sh).
"""
import pathlib
import re
import shutil
import subprocess
import sys

SKIP = 77
TARGET = "x86_64-w64-mingw32"
WINDOWS_INCLUDE = re.compile(r'^\s*#\s*include\s*[<"]windows\.h[>"]', re.IGNORECASE | re.MULTILINE)
# Mirrors the project arguments in meson.build and the per-library *_BUILD
# defines; defining every library's build macro only flips export/import.
DEFINES = ["-D_DEBUG", "-DVULKAN_RENDER", "-D_CRT_SECURE_NO_WARNINGS",
           "-DVELORA_CORE_BUILD", "-DVELORA_ASSETS_BUILD", "-DVELORA_ECS_BUILD",
           "-DVELORA_RENDER_BUILD", "-DVELORA_RENDER_BACKEND_BUILD"]
# Files mingw-w64 cannot compile for reasons that are not bugs; CI's Windows
# job still builds them.
EXCLUDE = {
    # vgltf.h includes C11 <threads.h>: MSVC's UCRT has it, mingw-w64 does not.
    "src/libraries/vulkan_render/velora_vulkan_render.c",
}


def find_sysroot():
    gcc = shutil.which(f"{TARGET}-gcc")
    candidates = []
    if gcc:
        out = subprocess.run([gcc, "-print-sysroot"], capture_output=True, text=True).stdout.strip()
        if out:
            candidates.append(pathlib.Path(out))
    candidates += [pathlib.Path("/usr") / TARGET, pathlib.Path("/usr/local") / TARGET]
    for root in candidates:
        if (root / "include" / "windows.h").exists():
            return root
    return None


def pkg_config_includes(package):
    if not shutil.which("pkg-config"):
        return []
    out = subprocess.run(["pkg-config", "--cflags-only-I", package], capture_output=True, text=True)
    # -isystem so the SDK's own headers are not held to -Werror.
    return [arg for flag in out.stdout.split() for arg in ("-isystem", flag[2:])]


root = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else pathlib.Path.cwd()
clang = shutil.which("clang")
sysroot = find_sysroot()
if not clang or not sysroot:
    print(f"skipped: needs clang and the mingw-w64 headers ({TARGET}/include/windows.h); "
          f"install mingw-w64 (apt: mingw-w64-x86-64-dev; see tools/setup_dev.sh)")
    sys.exit(SKIP)

sources = sorted(p for p in (root / "src").rglob("*.c")
                 if WINDOWS_INCLUDE.search(p.read_text(errors="replace"))
                 and p.relative_to(root).as_posix() not in EXCLUDE)
includes = ["-I", str(root / "src" / "common")] + pkg_config_includes("vulkan")

failed = False
for source in sources:
    cmd = [clang, f"--target={TARGET}", f"--sysroot={sysroot}", "-fsyntax-only",
           "-Wall", "-Werror", "-Wvarargs", *DEFINES, *includes, str(source)]
    result = subprocess.run(cmd, capture_output=True, text=True)
    rel = source.relative_to(root)
    if result.returncode != 0:
        failed = True
        print(f"FAIL {rel}\n{result.stderr}")
    else:
        print(f"ok   {rel}")

sys.exit(1 if failed else 0)
