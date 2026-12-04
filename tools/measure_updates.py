# Aster | A S T E R | 2026-11-21
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Measure dashboard updates through SDL and summarize the resulting samples."""
import argparse
import csv
import gzip
import io
import math
import statistics
import subprocess
from collections import Counter, defaultdict
from pathlib import Path


def run(args):
    args.logs.mkdir(parents=True, exist_ok=True)
    for backend in ("cairo", "thorvg"):
        for budget, variant in ((8, "dashboard"), (16, "dashboard"), (8, "div"), (8, "svg")):
            name = f"{args.platform}-{backend}-{budget}-{variant}"
            cmd = [args.probe, args.app, backend, str(budget), str(args.iterations), "--window"]
            if variant != "dashboard":
                cmd.append("--" + variant)
            with (args.logs / (name + ".log")).open("w") as f:
                subprocess.run(cmd, stdout=f, check=True)
            print(name, flush=True)


def percentile(values, fraction):
    return sorted(values)[math.ceil(len(values) * fraction) - 1]


def report(args):
    rows = []
    for log in sorted(args.logs.glob("*.log")):
        platform, backend, budget, variant = log.stem.split("-")
        lines = log.read_text().splitlines()
        if "PASS probe functional cleanup" not in lines:
            raise ValueError(f"Incomplete capture: {log}")
        driver = next(s.split("=")[1] for s in lines if s.startswith("WINDOW driver="))
        for line in lines:
            if line.startswith("TIMING "):
                rows.append(dict(platform=platform, backend=backend, budget=budget, variant=variant,
                                 driver=driver, **dict(x.split("=") for x in line.split()[1:])))
    if not rows:
        raise ValueError("No window samples")
    args.out.mkdir(parents=True, exist_ok=True)
    with (args.out / "samples.csv.gz").open("wb") as raw:
        with gzip.GzipFile(fileobj=raw, mode="wb", mtime=0) as compressed:
            with io.TextIOWrapper(compressed, newline="") as f:
                writer = csv.DictWriter(f, fieldnames=list(rows[0]), lineterminator="\n")
                writer.writeheader()
                writer.writerows(rows)
    groups = defaultdict(list)
    keys = ["platform", "backend", "budget", "variant", "phase"]
    for row in rows:
        groups[tuple(row[k] for k in keys)].append(row)
    summaries = []
    for group, samples in groups.items():
        for subset, items in (("all", samples), ("changed", [s for s in samples if int(s["pixels"])])):
            if not items or (subset == "changed" and len(items) == len(samples)):
                continue
            result = dict(zip(keys, group), subset=subset, n=len(items))
            for metric in ("total_us", "eval_us", "node_set_us", "binding_us", "pump_us", "dispatch_us", "style_us",
                           "layout_us", "render_us", "present_us", "pixels", "binding_nodes", "style_nodes",
                           "tree_builds", "layout_boxes", "scene_builds", "local_paragraphs"):
                values = [float(s[metric]) for s in items]
                result[metric + "_p50"] = round(statistics.median(values), 3)
                result[metric + "_p95"] = round(percentile(values, .95), 3)
            result["reasons"] = " ".join(f"{k}={v}" for k, v in sorted(Counter(s["reason"] for s in items).items()))
            summaries.append(result)
    with (args.out / "timings.csv").open("w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=list(summaries[0]), lineterminator="\n")
        writer.writeheader()
        writer.writerows(summaries)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(required=True)
    measure = commands.add_parser("run")
    measure.add_argument("probe")
    measure.add_argument("app")
    measure.add_argument("platform", choices=["macos", "linux"])
    measure.add_argument("logs", type=Path)
    measure.add_argument("--iterations", type=int, default=48)
    measure.set_defaults(handler=run)
    summarize = commands.add_parser("report")
    summarize.add_argument("logs", type=Path)
    summarize.add_argument("out", type=Path)
    summarize.set_defaults(handler=report)
    args = parser.parse_args()
    args.handler(args)
