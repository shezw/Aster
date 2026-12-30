#!/usr/bin/env python3
# Aster | A S T E R | Cross-Tier Budget Accounting & Regression Runner | 2026-12-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Measure package size, static RAM, dependencies, pruning integrity, and 8/16 MiB/Desktop peak memory."""
from __future__ import annotations
import argparse
import json
from pathlib import Path
import platform
import re
import subprocess
import sys


ARCHIVE_CATEGORIES = {
    # Common kernel
    "libaster.a": "common_kernel",
    "libaster_miniz.a": "common_kernel",
    "libaster_posix.a": "common_kernel",
    "libaster_html.a": "common_kernel",
    "libaster_css.a": "common_kernel",
    "libaster_script.a": "common_kernel",
    "libaster_view.a": "common_kernel",
    "libaster_canvas.a": "common_kernel",
    "libaster_bitmap.a": "common_kernel",
    "libaster_geometry.a": "common_kernel",
    "libaster_meditation.a": "common_kernel",
    # Graphics & text core
    "libaster_graphics.a": "graphics_text",
    "libaster_text.a": "graphics_text",
    "libaster_icu_bidi.a": "graphics_text",
    "libaster_icu_bidi_properties.a": "graphics_text",
    "libaster_unibreak.a": "graphics_text",
    # Optional / prunable web, net & acceleration
    "libaster_pbt_natv.a": "optional_web_net",
    "libaster_svg_document.a": "optional_web_net",
    "libaster_svg_drawing.a": "optional_web_net",
    "libaster_svg_geometry.a": "optional_web_net",
    "libaster_llhttp.a": "optional_web_net",
    "libaster_posix_net.a": "optional_web_net",
    "libaster_expat.a": "optional_web_net",
    "libmbedtls.a": "optional_web_net",
    "libmbedx509.a": "optional_web_net",
    "libmbedcrypto.a": "optional_web_net",
    "libtfpsacrypto.a": "optional_web_net",
    "libwebpdecoder.a": "optional_web_net",
    "libaster_brotli.a": "optional_web_net",
    # Desktop-only host/storage/devtools
    "libaster_posix_storage.a": "desktop_only",
    "libaster_sdl.a": "desktop_only",
    "libaster_inspector.a": "desktop_only",
    "libaster_inspector_posix.a": "desktop_only",
    "libaster_emb_mock.a": "desktop_only",
    # Core third-party engines & codecs
    "libaster_quickjs.a": "third_party_vendors",
    "libaster_dtoa.a": "third_party_vendors",
    "libaster_unicode.a": "third_party_vendors",
    "libcairo.a": "third_party_vendors",
    "libpixman-1.a": "third_party_vendors",
    "libaster_pixman_vendor.a": "third_party_vendors",
    "libaster_thorvg_vendor.a": "third_party_vendors",
    "libjpeg.a": "third_party_vendors",
    "libaster_png.a": "third_party_vendors",
    "libaster_png_inflate.a": "third_party_vendors",
}


def run_cmd(cmd: list[str], timeout: int = 120) -> tuple[int, str, str]:
    proc = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)
    return proc.returncode, proc.stdout, proc.stderr


