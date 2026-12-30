# Aster | Visible transition and scroll cadence on the published 200-track player | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Measure actual Meditation submissions without page observers or DOM queries."""

import argparse
from bisect import bisect_left, bisect_right
from hashlib import sha256
import json
import math
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory

from effects.run import record

# Includes one full 47 px row and its border at any scroll offset.
REGION = (8, 76, 180, 58)
BORDER = bytes.fromhex("475141ff")
WHEELS = 16
WARMUP = 3
DURATION = 620
GATE = 33.3


def inputs(trials):
    actions = [(0, "move", 38, 250)]
    bounds = []
    for i in range(trials):
        t = 200 + i * 1980
        actions.extend([(t, "down", 120, 253), (t + 30, "up", 120, 253)])
        start = len(actions) - 1
        for j in range(WHEELS):
            actions.append((t + 810 + j * 16, "wheel", 44, 114, 2))
        actions.extend([(t + 1190, "down", 38, 253), (t + 1220, "up", 38, 253)])
        bounds.append((start, start + 1, len(actions) - 2))
    return actions, bounds


def frames(file):
    times, readings, dispatches = [], [], []
    left, top, w, h = REGION
    with file.open("rb") as stream:
        while line := stream.readline():
            tag, stamp, *rest = line.split()
            stamp = int(stamp) / 1e6
            if tag == b"I":
                dispatches.append((stamp, int(rest[0])))
                continue
            if tag != b"F" or list(map(int, rest)) != [w, h]:
                raise ValueError("invalid trace record")
            raw = stream.read(w * h * 4)
            if len(raw) != w * h * 4:
                raise ValueError("incomplete frame")
            # Read the leading X of the row line at viewport y=91, and the
            # Y of a full horizontal border at x=178. No layout engine values.
            row = raw[(91 - top) * w * 4 : (92 - top) * w * 4]
            x = row.find(BORDER)
            scan = (178 - left) * 4
            y = next(
                (
                    y
                    for y in range(h)
                    if raw[scan + 4 * w * y : scan + 4 * w * y + 4] == BORDER
                ),
                None,
            )
            times.append(stamp)
            readings.append(
                (
                    left + x // 4 if x >= 0 and x % 4 == 0 else None,
                    (top + y) % 47 if y is not None else None,
                    sha256(raw).digest(),
                )
            )
    return times, readings, dispatches


def distribution(values):
    sort = sorted(values)
    return (
        {
            k: round(sort[math.ceil(p * len(sort)) - 1], 3)
            for k, p in (("p50", 0.5), ("p95", 0.95), ("max", 1))
        }
        if sort
        else {}
    )


def timing(changes, start):
    marks = [start, *changes]
    return [round(b - a, 3) for a, b in zip(marks, marks[1:])]


def observe(times, readings, dispatch, bounds):
    start, first, leave = bounds
    release, wheel, end = (dispatch[i][0] for i in (start, first, leave))
    lo, mid, hi = (bisect_left(times, t) for t in (release, wheel, end))
    xs = []
    moves = []
    changes = []
    previous = readings[lo - 1][2]
    for stamp, (x, _, pixel) in zip(times[lo:mid], readings[lo:mid]):
        if x is None:
            continue
        if not xs or x != xs[-1]:
            xs.append(x)
            moves.append(stamp)
        if pixel != previous:
            changes.append(stamp)
            previous = pixel
    # A late start is included. Stationary time after the final position is not.
    # Require contact with the first, middle and final ranges so a single final
    # image cannot pass with an apparently excellent submit timestamp.
    slide_ok = (
        len(xs) >= 4
        and xs[0] >= 48
        and any(28 <= v <= 38 for v in xs)
        and xs[-1] == 12
        and all(b <= a for a, b in zip(xs, xs[1:]))
    )
    slide = timing(changes, release)
    phase = readings[mid - 1][1]
    positions = [0]
    scroll_marks = []
    if phase is not None:
        for stamp, (_, y, _) in zip(times[mid:hi], readings[mid:hi]):
            if y is None:
                continue
            offset = (phase - y) % 47
            if offset != positions[-1]:
                positions.append(offset)
                scroll_marks.append(stamp)
    scroll_ok = positions[-1] == 2 * WHEELS and all(
        a < b for a, b in zip(positions, positions[1:])
    )
    scroll = timing(scroll_marks, wheel)
    return dict(
        slide=dict(
            valid=slide_ok,
            intervals_ms=slide,
            edges_x=xs,
            edge_times_ms=[round(s - release, 3) for s in moves],
            first_feedback_ms=slide[0] if slide else None,
            last_change_ms=round(changes[-1] - release, 3) if changes else None,
        ),
        scroll=dict(
            valid=scroll_ok,
            intervals_ms=scroll,
            offsets=positions,
            wheel_times_ms=[
                round(dispatch[i][0] - wheel, 3) for i in range(first, first + WHEELS)
            ],
        ),
    )


