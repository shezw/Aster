# Aster | Input release to visible application feedback | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
from bisect import bisect_left
import hashlib
import json
import math
from pathlib import Path
import resource
from tempfile import TemporaryDirectory

from PIL import Image
from build import CASES
from journeys import click
from run import native, SIZE, SUMMARY
from service import serving

# Match the entire readable status area to the independently captured task state.
TARGET = {
    "form": "receipt",
    "react": "album",
    "vue": "filtered",
    "hydrate": "station",
    "async": "latest",
    "live": "selected",
}
WARMUPS = 3


def sequence(app, count):
    actions = [(0, "move", 385, 215)]
    intervals = []
    t = 620
    if app in ("react", "live"):
        actions.append((400, "wheel", 62, 141, 64 if app == "react" else 96))
    if app == "hydrate":
        actions += click(180, 60, 108) + [(270, "text", "Vega")]
    for i in range(count):
        if app == "form":
            actions += click(t, 122, 108) + [(t + 48, "text", "-East")]
            delta = 65
        elif app == "hydrate" and i:
            actions += click(t, 55, 108) + [(t + 50, "text", "Vega")]
            delta = 76
        elif app == "async":
            actions += click(t, 55, 108)
            delta = 78
        else:
            delta = 0
        x, y = {
            "form": (200, 108),
            "react": (65, 140),
            "vue": (63, 107),
            "hydrate": (201, 108),
            "async": (182, 108),
            "live": (62, 140),
        }[app]
        actions += click(t + delta, x, y)
        release = len(actions) - 1
        at = t + delta + 30
        # Restore the actual UI before the next trial, using the same public controls as a user.
        reset = {
            "form": (60, 108),
            "react": (55, 108),
            "vue": (63, 107),
            "hydrate": (320, 108),
            "live": (62, 173),
        }
        if app in reset:
            actions += click(at + 100, *reset[app])
            end = release + 1
            t = at + 205
        else:
            t = at + 160
            end = release + 1
        intervals.append((release, end))
    actions.append((t + 250, "move", 388, 218))
    return actions, intervals


def digest(image):
    return hashlib.sha256(image.crop(SUMMARY).convert("RGB").tobytes()).digest()


def parse(file):
    inputs = []
    times = []
    pixels = []
    with file.open("rb") as stream:
        while line := stream.readline():
            fields = line.split()
            t = int(fields[1]) / 1e6
            if fields[0] == b"I":
                inputs.append((t, int(fields[2])))
                continue
            if fields[0] != b"F" or tuple(map(int, fields[2:])) != SIZE:
                raise ValueError("invalid frame")
            data = stream.read(4 * SIZE[0] * SIZE[1])
            if len(data) != 4 * SIZE[0] * SIZE[1]:
                raise ValueError("short frame")
            times.append(t)
            pixels.append(digest(Image.frombytes("RGBA", SIZE, data, "raw", "BGRA")))
    return inputs, times, pixels


def stats(samples):
    data = sorted(samples)
    return (
        {
            k: round(data[math.ceil(len(data) * v) - 1], 3)
            for k, v in [("p50", 0.5), ("p95", 0.95), ("max", 1)]
        }
        if data
        else {}
    )


def measure(args, app, fmt):
    path = args.packages / app
    if fmt == "astp":
        path = path.with_suffix(".astp")
    with Image.open(args.functional / app / fmt / (TARGET[app] + ".png")) as expected:
        target = digest(expected)
    actions, intervals = sequence(app, args.repeat + WARMUPS)
    with TemporaryDirectory() as d:
        tmp = Path(d)
        f = tmp / "frames"
        before = resource.getrusage(resource.RUSAGE_CHILDREN)
        log = native(
            args.binary,
            path,
            args.backend,
            tmp,
            actions,
            actions[-1][0] + 110,
            ["--frame-trace", f],
        )
        after = resource.getrusage(resource.RUSAGE_CHILDREN)
        if not f.exists():
            raise ValueError("missing frame stream: " + log[-500:])
        inputs, times, pixels = parse(f)
    # Each benchmark action is one native packet (no synthetic key-pair actions).
    kinds = {"move": 1, "down": 0, "up": 2, "text": 7, "wheel": 4}
    if [kinds[a[1]] for a in actions] != [k for _, k in inputs]:
        raise ValueError("incomplete input: " + log[-500:])
    records = []
    for sid, (release, boundary) in enumerate(intervals):
        t = inputs[release][0]
        lo = bisect_left(times, t)
        hi = bisect_left(times, inputs[boundary][0])
        valid = lo > 0 and pixels[lo - 1] != target
        changed = next(
            (j for j in range(lo, hi) if valid and pixels[j] != pixels[lo - 1]), None
        )
        reached = next(
            (j for j in range(lo, hi) if valid and pixels[j] == target), None
        )
        records.append(
            dict(
                warmup=sid < WARMUPS,
                feedback_ms=None if changed is None else round(times[changed] - t, 3),
                result_ms=None if reached is None else round(times[reached] - t, 3),
            )
        )
    samples = records[WARMUPS:]
    feedback = [r["feedback_ms"] for r in samples if r["feedback_ms"] is not None]
    results = [r["result_ms"] for r in samples if r["result_ms"] is not None]
    verified = (
        len(results) == len(samples)
        and "status=ok exceptions=0 " in log
        and "video=meditation" in log
    )
    return dict(
        passed=verified and stats(feedback)["p95"] <= 100,
        samples=len(samples),
        matched=len(results),
        feedback_ms=stats(feedback),
        result_ms=stats(results),
        records=records,
        cpu_seconds=round(
            after.ru_utime + after.ru_stime - before.ru_utime - before.ru_stime, 3
        ),
        host=next((s for s in log.splitlines() if s.startswith("status=")), ""),
    )


def main():
    p = argparse.ArgumentParser()
    for n in ("binary", "packages", "functional", "out"):
        p.add_argument(n, type=Path)
    p.add_argument("backend", choices=("cairo", "thorvg"))
    p.add_argument("--repeat", type=int, default=50)
    p.add_argument("--case", nargs="+", choices=CASES, default=CASES)
    p.add_argument(
        "--format",
        nargs="+",
        choices=("directory", "astp"),
        default=("directory", "astp"),
    )
    p.add_argument("--port", type=int, default=18793)
    args = p.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    if args.repeat < 1:
        p.error("positive repetition count required")
    results = {}
    validation = json.loads((args.functional / "results.json").read_text())
    with serving(args.port) as server:
        for app in args.case:
            for fmt in args.format:
                key = app + "/" + fmt
                if not validation[key]["passed"]:
                    results[key] = {"passed": False, "error": "functional task failed"}
                else:
                    start = len(server.requests)
                    results[key] = measure(args, app, fmt)
                    if app == "async":
                        results[key]["service_wait_ms"] = {
                            city: stats(
                                [
                                    v["wait_ms"]
                                    for v in server.requests[start:]
                                    if v["city"] == city
                                ]
                            )
                            for city in ("Oslo", "Bern")
                        }
                print(
                    key,
                    results[key].get("matched"),
                    results[key].get("feedback_ms"),
                    flush=True,
                )
                (args.out / "results.json").write_text(
                    json.dumps(results, indent=2) + "\n"
                )
    return int(not all(r["passed"] for r in results.values()))


if __name__ == "__main__":
    raise SystemExit(main())
