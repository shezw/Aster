# Aster | A S T E R | 2026-11-28
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Precompile local classic JS files into verified .astbc bytecode artifacts."""
import argparse
import hashlib
from pathlib import Path
import struct
import subprocess
import sys

MAGIC = b"ASBC"
FORMAT_VERSION = 1
QJS_VERSION = b"20260604"
PROFILES = {"LINES": 1, "FULL": 2, "NONE": 3}
HEADER_FMT = "<4sIIIQ32s8s"
assert struct.calcsize(HEADER_FMT) == 64


def compile_file(compiler: Path, source: Path, logical_name: str,
                 output: Path, profile: str, optimize: bool = False) -> tuple[int, int, str]:
    data = source.read_bytes()
    sha256 = hashlib.sha256(data).digest()
    compile_data = data
    if optimize:
        opt_tool = Path(__file__).resolve().parent / "js_o2_opt.mjs"
        if not opt_tool.is_file():
            raise RuntimeError(f"O2 optimizer not found: {opt_tool}")
        tmp_js = output.with_suffix(".o2.js")
        tmp_js.parent.mkdir(parents=True, exist_ok=True)
        try:
            subprocess.run(["node", str(opt_tool), str(source), str(tmp_js), "--stats"], check=True)
            compile_data = tmp_js.read_bytes()
        finally:
            if tmp_js.exists():
                tmp_js.unlink()
    bytecode = subprocess.run(
        [str(compiler), logical_name, str(len(compile_data)), profile],
        input=compile_data,
        stdout=subprocess.PIPE,
        check=True,
    ).stdout
    flags = 1 | (PROFILES[profile] << 1)  # bit 0: little-endian
    header = struct.pack(
        HEADER_FMT,
        MAGIC,
        FORMAT_VERSION,
        flags,
        len(bytecode),
        len(data),
        sha256,
        QJS_VERSION,
    )
    output.parent.mkdir(parents=True, exist_ok=True)
    tmp = output.with_suffix(output.suffix + ".tmp")
    tmp.write_bytes(header + bytecode)
    tmp.replace(output)
    return len(data), len(header) + len(bytecode), sha256.hex()[:12]


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiler", required=True, help="Path to aster-compile-builtin")
    parser.add_argument("--css-compiler", default=None,
                        help="Optional path to aster-compile-css to emit styles.astc (auto-detected beside --compiler if present)")
    parser.add_argument("--profile", default="LINES", choices=sorted(PROFILES),
                        help="Debug metadata profile (default: LINES)")
    parser.add_argument("--out-dir", default=None,
                        help="Output directory for .astbc files (default: alongside source)")
    parser.add_argument("--file", action="append", default=[],
                        help="Relative JS file path(s) inside app_dir (default: all *.js)")
    parser.add_argument("--optimize", action="store_true",
                        help="Run offline JS -O2/-Os static AST optimizer (js_o2_opt.mjs) before bytecode compilation")
    parser.add_argument("app_dir", help="Local application directory")
    args = parser.parse_args()

    compiler = Path(args.compiler).resolve()
    app_dir = Path(args.app_dir).resolve()
    out_dir = Path(args.out_dir).resolve() if args.out_dir else app_dir
    if not compiler.is_file():
        print(f"error: compiler not found: {compiler}", file=sys.stderr)
        return 1
    if not app_dir.is_dir():
        print(f"error: app directory not found: {app_dir}", file=sys.stderr)
        return 1

    if args.file:
        rel_files = [Path(f) for f in args.file]
    else:
        rel_files = sorted(
            p.relative_to(app_dir)
            for p in app_dir.rglob("*.js")
            if p.is_file() and not p.name.startswith("._")
        )
    if not rel_files:
        print(f"warning: no .js files found under {app_dir}", file=sys.stderr)
        return 0

    for rel in rel_files:
        src = app_dir / rel
        if not src.is_file():
            print(f"error: script not found: {src}", file=sys.stderr)
            return 1
        logical = rel.as_posix()
        dst = out_dir / (logical + ".astbc")
        src_n, bc_n, digest = compile_file(compiler, src, logical, dst, args.profile, optimize=args.optimize)
        print(f"[precompile] {logical} ({args.profile}): {src_n} B -> {bc_n} B (sha256={digest}..) => {dst}")

    css_compiler = Path(args.css_compiler).resolve() if args.css_compiler else (compiler.parent / "aster-compile-css")
    if css_compiler.is_file():
        css_inputs = []
        index_html = app_dir / "index.html"
        if index_html.is_file():
            css_inputs.extend(["--html", str(index_html)])
        for p in sorted(app_dir.rglob("*.css")):
            if p.is_file() and not p.name.startswith("._"):
                css_inputs.append(str(p))
        if css_inputs:
            astc_out = out_dir / "styles.astc"
            subprocess.run([str(css_compiler), str(astc_out), *css_inputs], check=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
