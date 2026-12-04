# Aster | A S T E R
# Playground/Cairo/tools/audit_allocators.py | 2026-11-15
# @link: https://shezw.com
# @author: shezw
# @email: hello@shezw.com
"""Fail if instrumented archives still refer directly to libc heap entry points."""
import json
import pathlib
import re
import subprocess
import sys

base = pathlib.Path(sys.argv[1]) / "deps/cairo/profiled-build"
unwrapped = {"malloc", "calloc", "realloc", "free", "strdup", "strndup",
             "posix_memalign", "aligned_alloc", "memalign", "valloc", "mmap", "munmap"}
result = {}
for path in (base / "src/libcairo.a", base / "subprojects/pixman/pixman/libpixman-1.a"):
    output = subprocess.check_output(["nm", "-u", str(path)], text=True, stderr=subprocess.DEVNULL)
    # Apple nm -u prints bare names; GNU nm -u prefixes each with U.
    names = set(re.findall(r"^\s*(?:U\s+)?_?(\w+)\s*$", output, re.M))
    if names & unwrapped:
        raise RuntimeError("Uninstrumented allocation references in {}: {}".format(path, names & unwrapped))
    redirected = sorted(n for n in names if n.startswith(("ac_", "ap_")))
    assert "ac_malloc" in names and "ap_free" in names, str(path)
    result[path.name] = redirected
print(json.dumps(result, indent=2))
