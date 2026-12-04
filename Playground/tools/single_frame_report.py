# Aster | A S T E R
# Playground/tools/single_frame_report.py | 2026-11-15
# @link: https://shezw.com
# @author: shezw
# @email: hello@shezw.com
"""Verify and summarize fresh single-frame samples; never execute renderers."""
import argparse
import csv
import hashlib
import json
import math
import pathlib
import statistics
from single_frame import check, heap, ENGINES


def stats(ns):
    values=sorted(ns)
    return {"count":len(values), "sum_ms":sum(values)/1e6,
            "mean_ms":statistics.mean(values)/1e6, "median_ms":statistics.median(values)/1e6,
            "p95_ms":values[math.ceil(len(values)*.95)-1]/1e6,
            "min_ms":values[0]/1e6,"max_ms":values[-1]/1e6}


def table(headers, rows):
    return "\n".join(["| "+" | ".join(headers)+" |", "| "+" | ".join("---" for _ in headers)+" |"]+
                     ["| "+" | ".join(map(str,row))+" |" for row in rows])


def fmt(value):
    return f"{value:.3f}"


def load(output, scene, engine, mode, variant, count):
    file=output/"raw"/f"{scene}-{mode}-{engine}-{variant}.jsonl"
    rows=[json.loads(line) for line in file.read_text().splitlines()]
    assert [row["repeat"] for row in rows] == list(range(count))
    samples=[row["sample"] for row in rows]
    for s in samples:
        check(s,mode,1 if mode=="fresh" else 100)
        assert s["scene"]==scene and s["variant"]==variant
        assert (s["width"],s["height"])==(800,480)
    return samples


def summarize(output):
    meta=json.loads((output/"metadata.json").read_text())
    assert "finished_at" in meta, "Sampling not finished"
    data={"schema":1,"metadata":meta,"cases":[],"raw_sha256":{}}
    for scene in meta["scenes"]:
        case={"scene":scene}
        for engine in ENGINES:
            raw={mode:{variant:load(output,scene,engine,mode,variant,
                    meta["fresh_repeats"] if mode=="fresh" else meta["retained_repeats"])
                 for variant in ("native","profiled")} for mode in ("fresh","retained")}
            assert len({s["first_hash"] for mode in raw.values() for samples in mode.values() for s in samples})==1
            fresh=raw["fresh"]["native"]
            phases={field:stats(s[field] for s in fresh) for field in
                    ("init_ns","build_ns","cold_render_ns","destroy_ns","term_ns")}
            phases["build_render_ns"]=stats(s["build_ns"]+s["cold_render_ns"] for s in fresh)
            phases["lifecycle_ns"]=stats(sum(s[f] for f in ("init_ns","build_ns","cold_render_ns","destroy_ns","term_ns")) for s in fresh)
            profiled=raw["fresh"]["profiled"]
            mem=[]
            for s in profiled:
                built,cold,end=heap(s,"scene_build"),heap(s,"cold_frame"),heap(s,"engine_term")
                mem.append({"peak_bytes":cold["peak_bytes"],"after_build_bytes":built["live_bytes"],
                    "after_draw_bytes":cold["live_bytes"],"after_term_bytes":end["live_bytes"],
                    "render_allocation_calls":cold["allocation_calls"]-built["allocation_calls"],
                    "render_realloc_calls":cold["realloc_calls"]-built["realloc_calls"],
                    "render_requested_bytes":cold["requested_total"]-built["requested_total"],
                    "total_requested_bytes":cold["requested_total"],"total_allocation_calls":cold["allocation_calls"],
                    "asset_bytes":s["asset_bytes"],"output_bytes":s["output_bytes"]})
            assert all(m==mem[0] for m in mem), (scene,engine,"memory not deterministic")
            controls=raw["retained"]["native"]
            controlmem=[]
            for s in raw["retained"]["profiled"]:
                cold,steady=heap(s,"cold_frame"),heap(s,"steady")
                controlmem.append({"peak_bytes":steady["peak_bytes"],"after_draw_bytes":steady["live_bytes"],
                    "allocation_calls_per_frame":(steady["allocation_calls"]-cold["allocation_calls"])/99,
                    "realloc_calls_per_frame":(steady["realloc_calls"]-cold["realloc_calls"])/99,
                    "requested_bytes_per_frame":(steady["requested_total"]-cold["requested_total"])/99})
            assert all(m==controlmem[0] for m in controlmem)
            reused=stats(t for s in controls for t in s["render_ns"])
            batch=stats(s["cold_render_ns"]+sum(s["render_ns"]) for s in controls)
            case[engine]={"fresh":phases,"memory":mem[0],"retained_memory":controlmem[0],
                          "retained_redraw":reused,"retained_100_total":batch,
                          "retained_runs":[{"first_ms":s["cold_render_ns"]/1e6,
                            "redraw_mean_ms":statistics.mean(s["render_ns"])/1e6,
                            "total_ms":(s["cold_render_ns"]+sum(s["render_ns"]))/1e6} for s in controls],
                          "first_hash":fresh[0]["first_hash"]}
        case["fresh_cairo_to_thorvg_ratio"]=case["cairo"]["fresh"]["cold_render_ns"]["sum_ms"]/case["thorvg"]["fresh"]["cold_render_ns"]["sum_ms"]
        case["retained_cairo_to_thorvg_ratio"]=case["cairo"]["retained_redraw"]["mean_ms"]/case["thorvg"]["retained_redraw"]["mean_ms"]
        data["cases"].append(case)
    for p in sorted((output/"raw").glob("*.jsonl")):
        data["raw_sha256"][p.name]=hashlib.sha256(p.read_bytes()).hexdigest()
    (output/"summary.json").write_text(json.dumps(data,ensure_ascii=False,indent=2)+"\n")
    flat=[]
    for case in data["cases"]:
        row={"scene":case["scene"]}
        for engine in ENGINES:
            item=case[engine]
            for phase,values in item["fresh"].items():
                for stat,val in values.items():
                    row[engine+"_fresh_"+phase+"_"+stat]=val
            for field,val in item["memory"].items():row[engine+"_"+field]=val
            row[engine+"_retained_redraw_mean_ms"]=item["retained_redraw"]["mean_ms"]
            row[engine+"_retained_100_total_mean_ms"]=item["retained_100_total"]["mean_ms"]
        row["fresh_cairo_to_thorvg_ratio"]=case["fresh_cairo_to_thorvg_ratio"]
        row["retained_cairo_to_thorvg_ratio"]=case["retained_cairo_to_thorvg_ratio"]
        flat.append(row)
    with (output/"summary.csv").open("w",newline="") as f:
        writer=csv.DictWriter(f,fieldnames=list(flat[0]),lineterminator="\n")
        writer.writeheader();writer.writerows(flat)
    return data


