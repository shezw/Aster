#!/usr/bin/env python3
# Aster | Mainstream WebGL Validation Subgroup Runner (tests/webgl) | 2026-12-31
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Execute Aster's mainstream WebGL validation subgroup (tests/webgl/*) across Roman & GPU backends."""

from __future__ import annotations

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


WEBGL_DIR = Path(__file__).resolve().parent
REPO_ROOT = WEBGL_DIR.parent.parent

PROJECTS = [
    "01-khronos-webgl2-conformance",
    "02-threejs-physical-skinning",
    "03-gltf2-pbr-ibl",
    "04-shadertoy-sdf-raymarch",
    "05-deferred-mrt-ssao-bloom",
    "06-gpu-picking-instanced-viz",
]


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


def roi_color_stats(rgba: bytes, width: int, x0: int, y0: int, x1: int, y1: int) -> dict:
    buckets = set()
    lumas = []
    for y in range(y0, y1, 2):
        for x in range(x0, x1, 2):
            idx = (y * width + x) * 4
            r, g, b = rgba[idx], rgba[idx + 1], rgba[idx + 2]
            buckets.add((r >> 3, g >> 3, b >> 3))
            lumas.append(0.2126 * r + 0.7152 * g + 0.0722 * b)
    if not lumas:
        return {"distinct_buckets": 0, "mean_luma": 0.0, "std_luma": 0.0}
    mean = sum(lumas) / len(lumas)
    var = sum((v - mean) ** 2 for v in lumas) / len(lumas)
    return {
        "distinct_buckets": len(buckets),
        "mean_luma": round(mean, 2),
        "std_luma": round(math.sqrt(var), 2),
    }


def extract_gate_json(stderr_text: str, project_name: str):
    candidates = []
    for raw_line in stderr_text.splitlines():
        line = raw_line.strip()
        if not line or "{" not in line:
            continue
        snippet = line[line.find("{") :]
        try:
            obj = json.loads(snippet)
        except Exception:
            continue
        if isinstance(obj, dict) and (
            obj.get("gate") == "WEBGL_SUBGROUP_GATE" or obj.get("project") == project_name
        ):
            candidates.append(obj)
    return candidates[-1] if candidates else None


def resolve_default_binary() -> Path:
    for cand in (
        REPO_ROOT / "build-3d-on" / "runtime" / "aster_view_demo",
        REPO_ROOT / "build" / "runtime" / "aster_view_demo",
    ):
        if cand.is_file():
            return cand
    return REPO_ROOT / "build-3d-on" / "runtime" / "aster_view_demo"


