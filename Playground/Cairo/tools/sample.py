# Aster | A S T E R
# Playground/Cairo/tools/sample.py | 2026-11-15
# @link: https://shezw.com
# @author: shezw
# @email: hello@shezw.com
"""Collect isolated native/profiled samples; SDL presentation is outside timing."""
import argparse
import datetime
import hashlib
import json
import pathlib
import platform
import re
import struct
import subprocess
import sys
import zlib
from report import write_report

def command_output(command):
    try:
        return subprocess.check_output(command, text=True, stderr=subprocess.STDOUT).strip()
    except (OSError, subprocess.CalledProcessError) as error:
        return str(error)

def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xffffffff)

def ppm_to_png(path):
    magic, dimensions, maximum, pixels = path.read_bytes().split(b"\n", 3)
    w, h = map(int, dimensions.split())
    if magic != b"P6" or maximum != b"255" or len(pixels) != w * h * 3:
        raise RuntimeError("Malformed image " + str(path))
    scanlines = b"".join(b"\0" + pixels[y*w*3:(y+1)*w*3] for y in range(h))
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(scanlines)) + chunk(b"IEND", b"")
    path.with_suffix(".png").write_bytes(png)
    path.unlink()

def linked_engine_bytes(map_file):
    if not map_file.exists() or sys.platform != "darwin":
        return None
    indices, total, in_symbols = set(), 0, False
    for line in map_file.read_text().splitlines():
        if "libcairo.a" in line or "libpixman-1.a" in line:
            match = re.match(r"\[\s*(\d+)\]", line)
            if match:
                indices.add(int(match.group(1)))
        if line == "# Symbols:":
            in_symbols = True
        elif line.startswith("# Dead Stripped Symbols"):
            in_symbols = False
        elif in_symbols:
            match = re.match(r"0x[0-9A-Fa-f]+\s+0x([0-9A-Fa-f]+)\s+\[\s*(\d+)\]", line)
            if match and int(match.group(2)) in indices:
                total += int(match.group(1), 16)
    return total

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", default="build/Playground/Cairo")
    parser.add_argument("--output", default="Playground/Cairo/reports/local")
    parser.add_argument("--repeats", type=int, default=3)
    parser.add_argument("--frames", type=int, default=120)
    parser.add_argument("--warmup", type=int, default=12)
    parser.add_argument("--windowed", action="store_true")
    args = parser.parse_args()
    if min(args.repeats, args.frames, args.warmup) < 1:
        parser.error("Counts must be positive")
    bindir = pathlib.Path(args.build).resolve()
    output = pathlib.Path(args.output).resolve()
    if (output / "summary.json").exists():
        parser.error("Choose a fresh output directory to preserve prior measurements")
    for d in (output, output / "raw", output / "images"):
        d.mkdir(parents=True, exist_ok=True)
    native = bindir / "cairo_play_native"
    specs = dict(line.split("\t", 1) for line in subprocess.check_output([str(native), "--list"], text=True).splitlines())
    cases = [(name, 800, 480) for name in specs]
    cases += [(name, 320, 240) for name in ("empty", "gradients", "alpha_groups", "alpha_mask", "blur")]
    metadata = {
        "recorded_at": datetime.datetime.now(datetime.timezone.utc).isoformat(),
        "host": platform.platform(), "machine": platform.machine(),
        "cpu": command_output(["sysctl", "-n", "machdep.cpu.brand_string"]) if sys.platform == "darwin" else platform.processor(),
        "compiler": command_output(["clang", "--version"]), "python": sys.version,
        "repeats": args.repeats, "frames": args.frames, "warmup": args.warmup,
        "windowed": args.windowed, "backend": "Cairo image + Pixman C paths; workers=0; explicit SIMD off; compiler auto-vectorization default; no raster-result cache",
        "native_executable_bytes": native.stat().st_size,
        "native_executable_sha256": hashlib.sha256(native.read_bytes()).hexdigest(),
        "native_size_output": command_output(["size", str(native)]),
        "linked_cairo_symbol_bytes": linked_engine_bytes(bindir / "cairo_play_native.map"),
        "provenance": json.loads((bindir.parent.parent / "deps/cairo/provenance.json").read_text())
    }
    (output / "metadata.json").write_text(json.dumps(metadata, ensure_ascii=False, indent=2) + "\n")
    raw, logs = {}, []
    for scene, w, h in cases:
        key = "{}-{}x{}".format(scene, w, h)
        samples = {"native": [], "profiled": []}
        for repeat in range(args.repeats):
            order = ("profiled", "native") if repeat % 2 == 0 else ("native", "profiled")
            for variant in order:
                executable = bindir / ("cairo_play_" + variant)
                dest = output / "raw" / "{}-{}-{}.json".format(key, variant, repeat)
                cmd = [str(executable), "--scene", scene, "--width", str(w), "--height", str(h),
                       "--frames", str(args.frames), "--warmup", str(args.warmup), "--json", str(dest)]
                if not args.windowed:
                    cmd.append("--headless")
                image = None
                if variant == "native" and repeat == 0 and w == 800:
                    image = output / "images" / (scene + ".ppm")
                    cmd += ["--image", str(image)]
                run = subprocess.run(cmd, capture_output=True, text=True)
                logs.append("$ " + " ".join(cmd) + "\n" + run.stdout + run.stderr)
                (output / "run.log").write_text("\n".join(logs))
                if run.returncode:
                    raise RuntimeError("Scene failed: " + key + "\n" + run.stderr)
                samples[variant].append(json.loads(dest.read_text()))
                if image:
                    ppm_to_png(image)
            a, b = samples["native"][-1], samples["profiled"][-1]
            if (a["first_hash"], a["final_hash"]) != (b["first_hash"], b["final_hash"]):
                raise RuntimeError("Native/profiled mismatch: " + key)
            for data in (a, b):
                terminal = data["stages"][-1]["heap"]
                startup = data["stages"][0]["heap"]
                if (terminal["failures"] or terminal["live_bytes"] != startup["live_bytes"]
                        or terminal["live_blocks"] != startup["live_blocks"]):
                    raise RuntimeError("Engine cleanup failed: " + key)
        raw[key] = samples
        print("sampled", key, flush=True)
    write_report(output, metadata, raw, specs)
    print("report", output / "REPORT.md")

if __name__ == "__main__":
    main()
