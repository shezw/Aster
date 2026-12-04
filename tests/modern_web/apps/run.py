# Aster | Native input, snapshots and feedback timing for controlled apps | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import sys
from tempfile import TemporaryDirectory

from PIL import Image
from build import CASES
from journeys import journey
from service import serving

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from effects.run import record, reference_inputs
from govuk_task import text_packet

SIZE = (400, 240)
SUMMARY = (16, 50, 375, 82)
ROOT = Path(__file__).resolve().parents[3]


def write_input(file, actions):
    file.write_bytes(
        b"".join(
            text_packet(a[2], a[0]) if a[1] == "text" else record(a) for a in actions
        )
    )


def normalized(image):
    rgb = image.convert("RGB")
    if rgb.size == SIZE:
        return rgb
    if rgb.width % SIZE[0] or rgb.width // SIZE[0] != rgb.height / SIZE[1]:
        raise ValueError(f"unexpected {rgb.size}")
    return rgb.resize(SIZE, Image.Resampling.LANCZOS)


def native(binary, app, backend, temp, inputs, duration, extra):
    inp = temp / "input"
    write_input(inp, inputs)
    command = [
        binary,
        "--meditation",
        "--backend",
        backend,
        "--app",
        app,
        "--viewport",
        "400x240",
        "--budget-mib",
        "unlimited",
        "--cache-dir",
        "",
        "--timed-replay",
        inp,
        "--run-ms",
        str(duration),
        *extra,
    ]
    p = subprocess.run(
        command,
        capture_output=True,
        text=True,
        errors="replace",
        timeout=duration / 1000 + 38,
    )
    if p.returncode:
        raise RuntimeError(f"Meditation exited {p.returncode}: {p.stderr[-800:]}")
    return p.stdout + "\n" + p.stderr


def picture_checks(image, bg):
    # Sample inside the actual status panel, away from its text and the controls.
    ok = bg is None or image.getpixel((362, 66)) == bg
    if bg is not None:
        colors = image.crop((22, 50, 270, 82)).getdata()
        ok = ok and sum(max(rgb) < 150 for rgb in colors) > 15
    return ok


def functional(args, app, location, out):
    inputs, states = journey(app)
    photos = {}
    rows = {}
    # Checkpoints are taken before the sentinel keydown. Its keyup has no default action.
    for t, name, _, _ in states:
        inputs.append((t, "key", "Shift"))
    inputs.sort()
    index = 0
    seen = 0
    for action in inputs:
        if action[1] == "key" and action[2] == "Shift":
            photos[states[seen][1]] = index
            seen += 1
        index += 2 if action[1] == "key" else 1
    with TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        log = native(
            args.binary,
            location,
            args.backend,
            tmp,
            inputs,
            states[-1][0] + 230,
            [
                "--replay-checkpoints",
                tmp,
                "--trace-boxes",
                "h1,#summary,#detail,input,.row:nth-child(-n+8)",
            ],
        )
        (out / "host.log").write_text(log)
        blocks = dict(
            re.findall(
                r"checkpoint-begin inputs=(\d+)\n(.*?)checkpoint-end inputs=\1",
                log,
                re.S,
            )
        )
        for _, name, expected, color in states:
            idx = str(photos[name])
            f = tmp / (idx + ".argb")
            text = blocks.get(idx, "")
            boxes = re.findall(
                r"^window-box tag=(\w+).*?point=\d+,\d+ text=(.*)$", text, re.M
            )
            present = f.exists() and f.stat().st_size == SIZE[0] * SIZE[1] * 4
            good = False
            if present:
                im = Image.frombytes(
                    "RGBA", SIZE, f.read_bytes(), "raw", "BGRA"
                ).convert("RGB")
                im.save(out / (name + ".png"))
                good = picture_checks(im, color)
            rows[name] = {
                "expected": expected,
                "visible": boxes,
                "image": present,
                "passed": bool(good and any(value == expected for _, value in boxes)),
            }
    if app == "hydrate":
        rows["identity"] = {
            "passed": bool(
                re.search(r'HYDRATION .*"typed":"Vega","same":true,"value":"Vega"', log)
            )
        }
    if app == "async":
        rows["cancel"] = {"passed": "ABORT Oslo" in log}
    if app in ("react", "live"):
        a, b = ("scrolled", "returned") if app == "react" else ("feed", "scrolled")
        if all(rows[x]["image"] for x in (a, b)):
            with (
                Image.open(out / (a + ".png")) as x,
                Image.open(out / (b + ".png")) as y,
            ):
                same = (
                    x.crop((18, 99, 200, 187)).tobytes()
                    == y.crop((18, 99, 200, 187)).tobytes()
                )
            rows["scroll_position"] = {"passed": same if app == "react" else not same}
    status = re.search(
        r"^status=(.*?) exceptions=(\d+) backend=\d+ video=(\w+).*?heap_peak=(\d+).*?rss_peak=(\d+)",
        log,
        re.M,
    )
    return dict(
        passed=bool(
            status
            and status[1] == "ok"
            and status[2] == "0"
            and status[3] == "meditation"
            and all(x["passed"] for x in rows.values())
        ),
        errors=[s for s in log.splitlines() if s.startswith("JS:")],
        states=rows,
        heap_peak=int(status[4]) if status else None,
        rss_peak=int(status[5]) if status else None,
    )


