#!/usr/bin/env python3
# Aster | Headless Meditation Gate Runner for Three.js, WebGPU & CSS 3D Showcases | 2026-12-31
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run Three.js WebGL2, WebGPU Compute+3D, and CSS 3D showcases in Meditation across Roman & GPU backends."""

import argparse
import json
import math
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile
import zlib


REPO_ROOT = Path(__file__).resolve().parent.parent

SHOWCASES = {
    "threejs-showcase": {
        "dir": REPO_ROOT / "examples" / "threejs-showcase",
        "viewport": (640, 530),
        "gate_tag": "THREE_GATE",
    },
    "webgpu-compute": {
        "dir": REPO_ROOT / "examples" / "webgpu-compute",
        "viewport": (800, 600),
        "gate_tag": "WEBGPU_GATE",
    },
    "css3d-showcase": {
        "dir": REPO_ROOT / "examples" / "css3d-showcase",
        "viewport": (800, 600),
        "gate_tag": "CSS3D_GATE",
    },
}


def unpremultiply_channel(c: int, a: int) -> int:
    if a <= 0:
        return 0
    if a >= 255:
        return c
    return min(255, (c * 255 + (a // 2)) // a)


def decode_argb_dump(raw_bytes: bytes, width: int, height: int) -> bytes:
    expected = width * height * 4
    if len(raw_bytes) != expected:
        raise ValueError(f"Expected {expected} ARGB bytes for {width}x{height}, got {len(raw_bytes)}")
    rgba = bytearray(expected)
    words = struct.unpack(f"<{width * height}I", raw_bytes)
    out_idx = 0
    for p in words:
        a = (p >> 24) & 0xFF
        r = unpremultiply_channel((p >> 16) & 0xFF, a)
        g = unpremultiply_channel((p >> 8) & 0xFF, a)
        b = unpremultiply_channel(p & 0xFF, a)
        rgba[out_idx] = r
        rgba[out_idx + 1] = g
        rgba[out_idx + 2] = b
        rgba[out_idx + 3] = a
        out_idx += 4
    return bytes(rgba)


def png_chunk(chunk_type: bytes, payload: bytes) -> bytes:
    crc = zlib.crc32(chunk_type)
    if payload:
        crc = zlib.crc32(payload, crc)
    return struct.pack(">I", len(payload)) + chunk_type + payload + struct.pack(">I", crc & 0xFFFFFFFF)


def write_rgba_png(path: Path, width: int, height: int, rgba: bytes) -> None:
    stride = width * 4
    raw_scanlines = bytearray((stride + 1) * height)
    for y in range(height):
        dst_off = y * (stride + 1)
        raw_scanlines[dst_off] = 0
        src_off = y * stride
        raw_scanlines[dst_off + 1 : dst_off + 1 + stride] = rgba[src_off : src_off + stride]
    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    compressed = zlib.compress(bytes(raw_scanlines), level=6)
    png_bytes = (
        b"\x89PNG\r\n\x1a\n"
        + png_chunk(b"IHDR", ihdr)
        + png_chunk(b"IDAT", compressed)
        + png_chunk(b"IEND", b"")
    )
    path.write_bytes(png_bytes)


def verify_png_integrity(path: Path, expected_w: int, expected_h: int) -> None:
    data = path.read_bytes()
    if not data.startswith(b"\x89PNG\r\n\x1a\n"):
        raise AssertionError(f"{path} missing PNG signature")
    pos = 8
    saw_ihdr = False
    saw_iend = False
    while pos < len(data):
        (size,) = struct.unpack_from(">I", data, pos)
        kind = data[pos + 4 : pos + 8]
        chunk = data[pos + 8 : pos + 8 + size]
        (expected_crc,) = struct.unpack_from(">I", data, pos + 8 + size)
        actual_crc = zlib.crc32(kind + chunk) & 0xFFFFFFFF
        if actual_crc != expected_crc:
            raise AssertionError(f"{path} chunk {kind!r} CRC mismatch")
        if kind == b"IHDR":
            w, h, depth, ctype, _, _, _ = struct.unpack(">IIBBBBB", chunk)
            if (w, h, depth, ctype) != (expected_w, expected_h, 8, 6):
                raise AssertionError(f"{path} unexpected IHDR {(w, h, depth, ctype)}")
            saw_ihdr = True
        elif kind == b"IEND":
            saw_iend = True
        pos += 12 + size
    if not (saw_ihdr and saw_iend and pos == len(data)):
        raise AssertionError(f"{path} truncated or malformed PNG")


def get_pixel(rgba: bytes, width: int, x: int, y: int):
    idx = (y * width + x) * 4
    return (rgba[idx], rgba[idx + 1], rgba[idx + 2], rgba[idx + 3])


def luma(px) -> float:
    return 0.2126 * px[0] + 0.7152 * px[1] + 0.0722 * px[2]


def roi_color_stats(rgba: bytes, width: int, x0: int, y0: int, x1: int, y1: int):
    buckets = set()
    lumas = []
    step = 2
    for y in range(y0, y1, step):
        for x in range(x0, x1, step):
            px = get_pixel(rgba, width, x, y)
            buckets.add((px[0] >> 3, px[1] >> 3, px[2] >> 3))
            lumas.append(luma(px))
    if not lumas:
        return {"distinct_buckets": 0, "mean_luma": 0.0, "std_luma": 0.0}
    mean = sum(lumas) / len(lumas)
    var = sum((v - mean) ** 2 for v in lumas) / len(lumas)
    return {
        "distinct_buckets": len(buckets),
        "mean_luma": round(mean, 2),
        "std_luma": round(math.sqrt(var), 2),
    }


def extract_gate_json(stderr_text: str, gate_tag: str):
    candidates = []
    for raw_line in stderr_text.splitlines():
        line = raw_line.strip()
        if not line or "{" not in line:
            continue
        brace = line.find("{")
        snippet = line[brace:]
        try:
            obj = json.loads(snippet)
        except Exception:
            continue
        if isinstance(obj, dict):
            if obj.get("gate") == gate_tag:
                candidates.append(obj)
            elif gate_tag == "THREE_GATE" and "revision" in obj and "isWebGL2" in obj:
                candidates.append(obj)
            elif gate_tag == "WEBGPU_GATE" and "computeMaxErr" in obj and "particleEnergyOk" in obj:
                candidates.append(obj)
            elif gate_tag == "CSS3D_GATE" and "preserve3d" in obj and "frontPoseHits" in obj:
                candidates.append(obj)
    return candidates[-1] if candidates else None


def verify_threejs_gate(gate: dict, rgba: bytes, vw: int, vh: int, errors: list) -> None:
    if not gate.get("ok"):
        errors.append(f"__THREE_GATE__.ok is not True: {gate}")
    try:
        rev = int(str(gate.get("revision", "0")))
    except ValueError:
        rev = 0
    if rev < 170:
        errors.append(f"Three.js REVISION expected >= 170, got {gate.get('revision')!r}")
    if gate.get("isWebGL2") is not True:
        errors.append(f"Expected WebGL2 context, got isWebGL2={gate.get('isWebGL2')!r}")
    if int(gate.get("drawCalls", 0)) < 6:
        errors.append(f"Expected >= 6 drawCalls, got {gate.get('drawCalls')}")
    if int(gate.get("triangles", 0)) < 1000:
        errors.append(f"Expected >= 1000 triangles, got {gate.get('triangles')}")
    prefix = str(gate.get("dataUrlPrefix", ""))
    if not prefix.startswith("data:image/png;base64,"):
        errors.append(f"Invalid canvas.toDataURL PNG prefix: {prefix!r}")

    center_px = gate.get("centerPixel") or [0, 0, 0, 0]
    shadow_px = gate.get("shadowPixel") or [0, 0, 0, 0]
    sphere_px = gate.get("litSpherePixel") or [0, 0, 0, 0]
    floor_px = gate.get("litFloorPixel") or [200, 200, 200, 255]

    if luma(center_px) <= 35.0:
        errors.append(f"Three.js centerPixel too dark: {center_px}")
    if luma(sphere_px) <= 55.0:
        errors.append(f"Three.js litSpherePixel too dark: {sphere_px}")
    if not (luma(floor_px) > 40.0 and luma(shadow_px) < luma(floor_px) * 0.88):
        errors.append(f"Shadow contrast failed in WebGL readback: shadow={shadow_px} vs litFloor={floor_px}")

    _ = vh
    canvas_stats = roi_color_stats(rgba, vw, 0, 0, 640, 480)
    if canvas_stats["distinct_buckets"] < 36 or canvas_stats["std_luma"] < 14.0:
        errors.append(f"Composited Three.js Meditation viewport lacks shaded 3D variety: {canvas_stats}")

    coords = gate.get("sampleCoordsGl") or {}
    if "shadow" in coords and "litFloor" in coords:
        sh_x, sh_y = int(coords["shadow"]["x"]), 479 - int(coords["shadow"]["y"])
        lf_x, lf_y = int(coords["litFloor"]["x"]), 479 - int(coords["litFloor"]["y"])
        png_shadow = get_pixel(rgba, vw, sh_x, sh_y)
        png_floor = get_pixel(rgba, vw, lf_x, lf_y)
        if not (luma(png_floor) > 40.0 and luma(png_shadow) < luma(png_floor) * 0.88):
            errors.append(
                f"Composited PNG shadow contrast failed: shadow@{sh_x},{sh_y}={png_shadow} "
                f"vs litFloor@{lf_x},{lf_y}={png_floor}"
            )
        for label, gl_key, gl_val in (
            ("center", "center", center_px),
            ("litSphere", "litSphere", sphere_px),
            ("shadow", "shadow", shadow_px),
        ):
            if gl_key in coords:
                px_x = int(coords[gl_key]["x"])
                px_y = 479 - int(coords[gl_key]["y"])
                vp_px = get_pixel(rgba, vw, px_x, px_y)
                max_diff = max(abs(int(vp_px[c]) - int(gl_val[c])) for c in range(3))
                if max_diff > 10:
                    errors.append(
                        f"Composited PNG {label}@{px_x},{px_y}={vp_px} diverged from gl.readPixels={gl_val}"
                    )


def verify_webgpu_gate(gate: dict, rgba: bytes, vw: int, vh: int, errors: list) -> None:
    _ = vh
    if not gate.get("ok"):
        errors.append(f"__WEBGPU_GATE__.ok is not True: {gate}")
    adapter = str(gate.get("adapter", ""))
    if not adapter or adapter in ("unavailable", "null", "error"):
        errors.append(f"Invalid WebGPU adapter: {adapter!r}")
    max_err = gate.get("computeMaxErr")
    if max_err is None or not math.isfinite(float(max_err)) or float(max_err) >= 1e-4:
        errors.append(f"WebGPU computeMaxErr expected < 1e-4, got {max_err!r}")
    if gate.get("particleEnergyOk") is not True:
        errors.append(f"WebGPU particleEnergyOk expected True, got {gate.get('particleEnergyOk')!r}")
    if gate.get("renderedPixelOk") is not True:
        errors.append(f"WebGPU renderedPixelOk expected True, got {gate.get('renderedPixelOk')!r}")

    # WebGPU canvas occupies approximately x=[30..470), y=[84..444) inside the left dashboard card
    crystal_stats = roi_color_stats(rgba, vw, 40, 95, 460, 440)
    if crystal_stats["distinct_buckets"] < 10 or crystal_stats["std_luma"] < 10.0:
        errors.append(f"Composited WebGPU crystal canvas ROI lacks shaded 3D output: {crystal_stats}")


def verify_css3d_gate(gate: dict, rgba: bytes, vw: int, vh: int, errors: list) -> None:
    _ = vh
    if not gate.get("ok"):
        errors.append(f"__CSS3D_GATE__.ok is not True: {gate}")
    if gate.get("perspective") != "800px":
        errors.append(f"Expected perspective='800px', got {gate.get('perspective')!r}")
    if gate.get("preserve3d") is not True or gate.get("backfaceHidden") is not True:
        errors.append(f"preserve3d/backfaceHidden check failed: {gate}")
    if gate.get("matrixIs3D") is not True:
        errors.append("Expected 4x4 3D DOMMatrix (is2D === false)")
    det = float(gate.get("matrixDeterminant", 0.0))
    if abs(det - 1.0) > 1e-3:
        errors.append(f"Expected unit rotation matrix determinant ~1.0, got {det}")
    if not (gate.get("frontPoseOk") and gate.get("rearPoseOk") and gate.get("carouselFrontOk")):
        errors.append(f"CSS 3D ray-plane elementFromPoint checks failed: {gate}")

    hits = gate.get("frontPoseHits") or {}
    expected_dominance = {
        "face-front": lambda p: p[2] > p[0] + 40,  # Cobalt blue (#2563eb)
        "face-left": lambda p: p[1] > p[0] + 40,   # Emerald green (#059669)
        "face-top": lambda p: p[0] > p[2] + 40,    # Amber gold (#d97706)
    }
    for face_id, check_fn in expected_dominance.items():
        info = hits.get(face_id)
        if not info:
            errors.append(f"Missing frontPoseHits[{face_id!r}]")
            continue
        fx = max(0, min(vw - 1, int(round(float(info["x"])))))
        fy = max(0, min(vh - 1, int(round(float(info["y"])))))
        px = get_pixel(rgba, vw, fx, fy)
        if not check_fn(px):
            errors.append(f"CSS 3D composited pixel at {face_id}@({fx},{fy})={px} unexpected color")


def run_single_case(binary: Path, app_name: str, backend: str, out_dir: Path, run_ms: int, timeout_s: int) -> dict:
    spec = SHOWCASES[app_name]
    vw, vh = spec["viewport"]
    png_path = out_dir / f"{app_name}-{backend}.png"
    errors = []

    with tempfile.TemporaryDirectory(prefix=f"aster-gate-{app_name}-{backend}-") as tmp:
        argb_path = Path(tmp) / "frame.argb"
        cmd = [
            str(binary),
            "--meditation",
            "--app", str(spec["dir"]),
            "--backend", backend,
            "--viewport", f"{vw}x{vh}",
            "--budget-mib", "unlimited",
            "--system-fonts",
            "--run-ms", str(run_ms),
            "--dump", str(argb_path),
        ]
        env = dict(os.environ)
        env["SDL_VIDEODRIVER"] = "meditation-no-video-driver"
        env.pop("DISPLAY", None)
        env.pop("WAYLAND_DISPLAY", None)

        proc = subprocess.run(cmd, env=env, capture_output=True, text=True, timeout=timeout_s)
        stdout_text = proc.stdout or ""
        stderr_text = proc.stderr or ""

        if proc.returncode != 0:
            errors.append(f"Process exited with non-zero code {proc.returncode}")

        js_exceptions = re.findall(r"^JS:\s*(.+)$", stderr_text, re.MULTILINE)
        if js_exceptions:
            errors.append(f"Uncaught JS exception(s): {js_exceptions}")

        status_match = re.search(
            r"^status=(\S+)\s+exceptions=(\d+)\s+backend=(\d+)\s+video=(\S+)\s+frames=(\d+)",
            stdout_text,
            re.MULTILINE,
        )
        if not status_match:
            errors.append(f"Missing Meditation status summary line in stdout: {stdout_text.strip()!r}")
        else:
            st_str, exc_cnt, _, video_drv, frame_cnt = status_match.groups()
            if st_str != "ok":
                errors.append(f"Host status={st_str!r} (expected 'ok')")
            if int(exc_cnt) != 0:
                errors.append(f"Host reported exceptions={exc_cnt} (expected 0)")
            if video_drv != "meditation":
                errors.append(f"Host video={video_drv!r} (expected 'meditation')")
            if int(frame_cnt) < 1:
                errors.append("Host rendered 0 frames")

        rgba = b""
        full_stats = {"distinct_buckets": 0, "mean_luma": 0.0, "std_luma": 0.0}
        if not argb_path.is_file():
            errors.append("Meditation framebuffer dump file was not produced")
        else:
            try:
                rgba = decode_argb_dump(argb_path.read_bytes(), vw, vh)
                write_rgba_png(png_path, vw, vh, rgba)
                verify_png_integrity(png_path, vw, vh)
                full_stats = roi_color_stats(rgba, vw, 0, 0, vw, vh)
                if full_stats["distinct_buckets"] < 24 or full_stats["std_luma"] < 12.0:
                    errors.append(f"Viewport PNG appears blank or flat: {full_stats}")
            except Exception as exc:
                errors.append(f"Framebuffer/PNG decode failure: {exc}")

        gate = extract_gate_json(stderr_text, spec["gate_tag"])
        if gate is None:
            errors.append(f"Missing {spec['gate_tag']} JSON payload in console output")
        elif rgba:
            if app_name == "threejs-showcase":
                verify_threejs_gate(gate, rgba, vw, vh, errors)
            elif app_name == "webgpu-compute":
                verify_webgpu_gate(gate, rgba, vw, vh, errors)
            elif app_name == "css3d-showcase":
                verify_css3d_gate(gate, rgba, vw, vh, errors)

    return {
        "app": app_name,
        "backend": backend,
        "passed": len(errors) == 0,
        "exit_code": proc.returncode,
        "png": str(png_path),
        "viewport": [vw, vh],
        "viewport_stats": full_stats,
        "gate": gate,
        "errors": errors,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--aster-view-demo",
        type=Path,
        required=True,
        help="Path to the compiled aster_view_demo executable (with ENABLE_3D=ON)",
    )
    parser.add_argument(
        "--output-dir",
        type=Path,
        default=None,
        help="Directory for captured Meditation viewport PNGs and summary.json",
    )
    parser.add_argument(
        "--backends",
        nargs="+",
        choices=("roman", "gpu"),
        default=["roman", "gpu"],
        help="Graphics compositor backends to verify (default: roman gpu)",
    )
    parser.add_argument(
        "--apps",
        nargs="+",
        choices=tuple(SHOWCASES.keys()),
        default=list(SHOWCASES.keys()),
        help="Showcase applications to run (default: all 3)",
    )
    parser.add_argument("--run-ms", type=int, default=1500, help="Meditation run duration per case in ms")
    parser.add_argument("--timeout", type=int, default=45, help="Subprocess timeout per case in seconds")
    args = parser.parse_args()

    binary = args.aster_view_demo.resolve()
    if not binary.is_file() or not os.access(binary, os.X_OK):
        print(f"ERROR: --aster-view-demo binary not found or not executable: {binary}", file=sys.stderr)
        return 2

    if args.output_dir is not None:
        out_dir = args.output_dir.resolve()
        out_dir.mkdir(parents=True, exist_ok=True)
    else:
        out_dir = Path(tempfile.mkdtemp(prefix="aster-web3d-showcase-gate-"))

    results = []
    all_passed = True
    for app_name in args.apps:
        for backend in args.backends:
            res = run_single_case(binary, app_name, backend, out_dir, args.run_ms, args.timeout)
            results.append(res)
            tag = "PASS" if res["passed"] else "FAIL"
            print(f"[{tag}] {app_name} (--backend {backend}) -> {res['png']}")
            if not res["passed"]:
                all_passed = False
                for err in res["errors"]:
                    print(f"       - {err}", file=sys.stderr)

    summary = {
        "ok": all_passed,
        "binary": str(binary),
        "output_dir": str(out_dir),
        "total_cases": len(results),
        "passed_cases": sum(1 for r in results if r["passed"]),
        "results": results,
    }
    summary_path = out_dir / "summary.json"
    summary_path.write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
    print(f"Summary written to {summary_path} ({summary['passed_cases']}/{summary['total_cases']} passed)")
    return 0 if all_passed else 1


if __name__ == "__main__":
    raise SystemExit(main())