def parse_sections(binary: Path) -> dict[str, int]:
    info = {
        "file_bytes": binary.stat().st_size if binary.exists() else 0,
        "text_bytes": 0,
        "rodata_bytes": 0,
        "data_bytes": 0,
        "bss_bytes": 0,
        "static_ram_bytes": 0,
    }
    if not binary.exists():
        return info
    sys_name = platform.system()
    if sys_name == "Darwin":
        rc, out, _ = run_cmd(["size", "-m", str(binary)])
        if rc == 0:
            seg = ""
            for line in out.splitlines():
                m_seg = re.match(r"^Segment\s+(\S+):", line)
                if m_seg:
                    seg = m_seg.group(1)
                    continue
                m_sec = re.match(r"^\s+Section\s+(\S+):\s+(\d+)", line)
                if not m_sec:
                    continue
                sec, val = m_sec.group(1), int(m_sec.group(2))
                if seg == "__TEXT" and sec == "__text":
                    info["text_bytes"] += val
                elif seg == "__TEXT" and sec in ("__const", "__cstring", "__ustring"):
                    info["rodata_bytes"] += val
                elif seg == "__DATA_CONST" and sec == "__const":
                    info["rodata_bytes"] += val
                elif seg == "__DATA" and sec == "__data":
                    info["data_bytes"] += val
                elif seg == "__DATA" and sec in ("__bss", "__common"):
                    info["bss_bytes"] += val
    elif sys_name == "Linux":
        rc, out, _ = run_cmd(["size", "-A", str(binary)])
        if rc == 0:
            for line in out.splitlines():
                parts = line.split()
                if len(parts) >= 2 and parts[1].isdigit():
                    sec, val = parts[0], int(parts[1])
                    if sec == ".text":
                        info["text_bytes"] += val
                    elif sec in (".rodata", ".data.rel.ro"):
                        info["rodata_bytes"] += val
                    elif sec == ".data":
                        info["data_bytes"] += val
                    elif sec == ".bss":
                        info["bss_bytes"] += val
    info["static_ram_bytes"] = info["data_bytes"] + info["bss_bytes"]
    return info


def read_dynamic_deps(binary: Path) -> list[str]:
    if not binary.exists():
        return []
    sys_name = platform.system()
    if sys_name == "Darwin":
        rc, out, _ = run_cmd(["otool", "-L", str(binary)])
        if rc != 0:
            return []
        deps = []
        for line in out.splitlines()[1:]:
            tok = line.strip().split(" ", 1)[0]
            if tok:
                deps.append(tok)
        return deps
    if sys_name == "Linux":
        rc, out, _ = run_cmd(["readelf", "-d", str(binary)])
        if rc != 0:
            return []
        return re.findall(r"\(NEEDED\)\s+Shared library:\s+\[([^\]]+)\]", out)
    return []


def collect_archives(build_dir: Path) -> dict:
    seen: dict[str, int] = {}
    for p in sorted(build_dir.rglob("*.a")):
        # Avoid double counting identical archive names copied into multiple dirs (e.g. mbedtls).
        name = p.name
        size = p.stat().st_size
        if name not in seen or size > seen[name]:
            seen[name] = size
    # Prefer libtfpsacrypto.a once; drop duplicate alias libmbedcrypto.a if identical.
    if "libtfpsacrypto.a" in seen and "libmbedcrypto.a" in seen and seen["libtfpsacrypto.a"] == seen["libmbedcrypto.a"]:
        del seen["libmbedcrypto.a"]
    host_tools: dict[str, int] = {}
    for host_only in ("libaster_pbt_natv_compiler.a",):
        if host_only in seen:
            host_tools[host_only] = seen.pop(host_only)
    by_cat: dict[str, int] = {}
    entries = []
    for name, size in sorted(seen.items(), key=lambda kv: (-kv[1], kv[0])):
        cat = ARCHIVE_CATEGORIES.get(name, "other")
        by_cat[cat] = by_cat.get(cat, 0) + size
        entries.append({"name": name, "bytes": size, "category": cat})
    return {"total_bytes": sum(seen.values()), "by_category": by_cat, "archives": entries, "host_tool_archives": host_tools}