def reference(args, app, location, out):
    inputs, states = journey(app)
    ref_inputs = [(t, "commit" if k == "text" else k, *a) for t, k, *a in inputs]
    steps = reference_inputs(
        args.backend, ref_inputs, [(t, n) for t, n, _, _ in states]
    )
    with TemporaryDirectory() as tmp:
        actionfile = Path(tmp) / "actions.json"
        actionfile.write_text(json.dumps(steps))
        url = (location / "index.html").resolve().as_uri()
        cmd = (
            [
                "node",
                ROOT / "tools/chromium_reference.mjs",
                args.binary,
                url,
                actionfile,
            ]
            if args.backend == "blink"
            else [args.binary, url, "--actions", actionfile, "--background"]
        )
        p = subprocess.run(
            cmd,
            capture_output=True,
            text=True,
            errors="replace",
            timeout=40,
            env=dict(
                os.environ,
                ASTER_REFERENCE_STATE="1",
                ASTER_REFERENCE_VIEWPORT="400x240",
                ASTER_REFERENCE_FRAMES=str(out.resolve()),
            ),
        )
    (out / "host.log").write_text(p.stdout + "\n" + p.stderr)
    try:
        summary = json.loads(p.stdout)["results"]
    except (ValueError, KeyError):
        summary = {}
    observations = {
        n: json.loads(row)
        for n, row in re.findall(r"^APP_STATE ([\w-]+) (.+)$", p.stderr, re.M)
    }
    background = (
        args.backend != "webkit"
        or "WEBKIT_HOST presentation=background visible=0" in p.stderr
    )
    rows = {}
    for _, name, expected, bg in states:
        path = out / (name + ".png")
        if path.exists():
            with Image.open(path) as im:
                image = normalized(im)
            image.save(path)
            seen = observations.get(name, {})
            rows[name] = picture_checks(image, bg) and expected == seen.get(
                "detail" if name == "dialog" else "summary"
            )
            if name in ("typed", "retained"):
                rows[name] = rows[name] and seen.get("input") == (
                    "Kyoto-East" if name == "typed" else "Vega"
                )
        else:
            rows[name] = False
    return dict(
        passed=background
        and p.returncode == 0
        and all(rows.values())
        and summary.get("summary") == states[-1][2],
        final=summary,
        frames=rows,
        observations=observations,
    )


def main():
    p = argparse.ArgumentParser()
    for n in ("binary", "packages", "out"):
        p.add_argument(n, type=Path)
    p.add_argument("backend", choices=("cairo", "thorvg", "blink", "webkit"))
    p.add_argument("--case", nargs="+", choices=CASES, default=CASES)
    p.add_argument(
        "--format",
        nargs="+",
        choices=("directory", "astp"),
        default=("directory", "astp"),
    )
    p.add_argument("--port", type=int, default=18793)
    args = p.parse_args()
    args.binary = args.binary.resolve()
    results = {}
    with serving(args.port) as server:
        for app in args.case:
            for fmt in args.format:
                loc = args.packages / app
                if fmt == "astp":
                    if args.backend in ("webkit", "blink"):
                        continue
                    loc = loc.with_suffix(".astp")
                out = args.out / app / fmt
                out.mkdir(parents=True, exist_ok=True)
                fn = reference if args.backend in ("blink", "webkit") else functional
                requests, batches = len(server.requests), server.batches
                result = fn(args, app, loc, out)
                if app == "async":
                    result["replies"] = server.requests[requests:]
                    result["passed"] &= sorted(
                        x["city"] for x in result["replies"]
                    ) == ["Bern", "Oslo"]
                if app == "live":
                    result["batches"] = server.batches - batches
                    result["passed"] &= result["batches"] == 4
                results[app + "/" + fmt] = result
                print(app, fmt, result["passed"], flush=True)
        results["service"] = {"requests": server.requests, "batches": server.batches}
    (args.out / "results.json").write_text(json.dumps(results, indent=2) + "\n")
    return int(not all(v["passed"] for k, v in results.items() if k != "service"))


if __name__ == "__main__":
    raise SystemExit(main())
