#!/usr/bin/env python3
# Aster | Web3D Zero-Overhead Pruning, MCU Profile, Benchmark & Linux EGL/GLES3 Gate | 2026-12-31
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Automated 4-stage verification gate for Aster Web3D & libs/xuper3d:
  (a) ENABLE_3D=OFF binary `nm` symbol audit (0 x3d_*/webgl_*/webgpu_* symbols)
      + live runtime XJS probe ('gpu' in navigator === false, getContext 3D -> null).
  (b) MCU_MINIMAL CMake profile audit (ENABLE_3D=OFF, WEBGL_ENABLE=OFF, WEBGPU_ENABLE=OFF, CSS3D_ENABLE=OFF).
  (c) Host/macOS xuper3d CTests + x3d_bench (< 2.0 ms/frame CPU submit, 0 steady-state mallocs, >99% PSO hit rate, 0 leaks).
  (d) Linux aarch64 Docker (jingwei-wpe-dev:local) xuper3d build + live headless Mesa EGL/GLES 3.0+ CTests & x3d_bench.
"""
from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess
import sys
import tempfile


ASTER_ROOT = Path(__file__).resolve().parents[1]
WS_ROOT = ASTER_ROOT.parent


def resolve_default_xuper3d_root() -> Path:
    for cand in (
        WS_ROOT / "libs" / "xuper3d",
        WS_ROOT.parent / "language-cx" / "libs" / "xuper3d",
    ):
        if (cand / "CMakeLists.txt").is_file():
            return cand
    return WS_ROOT / "libs" / "xuper3d"

FORBIDDEN_3D_SYMBOL_RE = re.compile(
    r"^(x3d_|webgl_|webgpu_|script_webgl_|script_webgpu_|aster_webgpu_)"
)


def run_cmd(cmd: list[str], cwd: Path | None = None, env: dict[str, str] | None = None, timeout: int = 300) -> str:
    print(f"  $ {' '.join(cmd)}", flush=True)
    proc = subprocess.run(cmd, cwd=str(cwd) if cwd else None, env=env, text=True, capture_output=True, timeout=timeout)
    out = (proc.stdout or "") + (proc.stderr or "")
    if proc.returncode != 0:
        sys.stderr.write(out + "\n")
        raise RuntimeError(f"Command failed with exit code {proc.returncode}: {' '.join(cmd)}")
    return out


def parse_cmake_cache(cache_path: Path) -> dict[str, str]:
    entries: dict[str, str] = {}
    for line in cache_path.read_text(encoding="utf-8", errors="replace").splitlines():
        if not line or line.startswith("//") or line.startswith("#"):
            continue
        m = re.match(r"^([A-Za-z0-9_]+):[^=]+=(.*)$", line)
        if m:
            entries[m.group(1)] = m.group(2).strip()
    return entries


def read_global_symbols(binary: Path) -> set[str]:
    out = subprocess.check_output(["nm", "-g", str(binary)], text=True, stderr=subprocess.DEVNULL)
    syms: set[str] = set()
    for line in out.splitlines():
        s = line.strip()
        if not s or s.endswith(":"):
            continue
        parts = s.split()
        if parts:
            syms.add(parts[-1].split("@")[0].lstrip("_"))
    return syms


def detect_aster_cmake_extras(xjs_root: Path | None = None, xuper3d_root: Path | None = None) -> list[str]:
    extras: list[str] = []
    dep_cache = WS_ROOT / "Aster" / "build-deps"
    if dep_cache.is_dir():
        extras.append(f"-DASTER_DEPENDENCY_CACHE={dep_cache}")
    if xuper3d_root is not None and xuper3d_root.is_dir():
        extras.append(f"-DASTER_XUPER3D_ROOT={xuper3d_root}")
    if xjs_root is not None and xjs_root.is_dir():
        extras.append(f"-DASTER_XJS_ROOT={xjs_root}")
    else:
        for candidate_xjs in (
            WS_ROOT / "projects" / "xjs",
            WS_ROOT.parent / "language-cx" / "projects" / "xjs",
        ):
            if candidate_xjs.is_dir():
                extras.append(f"-DASTER_XJS_ROOT={candidate_xjs}")
                break
    return extras


def gate_a_enable_3d_off_audit(off_build_dir: Path | None, xjs_root: Path | None = None) -> None:
    print("\n=== [Gate A] ENABLE_3D=OFF Binary Symbol Audit & Runtime XJS Probe ===", flush=True)
    reuse_existing = False
    if off_build_dir is None:
        candidate = ASTER_ROOT / "build-xjs"
        if (candidate / "CMakeCache.txt").is_file():
            cache = parse_cmake_cache(candidate / "CMakeCache.txt")
            if cache.get("ENABLE_3D") == "OFF" and (candidate / "runtime" / "aster_view_demo").is_file():
                off_build_dir = candidate
                reuse_existing = True

    temp_ctx = None
    if off_build_dir is None:
        temp_ctx = tempfile.TemporaryDirectory(prefix="aster-web3d-off-gate-")
        off_build_dir = Path(temp_ctx.name)

    try:
        if not reuse_existing:
            cfg_cmd = [
                "cmake", "-S", str(ASTER_ROOT), "-B", str(off_build_dir),
                "-DCMAKE_BUILD_TYPE=Release",
                "-DENABLE_3D=OFF",
                "-DASTER_BUILD_PLAYGROUNDS=OFF",
                *detect_aster_cmake_extras(xjs_root=xjs_root),
            ]
            run_cmd(cfg_cmd)
            jobs = str(os.cpu_count() or 8)
            run_cmd(["cmake", "--build", str(off_build_dir), "--target", "aster_view_demo", "-j", jobs])

        cache = parse_cmake_cache(off_build_dir / "CMakeCache.txt")
        for opt in ("ENABLE_3D", "WEBGL_ENABLE", "WEBGPU_ENABLE", "CSS3D_ENABLE"):
            val = cache.get(opt, "OFF")
            assert val == "OFF", f"Expected {opt}=OFF in ENABLE_3D=OFF build, got {val!r}"

        # Ensure libxuper3d_core.a is never built when ENABLE_3D=OFF
        leaked_archives = list(off_build_dir.rglob("*xuper3d*"))
        assert not leaked_archives, f"xuper3d build artifacts present when ENABLE_3D=OFF: {leaked_archives}"

        rt_dir = off_build_dir / "runtime"
        demo_bin = rt_dir / "aster_view_demo"
        assert demo_bin.is_file(), f"Missing {demo_bin}"

        audit_targets = [demo_bin] + sorted(rt_dir.glob("libaster*.a"))
        checked = 0
        for target in audit_targets:
            if not target.is_file():
                continue
            checked += 1
            syms = read_global_symbols(target)
            leaked = sorted(s for s in syms if FORBIDDEN_3D_SYMBOL_RE.search(s))
            assert not leaked, f"{target.name} leaked 3D symbols when ENABLE_3D=OFF: {leaked[:12]}"

        # Live runtime XJS probe on ENABLE_3D=OFF binary
        with tempfile.TemporaryDirectory(prefix="aster-web3d-off-app-") as app_dir:
            (Path(app_dir) / "index.html").write_text(
                "<!doctype html><body><canvas id=c width=16 height=16></canvas><script>\n"
                "const c = document.getElementById('c');\n"
                "const payload = {\n"
                "  gpuInNavigator: ('gpu' in navigator),\n"
                "  webgl: c.getContext('webgl'),\n"
                "  expWebgl: c.getContext('experimental-webgl'),\n"
                "  webgl2: c.getContext('webgl2'),\n"
                "  webgpu: c.getContext('webgpu'),\n"
                "  hasWebGLCtor: (typeof WebGLRenderingContext !== 'undefined'),\n"
                "  hasWebGL2Ctor: (typeof WebGL2RenderingContext !== 'undefined'),\n"
                "  has2d: (c.getContext('2d') !== null)\n"
                "};\n"
                "console.log('WEB3D_PRUNE_PROBE=' + JSON.stringify(payload));\n"
                "</script></body>\n",
                encoding="utf-8",
            )
            out = run_cmd([str(demo_bin), "--app", app_dir, "--backend", "roman", "--headless", "--frames", "1"], timeout=30)
            matches = [ln.split("=", 1)[1] for ln in out.splitlines() if ln.startswith("WEB3D_PRUNE_PROBE=")]
            assert matches, f"Runtime XJS probe marker missing from output:\n{out}"
            probe = json.loads(matches[-1])
            assert probe["gpuInNavigator"] is False, f"'gpu' in navigator must be false: {probe}"
            assert probe["webgl"] is None, f"getContext('webgl') must be null: {probe}"
            assert probe["expWebgl"] is None, f"getContext('experimental-webgl') must be null: {probe}"
            assert probe["webgl2"] is None, f"getContext('webgl2') must be null: {probe}"
            assert probe["webgpu"] is None, f"getContext('webgpu') must be null: {probe}"
            assert probe["hasWebGLCtor"] is False and probe["hasWebGL2Ctor"] is False, f"WebGL ctors leaked: {probe}"
            assert probe["has2d"] is True, f"2D canvas broken when ENABLE_3D=OFF: {probe}"

        print(f"  [PASS Gate A] ENABLE_3D=OFF verified across {checked} binaries/archives (0 3D symbols) + XJS runtime probe OK", flush=True)
    finally:
        if temp_ctx is not None:
            temp_ctx.cleanup()


def gate_b_mcu_minimal_profile_audit(xjs_root: Path | None = None) -> None:
    print("\n=== [Gate B] MCU_MINIMAL CMake Profile Audit (ENABLE_3D=OFF) ===", flush=True)
    profiles_text = (ASTER_ROOT / "runtime" / "profiles.cmake").read_text(encoding="utf-8")
    assert re.search(r"_aster_profile_default\(\s*ENABLE_3D\s+OFF\b", profiles_text), (
        "runtime/profiles.cmake missing _aster_profile_default(ENABLE_3D OFF ...)"
    )

    with tempfile.TemporaryDirectory(prefix="aster-mcu-minimal-gate-") as mcu_dir:
        cfg_cmd = [
            "cmake", "-S", str(ASTER_ROOT), "-B", mcu_dir,
            "-DASTER_PROFILE=MCU_MINIMAL",
            "-DCMAKE_BUILD_TYPE=MinSizeRel",
            *detect_aster_cmake_extras(xjs_root=xjs_root),
        ]
        run_cmd(cfg_cmd)
        cache = parse_cmake_cache(Path(mcu_dir) / "CMakeCache.txt")
        assert cache.get("ASTER_PROFILE") == "MCU_MINIMAL", cache.get("ASTER_PROFILE")
        assert cache.get("MCU_OPTIMIZE") == "ON", f"MCU_OPTIMIZE expected ON, got {cache.get('MCU_OPTIMIZE')}"
        for opt in ("ENABLE_3D", "WEBGL_ENABLE", "WEBGPU_ENABLE", "CSS3D_ENABLE", "ASTER_BACKEND_GPU"):
            assert cache.get(opt) == "OFF", f"MCU_MINIMAL must force {opt}=OFF, got {cache.get(opt)!r}"

    print("  [PASS Gate B] MCU_MINIMAL CMake profile forces ENABLE_3D=OFF, WEBGL/WEBGPU/CSS3D=OFF, ASTER_BACKEND_GPU=OFF", flush=True)


def parse_and_verify_bench_output(out: str, require_hw_2ms: bool) -> int:
    suite_headers = re.findall(r"\[x3d_bench \|\s*(x3d_rhi|x3d_gles)\s*\|\s*([A-Z]+)\s*\|([^\]]+)\]", out)
    cpu_lines = re.findall(r"CPU submit\s*:\s*avg=([0-9.]+)\s*ms/frame", out)
    pso_lines = re.findall(r"PSO cache\s*:\s*[a-z_]+_hit_rate=([0-9.]+)%", out)
    alloc_lines = re.findall(
        r"Allocator\s*:\s*mallocs_in_steady_frames=(\d+)\s*\|[^|]+\|\s*post_teardown live_blocks=(\d+)\s+live_bytes=(\d+)",
        out,
    )
    assert suite_headers and len(suite_headers) == len(cpu_lines) == len(pso_lines) == len(alloc_lines), (
        f"Malformed x3d_bench output:\n{out}"
    )
    for (mode, backend, renderer), cpu_s, pso_s, (steady_mallocs, live_blocks, live_bytes) in zip(
        suite_headers, cpu_lines, pso_lines, alloc_lines
    ):
        cpu_ms = float(cpu_s)
        pso_pct = float(pso_s)
        assert pso_pct > 99.0, f"{mode}/{backend} PSO hit rate {pso_pct}% <= 99.0%"
        assert int(steady_mallocs) == 0, f"{mode}/{backend} steady-state mallocs={steady_mallocs} != 0"
        assert int(live_blocks) == 0 and int(live_bytes) == 0, (
            f"{mode}/{backend} leaked {live_blocks} blocks / {live_bytes} bytes"
        )
        is_sw_or_shim = ("llvmpipe" in renderer) or (backend == "GL" and "Metal" in renderer)
        if require_hw_2ms and not is_sw_or_shim:
            assert cpu_ms < 2.0, f"{mode}/{backend} CPU submit {cpu_ms:.3f} ms >= 2.0 ms budget"
    return len(suite_headers)


def gate_c_host_xuper3d_tests_and_bench(xuper3d_root: Path, x3d_build_dir: Path | None) -> None:
    print("\n=== [Gate C] Host xuper3d CTests & x3d_bench (<2.0ms, >99% PSO hit, 0 steady mallocs, 0 leaks) ===", flush=True)
    build_dir = x3d_build_dir or (xuper3d_root / "build")
    jobs = str(os.cpu_count() or 8)
    run_cmd(["cmake", "-S", str(xuper3d_root), "-B", str(build_dir), "-DCMAKE_BUILD_TYPE=Release", "-DX3D_BUILD_TESTS=ON"])
    run_cmd(["cmake", "--build", str(build_dir), "-j", jobs])
    run_cmd(["ctest", "--test-dir", str(build_dir), "--output-on-failure", "-V"])

    bench_cmd = [str(build_dir / "x3d_bench")]
    if platform.system() == "Darwin":
        bench_cmd += ["--backend", "metal"]
    bench_out = run_cmd(bench_cmd)
    print(bench_out.rstrip(), flush=True)
    n_suites = parse_and_verify_bench_output(bench_out, require_hw_2ms=(platform.system() == "Darwin"))
    print(f"  [PASS Gate C] Host xuper3d CTests + {n_suites} x3d_bench suites verified", flush=True)


def gate_d_linux_aarch64_docker_egl_gles3(xuper3d_root: Path, docker_bin: str, image: str) -> None:
    print(f"\n=== [Gate D] Linux aarch64 Container ({image}) Build & Live Mesa EGL/GLES 3.0+ CTests ===", flush=True)
    if not Path(docker_bin).is_file():
        found = shutil.which("docker")
        assert found is not None, f"Docker binary not found at {docker_bin} or on PATH"
        docker_bin = found

    container_script = (
        "set -eu\n"
        "echo \"Container arch: $(uname -m) | kernel: $(uname -sr)\"\n"
        "GEN=\"\"\n"
        "if ! command -v make >/dev/null 2>&1 && command -v ninja >/dev/null 2>&1; then GEN=\"-G Ninja\"; fi\n"
        "cmake $GEN -S /xuper3d -B /tmp/x3d-linux-build -DCMAKE_BUILD_TYPE=Release -DX3D_BUILD_TESTS=ON\n"
        "cmake --build /tmp/x3d-linux-build -j 8\n"
        "export LIBGL_ALWAYS_SOFTWARE=1\n"
        "export EGL_PLATFORM=surfaceless\n"
        "ctest --test-dir /tmp/x3d-linux-build --output-on-failure -V\n"
        "/tmp/x3d-linux-build/x3d_bench\n"
    )
    out = run_cmd([
        docker_bin, "run", "--rm",
        "-v", f"{xuper3d_root}:/xuper3d:ro",
        image,
        "sh", "-c", container_script,
    ], timeout=300)
    print(out.rstrip(), flush=True)
    assert "Testing GLES:" in out and "OpenGL ES 3." in out, (
        "Linux container did not execute live Mesa EGL + OpenGL ES 3.x rendering!"
    )
    assert "[PASS] Backend GLES complete" in out, "Linux Mesa EGL/GLES3 RHI suite did not report PASS!"
    n_suites = parse_and_verify_bench_output(out, require_hw_2ms=False)
    print(f"  [PASS Gate D] Linux aarch64 Mesa EGL/GLES 3.x CTests + {n_suites} x3d_bench suites verified", flush=True)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--off-build-dir", type=Path, default=None, help="Optional ENABLE_3D=OFF build directory")
    parser.add_argument("--xuper3d-root", type=Path, default=None, help="Optional xuper3d source root")
    parser.add_argument("--xuper3d-build-dir", type=Path, default=None, help="Optional host xuper3d build directory")
    parser.add_argument("--xjs-root", type=Path, default=None, help="Optional XJS engine source root")
    parser.add_argument("--docker-bin", type=str, default="/usr/local/bin/docker", help="Docker CLI binary path")
    parser.add_argument("--docker-image", type=str, default="jingwei-wpe-dev:local", help="Linux dev container image")
    parser.add_argument("--skip-docker", action="store_true", help="Skip Gate D container verification")
    args = parser.parse_args()

    xuper3d_root = (args.xuper3d_root or resolve_default_xuper3d_root()).resolve()
    xjs_root = args.xjs_root.resolve() if args.xjs_root else None

    gate_a_enable_3d_off_audit(args.off_build_dir, xjs_root=xjs_root)
    gate_b_mcu_minimal_profile_audit(xjs_root=xjs_root)
    gate_c_host_xuper3d_tests_and_bench(xuper3d_root, args.xuper3d_build_dir)
    if not args.skip_docker:
        gate_d_linux_aarch64_docker_egl_gles3(xuper3d_root, args.docker_bin, args.docker_image)

    print("\n=== ALL WEB3D PRUNING, MCU PROFILE, THROUGHPUT & LINUX EGL/GLES3 GATES PASSED ===", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
