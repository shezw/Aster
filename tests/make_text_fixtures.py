# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Pin full fonts on disk; the runtime must stream them rather than preload them."""
from pathlib import Path
import hashlib
import json
import shutil
import struct
import sys
import urllib.request
import zipfile
import zlib

root, cache = map(Path, sys.argv[1:])
app = root / "app"
app.mkdir(parents=True, exist_ok=True)
cache.mkdir(parents=True, exist_ok=True)
(app / "index.html").write_text("<!doctype html><title>Aster text fixtures</title>\n")
for item in json.loads(Path(__file__).with_name("font-assets.json").read_text())["files"]:
    target = cache / item["name"]
    if not target.exists() or hashlib.sha256(target.read_bytes()).hexdigest() != item["sha256"]:
        data = urllib.request.urlopen(item["url"]).read()
        if hashlib.sha256(data).hexdigest() != item["sha256"]:
            raise RuntimeError("Font checksum mismatch: " + item["name"])
        target.write_bytes(data)
    shutil.copyfile(target, app / item["name"])

def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

# Straight RGBA: opaque red, half green, transparent blue, opaque white.
rgba = b"\xff\x00\x00\xff\x00\xff\x00\x80\x00\x00\xff\x00\xff\xff\xff\xff"
png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 2, 2, 8, 6, 0, 0, 0))
png += chunk(b"IDAT", zlib.compress(b"\0" + rgba[:8] + b"\0" + rgba[8:])) + chunk(b"IEND", b"")
(app / "pixels.png").write_bytes(png)
(app / "truncated.png").write_bytes(png[:40])
(app / "invalid.png").write_bytes(b"this is not a PNG")
icons = Path(__file__).parent / "assets/icon-fonts"
for item in json.loads((icons / "manifest.json").read_text())["files"]:
    asset = icons / item["name"]
    if hashlib.sha256(asset.read_bytes()).hexdigest() != item["sha256"]:
        raise RuntimeError("Icon font checksum mismatch: " + item["name"])
    shutil.copyfile(asset, app / item["name"])
with zipfile.ZipFile(root / "app.astp", "w") as archive:
    for path in sorted(app.iterdir()):
        archive.write(path, path.name, compress_type=zipfile.ZIP_STORED if path.suffix in (".ttf", ".otf", ".woff2") else zipfile.ZIP_DEFLATED)
with zipfile.ZipFile(root / "compressed-font.astp", "w", zipfile.ZIP_DEFLATED) as archive:
    archive.write(app / "index.html", "index.html")
    archive.write(app / "NotoSans-Regular.ttf", "NotoSans-Regular.ttf")
(root / "ready").write_text("ready\n")
