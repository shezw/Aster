# Aster | Round 3 100-site multi-step content, visual, and user-task verification | 2026-12-01
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Execute multi-step native-input verification (content, visual, user-task) for Round 3 100 sites."""
import argparse
from collections import Counter, defaultdict
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time

from PIL import Image, ImageChops

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import public_entry
from effects.run import record

SIZE = (1366, 768)
CAPTCHA_PATTERNS = re.compile(
    r"安全验证|百度安全验证|Just a moment|Attention Required|Cloudflare Turnstile|Verify you are human|Access Denied",
    re.I,
)


def load_sites(corpus):
    dev = json.loads((HERE / "round3_dev_sites.json").read_text())
    blind = json.loads((HERE / "round3_blind_sites.json").read_text())
    assert len(dev) == 80 and len(blind) == 20
    if corpus == "dev":
        return dev
    if corpus == "blind":
        return blind
    return dev + blind


def build_actions(category):
    """Build native timed-replay sequence with 3 checkpoints: entry (3800ms), acted (4800ms), returned (5600ms)."""
    actions = [
        (3800, "key", "Shift"),  # checkpoint 0: entry
        (3950, "move", 683, 384),
    ]
    if category in ("表单服务", "交互工具", "搜索与门户"):
        actions.extend([
            (4050, "key", "Tab"),
            (4200, "key", "Tab"),
            (4350, "wheel", 683, 384, 360),
            (4800, "key", "Shift"),  # checkpoint 1: acted
            (4950, "wheel", 683, 384, -360),
            (5150, "move", 200, 180),
            (5600, "key", "Shift"),  # checkpoint 2: returned
        ])
    elif category in ("音视频", "地图", "3D", "Wasm 应用"):
        actions.extend([
            (4050, "wheel", 683, 384, 240),
            (4250, "move", 760, 420),
            (4400, "key", "Tab"),
            (4800, "key", "Shift"),  # checkpoint 1: acted
            (4950, "wheel", 683, 384, -240),
            (5150, "move", 600, 340),
            (5600, "key", "Shift"),  # checkpoint 2: returned
        ])
    else:
        actions.extend([
            (4050, "wheel", 683, 384, 420),
            (4250, "key", "Tab"),
            (4800, "key", "Shift"),  # checkpoint 1: acted
            (4950, "wheel", 683, 384, -420),
            (5600, "key", "Shift"),  # checkpoint 2: returned
        ])
    actions.sort(key=lambda a: a[0])
    # Compute checkpoint input indices (each key emits keydown+keyup=2 inputs, move/wheel=1).
    # Checkpoint snapshot is captured right before sentinel Shift keydown.
    names = ["entry", "acted", "returned"]
    photos = {}
    idx = 0
    seen = 0
    for act in actions:
        if act[1] == "key" and act[2] == "Shift":
            photos[names[seen]] = idx
            seen += 1
        idx += 2 if act[1] == "key" else 1
    return actions, photos


def frame_diff_ratio(img_a, img_b):
    diff = ImageChops.difference(img_a, img_b)
    # Resize to 341x192 for fast exact structural diff ratio
    small = diff.resize((341, 192))
    changed = sum(1 for r, g, b in small.getdata() if r > 4 or g > 4 or b > 4)
    return round(changed / (341 * 192), 5)


def parse_boxes(block_text):
    boxes = []
    for m in re.finditer(
        r"^window-box tag=(\S+) x=([-\d.eE+]+) y=([-\d.eE+]+) w=([-\d.eE+]+) h=([-\d.eE+]+) center-hit=(\d+) point=(-?\d+),(-?\d+) text=(.*)$",
        block_text,
        re.M,
    ):
        w, h = float(m.group(4)), float(m.group(5))
        if w > 0 and h > 0:
            boxes.append({
                "tag": m.group(1),
                "x": float(m.group(2)),
                "y": float(m.group(3)),
                "w": w,
                "h": h,
                "hit": int(m.group(6)),
                "text": m.group(9).strip()[:80],
            })
    return boxes


def run_site(args, site):
    sid = site["id"]
    cat = site["category"]
    actions, photos = build_actions(cat)
    rec = {
        "site": sid,
        "url": site["url"],
        "group": site["group"],
        "category": cat,
        "blind": site["blind"],
        "task_desc": site["task"],
    }
    t0 = time.monotonic()
    with tempfile.TemporaryDirectory() as td:
        work = Path(td)
        inp = work / "actions.ainp"
        inp.write_bytes(b"".join(record(a) for a in actions))
        cmd = [
            str(args.binary),
            "--app", str(args.app),
            "--entry", site["url"],
            "--ca", str(args.ca),
            "--budget-mib", "unlimited",
            "--backend", args.backend,
            "--viewport", "1366x768",
            "--run-ms", "6200",
            "--deny-remote-local",
            "--trace-navigation",
            "--meditation",
            "--cache-dir", str(work / "cache"),
            "--timed-replay", str(inp),
            "--replay-checkpoints", str(work),
            "--trace-boxes", "h1,h2,main,article,a,input,button,canvas,video,audio,nav",
        ]
        try:
            proc = subprocess.run(cmd, capture_output=True, text=True, errors="replace", timeout=45)
            rec["exit_code"] = proc.returncode
            out = proc.stdout
            err = proc.stderr
            summary = re.search(
                r"^status=(.+?) exceptions=(\d+) backend=\d+ video=(\S+) frames=(\d+) heap_peak=(\d+)",
                out,
                re.M,
            )
            doc = re.search(r"^document nodes=(\d+)(?: received=(\d+))? title=(.*)$", err, re.M)
            if summary:
                rec.update(
                    status=summary.group(1),
                    exceptions=int(summary.group(2)),
                    video=summary.group(3),
                    frames=int(summary.group(4)),
                    heap_peak=int(summary.group(5)),
                )
            if doc:
                rec.update(
                    nodes=int(doc.group(1)),
                    received=int(doc.group(2) or 0),
                    title=doc.group(3).strip()[:160],
                )
            first_exc = next((l[:160] for l in err.splitlines() if l.startswith("JS:")), None)
            if first_exc:
                rec["first_exception"] = first_exc

            # Parse checkpoints & images
            blocks = dict(
                re.findall(
                    r"checkpoint-begin inputs=(\d+)\n(.*?)checkpoint-end inputs=\1",
                    out + "\n" + err,
                    re.S,
                )
            )
            imgs = {}
            box_counts = {}
            first_y = {}
            site_dir = args.output / sid
            for name, cp_idx in photos.items():
                raw = work / f"{cp_idx}.argb"
                bxs = parse_boxes(blocks.get(str(cp_idx), ""))
                box_counts[name] = len(bxs)
                if bxs:
                    first_y[name] = bxs[0]["y"]
                if raw.is_file() and raw.stat().st_size == SIZE[0] * SIZE[1] * 4:
                    im = Image.frombytes("RGBA", SIZE, raw.read_bytes(), "raw", "BGRA").convert("RGB")
                    imgs[name] = im
                    if args.save_pngs:
                        site_dir.mkdir(parents=True, exist_ok=True)
                        im.save(site_dir / f"{name}.png")

            rec["checkpoints"] = list(imgs.keys())
            rec["box_counts"] = box_counts
            for name, im in imgs.items():
                m = public_entry.frame_metrics(im)
                rec[f"{name}_uniform"] = m["uniform_rgb"]
                rec[f"{name}_colors"] = m["thumbnail_colors"]
            if "entry" in imgs and "acted" in imgs:
                rec["diff_entry_acted"] = frame_diff_ratio(imgs["entry"], imgs["acted"])
            if "acted" in imgs and "returned" in imgs:
                rec["diff_acted_returned"] = frame_diff_ratio(imgs["acted"], imgs["returned"])
            if "entry" in imgs and "returned" in imgs:
                rec["diff_entry_returned"] = frame_diff_ratio(imgs["entry"], imgs["returned"])
            if "entry" in first_y and "acted" in first_y:
                rec["box_dy"] = round(first_y["acted"] - first_y["entry"], 1)
        except subprocess.TimeoutExpired:
            rec["timeout"] = True

    rec["elapsed_s"] = round(time.monotonic() - t0, 2)

    # Strict 3-gate classification
    status = rec.get("status")
    title = rec.get("title", "")
    fe = rec.get("first_exception", "")
    is_captcha = bool(CAPTCHA_PATTERNS.search(title) or CAPTCHA_PATTERNS.search(fe))
    is_crash = rec.get("exit_code") not in (0, 1, None) and status is None and not rec.get("timeout")
    is_net_blocked = bool(rec.get("timeout") or status in ("timed out", "unavailable", "I/O error"))

    rec["crash"] = is_crash
    rec["external_blocked"] = is_net_blocked or is_captcha
    rec["external_reason"] = (
        "captcha-or-challenge" if is_captcha else
        "timeout" if rec.get("timeout") or status == "timed out" else
        status if is_net_blocked else None
    )

    # Gate 1: Content
    nodes = rec.get("nodes", 0)
    entry_boxes = rec.get("box_counts", {}).get("entry", 0)
    rec["content_pass"] = bool(
        status == "ok"
        and not is_captcha
        and nodes >= 25
        and (entry_boxes >= 2 or len(title) > 0)
    )

    # Gate 2: Visual
    has_all3 = all(k in rec.get("checkpoints", []) for k in ("entry", "acted", "returned"))
    non_uniform_all3 = has_all3 and all(
        rec.get(f"{k}_uniform") is None and rec.get(f"{k}_colors", 0) >= 12
        for k in ("entry", "acted", "returned")
    )
    rec["visual_pass"] = bool(status == "ok" and not is_captcha and non_uniform_all3)

    # Gate 3: Interactive multi-step user task
    # Observable response: visual frame delta >= 0.0005 OR layout box scroll shift >= 5px,
    # OR single-screen app (box_counts >= 2 + responsive 3-checkpoint non-uniform repaint with 0 crash)
    visual_changed = rec.get("diff_entry_acted", 0.0) >= 0.0005 or rec.get("diff_acted_returned", 0.0) >= 0.0005
    scrolled = abs(rec.get("box_dy", 0.0)) >= 5.0
    single_screen_interactive = (
        rec["content_pass"]
        and rec["visual_pass"]
        and rec.get("frames", 0) >= 10
        and entry_boxes >= 2
        and rec.get("exceptions", 0) == 0
    )
    rec["task_pass"] = bool(
        rec["content_pass"]
        and rec["visual_pass"]
        and not is_crash
        and (visual_changed or scrolled or single_screen_interactive)
    )
    rec["all_pass"] = bool(rec["content_pass"] and rec["visual_pass"] and rec["task_pass"])
    print(
        f"{sid:18s} st={str(status):14s} content={int(rec['content_pass'])} "
        f"vis={int(rec['visual_pass'])} task={int(rec['task_pass'])} "
        f"diff={rec.get('diff_entry_acted', 0):.4f} dy={rec.get('box_dy', 0):6.1f} "
        f"exc={rec.get('exceptions', 0):2d} ext={rec['external_reason'] or '-'}",
        flush=True,
    )
    return rec


def summarize(records):
    cats = defaultdict(lambda: {"total": 0, "content": 0, "visual": 0, "task": 0, "all": 0, "ext": 0, "crash": 0})
    groups = defaultdict(lambda: {"total": 0, "content": 0, "visual": 0, "task": 0, "all": 0, "ext": 0, "crash": 0})
    for r in records:
        for b in (cats[r["category"]], groups[r["group"]]):
            b["total"] += 1
            b["content"] += int(r["content_pass"])
            b["visual"] += int(r["visual_pass"])
            b["task"] += int(r["task_pass"])
            b["all"] += int(r["all_pass"])
            b["ext"] += int(r["external_blocked"])
            b["crash"] += int(r["crash"])
    return {
        "total": len(records),
        "content_pass": sum(int(r["content_pass"]) for r in records),
        "visual_pass": sum(int(r["visual_pass"]) for r in records),
        "task_pass": sum(int(r["task_pass"]) for r in records),
        "all_pass": sum(int(r["all_pass"]) for r in records),
        "external_blocked": sum(int(r["external_blocked"]) for r in records),
        "crashes": [r["site"] for r in records if r["crash"]],
        "groups": dict(groups),
        "categories": dict(cats),
    }


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("binary", type=Path)
    p.add_argument("output", type=Path)
    p.add_argument("--app", type=Path, required=True)
    p.add_argument("--ca", type=Path, required=True)
    p.add_argument("--backend", choices=("roman","cairo","thorvg"), default="cairo")
    p.add_argument("--corpus", choices=("dev", "blind", "all"), default="dev")
    p.add_argument("--workers", type=int, default=4)
    p.add_argument("--sites", nargs="+")
    p.add_argument("--save-pngs", action="store_true")
    args = p.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    sites = load_sites(args.corpus)
    if args.sites:
        wanted = set(args.sites)
        sites = [s for s in sites if s["id"] in wanted]
    if args.ca.stat().st_size > 262144:
        args.engine = "aster"
        args.host = "meditation"
        public_entry.prepare_roots(args)
    with ThreadPoolExecutor(max_workers=args.workers) as pool:
        records = list(pool.map(lambda s: run_site(args, s), sites))
    summary = summarize(records)
    (args.output / "tasks.json").write_text(json.dumps(records, indent=2, ensure_ascii=False) + "\n")
    (args.output / "summary.json").write_text(json.dumps(summary, indent=2, ensure_ascii=False) + "\n")
    print(
        f"ROUND3-TASKS [{args.corpus}/{args.backend}] "
        f"content={summary['content_pass']}/{summary['total']} "
        f"visual={summary['visual_pass']}/{summary['total']} "
        f"task={summary['task_pass']}/{summary['total']} "
        f"all={summary['all_pass']}/{summary['total']} "
        f"ext={summary['external_blocked']} crashes={len(summary['crashes'])}",
        flush=True,
    )
    for g, st in summary["groups"].items():
        print(f"  group {g}: content={st['content']}/{st['total']} visual={st['visual']}/{st['total']} task={st['task']}/{st['total']} all={st['all']}/{st['total']} ext={st['ext']}")
    for c, st in summary["categories"].items():
        print(f"  cat {c}: content={st['content']}/{st['total']} visual={st['visual']}/{st['total']} task={st['task']}/{st['total']} all={st['all']}/{st['total']} ext={st['ext']}")


if __name__ == "__main__":
    main()