def write_tables(output,data):
    cases=data["cases"]
    sections=[]
    sections.append("## 单帧 ×100：仅首次绘制时间\n\n"+table(
        ["场景","T 合计 ms","C 合计 ms","T 均值 ms","C 均值 ms","C/T"],
        [[c["scene"]]+[fmt(c[e]["fresh"]["cold_render_ns"][v]) for v in ("sum_ms","mean_ms") for e in ENGINES]
         +[fmt(c["fresh_cairo_to_thorvg_ratio"])+"×" if c["scene"]!="empty" else "—"] for c in cases]))
    sections.append("## 同输入复用对照\n\n"+table(
        ["场景","单帧 C/T","复用 C/T","T 首次/复用均值","C 首次/复用均值","T 连续100帧 ms","C 连续100帧 ms"],
        [[c["scene"],fmt(c["fresh_cairo_to_thorvg_ratio"])+"×",fmt(c["retained_cairo_to_thorvg_ratio"])+"×"]+
         [fmt(c[e]["fresh"]["cold_render_ns"]["mean_ms"]/c[e]["retained_redraw"]["mean_ms"])+"×" for e in ENGINES]+
         [fmt(c[e]["retained_100_total"]["mean_ms"]) for e in ENGINES] for c in cases if c["scene"]!="empty"]))
    sections.append("## 首帧峰值和分配代价\n\n"+table(
        ["场景","T 峰值 KiB","C 峰值 KiB","T 绘制请求次数","C 绘制请求次数","T 绘制累计请求 KiB","C 绘制累计请求 KiB"],
        [[c["scene"]]+[f'{c[e]["memory"]["peak_bytes"]/1024:.2f}' for e in ENGINES]+
         [c[e]["memory"]["render_allocation_calls"] for e in ENGINES]+
         [f'{c[e]["memory"]["render_requested_bytes"]/1024:.2f}' for e in ENGINES] for c in cases]))
    sections.append("## 首帧结束持有和后续分配\n\n"+table(
        ["场景","T 首帧持有 KiB","C 首帧持有 KiB","T 复用请求/帧","C 复用请求/帧","T 复用累计 KiB/帧","C 复用累计 KiB/帧"],
        [[c["scene"]]+[f'{c[e]["memory"]["after_draw_bytes"]/1024:.2f}' for e in ENGINES]+
         [f'{c[e]["retained_memory"]["allocation_calls_per_frame"]:.1f}' for e in ENGINES]+
         [f'{c[e]["retained_memory"]["requested_bytes_per_frame"]/1024:.2f}' for e in ENGINES] for c in cases]))
    phase_rows=[]
    for c in cases:
        for e in ENGINES:
            p=c[e]["fresh"]
            phase_rows.append([c["scene"],e]+[fmt(p[f]["mean_ms"]) for f in
                ("init_ns","build_ns","cold_render_ns","destroy_ns","term_ns","build_render_ns","lifecycle_ns")])
    sections.append("## 分阶段均值（ms / 单次）\n\n"+table(
        ["场景","库","初始化","构建","绘制","销毁","清理","构建+绘制","完整生命周期"],phase_rows))
    sections.append("## 首次绘制分布（ms / 单次）\n\n"+table(
        ["场景","库","中位数","P95","最小","最大"],
        [[c["scene"],e]+[fmt(c[e]["fresh"]["cold_render_ns"][s]) for s in ("median_ms","p95_ms","min_ms","max_ms")]
         for c in cases for e in ENGINES]))
    header="<!-- Aster | A S T E R | 2026-11-15 | @link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->\n"
    preface=("# 单帧 ×100 复算表\n\nT = ThorVG；C = Cairo + Pixman（blur 含 Aster 补充滤镜）。800×480，CPU，零 worker，显式 SIMD 关闭。\n\n"
        "每场景每库 100 个独立 native 进程，每进程仅绘制初始状态一帧；另外 100 个 profiled 进程记录内存。"
        "复用对照在每场景开始、中间、结束各运行一次，每进程同输入连续画 100 帧（1 次首次 + 99 次复用，零预热）。"
        "复用时间列取三次合计的均值，复用单帧统计合并 297 帧。\n\n"
        "主表合计是 100 次实际计时相加；进程加载、SDL、源像素初始化、哈希和文件输出不计入。"
        "构建和销毁单列；完整生命周期为每样本先相加五个阶段，再统计，仍不含进程加载与外部像素准备。"
        "fresh 的操作系统代码页、CPU 缓存没有人为清空；它保证没有前一次绘制的引擎对象/覆盖率缓存。"
        "首次/复用差值包含引擎缓存、分配复用及首次执行效应，不能全部归给某一项。\n\n"
        "内存取 profiled 请求字节，100 次完全一致；含库/适配层及内部效果表面，外部目标 1,500 KiB、位图源 256 KiB 单列。"
        "绘制请求次数含 realloc；累计请求不是同时占用。堆中不含栈、分配器元数据及桶取整。\n\n"
        "curves_recolor、curves_morph 与 bitmap_update 在此实验均固定初始状态，不执行改色、变形或像素更新；前三种曲线初始图相同。"
        "empty 只计量调用底噪，不作速度比结论。两库输出精度仍与原 play 一致，未为了本次比较调整抗锯齿或采样质量。\n\n")
    (output/"TABLES.md").write_text(header+preface+"\n\n".join(sections)+"\n")


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("directory",type=pathlib.Path)
    args=p.parse_args()
    data=summarize(args.directory.resolve())
    write_tables(args.directory.resolve(),data)
    total=len(data["cases"])*2*2*(data["metadata"]["fresh_repeats"]+3)
    print("PASS",total,"process samples; exact counts, fixed pixels, cleanup, deterministic memory; tables rebuilt")
    for c in data["cases"]:
        print(c["scene"],"fresh C/T",fmt(c["fresh_cairo_to_thorvg_ratio"]),
              "retained C/T",fmt(c["retained_cairo_to_thorvg_ratio"]))


if __name__=="__main__":main()
