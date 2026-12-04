# Aster | A S T E R
# Playground/tools/merge_renderer_reports.py | 2026-11-15
# @link: https://shezw.com
# @author: shezw
# @email: hello@shezw.com
"""Reconcile preserved benchmark samples; no renderer execution or new timing runs."""
import csv
import hashlib
import json
import pathlib
import re
import statistics

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / "Playground/reports/20261115-renderer-comparison"
BASE = ROOT / "Playground/Cairo/reports/20261115-m4"
ORIGINAL = ROOT / "Playground/ThorVG/reports/20261115-m4"
PATHS = {"thorvg": BASE / "thorvg-reference", "cairo": BASE}

def stage(sample, name):
    return next(s["heap"] for s in sample["stages"] if s["name"] == name)

def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def table(headers, rows):
    return "\n".join(["| " + " | ".join(headers) + " |",
        "| " + " | ".join("---" for _ in headers) + " |"] +
        ["| " + " | ".join(map(str, row)) + " |" for row in rows])

def number(value, digits=2):
    return format(value, ".{}f".format(digits))

def collect(root, row):
    key = "{}-{}x{}".format(row["scene"], row["width"], row["height"])
    samples = {}
    for variant in ("native", "profiled"):
        files = sorted((root / "raw").glob(key + "-" + variant + "-*.json"))
        assert len(files) == 3, (key, variant)
        samples[variant] = [json.loads(f.read_text()) for f in files]
        for d in samples[variant]:
            assert (d["scene"],d["width"],d["height"]) == (row["scene"],row["width"],row["height"])
            assert d["frames"] == 120 and d["warmup"] == 12
            assert len(d["render_ns"]) == len(d["mutation_ns"]) == d["frames"]
            assert d["workers"] == 0 and not d["simd"] and not d["windowed"]
            assert d["output_bytes"] == d["width"] * d["height"] * 4
            assert d["asset_bytes"] == row["asset_bytes"]
            assert stage(d, "engine_term")["failures"] == 0
            startup = stage(d, "library_startup") if "cairo" in d else {"live_bytes": 0, "live_blocks": 0}
            for k in ("live_bytes", "live_blocks"):
                assert stage(d, "engine_term")[k] == startup[k], (key, k)
    native, profiled = samples["native"], samples["profiled"]
    for n, p in zip(native, profiled):
        assert (n["first_hash"], n["final_hash"]) == (p["first_hash"], p["final_hash"])
    draws = sorted(t for d in native for t in d["render_ns"])
    assert statistics.median(draws) / 1e6 == row["render_median_ms"]
    peaks = [stage(d, "steady")["peak_bytes"] for d in profiled]
    assert min(peaks) == row["engine_peak_min_bytes"]
    assert max(peaks) == row["engine_peak_bytes"]
    assert len(set(peaks)) == 1, "Report's deterministic-peak statement needs revisiting"
    metrics = dict(row)
    metrics.update({
        "frame_median_ms": statistics.median(x+y for d in native for x,y in zip(d["render_ns"],d["mutation_ns"])) / 1e6,
        # Deliberately exclude process startup, SDL, and external buffer creation.
        "api_init_build_cold_median_ms": statistics.median(d["init_ns"] + d["build_ns"] + d["cold_render_ns"] for d in native) / 1e6,
        "requests_bytes_per_frame": statistics.mean((stage(d,"steady")["requested_total"] - stage(d,"warm")["requested_total"]) / d["frames"] for d in profiled),
        "malloc_calloc_calls_per_frame": statistics.mean((d["steady_allocation_calls"]-d["steady_realloc_calls"]) / d["frames"] for d in profiled),
        "realloc_calls_per_frame": statistics.mean(d["steady_realloc_calls"] / d["frames"] for d in profiled),
        "render_repeat_min_ms": min(statistics.median(d["render_ns"])/1e6 for d in native),
        "render_repeat_max_ms": max(statistics.median(d["render_ns"])/1e6 for d in native),
        "warmup_to_steady_live_growth_bytes": max(stage(d,"steady")["live_bytes"]-stage(d,"warm")["live_bytes"] for d in profiled),
    })
    assert all(stage(d,"steady")["live_bytes"] == stage(d,"warm")["live_bytes"] for d in profiled)
    return metrics

