#!/usr/bin/env python3
# Aster | A S T E R | Unified Binary Acceleration Toolchain Driver | 2026-12-08
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Unified offline build & inspection CLI for Aster binary acceleration artifacts:
  - PBT (CSSB, JSB + multi-arch NATV, PBTB app.pbt)
  - .astbc (ASBC v1 QuickJS classic bytecode sidecars)
  - .astf (static bitmap font sidecars with source TTF SHA-256 verification)
  - .astb (Kernel SLOT ABI v1 binary templates — validation & inspection)
  - .astp (ZIP_STORED zero-copy package archive)
"""
from __future__ import annotations

import argparse
from html.parser import HTMLParser
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ACCEL_EXTENSIONS = {".pbt", ".cssb", ".jsb", ".astbc", ".astb", ".astf"}
VALID_ARCHS = ("host", "arm64", "arm32", "x86_64", "riscv64", "riscv32", "none")


class _StyleCollector(HTMLParser):
    def __init__(self) -> None:
        super().__init__(convert_charrefs=False)
        self._in_style = False
        self._chunks: list[str] = []
        self.blocks: list[str] = []

    def handle_starttag(self, tag: str, attrs: list[tuple[str, str | None]]) -> None:
        if tag.lower() == "style":
            self._in_style = True
            self._chunks = []

    def handle_endtag(self, tag: str) -> None:
        if tag.lower() == "style" and self._in_style:
            self._in_style = False
            text = "".join(self._chunks)
            if text:
                self.blocks.append(text)
            self._chunks = []

    def handle_data(self, data: str) -> None:
        if self._in_style:
            self._chunks.append(data)


def _find_tool(name: str, tools_dir: Path | None, subpaths: tuple[str, ...] = ("", "runtime")) -> Path | None:
    candidates: list[Path] = []
    if tools_dir:
        for sub in subpaths:
            candidates.append((tools_dir / sub / name) if sub else (tools_dir / name))
    env_dir = os.environ.get("ASTER_TOOLS_DIR")
    if env_dir:
        base = Path(env_dir)
        for sub in subpaths:
            candidates.append((base / sub / name) if sub else (base / name))
    repo_root = Path(__file__).resolve().parent.parent
    for build_name in ("build-alpha-release-net", "build-alpha", "build"):
        for sub in ("runtime", "runtime/builtins", ""):
            candidates.append(repo_root / build_name / sub / name)
    for c in candidates:
        if c.is_file() and os.access(c, os.X_OK):
            return c.resolve()
    which = shutil.which(name)
    return Path(which).resolve() if which else None


def _iter_files(root: Path, suffixes: tuple[str, ...]) -> list[Path]:
    out: list[Path] = []
    for p in sorted(root.rglob("*")):
        if not p.is_file() or p.name.startswith("._"):
            continue
        if p.suffix.lower() in suffixes:
            out.append(p)
    return out


def _build_pbt(
    app_dir: Path,
    out_dir: Path,
    tools_dir: Path | None,
    arch: str,
    force_jit: bool,
    out_pbt: Path,
) -> bool:
    pbt_tool = _find_tool("aster-compile-pbt", tools_dir)
    css_tool = _find_tool("aster-compile-css", tools_dir)
    if not pbt_tool:
        print("error: aster-compile-pbt not found (pass --tools-dir or set ASTER_TOOLS_DIR)", file=sys.stderr)
        return False

    html_files = _iter_files(app_dir, (".html", ".htm"))
    css_files = _iter_files(app_dir, (".css",))
    js_files = _iter_files(app_dir, (".js", ".mjs"))

    bundle_args: list[str] = []
    with tempfile.TemporaryDirectory(prefix="aster-pbt-") as tmp:
        tmp_dir = Path(tmp)

        # 1. Compile CSSB entries (external stylesheets + inline <style> blocks)
        if css_tool and (css_files or html_files):
            css_idx = 0
            for cf in css_files:
                rel = cf.relative_to(app_dir).as_posix()
                out_cssb = tmp_dir / f"css_{css_idx}.cssb"
                css_idx += 1
                subprocess.run([str(css_tool), "--cssb", str(out_cssb), str(cf)], check=True)
                bundle_args.extend(["--cssb", f"{rel}={out_cssb}"])

            for hf in html_files:
                rel = hf.relative_to(app_dir).as_posix()
                parser = _StyleCollector()
                parser.feed(hf.read_text(encoding="utf-8", errors="replace"))
                for bi, block in enumerate(parser.blocks):
                    raw_css = tmp_dir / f"inline_{css_idx}.css"
                    out_cssb = tmp_dir / f"inline_{css_idx}.cssb"
                    css_idx += 1
                    raw_css.write_text(block, encoding="utf-8")
                    subprocess.run([str(css_tool), "--cssb", str(out_cssb), str(raw_css)], check=True)
                    bundle_args.extend(["--cssb", f"{rel}#style[{bi}]={out_cssb}"])
        elif not css_tool and (css_files or html_files):
            print("warning: aster-compile-css not found; skipping CSSB entries", file=sys.stderr)

        # 2. Compile JSB (+ NATV) entries
        for ji, jf in enumerate(js_files):
            rel = jf.relative_to(app_dir).as_posix()
            out_jsb = tmp_dir / f"js_{ji}.jsb"
            cmd = [
                str(pbt_tool),
                "compile-jsb",
                "--in", str(jf),
                "--out", str(out_jsb),
                "--name", rel,
                "--arch", arch,
            ]
            if jf.suffix.lower() == ".mjs":
                cmd.append("--module")
            if force_jit:
                cmd.append("--force-jit")
            subprocess.run(cmd, check=True)
            bundle_args.extend(["--jsb", f"{rel}={out_jsb}"])

        if not bundle_args:
            print(f"[accel] no CSS/JS inputs found under {app_dir}; skipping app.pbt")
            return True

        out_pbt.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run([str(pbt_tool), "bundle", "--out", str(out_pbt), *bundle_args], check=True)
        # Self-verify emitted bundle with public wire validator
        subprocess.run([str(pbt_tool), "inspect", str(out_pbt)], check=True, stdout=subprocess.DEVNULL)
        return True


def _build_astbc(
    app_dir: Path,
    out_dir: Path,
    tools_dir: Path | None,
    profile: str,
    optimize: bool,
) -> bool:
    builtin_tool = _find_tool("aster-compile-builtin", tools_dir, ("builtins", "runtime/builtins", ""))
    if not builtin_tool:
        print("error: aster-compile-builtin not found (pass --tools-dir or set ASTER_TOOLS_DIR)", file=sys.stderr)
        return False
    precompile_py = Path(__file__).resolve().parent / "precompile_app.py"
    cmd = [
        sys.executable,
        str(precompile_py),
        "--compiler", str(builtin_tool),
        "--profile", profile,
        "--out-dir", str(out_dir),
    ]
    if optimize:
        cmd.append("--optimize")
    cmd.append(str(app_dir))
    subprocess.run(cmd, check=True)
    return True


def _build_astf(app_dir: Path, out_dir: Path, tools_dir: Path | None, font_sizes: str | None) -> bool:
    font_files = _iter_files(app_dir, (".ttf", ".otf"))
    if not font_files:
        return True
    font_tool = _find_tool("aster-compile-font", tools_dir)
    if not font_tool:
        print("warning: aster-compile-font not found; skipping .astf compilation", file=sys.stderr)
        return True

    html_files = _iter_files(app_dir, (".html", ".htm"))
    css_files = _iter_files(app_dir, (".css",))

    for ff in font_files:
        rel = ff.relative_to(app_dir)
        out_astf = (out_dir / rel).with_suffix(".astf")
        out_astf.parent.mkdir(parents=True, exist_ok=True)
        cmd = [str(font_tool), "--ttf", str(ff), "--out", str(out_astf)]
        for hf in html_files:
            cmd.extend(["--html", str(hf)])
        for cf in css_files:
            cmd.extend(["--css", str(cf)])
        if font_sizes:
            cmd.extend(["--sizes", font_sizes])
        subprocess.run(cmd, check=True)
    return True


def cmd_build(args: argparse.Namespace) -> int:
    app_dir = Path(args.app_dir).resolve()
    if not app_dir.is_dir():
        print(f"error: app directory not found: {app_dir}", file=sys.stderr)
        return 1
    out_dir = Path(args.out_dir).resolve() if args.out_dir else app_dir
    tools_dir = Path(args.tools_dir).resolve() if args.tools_dir else None

    if not args.no_pbt:
        out_pbt = Path(args.out_pbt).resolve() if args.out_pbt else (out_dir / "app.pbt")
        if not _build_pbt(app_dir, out_dir, tools_dir, args.arch, args.force_jit, out_pbt):
            return 1

    if args.astbc:
        if not _build_astbc(app_dir, out_dir, tools_dir, args.profile, args.optimize):
            return 1

    if not args.no_astf:
        if not _build_astf(app_dir, out_dir, tools_dir, args.font_sizes):
            return 1

    if args.astp:
        pack_py = Path(__file__).resolve().parent / "pack.py"
        astp_out = Path(args.astp).resolve()
        astp_out.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run([sys.executable, str(pack_py), str(out_dir), str(astp_out)], check=True)

    return 0


def cmd_inspect(args: argparse.Namespace) -> int:
    target = Path(args.target).resolve()
    tools_dir = Path(args.tools_dir).resolve() if args.tools_dir else None
    pbt_tool = _find_tool("aster-compile-pbt", tools_dir)
    if not pbt_tool:
        print("error: aster-compile-pbt not found (pass --tools-dir or set ASTER_TOOLS_DIR)", file=sys.stderr)
        return 1

    if target.is_file():
        return subprocess.run([str(pbt_tool), "inspect", str(target)]).returncode

    if not target.is_dir():
        print(f"error: path not found: {target}", file=sys.stderr)
        return 1

    artifacts = _iter_files(target, tuple(sorted(ACCEL_EXTENSIONS)))
    if not artifacts:
        print(f"[inspect] no binary acceleration artifacts found under {target}")
        return 0

    failures = 0
    for art in artifacts:
        res = subprocess.run([str(pbt_tool), "inspect", str(art)])
        print("-" * 60)
        if res.returncode != 0:
            failures += 1

    print(f"[inspect] checked {len(artifacts)} artifact(s), {failures} invalid")
    return 1 if failures else 0


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        prog="aster_accel.py",
        description="Unified offline build & inspection CLI for Aster binary acceleration artifacts",
    )
    sub = parser.add_subparsers(dest="command", required=True)

    pb = sub.add_parser("build", help="Compile app binary acceleration artifacts (PBTB, .astbc, .astf, .astp)")
    pb.add_argument("app_dir", help="Application directory containing index.html / CSS / JS / fonts")
    pb.add_argument("--out-dir", default=None, help="Output directory (default: app_dir)")
    pb.add_argument("--out-pbt", default=None, help="Explicit output path for app.pbt (default: <out-dir>/app.pbt)")
    pb.add_argument("--tools-dir", default=None, help="Directory containing aster-compile-* binaries")
    pb.add_argument("--arch", default="host", choices=VALID_ARCHS,
                    help="Target NATV ISA for JSB compilation (default: host)")
    pb.add_argument("--force-jit", action="store_true", help="Force NATV emission for all eligible JS functions")
    pb.add_argument("--no-pbt", action="store_true", help="Skip PBTB (CSSB + JSB) compilation")
    pb.add_argument("--astbc", action="store_true", help="Also emit .astbc classic QuickJS bytecode sidecars")
    pb.add_argument("--profile", default="LINES", choices=("LINES", "FULL", "NONE"),
                    help="Debug profile for .astbc compilation (default: LINES)")
    pb.add_argument("--optimize", action="store_true", help="Run js_o2_opt.mjs before .astbc compilation")
    pb.add_argument("--no-astf", action="store_true", help="Skip .astf static bitmap font compilation")
    pb.add_argument("--font-sizes", default=None, help="Explicit --sizes override for aster-compile-font")
    pb.add_argument("--astp", default=None, help="Also pack output directory into a .astp archive")
    pb.set_defaults(func=cmd_build)

    pi = sub.add_parser("inspect", help="Validate & inspect binary artifacts (PBTB/CSSB/JSB/ASBC/ASTB/ASTF)")
    pi.add_argument("target", help="Artifact file or directory to validate")
    pi.add_argument("--tools-dir", default=None, help="Directory containing aster-compile-pbt")
    pi.set_defaults(func=cmd_inspect)

    args = parser.parse_args(argv)
    return args.func(args)


if __name__ == "__main__":
    raise SystemExit(main())