def parse_alpha_output(out: str) -> dict:
    res: dict = {"phases": {}, "status": "unknown", "exceptions": None, "peak_bytes": 0, "live_final_bytes": 0, "external_target_bytes": 0}
    for line in out.splitlines():
        m = re.match(r"memory phase=(\S+) live=(\d+) peak=(\d+) blocks=(\d+) calls=(\d+)", line)
        if m:
            phase = m.group(1)
            res["phases"][phase] = {
                "live_bytes": int(m.group(2)),
                "peak_bytes": int(m.group(3)),
                "blocks": int(m.group(4)),
                "calls": int(m.group(5)),
            }
            res["peak_bytes"] = max(res["peak_bytes"], int(m.group(3)))
            if phase == "final":
                res["live_final_bytes"] = int(m.group(2))
        m2 = re.match(r"status=(.+?) exceptions=(\d+) closed_live=(\d+) external_target=(\d+) budget_mib=(\d+)", line)
        if m2:
            res["status"] = m2.group(1).strip()
            res["exceptions"] = int(m2.group(2))
            res["closed_live_bytes"] = int(m2.group(3))
            res["external_target_bytes"] = int(m2.group(4))
            res["budget_mib"] = int(m2.group(5))
    return res


def parse_view_demo_output(out: str) -> dict:
    res: dict = {"status": "unknown"}
    for line in out.splitlines():
        if "heap_peak=" in line and "rss_peak=" in line:
            m_st = re.search(r"status=(.+?)\s+exceptions=(\d+)", line)
            if m_st:
                res["status"] = m_st.group(1).strip()
                res["exceptions"] = int(m_st.group(2))
            for key in ("frames", "heap_peak", "heap_live", "closed_live", "external_target", "rss_peak", "instance_bytes", "closed_blocks", "reserved"):
                m = re.search(rf"\b{key}=(\d+)", line)
                if m:
                    res[key] = int(m.group(1))
            m_vid = re.search(r"\bvideo=(\S+)", line)
            if m_vid:
                res["video"] = m_vid.group(1)
    return res