def link_map(path):
    objects, sections, result = {}, [], {}
    part = ""
    for line in path.read_text().splitlines():
        if line == "# Object files:": part = "objects"
        elif line == "# Sections:": part = "sections"
        elif line == "# Symbols:": part = "symbols"
        elif line.startswith("# Dead Stripped Symbols"): part = "dead"
        if part == "objects":
            m = re.match(r"\[\s*(\d+)\]\s+(.*)", line)
            if m:
                for archive in ("libthorvg_native.a", "libcairo.a", "libpixman-1.a"):
                    if archive in m[2]: objects[int(m[1])] = archive
        elif part == "sections":
            m = re.match(r"0x(\w+)\s+0x(\w+)\s+(\S+)\s+(\S+)", line)
            if m: sections.append((int(m[1],16), int(m[2],16), m[3], m[4]))
        elif part == "symbols":
            m = re.match(r"0x(\w+)\s+0x(\w+)\s+\[\s*(\d+)\]", line)
            if not m or int(m[3]) not in objects: continue
            address, size = int(m[1],16), int(m[2],16)
            if not size: continue
            matches = [s for s in sections if s[0] <= address and address+size <= s[0]+s[1]]
            assert len(matches) == 1, line
            _, _, segment, section = matches[0]
            bucket = result.setdefault(objects[int(m[3])], {})
            key = segment + "/" + section
            bucket[key] = bucket.get(key, 0) + size
    return result

def main():
    summaries = {key: json.loads((path/"summary.json").read_text()) for key,path in PATHS.items()}
    original = json.loads((ORIGINAL/"summary.json").read_text())
    tmeta, cmeta = summaries["thorvg"]["metadata"], summaries["cairo"]["metadata"]
    assert original["metadata"]["native_executable_sha256"] == tmeta["native_executable_sha256"]
    metrics = {key: {(r["scene"],r["width"],r["height"]): collect(PATHS[key],r) for r in d["rows"]}
               for key,d in summaries.items()}
    assert metrics["thorvg"].keys() == metrics["cairo"].keys()
    assert len(metrics["thorvg"]) == len(original["rows"]) == 17
    for old in original["rows"]:
        collect(ORIGINAL,old)
        current = metrics["thorvg"][old["scene"],old["width"],old["height"]]
        assert old["engine_peak_bytes"] == current["engine_peak_bytes"]
    code = link_map(ORIGINAL/"native-link.map")
    code.update(link_map(BASE/"native-link.map"))
    assert sum(code["libthorvg_native.a"].values()) == tmeta["linked_thorvg_symbol_bytes"]
    assert sum(sum(code[lib].values()) for lib in ("libcairo.a","libpixman-1.a")) == cmeta["linked_cairo_symbol_bytes"]
    visuals = json.loads((BASE/"comparison/verification.json").read_text())
    assert len(visuals) == 12
    for root in (BASE, ORIGINAL):
        checks = json.loads((root/"windowed/verification.json").read_text())
        assert len(checks) == 5
        assert all(x["engine_heap_matches_headless"] and x["pixels_match_headless"] for x in checks)
    rows = []
    for key in metrics["thorvg"]:
        t, c = metrics["thorvg"][key], metrics["cairo"][key]
        rows.append({"scene":key[0], "width":key[1], "height":key[2], "thorvg":t, "cairo":c,
            "cairo_to_thorvg_render_ratio": c["render_median_ms"]/t["render_median_ms"] if t["render_median_ms"] else None,
            "cairo_to_thorvg_heap_ratio": c["engine_peak_bytes"]/t["engine_peak_bytes"],
            "cairo_peak_saving_bytes":t["engine_peak_bytes"]-c["engine_peak_bytes"]})
    provenance = {}
    for name,root in {**PATHS,"thorvg_original":ORIGINAL}.items():
        digest = hashlib.sha256()
        files = sorted((root/"raw").glob("*.json"))
        assert len(files) == 102
        for path in files:
            digest.update(path.name.encode()+b"\0"+path.read_bytes())
        provenance[name] = {"directory":str(root.relative_to(ROOT)), "summary_sha256":sha(root/"summary.json"),
                            "raw_files":len(files), "raw_set_sha256":digest.hexdigest()}
    OUT.mkdir(parents=True,exist_ok=True)
    data = {"schema":1, "sources":provenance, "linked_library_sections_bytes":code,
            "rows":rows, "image_differences":visuals,
            "verification":{"compared_runs":204,"historical_runs_checked":102,"dimension_scene_pairs":17,
                "native_profiled_hash_matches":True,"repeat_peaks_identical":True,
                "steady_live_growth_zero":True,"original_thorvg_binary_and_peaks_match":True}}
    (OUT/"comparison.json").write_text(json.dumps(data,ensure_ascii=False,indent=2)+"\n")
    flat = []
    for row in rows:
        r = {k:v for k,v in row.items() if k not in ("thorvg","cairo")}
        for engine in ("thorvg","cairo"):
            for field in ("engine_peak_bytes","engine_steady_bytes","render_median_ms","render_p95_ms",
                    "frame_median_ms","api_init_build_cold_median_ms","malloc_calloc_calls_per_frame",
                    "realloc_calls_per_frame","requests_bytes_per_frame","render_repeat_min_ms","render_repeat_max_ms"):
                r[engine+"_"+field] = row[engine][field]
        flat.append(r)
    with (OUT/"comparison.csv").open("w",newline="") as f:
        writer = csv.DictWriter(f,fieldnames=list(flat[0]),lineterminator="\n"); writer.writeheader(); writer.writerows(flat)
    replacements = build_tables(rows, code, visuals)
    template = (pathlib.Path(__file__).with_name("renderer_comparison.template.md")).read_text()
    for name,content in replacements.items(): template = template.replace("{{"+name+"}}",content)
    assert not re.search(r"\{\{\w+\}\}",template)
    (OUT/"REPORT.md").write_text(template)
    print("PASS: 204 comparison runs, 102 historical runs, 17 cases, heap/time hashes and link maps reconciled")
    print(OUT/"REPORT.md")

