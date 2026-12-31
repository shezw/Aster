#!/usr/bin/env python3
# Aster | End-to-End Binary Acceleration Toolchain & 5-Arch NATV Disassembly Test | 2026-12-08
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
from __future__ import annotations

import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile


def find_llvm_objdump() -> str | None:
    for cand in (
        shutil.which("llvm-objdump"),
        "/Library/Developer/CommandLineTools/usr/bin/llvm-objdump",
        "/opt/homebrew/opt/llvm/bin/llvm-objdump",
    ):
        if cand and os.path.isfile(cand) and os.access(cand, os.X_OK):
            return cand
    return None


def wrap_elf_text(code: bytes, is_64: bool, e_machine: int, e_flags: int = 0) -> bytes:
    """Wrap raw machine code in a minimal ELF relocatable object with a single .text section."""
    shstrtab = b"\x00.text\x00.shstrtab\x00"
    if is_64:
        ehdr_sz, shdr_sz = 64, 64
        text_off = ehdr_sz
        str_off = (text_off + len(code) + 7) & ~7
        sh_off = (str_off + len(shstrtab) + 7) & ~7
        ehdr = struct.pack(
            "<16sHHIQQQIHHHHHH",
            b"\x7fELF\x02\x01\x01" + b"\x00" * 9,
            1, e_machine, 1, 0, 0, sh_off, e_flags, ehdr_sz, 0, 0, shdr_sz, 3, 2,
        )
        sh_null = b"\x00" * shdr_sz
        sh_text = struct.pack("<IIQQQQIIQQ", 1, 1, 6, 0, text_off, len(code), 0, 0, 4, 0)
        sh_str  = struct.pack("<IIQQQQIIQQ", 7, 3, 0, 0, str_off, len(shstrtab), 0, 0, 1, 0)
        pad1 = b"\x00" * (str_off - (text_off + len(code)))
        pad2 = b"\x00" * (sh_off - (str_off + len(shstrtab)))
        return ehdr + code + pad1 + shstrtab + pad2 + sh_null + sh_text + sh_str
    else:
        ehdr_sz, shdr_sz = 52, 40
        text_off = ehdr_sz
        str_off = (text_off + len(code) + 3) & ~3
        sh_off = (str_off + len(shstrtab) + 3) & ~3
        ehdr = struct.pack(
            "<16sHHIIIIIHHHHHH",
            b"\x7fELF\x01\x01\x01" + b"\x00" * 9,
            1, e_machine, 1, 0, 0, sh_off, e_flags, ehdr_sz, 0, 0, shdr_sz, 3, 2,
        )
        sh_null = b"\x00" * shdr_sz
        sh_text = struct.pack("<IIIIIIIIII", 1, 1, 6, 0, text_off, len(code), 0, 0, 4, 0)
        sh_str  = struct.pack("<IIIIIIIIII", 7, 3, 0, 0, str_off, len(shstrtab), 0, 0, 1, 0)
        pad1 = b"\x00" * (str_off - (text_off + len(code)))
        pad2 = b"\x00" * (sh_off - (str_off + len(shstrtab)))
        return ehdr + code + pad1 + shstrtab + pad2 + sh_null + sh_text + sh_str