def measure_build(label: str, build_dir: Path, repo_root: Path, run_tests: bool) -> dict:
    rt = build_dir / "runtime"
    manifest_path = rt / "profile-pruning-manifest.json"
    manifest = json.loads(manifest_path.read_text()) if manifest_path.exists() else {"profile": "UNKNOWN", "options": {}}
    opts = manifest.get("options", {})

    view_demo = rt / "aster_view_demo"
    host_bin = rt / "aster_host"
    alpha_bin = rt / "aster_alpha_application_test"
    budget_bin = rt / "aster_budget_profile_test"
    core_bin = rt / "aster_core_test"

    record: dict = {
        "label": label,
        "profile": manifest.get("profile", "UNKNOWN"),
        "options": opts,
        "host_platform": f"{platform.system()} {platform.machine()} (HOST ONLY - NOT REAL MCU/RTOS BOARD)",
        "binaries": {
            "aster_view_demo": parse_sections(view_demo),
            "aster_host": parse_sections(host_bin),
            "aster_alpha_application_test": parse_sections(alpha_bin),
        },
        "dynamic_deps": {
            "aster_view_demo": read_dynamic_deps(view_demo),
            "aster_host": read_dynamic_deps(host_bin),
        },
        "archives": collect_archives(build_dir),
        "audits": {},
        "memory_runs": {},
    }

    if not run_tests:
        return record

    # 1. Profile pruning symbol & shared-lib audit
    if manifest_path.exists():
        audit_script = repo_root / "tests/audit_profile_pruning.py"
        candidates = [
            ("aster", rt / "libaster.a"),
            ("aster_host", host_bin),
            ("aster_graphics", rt / "libaster_graphics.a"),
            ("aster_text", rt / "libaster_text.a"),
            ("aster_html", rt / "libaster_html.a"),
            ("aster_css", rt / "libaster_css.a"),
            ("aster_script", rt / "libaster_script.a"),
            ("aster_pbt_natv", rt / "libaster_pbt_natv.a"),
            ("aster_view", rt / "libaster_view.a"),
            ("aster_view_demo", view_demo),
        ]
        args = [sys.executable, str(audit_script), str(manifest_path)]
        for name, p in candidates:
            if p.exists():
                args.append(f"{name}={p}")
        rc, out, err = run_cmd(args)
        record["audits"]["profile_pruning"] = {"pass": rc == 0, "output": (out + err).strip()}

    # 2. Core budget & profile C tests
    if budget_bin.exists():
        rc, out, err = run_cmd([str(budget_bin)])
        record["audits"]["budget_profile_test"] = {"pass": rc == 0, "output": (out + err).strip()}

    if core_bin.exists() and (rt / "fixtures/ready").exists():
        rc, out, err = run_cmd([str(core_bin), str(rt / "fixtures")])
        record["audits"]["core_resources_budget"] = {"pass": rc == 0, "output": (out + err).strip().splitlines()[-1] if (out + err).strip() else ""}

    # 3. Alpha dashboard application 8 MiB & 16 MiB runs per compiled backend
    alpha_app = rt / "alpha-fixtures/app"
    if alpha_bin.exists() and alpha_app.exists():
        backends = []
        if opts.get("ASTER_BACKEND_ROMAN", 1):
            backends.append("roman")
        if opts.get("ASTER_BACKEND_CAIRO", 0):
            backends.append("cairo")
        if opts.get("ASTER_BACKEND_THORVG", 0):
            backends.append("thorvg")
        for backend in backends:
            for mib in (8, 16):
                out_argb = build_dir / f"budget-probe-{backend}-{mib}.argb"
                rc, out, err = run_cmd([str(alpha_bin), str(alpha_app), backend, str(out_argb), str(mib)])
                parsed = parse_alpha_output(out)
                parsed["exit_code"] = rc
                parsed["pass"] = (rc == 0 and parsed["status"] == "ok")
                parsed["static_ram_bytes"] = record["binaries"]["aster_alpha_application_test"]["static_ram_bytes"]
                record["memory_runs"][f"alpha_{backend}_{mib}mib"] = parsed

    # 4. aster_view_demo meditation mode across 8 MiB, 16 MiB, and Desktop unlimited
    if view_demo.exists() and alpha_app.exists():
        default_backend = (
            "roman" if opts.get("ASTER_BACKEND_ROMAN", 1)
            else ("cairo" if opts.get("ASTER_BACKEND_CAIRO", 0) else "thorvg")
        )
        modes = [
            ("view_demo_8mib", ["--budget-mib", "8"]),
            ("view_demo_16mib", ["--budget-mib", "16"]),
            ("view_demo_desktop_unlimited", ["--budget-mib", "unlimited"]),
        ]
        if opts.get("NET_ENABLE", 0):
            modes.insert(1, ("view_demo_8mib_no_net", ["--deny-network", "--budget-mib", "8"]))
        for key, extra in modes:
            cmd = [str(view_demo), "--app", str(alpha_app), "--backend", default_backend, "--meditation", "--frames", "3"] + extra
            rc, out, err = run_cmd(cmd)
            parsed = parse_view_demo_output(out + "\n" + err)
            parsed["backend"] = default_backend
            parsed["exit_code"] = rc
            parsed["pass"] = (rc == 0 and parsed.get("status") == "ok")
            parsed["static_ram_bytes"] = record["binaries"]["aster_view_demo"]["static_ram_bytes"]
            record["memory_runs"][key] = parsed

    return record


def fmt_kib(b: int) -> str:
    return f"{b / 1024:.1f} KiB" if b < 1024 * 1024 else f"{b / (1024 * 1024):.2f} MiB"