def build_tables(rows, code, visuals):
    large = [r for r in rows if r["width"]==800]
    get = lambda name,w=800: next(r for r in rows if r["scene"]==name and r["width"]==w)
    result = {}
    result["MAIN_TABLE"] = table(["场景","ThorVG 峰值 KiB","Cairo 峰值 KiB","ThorVG 绘制 ms","Cairo 绘制 ms","C/T 耗时"],
        [[r["scene"],number(r["thorvg"]["engine_peak_bytes"]/1024),number(r["cairo"]["engine_peak_bytes"]/1024),
          number(r["thorvg"]["render_median_ms"],3),number(r["cairo"]["render_median_ms"],3),
          number(r["cairo_to_thorvg_render_ratio"])+"×" if r["cairo_to_thorvg_render_ratio"] else "—"] for r in large])
    result["LIFETIME_TABLE"] = table(["场景","ThorVG 帧末持有 KiB","Cairo 帧末持有 KiB","T 请求次数/帧","C 请求次数/帧","C 其中 realloc/帧","T 累计请求 KiB/帧","C 累计请求 KiB/帧"],
        [[r["scene"],number(r["thorvg"]["engine_steady_bytes"]/1024),number(r["cairo"]["engine_steady_bytes"]/1024),
          number(r["thorvg"]["allocations_per_frame"],1),number(r["cairo"]["allocations_per_frame"],1),
          number(r["cairo"]["realloc_calls_per_frame"],1),number(r["thorvg"]["requests_bytes_per_frame"]/1024),
          number(r["cairo"]["requests_bytes_per_frame"]/1024)] for r in large])
    result["RESOLUTION_TABLE"] = table(["场景","T 320×240 KiB","T 800×480 KiB","C 320×240 KiB","C 800×480 KiB"],
        [[name]+[number(get(name,w)[e]["engine_peak_bytes"]/1024) for e,w in
            (("thorvg",320),("thorvg",800),("cairo",320),("cairo",800))]
            for name in ("empty","gradients","alpha_groups","alpha_mask","blur")])
    result["COLD_TABLE"] = table(["场景","T API 初始化+构建+冷帧 ms","C 对应 ms","T 更新+绘制 ms","C 更新+绘制 ms"],
        [[r["scene"]]+[number(r[e][field],3) for field in ("api_init_build_cold_median_ms","frame_median_ms") for e in ("thorvg","cairo")]
            for r in large if r["scene"] in ("rects","curves_static","curves_morph","gradients","bitmap_update","alpha_groups","blur")])
    result["REPEATS_TABLE"] = table(["场景","T 三次中位数范围 ms","C 三次中位数范围 ms","T P95 ms","C P95 ms"],
        [[r["scene"]]+[number(r[e]["render_repeat_min_ms"],3)+"–"+number(r[e]["render_repeat_max_ms"],3) for e in ("thorvg","cairo")]
         +[number(r[e]["render_p95_ms"],3) for e in ("thorvg","cairo")] for r in large if r["scene"]!="empty"])
    code_rows = []
    for lib,sections in code.items():
        instruction = sections.get("__TEXT/__text",0)
        readonly = sum(v for k,v in sections.items() if k.startswith("__TEXT/") and k!="__TEXT/__text")
        reloc = sum(v for k,v in sections.items() if k.startswith("__DATA_CONST/"))
        tls = sum(v for k,v in sections.items() if k.startswith("__DATA/__thread"))
        rw = sum(v for k,v in sections.items() if k.startswith("__DATA/") and not k.startswith("__DATA/__thread"))
        code_rows.append([lib,number(instruction/1024),number(readonly/1024),number(reloc/1024),rw,tls,number(sum(sections.values())/1024)])
    result["CODE_TABLE"] = table(["静态库","指令 KiB","只读数据 KiB","重定位后只读 KiB","可写静态 B","TLS B","存活符号合计 KiB"],code_rows)
    result["IMAGES_TABLE"] = table(["场景","RGB MAE（0–255 标度）","不同像素 %","最大通道差","画面"],
        [[v["scene"],number(v["rgb_mae"],3),number(v["different_pixels_percent"]),v["max_channel_difference"],
          "[Cairo 左 / ThorVG 右](../../Cairo/reports/20261115-m4/comparison/"+v["scene"]+".png)"] for v in visuals])
    return result

if __name__ == "__main__":
    main()
