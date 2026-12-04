# Aster | A S T E R
# Playground/ThorVG/tools/prepare_thorvg.py | 2026-11-15
# @link: https://shezw.com
# @author: shezw
# @email: hello@shezw.com
"""Fetch a pinned archive and make a separate, allocator-only instrumented copy."""
import hashlib
import json
import pathlib
import re
import shutil
import sys
import tarfile
import urllib.request

COMMIT = "b004a778f53a5df61f06be45748761ae42c52dda"
SHA256 = "975920be9ca4539498358e9bc744d4df291ab7024421e9a48267e8b62c93102f"
URL = "https://codeload.github.com/thorvg/thorvg/tar.gz/" + COMMIT
cache = pathlib.Path(sys.argv[1]).resolve()
cache.mkdir(parents=True, exist_ok=True)
archive = cache / "thorvg-1.1.2.tar.gz"
if not archive.exists():
    partial = archive.with_suffix(".part")
    urllib.request.urlretrieve(URL, partial)
    if hashlib.sha256(partial.read_bytes()).hexdigest() != SHA256:
        raise SystemExit("ThorVG archive checksum mismatch")
    partial.replace(archive)
if hashlib.sha256(archive.read_bytes()).hexdigest() != SHA256:
    raise SystemExit("ThorVG archive checksum mismatch")
source = cache / ("thorvg-" + COMMIT)
if not source.exists():
    with tarfile.open(archive) as package:
        for entry in package.getmembers():
            target = (cache / entry.name).resolve()
            if cache not in target.parents or not (entry.isfile() or entry.isdir()):
                raise SystemExit("Unsafe source archive member: " + entry.name)
        package.extractall(cache)
profiled = cache / "thorvg-profiled"
stamp = profiled / ".aster-profile-v1"
if not stamp.exists():
    if profiled.exists():
        shutil.rmtree(profiled)
    shutil.copytree(source, profiled)
    allocator = profiled / "src/common/tvgAllocator.h"
    text = allocator.read_text()
    text = text.replace("#include <cstddef>", '#include <cstddef>\n#include "profile.h"')
    for name in ("malloc", "calloc", "realloc", "free"):
        old = "std::" + name + "("
        if text.count(old) != 1:
            raise SystemExit("Unexpected upstream allocator: " + name)
        text = text.replace(old, "ap_" + name + "(")
    allocator.write_text(text)
    stamp.write_text(COMMIT + "\n")

# Audit all enabled sources, including headers. Allocation entry points must
# remain centralized; member .free() calls and the wrapper's declarations
# are not libc calls.
enabled = [source / "src/common", source / "src/renderer",
           source / "src/renderer/cpu_engine", source / "src/loaders/raw",
           source / "src/bindings/capi"]
unexpected = []
for directory in enabled:
    for path in directory.iterdir():
        if path.suffix not in (".cpp", ".h") or path.name in ("tvgAllocator.h", "tvgInlist.h"):
            continue
        for number, line in enumerate(path.read_text().splitlines(), 1):
            code = line.split("//", 1)[0]
            if re.search(r"(?<![\w:.])(?:std::)?(?:malloc|calloc|realloc|free|strdup|strndup|aligned_alloc|posix_memalign)\s*(?:<[^>]+>)?\s*\(", code):
                unexpected.append(str(path.relative_to(source)) + ":" + str(number))
if unexpected:
    raise SystemExit("Uninstrumented allocator calls: " + ", ".join(unexpected))
(cache / "provenance.json").write_text(json.dumps({
    "version": "1.1.2", "commit": COMMIT, "archive_sha256": SHA256,
    "source_url": URL, "instrumentation": "tvgAllocator.h wrappers only",
    "allocation_audit": "passed", "threads": False, "simd": False,
    "svg": False, "lottie": False, "file_io": False,
    "notes": "Upstream defines global new/delete and new[]/delete[] via tvgAllocator."
}, indent=2) + "\n")
print("ThorVG 1.1.2 verified; native + allocator-instrumented copies ready")