def render_markdown(results: list[dict], baseline: dict | None) -> str:
    lines = [
        "# Aster Budget & Layering Verification Report",
        "",
        f"- **Host Environment**: `{platform.system()} {platform.machine()}` *(host measurement only; NOT real MCU/RTOS board sign-off)*",
        "- **Accounting Separation**: Engine tracked heap (`heap_peak`/`peak_bytes`) and static mutable RAM (`__data + __bss`) are reported separately from external framebuffer (`external_target`, 1,536,000 B at 800x480x4) and host process RSS (`rss_peak`). Uncovered host items: OS thread stack, small-object slab slack when `platform.context == NULL`, and shared system library caches (ICU/SQLite/Metal/SDL when compiled).",
        "",
        "## 1. Binary Size, Static RAM & Pruning Audit",
        "",
        "| Target Profile | `aster_view_demo` | `__text` | `__rodata/__const` | Static RAM (`data+bss`) | Archives Total | Shared Libs | Pruning Audit |",
        "| --- | ---: | ---: | ---: | ---: | ---: | ---: | --- |",
    ]
    for r in results:
        vd = r["binaries"]["aster_view_demo"]
        deps = r["dynamic_deps"]["aster_view_demo"]
        non_sys = [Path(d).name for d in deps if not d.endswith(("libSystem.B.dylib", "libc++.1.dylib", "libc.so.6", "libm.so.6", "libstdc++.so.6"))]
        audit_ok = r["audits"].get("profile_pruning", {}).get("pass")
        audit_str = "PASS" if audit_ok else ("FAIL" if audit_ok is False else "N/A")
        lines.append(
            f"| `{r['label']}` (`{r['profile']}`) | {fmt_kib(vd['file_bytes'])} ({vd['file_bytes']:,} B) | {fmt_kib(vd['text_bytes'])} | "
            f"{fmt_kib(vd['rodata_bytes'])} | {fmt_kib(vd['static_ram_bytes'])} ({vd['static_ram_bytes']:,} B) | "
            f"{fmt_kib(r['archives']['total_bytes'])} | {len(non_sys)} ({', '.join(non_sys[:4])}{'...' if len(non_sys) > 4 else ''}) | **{audit_str}** |"
        )

    lines += [
        "",
        "## 2. Runtime Memory Budget Matrix (8 MiB / 16 MiB / Desktop)",
        "",
        "| Profile | Workload | Status | Heap Peak | Headroom vs Limit | External Target | Host RSS Peak |",
        "| --- | --- | --- | ---: | ---: | ---: | ---: |",
    ]
    for r in results:
        for wname, w in r["memory_runs"].items():
            peak = w.get("peak_bytes", w.get("heap_peak", 0))
            ext = w.get("external_target_bytes", w.get("external_target", 0))
            rss = w.get("rss_peak", 0)
            limit = 8 * 1024 * 1024 if "8mib" in wname else (16 * 1024 * 1024 if "16mib" in wname else 0)
            headroom = f"{(limit - peak) / 1024:.1f} KiB" if limit else "unbounded"
            rss_s = fmt_kib(rss) if rss else "-"
            st = "PASS" if w.get("pass") else f"FAIL ({w.get('status', 'err')})"
            lines.append(
                f"| `{r['label']}` | `{wname}` | {st} | {fmt_kib(peak)} ({peak:,} B) | {headroom} | {fmt_kib(ext)} | {rss_s} |"
            )

    if baseline:
        base_map = {item["label"]: item for item in baseline.get("builds", [])}
        lines += ["", "## 3. Delta vs Baseline", "", "| Profile | Binary Delta | Static RAM Delta | Peak Heap Deltas |", "| --- | ---: | ---: | --- |"]
        for r in results:
            b = base_map.get(r["label"])
            if not b:
                continue
            d_bin = r["binaries"]["aster_view_demo"]["file_bytes"] - b["binaries"]["aster_view_demo"]["file_bytes"]
            d_ram = r["binaries"]["aster_view_demo"]["static_ram_bytes"] - b["binaries"]["aster_view_demo"]["static_ram_bytes"]
            mem_deltas = []
            for k, w in r["memory_runs"].items():
                if k in b.get("memory_runs", {}):
                    cur_p = w.get("peak_bytes", w.get("heap_peak", 0))
                    old_p = b["memory_runs"][k].get("peak_bytes", b["memory_runs"][k].get("heap_peak", 0))
                    mem_deltas.append(f"`{k}`: {cur_p - old_p:+d} B")
            lines.append(f"| `{r['label']}` | {d_bin:+d} B | {d_ram:+d} B | {', '.join(mem_deltas) or '-'} |")

    return "\n".join(lines) + "\n"


