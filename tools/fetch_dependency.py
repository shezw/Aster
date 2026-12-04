# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Download a pinned dependency and print its verified local source directory."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import tarfile
import urllib.request


def fetch(name, cache):
    root = Path(__file__).resolve().parents[1]
    spec = json.loads((root / "runtime/dependencies.json").read_text())["dependencies"][name]
    cache.mkdir(parents=True, exist_ok=True)
    archive = cache / (spec["directory"] + ".tar.gz")
    if spec.get("file"):
        archive = cache / spec["file"]
    if not archive.exists():
        partial = archive.with_suffix(".part")
        with urllib.request.urlopen(spec["url"], timeout=60) as source, partial.open("wb") as target:
            shutil.copyfileobj(source, target, 65536)
        archive = partial
    if hashlib.sha256(archive.read_bytes()).hexdigest() != spec["sha256"]:
        raise RuntimeError("Checksum mismatch: " + name)
    if archive.suffix == ".part":
        final = cache / (spec.get("file") or spec["directory"] + ".tar.gz")
        archive.replace(final)
        archive = final
    dest = cache / spec["directory"]
    stamp = dest / ".aster-source-sha256"
    if not stamp.exists() or stamp.read_text() != spec["sha256"]:
        if dest.exists():
            shutil.rmtree(dest)
        dest.mkdir()
        if spec.get("file"):
            shutil.copyfile(archive, dest / spec["file"])
        else:
            with tarfile.open(archive) as package:
                for member in package.getmembers():
                    parts = member.name.split("/")[1:]
                    if not parts or not (member.isfile() or member.isdir()):
                        continue
                    if any(part in (".", "..") for part in parts) or Path(member.name).is_absolute():
                        raise RuntimeError("Unsafe archive member: " + member.name)
                    member.name = "/".join(parts)
                    package.extract(member, dest)
        stamp.write_text(spec["sha256"])
    print(dest)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("name")
    parser.add_argument("cache", type=Path)
    args = parser.parse_args()
    fetch(args.name, args.cache.resolve())
