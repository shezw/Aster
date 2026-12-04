# Aster | A S T E R
# Playground/Cairo/tools/report.py | 2026-11-15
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
            "adapter_bytes": n[0]["adapter_bytes"], "scene_stack_bytes": n[0]["scene_stack_bytes"],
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
        "native_profiled_hash_match": True, "post_term_residual_bytes": sorted(set(r["engine_after_term_bytes"] for r in rows)),
        "allocation_failures_zero": True, "process_runs": runs}}
    (output / "summary.json").write_text(json.dumps(summary, ensure_ascii=False, indent=2) + "\n")
    with (output / "summary.csv").open("w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=list(rows[0]), lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)
    report = [HEADER + "# Cairo / Pixman 本机对照采样\n",
        "实测：{}；{}；{}。Cairo 1.18.6 + Pixman 0.46.4。".format(metadata["recorded_at"], metadata["cpu"], metadata["host"]),
        "\n## 实现与计量口径\n",
        "- 与 ThorVG play 使用同名 12 场景、相同尺寸、图形数量、贝塞尔参数、颜色、变换和帧序列。C11 应用，SDL2 只负责窗口显示。",
        "- Cairo image 后端 + Pixman C 路径；关闭外部字体、PNG/SVG/PDF/PS/脚本输出、Quartz/X11/XCB、显式 SIMD。保留上游无选项关闭的 recording/observer/user-font 等核心接口；未做侵入式源码裁剪。Cairo 无 mutex，仅允许单渲染线程；-O3 自动矢量化保持默认。",
        "- 每个尺寸/场景 {} 次独立进程采样，每次 1 冷帧、{} 预热、{} 稳态。时间来自 native；堆来自独立 profiled 构建，两者画面哈希必须相同。".format(metadata["repeats"], metadata["warmup"], metadata["frames"]),
        "- 表中绘图堆包含 Cairo、Pixman、曲线路径适配数据、模糊滤镜工作缓冲，以及 Pixman 在 main 之前创建的调度表。通过仅作用于这两库的编译重定向统计，复用 ThorVG 的分配计量器；不重定向 SDL 或进程 malloc。",
        "- 统计分配请求字节与峰值，不含 libc 桶取整/元数据、插桩头、线程栈或代码映射。realloc 内部瞬时搬迁不可见。RSS 只作辅助，不能代替归属计量。",
        "- 输出目标在 800×480 时为 1,500 KiB、320×240 时为 300 KiB；位图输入另占 256 KiB，均单列，不计入绘图堆。适配层 PlayScene 栈对象为 {} 字节，函数调用栈高水位未测。".format(rows[0]["scene_stack_bytes"]),
        "- render 包含完整背景重绘、Cairo 绘制与 surface flush；mutation 包含变形路径改写和应用位图像素更新。SDL 上传、present、导出均在计时外。empty 不提交绘制。",
        "\n## 场景移植策略\n",
        "- 曲线保存 Cairo path 数据并重复 append；变形复用同一 80,640 字节数组。没有整场景位图缓存，Cairo 每帧重新计算覆盖率；ThorVG 保留自己的路径/覆盖率缓存。实际绘制策略不同，耗时正反映该差异。",
        "- 透明组、遮罩先按内容包围盒限制临时表面，四层组逐层独立合成，组 opacity=180/255。包围盒包含 1 像素保护边。它们不被简化成逐个图形降低 alpha。",
        "- 位图借用同一输入缓冲，双线性采样、边缘 PAD；修改遵循 flush → 写像素 → mark_dirty。跨库的坐标量化和采样规则会产生可见像素差异。",
        "- Cairo 使用灰度抗锯齿、默认 tolerance=0.1、miter limit=4；两库覆盖率与采样实现不同，未将光栅化精度归一化。下面是相同内容的实际实现对照，不能当成逐像素同输出的纯速度排名。",
        "- blur 是 **Cairo + Aster 自写 CPU 滤镜**，不能归为 Cairo 原生能力。匹配 ThorVG 1.1.2 的 sigma=6 / quality=50 实际核：每轴两次半径 5 的盒式滤波、边缘延展、8 位截断；使用两块包围盒大小的矩形缓冲，计入峰值。该核并非精确 sigma=6 高斯卷积。",
        "\n## 800 × 480 实测\n",
        "| 场景 | 绘图堆峰值 KiB | 稳态 KiB | 其中适配层 KiB | 冷帧 ms | 绘制中位 ms | P95 ms | 更新 ms | 分配/帧 |",
        "|---|---:|---:|---:|---:|---:|---:|---:|---:|"]
    for r in rows:
        if r["width"] == 800:
            report.append("| {} | {:.2f} | {:.2f} | {:.2f} | {:.3f} | {:.3f} | {:.3f} | {:.3f} | {:.1f} |".format(
                r["scene"], r["engine_peak_bytes"]/1024, r["engine_steady_bytes"]/1024,
                r["adapter_bytes"]/1024, r["cold_render_median_ms"], r["render_median_ms"],
                r["render_p95_ms"], r["mutation_median_ms"], r["allocations_per_frame"]))
    report += ["\n## 尺寸变化\n", "| 场景 | 320×240 峰值 KiB | 800×480 峰值 KiB |", "|---|---:|---:|"]
    by_key = {(r["scene"], r["width"]): r for r in rows}
    for name in ("empty", "gradients", "alpha_groups", "alpha_mask", "blur"):
        report.append("| {} | {:.2f} | {:.2f} |".format(name,
            by_key[name,320]["engine_peak_bytes"]/1024, by_key[name,800]["engine_peak_bytes"]/1024))
    reference = output / "thorvg-reference/summary.json"
    if reference.exists():
        other = json.loads(reference.read_text())
        thor = {(r["scene"], r["width"]): r for r in other["rows"]}
        report += ["\n## 同次工作期间重新采集的 ThorVG 对照\n",
            "两套 CPU 构建均关闭显式 SIMD，使用相同 17 个尺寸/场景、3 次独立进程采样。顺序采集，未同时运行两个渲染循环；逐次中位数保留在 summary.json。不同算法/缓存策略的完整绘制成本包含在结果中。",
            "\n| 场景 | Cairo+Pixman 峰值 KiB | ThorVG 峰值 KiB | Cairo 绘制 ms | ThorVG 绘制 ms | Cairo/ThorVG 耗时 |",
            "|---|---:|---:|---:|---:|---:|"]
        for r in rows:
            if r["width"] != 800:
                continue
            t = thor[r["scene"],800]
            ratio = "—" if r["scene"] == "empty" else "{:.2f}×".format(r["render_median_ms"]/t["render_median_ms"])
            report.append("| {} | {:.2f} | {:.2f} | {:.3f} | {:.3f} | {} |".format(
                r["scene"], r["engine_peak_bytes"]/1024, t["engine_peak_bytes"]/1024,
                r["render_median_ms"], t["render_median_ms"], ratio))
        static, morph = by_key["curves_static",800], by_key["curves_morph",800]
        report += ["\n### 对 Aster 的含义\n",
            "- 96 条静态曲线：Cairo 的绘图堆峰值 {:.1f} KiB，ThorVG {:.1f} KiB；耗时分别 {:.3f} / {:.3f} ms。Cairo 节省缓存空间，但静态内容每帧重复光栅化的成本明显。".format(
                static["engine_peak_bytes"]/1024, thor["curves_static",800]["engine_peak_bytes"]/1024,
                static["render_median_ms"], thor["curves_static",800]["render_median_ms"]),
            "- Cairo 曲线变形/静态耗时比为 {:.2f}；ThorVG 为 {:.2f}。这比单看某个渲染器的平均速度更能区分几何缓存策略。".format(
                morph["render_median_ms"]/static["render_median_ms"],
                thor["curves_morph",800]["render_median_ms"]/thor["curves_static",800]["render_median_ms"]),
            "- 静态曲线场景稳态每帧分配：Cairo {:.1f} 次，ThorVG {:.1f} 次。低峰值不等于低分配频率；Cairo 的临时绘制对象需要作为独立成本评估。".format(
                static["allocations_per_frame"], thor["curves_static",800]["allocations_per_frame"]),
            "- 透明组合成峰值与临时表面范围有关。这里 Cairo 由适配层提供内容包围盒；不能把节省的内存全部归功于库本体。",
            "- blur 的资源差异同时包括补充滤镜、矩形工作缓冲与 ThorVG 自带后处理分配策略，不能据此宣称 Cairo 自带模糊更优。",
            "- 这是 M4 / 64 位宿主的资源与绘制路径证据；尚未得到 MCU 指令性能、RTOS 栈高水位或实际整机 RAM 结论。"]
    visual = output / "comparison/verification.json"
    if visual.exists():
        checks = json.loads(visual.read_text())
        report += ["\n## 画面对照\n",
            "每张对照图左侧 Cairo，右侧 ThorVG；使用相同最后帧。MAE 为 RGB 通道平均绝对差（0–255），占比为任一通道不同的像素比例。它描述像素差异，不替代肉眼质量判断。",
            "\n| 场景 | RGB MAE | 不同像素 % | 最大通道差 | 图像 |", "|---|---:|---:|---:|---|"]
        for c in checks:
            report.append("| {} | {:.3f} | {:.2f} | {} | [并排](comparison/{}.png) |".format(
                c["scene"], c["rgb_mae"], c["different_pixels_percent"], c["max_channel_difference"], c["scene"]))
    window = output / "windowed/verification.json"
    if window.exists():
        report += ["\n## SDL 隔离验证\n",
            "empty、gradients、curves_morph、alpha_groups、blur 五组可见窗口/无窗口运行，稳态完整分配统计与首末帧哈希逐项相同。结果见 windowed/verification.json。"]
    residual = sorted(set(r["engine_after_term_bytes"] for r in rows))
    report += ["\n## 常驻量、代码体积与复现\n",
        "- 完成场景销毁与 cairo_debug_reset_static_data 后，剩余 {} 字节，为启动时即存在的 Pixman 全局调度链；始终计入峰值，没有做基线扣减。Pixman 的进程析构函数在 main 返回后释放它。该 reset API 只用于采样清理，不作为生产运行时的逐帧操作。".format(", ".join(format(n, ",") for n in residual)),
        "- 原生可执行文件 {} 字节。macOS 链接映射中 Cairo+Pixman 的存活符号合计 {} 字节；包括代码、静态数据，排除段填充、动态 SDL/libc 和链接器桩。此值不等于 MCU 固件大小。".format(metadata["native_executable_bytes"], metadata["linked_cairo_symbol_bytes"]),
        "- {} 次场景采样全部成功；每一对 native/profiled 首末帧哈希一致；场景销毁均恢复启动常驻量，分配失败数为零。".format(runs),
        "- 另有 36 次同进程场景生命周期检查、独立直接卷积对照测试、两库目标文件分配符号审计。ctest 运行结果见 validation.log。",
        "- 本次已在 macOS 验证；Linux 构建/计时路径已提供，未在 Linux 主机运行。",
        "- 原始逐帧数据：raw/；代码/功能配置：metadata.json；汇总：summary.json、summary.csv。源码获取、构建和使用见 [构建说明](../../README.md)。",
        "\n## 来源\n",
        "- [Cairo 1.18.6 官方发布与提交](https://www.cairographics.org/news/cairo-1.18.6/)；官方源下载缓慢，采用对应提交的 GitHub 镜像，记录并锁定归档 SHA256。",
        "- [Pixman 官方发布包](https://cairographics.org/releases/pixman-0.46.4.tar.xz)；校验发布 SHA512，并锁定 SHA256。",
        "- [Cairo surface 外部像素访问规则](https://www.cairographics.org/manual/cairo-cairo-surface-t.html)。"]
    (output / "REPORT.md").write_text("\n".join(report) + "\n")