def main() -> int:
    parser = argparse.ArgumentParser(description="Aster cross-tier budget accounting and regression runner.")
    parser.add_argument("--build", action="append", required=True, help="Build spec in label=/path/to/build format (repeatable).")
    parser.add_argument("--repo-root", type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument("--no-run", action="store_true", help="Only inspect binary/archive sizes without executing tests.")
    parser.add_argument("--baseline", type=Path, help="Optional baseline JSON to diff against.")
    parser.add_argument("--json-out", type=Path, help="Write structured JSON report.")
    parser.add_argument("--md-out", type=Path, help="Write Markdown summary report.")
    parser.add_argument("--max-binary-growth-bytes", type=int, default=None, help="Fail if aster_view_demo grows by more than N bytes vs baseline.")
    parser.add_argument("--max-peak-growth-bytes", type=int, default=None, help="Fail if any passing 8/16 MiB workload heap peak grows by more than N bytes vs baseline.")
    parser.add_argument("--fail-on-audit", action="store_true", help="Exit non-zero if any pruning audit or budget_profile_test fails.")
    args = parser.parse_args()

    results = []
    for spec in args.build:
        if "=" not in spec:
            raise SystemExit(f"Invalid --build spec '{spec}', expected label=/path/to/build")
        label, raw_path = spec.split("=", 1)
        results.append(measure_build(label, Path(raw_path).resolve(), args.repo_root.resolve(), not args.no_run))

    baseline = json.loads(args.baseline.read_text()) if args.baseline and args.baseline.exists() else None
    payload = {"builds": results}
    md = render_markdown(results, baseline)

    if args.json_out:
        args.json_out.parent.mkdir(parents=True, exist_ok=True)
        args.json_out.write_text(json.dumps(payload, indent=2) + "\n")
    if args.md_out:
        args.md_out.parent.mkdir(parents=True, exist_ok=True)
        args.md_out.write_text(md)
    else:
        print(md)

    failed = False
    if args.fail_on_audit:
        for r in results:
            for aname, ares in r["audits"].items():
                if not ares.get("pass"):
                    sys.stderr.write(f"AUDIT FAIL [{r['label']}] {aname}: {ares.get('output')}\n")
                    failed = True

    if baseline and (args.max_binary_growth_bytes is not None or args.max_peak_growth_bytes is not None):
        base_map = {item["label"]: item for item in baseline.get("builds", [])}
        for r in results:
            b = base_map.get(r["label"])
            if not b:
                continue
            if args.max_binary_growth_bytes is not None:
                delta = r["binaries"]["aster_view_demo"]["file_bytes"] - b["binaries"]["aster_view_demo"]["file_bytes"]
                if delta > args.max_binary_growth_bytes:
                    sys.stderr.write(f"REGRESSION [{r['label']}]: aster_view_demo grew by {delta} B > {args.max_binary_growth_bytes} B\n")
                    failed = True
            if args.max_peak_growth_bytes is not None:
                for k, w in r["memory_runs"].items():
                    if ("8mib" in k or "16mib" in k) and w.get("pass") and k in b.get("memory_runs", {}):
                        cur_p = w.get("peak_bytes", w.get("heap_peak", 0))
                        old_p = b["memory_runs"][k].get("peak_bytes", b["memory_runs"][k].get("heap_peak", 0))
                        if cur_p - old_p > args.max_peak_growth_bytes:
                            sys.stderr.write(f"REGRESSION [{r['label']}] {k}: peak grew by {cur_p - old_p} B > {args.max_peak_growth_bytes} B\n")
                            failed = True

    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