def run_case(
    binary: Path,
    project: str,
    backend: str,
    out_dir: Path | None,
    vw: int,
    vh: int,
    run_ms: int,
    timeout_s: int,
) -> dict:
    app_dir = WEBGL_DIR / project
    errors: list[str] = []
    if not (app_dir / "index.html").is_file():
        return {
            "project": project,
            "backend": backend,
            "passed": False,
            "errors": [f"Missing {app_dir / 'index.html'}"],
        }

    with tempfile.TemporaryDirectory(prefix=f"aster-webgl-{project}-{backend}-") as tmp:
        argb_path = Path(tmp) / "frame.argb"
        cmd = [
            str(binary),
            "--meditation",
            "--app", str(app_dir),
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
            errors.append(f"Process exited with code {proc.returncode}")

        js_exceptions = re.findall(r"^JS:\s*(.+)$", stderr_text, re.MULTILINE)
        if js_exceptions:
            errors.append(f"Uncaught JS exception(s): {js_exceptions}")

        status_match = re.search(
            r"^status=(\S+)\s+exceptions=(\d+)\s+backend=(\d+)\s+video=(\S+)\s+frames=(\d+)",
            stdout_text,
            re.MULTILINE,
        )
        if not status_match:
            errors.append(f"Missing Meditation status summary line: {stdout_text.strip()!r}")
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

        stats = {"distinct_buckets": 0, "mean_luma": 0.0, "std_luma": 0.0}
        png_out = None
        if not argb_path.is_file():
            errors.append("Meditation framebuffer dump not produced")
        else:
            rgba = decode_argb_dump(argb_path.read_bytes(), vw, vh)
            stats = roi_color_stats(rgba, vw, 0, 0, vw, vh)
            if stats["distinct_buckets"] < 20 or stats["std_luma"] < 8.0:
                errors.append(f"Composited viewport lacks visual 3D shading variety: {stats}")
            if out_dir is not None:
                out_dir.mkdir(parents=True, exist_ok=True)
                png_out = out_dir / f"{project}-{backend}.png"
                write_rgba_png(png_out, vw, vh, rgba)

        gate = extract_gate_json(stderr_text, project)
        if gate is None:
            errors.append(f"Missing WEBGL_SUBGROUP_GATE JSON in stderr: {stderr_text[-600:]!r}")
        else:
            if gate.get("ok") is not True:
                errors.append(f"gate.ok is not True: {gate}")
            if int(gate.get("glError", -1)) != 0:
                errors.append(f"Expected glError=0, got {gate.get('glError')}")
            sp = int(gate.get("subtestsPassed", 0))
            st = int(gate.get("subtestsTotal", 0))
            if st < 1 or sp != st:
                errors.append(f"Subtest count mismatch: {sp}/{st}")
            if gate.get("dataUrlOk") is not True:
                errors.append(f"Expected dataUrlOk=True, got {gate.get('dataUrlOk')!r}")

        return {
            "project": project,
            "backend": backend,
            "passed": len(errors) == 0,
            "subtests": f"{gate.get('subtestsPassed', 0)}/{gate.get('subtestsTotal', 0)}" if gate else "0/0",
            "viewport_stats": stats,
            "png": str(png_out) if png_out else None,
            "gate": gate,
            "errors": errors,
        }


def resolve_projects(filter_arg: str | None) -> list[str]:
    if not filter_arg:
        return list(PROJECTS)
    matched = [p for p in PROJECTS if p == filter_arg or p.startswith(filter_arg)]
    if not matched:
        raise SystemExit(f"Unknown WebGL validation project {filter_arg!r}; available: {PROJECTS}")
    return matched


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--aster-view-demo", type=Path, default=None, help="Path to aster_view_demo executable")
    parser.add_argument("--project", type=str, default=None, help="Run a specific project by name or numeric prefix")
    parser.add_argument("--backend", choices=("roman", "gpu", "both"), default="both", help="Backend(s) to verify")
    parser.add_argument("--output-dir", type=Path, default=None, help="Optional directory for PNG captures & summary.json")
    parser.add_argument("--run-ms", type=int, default=260, help="Meditation settle duration in milliseconds")
    parser.add_argument("--timeout", type=int, default=45, help="Per-case timeout in seconds")
    args = parser.parse_args()

    binary = (args.aster_view_demo or resolve_default_binary()).resolve()
    if not binary.is_file():
        sys.stderr.write(f"aster_view_demo not found at {binary}\n")
        return 2

    selected = resolve_projects(args.project)
    backends = ("roman", "gpu") if args.backend == "both" else (args.backend,)

    results = []
    failed = 0
    for proj in selected:
        for bk in backends:
            res = run_case(binary, proj, bk, args.output_dir, 800, 600, args.run_ms, args.timeout)
            results.append(res)
            tag = "PASS" if res["passed"] else "FAIL"
            extra = f" -> {res['png']}" if res.get("png") else ""
            print(f"[{tag}] {proj} (--backend {bk}, subtests={res['subtests']}){extra}", flush=True)
            if not res["passed"]:
                failed += 1
                for err in res["errors"]:
                    print(f"       - {err}", file=sys.stderr, flush=True)

    if args.output_dir is not None:
        args.output_dir.mkdir(parents=True, exist_ok=True)
        summary_path = args.output_dir / "summary.json"
        summary_path.write_text(
            json.dumps(
                {
                    "total": len(results),
                    "passed": len(results) - failed,
                    "failed": failed,
                    "results": results,
                },
                indent=2,
            ),
            encoding="utf-8",
        )
        print(f"Summary written to {summary_path} ({len(results) - failed}/{len(results)} passed)", flush=True)

    return 0 if failed == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
