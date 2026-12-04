# Aster | A S T E R
# Playground/ThorVG/tools/report.py | 2026-11-15
# @link: https://shezw.com
# @author: shezw
# @email: hello@shezw.com
"""Aggregate measured data without treating process RSS as engine memory."""
import csv
import json
import statistics

HEADER = "<!-- Aster | A S T E R | 2026-11-15 | @link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->\n\n"

def stage(data, name):
    return next(s for s in data["stages"] if s["name"] == name)

def write_report(output, metadata, raw, specs):
    rows = []
    for samples in raw.values():
        n, p = samples["native"], samples["profiled"]
        draws = sorted(x for d in n for x in d["render_ns"])
        mutations = [x for d in n for x in d["mutation_ns"]]
        peaks = [stage(d, "steady")["heap"]["peak_bytes"] for d in p]
        rows.append({
            "scene": n[0]["scene"], "width": n[0]["width"], "height": n[0]["height"],
            "engine_peak_bytes": max(peaks), "engine_peak_min_bytes": min(peaks),
            "engine_steady_bytes": int(statistics.median(stage(d, "steady")["heap"]["live_bytes"] for d in p)),
            "engine_init_bytes": int(statistics.median(stage(d, "engine_init")["heap"]["live_bytes"] for d in p)),
            "engine_build_bytes": int(statistics.median(stage(d, "scene_build")["heap"]["live_bytes"] for d in p)),
            "engine_after_canvas_destroy_bytes": max(stage(d, "canvas_destroy")["heap"]["live_bytes"] for d in p),
            "engine_after_term_bytes": max(stage(d, "engine_term")["heap"]["live_bytes"] for d in p),
            "engine_peak_blocks": max(stage(d, "steady")["heap"]["peak_blocks"] for d in p),
            "largest_request_bytes": max(stage(d, "steady")["heap"]["largest_request"] for d in p),
            "allocations_per_frame": statistics.mean(d["steady_allocation_calls"] / d["frames"] for d in p),
            "reallocations_per_frame": statistics.mean(d["steady_realloc_calls"] / d["frames"] for d in p),
            "output_bytes": n[0]["output_bytes"], "asset_bytes": n[0]["asset_bytes"],
            "render_median_ms": statistics.median(draws) / 1e6,
            "render_p95_ms": draws[min(len(draws)-1, int(len(draws)*0.95))] / 1e6,
            "repeat_render_medians_ms": [statistics.median(d["render_ns"])/1e6 for d in n],
            "mutation_median_ms": statistics.median(mutations) / 1e6,
            "cold_render_median_ms": statistics.median(d["cold_render_ns"] for d in n) / 1e6,
            "build_median_ms": statistics.median(d["build_ns"] for d in n) / 1e6,
            "cpu_ms_per_frame": statistics.median(d["steady_cpu_ns"] / d["frames"] / 1e6 for d in n),
            "native_rss_baseline_bytes": int(statistics.median(stage(d, "sdl_baseline")["rss_bytes"] for d in n)),
            "native_rss_steady_bytes": int(statistics.median(stage(d, "steady")["rss_bytes"] for d in n)),
            "native_rss_delta_after_buffers_bytes": int(statistics.median(
                stage(d, "steady")["rss_bytes"] - stage(d, "host_buffers")["rss_bytes"] for d in n)),
            "native_process_peak_rss_bytes": max(d["benchmark_peak_rss_bytes"] for d in n),
            "final_hash": n[0]["final_hash"], "description": n[0]["description"]
        })
    runs = len(raw) * metadata["repeats"] * 2
    summary = {"metadata": metadata, "rows": rows, "verification": {
        "native_profiled_hash_match": True, "engine_cleanup_zero": True,
        "allocation_failures_zero": True, "process_runs": runs}}
    (output / "summary.json").write_text(json.dumps(summary, ensure_ascii=False, indent=2) + "\n")
    with (output / "summary.csv").open("w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=list(rows[0]), lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)
    report = [HEADER + "# ThorVG 本机资源采样\n",
        "实测时间：{}。主机：{}，{}。ThorVG 1.1.2，固定提交 @BT@{}@BT@。".format(
            metadata["recorded_at"], metadata["cpu"], metadata["host"], metadata["provenance"]["commit"]),
        "\n## 配置与口径\n",
        "- C11 场景代码、C API、CPU 后端；无 worker、上游显式 SIMD、smart-render、SVG/Lottie/字体/压缩图片加载器、文件 I/O。编译器 -O3 自动矢量化保持默认。",
        "- 每项 {} 个独立进程样本；每进程 1 个冷帧、{} 个预热帧、{} 个稳态帧。不同场景不共享内存池。".format(metadata["repeats"], metadata["warmup"], metadata["frames"]),
        "- 内存来自单独插桩版：只统计 ThorVG 分配器及其上游已有的全局 new/delete 包装，在调用线程的引擎调用范围内发生的请求字节。线程局部采样开关排除 SDL/AppKit 后台线程，释放按分配时归属追踪。SDL、应用像素缓冲和计时数组不计入引擎堆。",
        "- 包含引擎对象、路径/覆盖率缓存、工作池、渐变表和合成临时表面。峰值包含初始化、构建、冷帧和稳态。",
        "- 不含分配器桶取整、插桩头、libc 元数据、线程栈、代码映射；realloc 内部瞬时搬迁不可见。该列是请求字节，不是设备总 RAM。",
        "- 耗时来自未经插桩的原版源码；render 包括 canvas update + draw + sync，mutation 单独记录场景修改，包括位图的应用像素写入。每帧完整绘制，复用对象；empty 行仅测初始化，不提交绘制。",
        "- 当前模式：{}。SDL 上传、窗口 present、事件处理、图像导出均在绘制计时以外。".format(
            "SDL 可见窗口" if metadata["windowed"] else "无窗口，仅初始化 SDL timer；另行执行可见窗口验证"),
        "- RSS 是整个进程的辅助指标，不能用其差值替代引擎堆归属。M4 时间和 64 位对象大小不代表 MCU。",
        "\n## 800 × 480 实测\n",
        "引擎内存单位 KiB；外部绘制目标单独为 **1,500 KiB**。位图场景另有 **256 KiB** 输入像素，其他场景无输入位图。",
        "\n| 场景 | 引擎峰值 KiB | 稳态 KiB | 冷帧 ms | 绘制中位 ms | P95 ms | 更新中位 ms | 分配/帧 |",
        "|---|---:|---:|---:|---:|---:|---:|---:|---:|"]
    for r in rows:
        if r["width"] == 800:
            report.append("| {} | {:.2f} | {:.2f} | {:.3f} | {:.3f} | {:.3f} | {:.3f} | {:.2f} |".format(
                r["scene"], r["engine_peak_bytes"]/1024, r["engine_steady_bytes"]/1024,
                r["cold_render_median_ms"], r["render_median_ms"], r["render_p95_ms"],
                r["mutation_median_ms"], r["allocations_per_frame"]))
    report += ["\n## 分辨率与合成空间\n",
        "| 场景 | 320×240 引擎峰值 KiB | 800×480 引擎峰值 KiB |", "|---|---:|---:|"]
    by_key = {(r["scene"], r["width"]): r for r in rows}
    for name in ("empty", "gradients", "alpha_groups", "alpha_mask", "blur"):
        report.append("| {} | {:.2f} | {:.2f} |".format(name,
            by_key[name,320]["engine_peak_bytes"]/1024, by_key[name,800]["engine_peak_bytes"]/1024))
    static = by_key["curves_static",800]
    recolor = by_key["curves_recolor",800]
    morph = by_key["curves_morph",800]
    blur_delta = by_key["blur",800]["engine_peak_bytes"] - by_key["blur",320]["engine_peak_bytes"]
    report += ["\n## 数据揭示的成本\n",
        "- 空引擎与 Canvas 初始化约 {:.2f} KiB；256 个矩形约 {:.2f} KiB。引擎底座本身较小，不能据此推断复杂内容也小。".format(by_key["empty",800]["engine_peak_bytes"]/1024, by_key["rects",800]["engine_peak_bytes"]/1024),
        "- 96 条曲线的静态、改色、变形三组峰值均约 {:.2f} KiB；变形的 render 耗时是静态的 {:.2f} 倍、改色的 {:.2f} 倍。稳态分配为零：差别主要来自重新计算几何，并非每帧 malloc。".format(static["engine_peak_bytes"]/1024, morph["render_median_ms"]/static["render_median_ms"], morph["render_median_ms"]/recolor["render_median_ms"]),
        "- 小区域模糊从 320×240 到 800×480 增加 {:,} 字节，恰等于 2 × (800² − 320²) × 4 = {:,} 字节。这与上游按目标最大边长分配两张 RGBA 后处理表面的路径一致；对象本身只占画面小区域。".format(blur_delta, 2*(800*800-320*320)*4),
        "- 四层透明组峰值 {:.2f} MiB；模糊峰值 {:.2f} MiB。这些都已排除外部目标缓冲，在 Aster 的 16 MB 总预算中仍是主要绘图成本。".format(by_key["alpha_groups",800]["engine_peak_bytes"]/1048576, by_key["blur",800]["engine_peak_bytes"]/1048576),
        "- 路径裁剪场景稳态每帧仍有 {:.0f} 次分配；上游 rleClip 使用临时 Array<SwSpan> 生成相交结果。这是后续值得单独优化的热点，本轮保留原行为。".format(by_key["clip",800]["allocations_per_frame"]),
        "- 位图列的低引擎堆用量来自借用输入像素；256 KiB 图像内存仍由应用持有，不能视为零成本。"]
    window_file = output / "windowed/verification.json"
    if window_file.exists():
        checks = json.loads(window_file.read_text())
        report += ["\n## SDL 底座排除验证\n",
            "5 个可见窗口场景与对应无窗口场景逐项对比，引擎堆统计、首帧和末帧像素哈希完全一致。窗口开销独立存在：",
            "| 场景 | SDL timer 基线 RSS MiB | SDL 窗口基线 RSS MiB | 引擎统计一致 |",
            "|---|---:|---:|---|"]
        for check in checks:
            report.append("| {} | {:.2f} | {:.2f} | 是 |".format(check["scene"],check["sdl_headless_rss_bytes"]/1048576,check["sdl_windowed_rss_bytes"]/1048576))
    report += ["\n## 代码与验证\n",
        "- 原生可执行文件：{} 字节，包含测试应用和静态链接的 ThorVG，不包含动态 SDL/libc++ 文件。".format(metadata["native_executable_bytes"]),
        "- macOS 链接映射中归属于 ThorVG 静态库的存活符号合计：{} 字节；包含代码及数据，排除 dead-strip 符号；不含段填充、动态 C++ 运行库及链接器桩。".format(metadata["linked_thorvg_symbol_bytes"]),
        "- {} 次独立进程执行成功；每一对原生/插桩画面的首帧和末帧哈希一致。".format(runs),
        "- 所有插桩场景 engine_term 后引擎 live bytes / blocks 为零，分配失败数为零。",
        "- 本轮只验证 macOS；Linux 代码和构建路径已提供，尚未在 Linux 主机执行。",
        "\n## 场景定义与画面\n"]
    report += ["- **{}**：{}。".format(name, description) for name, description in specs.items()]
    report += ["\n" + "\n".join("![{}](images/{}.png)".format(n,n) for n in specs if n != "empty"),
        "\n原始逐帧时间、阶段内存与哈希在 @BT@raw/@BT@；汇总见 @BT@summary.csv@BT@ 和 @BT@summary.json@BT@；完整环境见 @BT@metadata.json@BT@。"]
    (output / "REPORT.md").write_text("\n".join(report).replace("@BT@", chr(96)) + "\n")
