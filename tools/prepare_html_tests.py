# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Fetch the complete pinned WPT tree-construction data and verify Git blob IDs."""
import concurrent.futures
import hashlib
import json
from pathlib import Path
import os
import sys
import urllib.request

if os.environ.get("ASTER_SKIP_WPT_PREPARE") == "1":
    Path(sys.argv[1]).mkdir(parents=True, exist_ok=True)
    sys.exit(0)

root = Path(__file__).resolve().parents[1]
manifest = json.loads((root / "tests/html-corpus.json").read_text())
destination = Path(sys.argv[1])
destination.mkdir(parents=True, exist_ok=True)

def fetch(spec):
    path = destination / Path(spec["path"]).name
    if not path.exists():
        with urllib.request.urlopen(spec["url"], timeout=60) as stream:
            data = stream.read()
    else:
        data = path.read_bytes()
    digest = hashlib.sha1(b"blob " + str(len(data)).encode() + b"\0" + data).hexdigest()
    if digest != spec["git_blob_sha"]:
        raise RuntimeError("WPT Git blob mismatch: " + spec["path"])
    if not path.exists():
        path.write_bytes(data)
    return dict(path=spec["path"], sha256=hashlib.sha256(data).hexdigest(), bytes=len(data))

with concurrent.futures.ThreadPoolExecutor(max_workers=4) as executor:
    records = list(executor.map(fetch, manifest["files"]))
(destination / "verified.json").write_text(json.dumps(dict(commit=manifest["commit"], files=records), indent=2) + "\n")
print("Verified", len(records), "WPT parser resource files at", manifest["commit"])
