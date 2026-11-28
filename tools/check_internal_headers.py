#!/usr/bin/env python3
"""Fail if a source under src/ includes a libc or kernel internal header.

<bits/...>, <asm/...> and <asm-generic/...> are glibc and Linux internals that
editors insert automatically (clangd's include insertion picks the header that
defines a symbol, not the one that documents it). They compile on one libc by
accident. Include the public header instead: <errno.h>, <time.h>, <signal.h>.
"""
import pathlib
import re
import sys

INTERNAL_INCLUDE = re.compile(r'^\s*#\s*include\s*<\s*(bits|asm|asm-generic|sys/cdefs)[/.>]')

root = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else pathlib.Path.cwd()

failures = []
for path in sorted((root / "src").rglob("*")):
    if path.suffix not in (".c", ".h", ".cpp", ".hpp"):
        continue
    for lineno, line in enumerate(path.read_text(errors="replace").splitlines(), 1):
        if INTERNAL_INCLUDE.match(line):
            failures.append(f"{path.relative_to(root)}:{lineno}: {line.strip()}")

if failures:
    for failure in failures:
        print(f"{failure}\n  internal libc/kernel header; include the public one "
              f"(for example <errno.h> or <time.h>)")
    sys.exit(1)
print("no internal system headers")
