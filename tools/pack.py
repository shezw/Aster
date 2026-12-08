# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Create a deterministic .astp ZIP; store fonts for direct random access."""
import argparse
from pathlib import Path
import zipfile


def pack(source, destination):
    source = Path(source).resolve()
    destination = Path(destination).resolve()
    if not (source / "index.html").is_file():
        raise ValueError("application must contain index.html")
    files = sorted(p for p in source.rglob("*") if p.is_file())
    if destination in files or source == destination.parent or source in destination.parents:
        raise ValueError("output archive must be outside the application directory")
    destination.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(destination, "w") as archive:
        for path in files:
            if path.is_symlink():
                raise ValueError("package symlinks are not supported")
            info = zipfile.ZipInfo(path.relative_to(source).as_posix(), (1980, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_STORED if path.suffix.lower() in {
                ".ttf", ".otf", ".woff2", ".astc", ".astbc", ".astf", ".astb", ".cssb", ".jsb", ".pbt"
            } else zipfile.ZIP_DEFLATED
            info.external_attr = 0o100644 << 16
            with path.open("rb") as src, archive.open(info, "w") as dst:
                while True:
                    chunk = src.read(65536)
                    if not chunk:
                        break
                    dst.write(chunk)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source")
    parser.add_argument("destination")
    args = parser.parse_args()
    pack(args.source, args.destination)