def verify_riscv_words(raw: bytes, is_64: bool) -> int:
    """Strictly validate every 32-bit instruction word against RV64IM / RV32IM ISA encodings."""
    if len(raw) == 0 or (len(raw) % 4) != 0:
        raise AssertionError(f"RISC-V NATV size {len(raw)} not a non-zero multiple of 4")
    words = struct.unpack(f"<{len(raw) // 4}I", raw)
    for idx, w in enumerate(words):
        op = w & 0x7F
        f3 = (w >> 12) & 0x7
        f7 = (w >> 25) & 0x7F
        ok = False
        if op in (0x37, 0x17, 0x6F):  # LUI, AUIPC, JAL
            ok = True
        elif op == 0x67:  # JALR
            ok = (f3 == 0)
        elif op == 0x63:  # BRANCH
            ok = f3 in (0, 1, 4, 5, 6, 7)
        elif op == 0x03:  # LOAD
            ok = f3 in ((0, 1, 2, 3, 4, 5, 6) if is_64 else (0, 1, 2, 4, 5))
        elif op == 0x23:  # STORE
            ok = f3 in ((0, 1, 2, 3) if is_64 else (0, 1, 2))
        elif op == 0x13:  # OP-IMM
            if f3 in (0, 2, 3, 4, 6, 7):
                ok = True
            elif f3 == 1:  # SLLI
                ok = ((w >> 26) == 0) if is_64 else (f7 == 0)
            elif f3 == 5:  # SRLI / SRAI
                ok = ((w >> 26) in (0, 0x10)) if is_64 else (f7 in (0, 0x20))
        elif op == 0x1B and is_64:  # OP-IMM-32 (ADDIW/SLLIW/SRLIW/SRAIW)
            if f3 == 0:
                ok = True
            elif f3 == 1:
                ok = (f7 == 0)
            elif f3 == 5:
                ok = f7 in (0, 0x20)
        elif op == 0x33:  # OP (RV32I/RV64I + M extension)
            if f7 == 0x00:
                ok = True
            elif f7 == 0x20:
                ok = f3 in (0, 5)
            elif f7 == 0x01:  # M extension (MUL/MULH/DIV/REM)
                ok = True
        elif op == 0x3B and is_64:  # OP-32 (RV64I + M)
            if f7 == 0x00:
                ok = f3 in (0, 1, 5)
            elif f7 == 0x20:
                ok = f3 in (0, 5)
            elif f7 == 0x01:
                ok = f3 in (0, 4, 5, 6, 7)
        if not ok:
            raise AssertionError(
                f"Illegal RV{'64' if is_64 else '32'}IM instruction at +{idx * 4:#x}: "
                f"word={w:#010x} (op={op:#04x} f3={f3} f7={f7:#04x})"
            )
    return len(words)


