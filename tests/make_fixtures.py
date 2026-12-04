# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Build test resources in the build tree only."""
from pathlib import Path
import struct
import sys
import zipfile

root = Path(sys.argv[1])
app = root / "app"
app.mkdir(parents=True, exist_ok=True)
content = {
    "index.html": b"<!doctype html><html><body>Aster</body></html>\n",
    "large.txt": ("Aster 中文 مرحبا\n" * 16000).encode(),
    "stored.bin": bytes(range(256)) * 400,
    "empty.txt": b"",
}
for name, data in content.items():
    (app / name).write_bytes(data)
with zipfile.ZipFile(root / "app.astp", "w") as archive:
    for name, data in content.items():
        archive.writestr(name, data, compress_type=zipfile.ZIP_STORED if name == "stored.bin" else zipfile.ZIP_DEFLATED)
(root / "bad.astp").write_bytes(b"not a zip")
with zipfile.ZipFile(root / "missing.astp", "w") as archive:
    archive.writestr("other.txt", b"missing entry")
for entry, output in [("stored.bin", "bad-stored.astp"), ("large.txt", "bad-deflate.astp")]:
    data = bytearray((root / "app.astp").read_bytes())
    with zipfile.ZipFile(root / "app.astp") as archive:
        info = archive.getinfo(entry)
    name_len, extra_len = struct.unpack_from("<HH", data, info.header_offset + 26)
    start = info.header_offset + 30 + name_len + extra_len
    data[start + info.compress_size // 2] ^= 0x80
    (root / output).write_bytes(data)
(root / "ready").write_text("ready\n")
style_app = root / "style-app"
style_resources = {
    "index.html": "<!doctype html><link rel=stylesheet href='./styles/base.css'><style>"
        "body{--accent:blue;font-size:20px}.dark{--accent:red}#target{color:var(--accent);width:calc(100% - 2em)}"
        "@media screen and (min-width:500px){#target{padding-left:4%}}"
        "@media (max-width:499px){#target{padding-left:3px}}"
        "</style><style media=print>#target{width:999px}</style><body><section><div id=target class=pane>text</div></section></body>",
    "styles/base.css": ".pane{width:200px;height:40px;border:1px solid currentcolor}section{display:flex}"
}
for name, value in style_resources.items():
    path = style_app / name
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(value, encoding="utf-8")
with zipfile.ZipFile(root / "style-app.astp", "w", compression=zipfile.ZIP_DEFLATED) as archive:
    for name, value in style_resources.items():
        archive.writestr(name, value.encode())
document = root / "document"
scripts = {
    "index.html": "\ufeff<!doctype html><html><head><script>\n"
        "function assert(v){if(!v)throw Error('fixture assertion')}var sequence=[];"
        "document.addEventListener('DOMContentLoaded',()=>{sequence.push('dcl');queueMicrotask(()=>sequence.push('dcl-micro'))});"
        "window.addEventListener('load',()=>{assert(document.readyState==='complete');sequence.push('load')});"
        "</script><script id=classic src='./scripts/classic.js'></script>"
        "<script defer src='./scripts/defer.js'></script>"
        "<script type=module src='./scripts/main.js'></script>"
        "<script async src='./scripts/async.js'></script></head><body><p id=after>ready</p></body></html>",
    "scripts/classic.js": "assert(document.readyState==='loading');assert(document.currentScript.id==='classic');sequence.push('classic');",
    "scripts/defer.js": "assert(document.readyState==='interactive');assert(document.getElementById('after').textContent==='ready');sequence.push('defer');",
    "scripts/value.js": "globalThis.moduleEvaluations=(globalThis.moduleEvaluations||0)+1;export let value=41;export function bump(){value++}",
    "scripts/sub/nested.js": "export {value,bump} from '../value.js';",
    "scripts/main.js": "import {value,bump} from './value.js';import {value as other} from './sub/nested.js';"
        "assert(document.currentScript===null);assert(value===41 && other===41);bump();assert(other===42);"
        "sequence.push('module-start');await Promise.resolve();globalThis.answer=value;sequence.push('module-end');",
    "scripts/async.js": "assert(document.readyState==='interactive');sequence.push('async');",
}
with zipfile.ZipFile(root / "document.astp", "w") as archive:
    for name, text in scripts.items():
        destination=document/name
        destination.parent.mkdir(parents=True, exist_ok=True)
        data=text.encode("utf-8")
        destination.write_bytes(data)
        archive.writestr(name, data, compress_type=zipfile.ZIP_DEFLATED)
