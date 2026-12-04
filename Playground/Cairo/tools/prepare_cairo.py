# Aster | A S T E R
# Playground/Cairo/tools/prepare_cairo.py | 2026-11-15
# @link: https://shezw.com
# @author: shezw
# @email: hello@shezw.com
"""Build pinned, image-only Cairo + scalar Pixman, native and allocation-instrumented."""
import argparse
import hashlib
import json
import os
import pathlib
import shutil
import subprocess
import sys
import tarfile
import venv

COMMIT = "018b3424a10ecd37450360f21454ecf0f3007e17"
SOURCES = [
    {"name": "cairo", "version": "1.18.6", "commit": COMMIT,
     "archive": "cairo-github.tar.gz", "directory": "cairo-" + COMMIT,
     "url": "https://codeload.github.com/NoMercy-CI-Mirrors/cairo/tar.gz/" + COMMIT,
     "sha256": "f615e47542b78fb6fd8cb0114c627ea7a61bb4c997ef69682a9c2d71fe3b25d9",
     "upstream": "https://www.cairographics.org/news/cairo-1.18.6/"},
    {"name": "pixman", "version": "0.46.4", "archive": "pixman-0.46.4.tar.xz",
     "directory": "pixman-0.46.4", "url": "https://cairographics.org/releases/pixman-0.46.4.tar.xz",
     "sha256": "a098c33924754ad43f981b740f6d576c70f9ed1006e12221b1845431ebce1239",
     "sha512": "83b133e7969ba34f883f4e08dcc5d388c4397f43ce836c191c05945fe77c16ff501d531600780c12678a0d08105828a6bdeff2156b63f9c1a84087bc7f40ae9f"},
]

def run(command, **kw):
    print("+", " ".join(map(str, command)), flush=True)
    subprocess.run(list(map(str, command)), check=True, **kw)

def extract(base, spec):
    archive = base / spec["archive"]
    if not archive.exists() or hashlib.sha256(archive.read_bytes()).hexdigest() != spec["sha256"]:
        temporary = archive.with_suffix(archive.suffix + ".part")
        run(["curl", "-L", "--fail", "--connect-timeout", "20", "--max-time", "300",
             "--retry", "2", "--output", temporary, spec["url"]])
        if hashlib.sha256(temporary.read_bytes()).hexdigest() != spec["sha256"]:
            raise RuntimeError("Source checksum mismatch: " + spec["name"])
        temporary.replace(archive)
    root = base / spec["directory"]
    if not root.exists():
        with tarfile.open(archive) as tar:
            regular = []
            for item in tar.getmembers():
                destination = (base / item.name).resolve()
                if base not in destination.parents:
                    raise RuntimeError("Unsafe archive member: " + item.name)
                if item.isfile() or item.isdir():
                    regular.append(item)
                elif not item.issym():
                    raise RuntimeError("Unsupported archive member: " + item.name)
                # Unused upstream CI symlinks are deliberately omitted.
            tar.extractall(base, members=regular)
    return root

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("build", type=pathlib.Path)
    parser.add_argument("--disable-autovector", action="store_true")
    parser.add_argument("--system-tools", action="store_true")
    args = parser.parse_args()
    build = args.build.resolve()
    base = build / "deps/cairo"
    base.mkdir(parents=True, exist_ok=True)
    play = pathlib.Path(__file__).resolve().parents[1]
    common = play.parent / "ThorVG/src"
    toolenv = build / "cairo-tools"
    if not args.system_tools and not (toolenv / "bin/python").exists():
        venv.EnvBuilder(with_pip=True).create(toolenv)
    if not args.system_tools and (not (toolenv / "bin/meson").exists() or not (toolenv / "bin/ninja").exists()):
        run([toolenv / "bin/python", "-m", "pip", "install", "meson==1.10.0", "ninja==1.13.0"])
    env = os.environ.copy()
    if not args.system_tools:
        env["PATH"] = str(toolenv / "bin") + os.pathsep + env.get("PATH", "")
    meson, ninja = shutil.which("meson", path=env["PATH"]), shutil.which("ninja", path=env["PATH"])
    if not meson or not ninja:
        raise RuntimeError("Meson and Ninja are required")
    cairo, pixman = [extract(base, spec) for spec in SOURCES]
    flags = ["-O3", "-fno-math-errno", "-ffunction-sections", "-fdata-sections", "-DCAIRO_NO_MUTEX=1"]
    if args.disable_autovector:
        flags += ["-fno-vectorize", "-fno-slp-vectorize"]
    options = ["--buildtype=release", "--default-library=static", "--wrap-mode=nodownload",
               "--force-fallback-for=pixman-1", "-Dauto_features=disabled", "-Dgtk_doc=false",
               "-Dpixman:tls=enabled", "-Dc_args=" + json.dumps(flags)]
    redirect = ["-include", str(play / "src/allocator_redirect.h"), "-I" + str(common)]
    for variant in ("native", "profiled"):
        src, dest = base / (variant + "-source"), base / (variant + "-build")
        if not src.exists():
            shutil.copytree(cairo, src, ignore=shutil.ignore_patterns("test", "perf", "doc", ".gitlab-ci*"))
            shutil.copytree(pixman, src / "subprojects/pixman")
            if variant == "profiled":
                for path in (src / "src/meson.build", src / "subprojects/pixman/pixman/meson.build"):
                    path.write_text("add_project_arguments(" + repr(redirect) + ", language: 'c')\n" + path.read_text())
        # Upstream's wrap names another versioned directory; use our verified copy.
        wrap = src / "subprojects/pixman.wrap"
        if wrap.exists():
            wrap.unlink()
        configured = (dest / "aster-options.json")
        if not (dest / "build.ninja").exists():
            run([meson, "setup", dest, src] + options, env=env)
        elif not configured.exists() or json.loads(configured.read_text()) != options:
            run([meson, "setup", "--reconfigure", dest, src] + options, env=env)
        configured.write_text(json.dumps(options))
        run([ninja, "-C", dest, "-j", str(min(8, os.cpu_count() or 2)),
             "src/libcairo.a", "subprojects/pixman/pixman/libpixman-1.a"], env=env)
    provenance = {"sources": SOURCES, "meson_options": options,
                  "instrumentation": "Only profiled target compile arguments redirect malloc/calloc/realloc/free/strdup/strndup; no renderer code changes",
                  "scope": "Single render thread; no Cairo mutex, explicit Pixman SIMD disabled; compiler auto-vectorization " + ("disabled" if args.disable_autovector else "enabled"),
                  "build_tools": {"meson": subprocess.check_output([meson,"--version"],text=True).strip(),
                                  "ninja": subprocess.check_output([ninja,"--version"],text=True).strip()},
                  "scene_reference_sha256": hashlib.sha256((play.parent / "ThorVG/src/scenes.c").read_bytes()).hexdigest()}
    (base / "provenance.json").write_text(json.dumps(provenance, indent=2) + "\n")

if __name__ == "__main__":
    main()
