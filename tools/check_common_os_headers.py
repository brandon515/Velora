#!/usr/bin/env python3
"""Fail if a header under src/common/ includes an OS or window-system header.

src/common/ holds every library's headers, and they reach every consumer
(logger.h includes platform.h, for example). OS types stay in the platform
sources and reach other libraries through accessors: see ADR 0003. A .c file
that needs an OS header for its own API (vulkan_xlib.h needs X11/Xlib.h)
includes it itself.
"""
import pathlib
import re
import sys

OS_INCLUDE = re.compile(
    r'^\s*#\s*include\s*[<"]\s*(X11/|xcb/|wayland-|windows\.h|windowsx\.h)',
    re.IGNORECASE,
)

root = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else pathlib.Path.cwd()
common = root / "src" / "common"

failures = []
for path in sorted(common.rglob("*")):
    if path.suffix not in (".h", ".hpp"):
        continue
    for lineno, line in enumerate(path.read_text(errors="replace").splitlines(), 1):
        if OS_INCLUDE.match(line):
            failures.append(f"{path.relative_to(root)}:{lineno}: {line.strip()}")

if failures:
    for failure in failures:
        print(f"{failure}\n  OS headers stay out of src/common/; expose the data "
              f"through a platform accessor instead (docs/adr/0003)")
    sys.exit(1)
print("common headers OS-free")