def expected_edge(stamp):
    # CSS ease-out = cubic-bezier(0,0,.58,1). Invert x to evaluate y.
    time = max(0, min(1, stamp / DURATION))
    low, high = 0.0, 1.0
    for _ in range(24):
        u = (low + high) / 2
        if 3 * 0.58 * (1 - u) * u * u + u**3 < time:
            low = u
        else:
            high = u
    u = (low + high) / 2
    return 54 - 42 * (3 * u * u - 2 * u**3)


def trajectory_ok(slide):
    # Allow one budgeted frame of phase error and one CSS pixel of raster rounding.
    for t in (DURATION * 0.25, DURATION * 0.50, DURATION * 0.75):
        i = bisect_right(slide["edge_times_ms"], t) - 1
        if i < 0:
            return False
        x = slide["edges_x"][i]
        if not expected_edge(t + GATE) - 1 <= x <= expected_edge(t - GATE) + 1:
            return False
    return True


def summarize(scored):
    summary = {}
    for effect in ("slide", "scroll"):
        series = [r[effect] for r in scored]
        valid = sum(
            r["valid"] and (effect != "slide" or trajectory_ok(r)) for r in series
        )
        values = [ms for r in series for ms in r["intervals_ms"]]
        per_trial = [distribution(r["intervals_ms"]).get("p95") for r in series]
        stats = distribution(values)
        gaps = []
        for trial, r in enumerate(series, 1):
            elapsed = 0.0
            for j, interval in enumerate(r["intervals_ms"]):
                if interval > GATE:
                    gap = dict(trial=trial, begin_ms=round(elapsed, 3), gap_ms=interval)
                    if effect == "scroll":
                        # Each packet requests two more CSS pixels. Account for
                        # time before the first outstanding move was delivered.
                        next_wheel = r["offsets"][j] // 2
                        if next_wheel < len(r["wheel_times_ms"]):
                            wait = max(
                                0,
                                min(
                                    interval, r["wheel_times_ms"][next_wheel] - elapsed
                                ),
                            )
                            gap.update(
                                before_input_ms=round(wait, 3),
                                after_input_ms=round(interval - wait, 3),
                            )
                    else:
                        gap["expected_travel_px"] = round(
                            expected_edge(elapsed) - expected_edge(elapsed + interval),
                            2,
                        )
                    gaps.append(gap)
                elapsed += interval
        summary[effect] = dict(
            valid=valid,
            samples=len(series),
            interval_count=len(values),
            **stats,
            gaps_over_budget=gaps,
            trials_with_p95_within_gate=sum(
                v is not None and v <= GATE for v in per_trial
            ),
            passed=valid == len(series) and bool(stats) and stats["p95"] <= GATE,
        )
    return summary


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ("binary", "app", "fonts", "output"):
        p.add_argument(name, type=Path)
    p.add_argument("backend", choices=("roman","cairo","thorvg"))
    p.add_argument("--repeat", type=int, default=50)
    args = p.parse_args()
    if args.repeat < 1:
        p.error("--repeat must be positive")
    actions, bounds = inputs(args.repeat + WARMUP)
    with TemporaryDirectory() as name:
        tmp = Path(name)
        app = tmp / "app"
        shutil.copytree(args.app, app)
        for font in (
            "NotoSans-Regular.ttf",
            "NotoSansCJKsc-Regular.otf",
            "NotoNaskhArabic-Regular.ttf",
        ):
            shutil.copyfile(args.fonts / font, app / font)
        events = tmp / "inputs"
        trace = tmp / "trace"
        duration = actions[-1][0] + 720
        events.write_bytes(b"".join(map(record, actions)))
        replay = subprocess.run(
            [
                args.binary,
                "--meditation",
                "--backend",
                args.backend,
                "--app",
                app,
                "--viewport",
                "240x280",
                "--budget-mib",
                "unlimited",
                "--timed-replay",
                events,
                "--frame-trace",
                trace,
                "--frame-trace-region",
                ",".join(map(str, REGION)),
                "--run-ms",
                str(duration),
            ],
            capture_output=True,
            text=True,
            timeout=duration / 1000 + 45,
        )
        if (
            replay.returncode
            or "video=meditation" not in replay.stdout
            or "exceptions=0 " not in replay.stdout
        ):
            raise RuntimeError(replay.stdout[-1000:] + replay.stderr[-1000:])
        times, readings, dispatch = frames(trace)
    kinds = {"move": 1, "down": 0, "up": 2, "wheel": 4}
    if [k for t, k in dispatch] != [kinds[a[1]] for a in actions]:
        raise ValueError("incomplete input stream")
    trials = [observe(times, readings, dispatch, b) for b in bounds]
    summary = summarize(trials[WARMUP:])
    result = dict(
        backend=args.backend,
        app_hash={
            v.name: sha256(v.read_bytes()).hexdigest()
            for v in sorted(args.app.iterdir())
            if v.is_file()
        },
        host=replay.stdout.strip(),
        warmup=WARMUP,
        region=REGION,
        summary=summary,
        trials=trials,
    )
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, separators=(",", ":")) + "\n")
    print(json.dumps(summary), flush=True)
    return int(not all(v["passed"] for v in summary.values()))


if __name__ == "__main__":
    raise SystemExit(main())