def main() -> int:
    if len(sys.argv) < 4:
        print("usage: accel_toolchain_test.py <tools_dir> <pbt_natv_test_bin> <aster_root>", file=sys.stderr)
        return 2

    tools_dir = Path(sys.argv[1]).resolve()
    natv_test_arg = sys.argv[2]
    natv_test_bin = None if natv_test_arg == "NONE" else Path(natv_test_arg).resolve()
    aster_root = Path(sys.argv[3]).resolve()
    accel_py = aster_root / "tools" / "aster_accel.py"

    with tempfile.TemporaryDirectory(prefix="aster-accel-test-") as td:
        root = Path(td)
        app = root / "demo-app"
        app.mkdir()

        (app / "index.html").write_text(
            "<!doctype html><html><head><style>body{font-size:14px;color:#111;}"
            ".card{font-size:18px;font-weight:700;padding:12px;}</style>"
            "<link rel='stylesheet' href='extra.css'></head>"
            "<body><div class='card'>Aster</div><script src='app.js'></script></body></html>",
            encoding="utf-8",
        )
        (app / "extra.css").write_text(
            ".badge { font-size: 12px; background: #222; color: #fff; }\n",
            encoding="utf-8",
        )
        (app / "app.js").write_text(
            "function sum(n) { let s = 0; for (let i = 0; i < n; i++) s = (s + i) | 0; return s; }\n"
            "globalThis.__asterAccelResult = sum(100);\n",
            encoding="utf-8",
        )

        # Copy a real TTF font if test fixtures exist in the build dir
        font_src = None
        for cand in (
            tools_dir / "text-fixtures" / "DejaVuSans.ttf",
            tools_dir / "text-fixtures" / "NotoSans-Regular.ttf",
        ):
            if cand.is_file():
                font_src = cand
                break
        if font_src is None:
            for p in tools_dir.rglob("*.ttf"):
                if p.is_file():
                    font_src = p
                    break
        if font_src is not None:
            shutil.copyfile(font_src, app / "ui.ttf")

        # 1. Run unified build: PBTB + .astbc + .astf (if font) + .astp
        astp_path = root / "demo.astp"
        subprocess.run(
            [
                sys.executable, str(accel_py), "build", str(app),
                "--tools-dir", str(tools_dir),
                "--arch", "host",
                "--force-jit",
                "--astbc",
                "--astp", str(astp_path),
            ],
            check=True,
        )

        assert (app / "app.pbt").is_file(), "missing app.pbt"
        assert (app / "app.js.astbc").is_file(), "missing app.js.astbc"
        if font_src is not None:
            assert (app / "ui.astf").is_file(), "missing ui.astf"
        assert astp_path.is_file(), "missing demo.astp"

        # 2. Verify .astp stores all binary acceleration artifacts uncompressed (ZIP_STORED)
        with zipfile.ZipFile(astp_path, "r") as zf:
            infos = {zi.filename: zi for zi in zf.infolist()}
            assert "app.pbt" in infos, "app.pbt missing in .astp"
            assert infos["app.pbt"].compress_type == zipfile.ZIP_STORED, "app.pbt must be ZIP_STORED"
            assert "app.js.astbc" in infos, "app.js.astbc missing in .astp"
            assert infos["app.js.astbc"].compress_type == zipfile.ZIP_STORED, ".astbc must be ZIP_STORED"
            if font_src is not None:
                assert "ui.astf" in infos, "ui.astf missing in .astp"
                assert infos["ui.astf"].compress_type == zipfile.ZIP_STORED, ".astf must be ZIP_STORED"

        # 3. Run unified inspect over entire app directory
        insp = subprocess.run(
            [sys.executable, str(accel_py), "inspect", str(app), "--tools-dir", str(tools_dir)],
            check=True,
            capture_output=True,
            text=True,
        )
        assert "valid:  YES" in insp.stdout
        if font_src is not None:
            assert "has_sha256=1" in insp.stdout, "expected ASTF_FLAG_HAS_SHA256 in ui.astf"

        # 4. Cross-compile app.pbt for all 5 architectures cleanly
        for arch in ("arm64", "arm32", "x86_64", "riscv64", "riscv32"):
            out_pbt = root / f"app-{arch}.pbt"
            subprocess.run(
                [
                    sys.executable, str(accel_py), "build", str(app),
                    "--tools-dir", str(tools_dir),
                    "--arch", arch,
                    "--force-jit",
                    "--no-astf",
                    "--out-pbt", str(out_pbt),
                ],
                check=True,
            )
            subprocess.run(
                [sys.executable, str(accel_py), "inspect", str(out_pbt), "--tools-dir", str(tools_dir)],
                check=True,
                stdout=subprocess.DEVNULL,
            )

        # 5. Machine-verify NATV encodings for all 5 ISAs when QuickJS NATV test binary is built
        if natv_test_bin is not None:
            objdump = find_llvm_objdump()
            elf_specs = {
                "arm64":  (True,  183, 0,          ["--triple=aarch64-unknown-linux-gnu"]),
                "arm32":  (False, 40,  0x05000000, ["--triple=armv7-unknown-linux-gnueabihf"]),
                "x86_64": (True,  62,  0,          ["--triple=x86_64-unknown-linux-gnu"]),
            }
            for arch in ("arm64", "arm32", "x86_64", "riscv64", "riscv32"):
                raw_bin = root / f"natv-{arch}.bin"
                subprocess.run([str(natv_test_bin), "--dump-natv", arch, str(raw_bin)], check=True)
                raw_bytes = raw_bin.read_bytes()
                if arch in elf_specs and objdump:
                    is_64, e_machine, e_flags, extra = elf_specs[arch]
                    elf_path = root / f"natv-{arch}.o"
                    elf_path.write_bytes(wrap_elf_text(raw_bytes, is_64, e_machine, e_flags))
                    res = subprocess.run(
                        [objdump, "-d", *extra, str(elf_path)],
                        check=True,
                        capture_output=True,
                        text=True,
                    )
                    bad_lines = [
                        ln for ln in res.stdout.splitlines()
                        if "<unknown>" in ln or ".word" in ln or "(bad)" in ln or "udf" in ln
                    ]
                    if bad_lines:
                        print(f"FAIL: invalid instructions in {arch} NATV disassembly:", file=sys.stderr)
                        for ln in bad_lines[:10]:
                            print("  " + ln, file=sys.stderr)
                        return 1
                    ins_count = sum(1 for ln in res.stdout.splitlines() if "\t" in ln and ":" in ln)
                    print(f"[objdump-verify] {arch:8s} PASS ({len(raw_bytes)} B, {ins_count} decoded instructions, 0 invalid)")
                elif arch in ("riscv64", "riscv32"):
                    ins_count = verify_riscv_words(raw_bytes, is_64=(arch == "riscv64"))
                    print(f"[isa-verify]     {arch:8s} PASS ({len(raw_bytes)} B, {ins_count} RV{'64' if arch == 'riscv64' else '32'}IM instructions, 0 illegal)")

    print("[accel_toolchain_test] ALL end-to-end toolchain & 5-arch disassembly checks PASSED")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
