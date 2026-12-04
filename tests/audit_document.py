# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Reject document/script vendors that bypass allocator and platform hooks."""
from pathlib import Path
import re
import subprocess
import sys

for archive in sys.argv[1:-1]:
    output = subprocess.check_output(["nm", "-u", archive], text=True)
    symbols = {line.split()[-1].split("@")[0].lstrip("_")
               for line in output.splitlines() if line.strip() and not line.endswith(":")}
    forbidden = symbols & {"malloc", "calloc", "realloc", "free", "malloc_size", "malloc_usable_size",
                           "fopen", "open", "read", "pread", "close", "gettimeofday", "localtime_r",
                           "clock_gettime", "pthread_create", "pthread_cond_wait", "socket", "connect", "qsort", "qsort_r"}
    assert not forbidden, (archive, forbidden)
    assert not any(re.match(r"(SDL_|cairo_|tvg_|mbedtls_|llhttp_)", name) for name in symbols), archive
source = Path(sys.argv[-1])
for path in (source / "include/aster").glob("*.h"):
    text = path.read_text()
    assert not re.search(r"\b(JSValue|JSContext|JSRuntime|SDL_Window|cairo_t|Tvg_Canvas)\b", text), path
print("PASS: HTML, DOM, script and QuickJS use explicit allocator/platform hooks; public APIs are opaque")
