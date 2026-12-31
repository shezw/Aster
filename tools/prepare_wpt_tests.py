# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Fetch/verify a pinned WPT subset without editing upstream expectations."""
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
manifest = json.loads(Path(sys.argv[2]).read_text())
destination = Path(sys.argv[1]); destination.mkdir(parents=True, exist_ok=True)
specs = manifest['files'] + manifest.get('resources', [])
def cache_name(spec):
    return Path(spec['path']) if manifest.get('tree_cache') else Path(spec['path']).name

assert len({cache_name(s) for s in specs}) == len(specs)

def fetch(spec):
    path = destination / cache_name(spec)
    path.parent.mkdir(parents=True, exist_ok=True)
    if path.exists(): data = path.read_bytes()
    else:
        with urllib.request.urlopen(spec['url'], timeout=30) as stream: data = stream.read()
    if hashlib.sha1(b'blob ' + str(len(data)).encode() + b'\0' + data).hexdigest() != spec['git_blob_sha']:
        raise RuntimeError('WPT blob mismatch: ' + spec['path'])
    if not path.exists(): path.write_bytes(data)
    return dict(path=spec['path'], bytes=len(data), sha256=hashlib.sha256(data).hexdigest())

with concurrent.futures.ThreadPoolExecutor(max_workers=4) as executor:
    records = list(executor.map(fetch, specs))
(destination / 'verified.json').write_text(json.dumps(dict(commit=manifest['commit'], files=records), indent=2) + '\n')
print('Verified', len(records), 'WPT resources at', manifest['commit'])
