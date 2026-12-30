# Aster | Observe the visible and clickable sibling during natural CSS animation | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Replay an actual click at the expected mid-transition position in all engines."""

import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory

from PIL import Image
from effects.run import record, reference_inputs

HERE = Path(__file__).resolve().parent
ACTIONS = [
    (0, "move", 360, 220),
    (300, "down", 40, 19),
    (330, "up", 40, 19),
    (916, "down", 90, 134),
    (933, "up", 90, 134),
]
SHOTS = [(220, "before"), (820, "middle"), (1800, "after")]
SIZE = (400, 240)


def measure(image):
    # Count both panels along a line away from the centered button text.
    def band(color):
        ys = [
            y
            for y in range(40, 211)
            if max(abs(a - b) for a, b in zip(image.getpixel((20, y)), color)) <= 18
        ]
        return (ys[0], len(ys)) if ys else (None, 0)

    return {"panel": band((76, 131, 145)), "following": band((224, 153, 94))}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("engine", choices=("roman","cairo","thorvg", "blink", "webkit"))
    for name in ("binary", "fonts", "output"):
        p.add_argument(name, type=Path)
    a = p.parse_args()
    out = a.output.resolve()
    out.mkdir(parents=True, exist_ok=True)
    native = a.engine in ("roman", "cairo", "thorvg")
    with TemporaryDirectory() as name:
        tmp = Path(name)
        app = tmp / "app"
        app.mkdir()
        html = HERE / "expanding_hit.html"
        source = html.read_text()
        if native:

            for f in (
                "NotoSans-Regular.ttf",
                "NotoNaskhArabic-Regular.ttf",
                "NotoSansCJKsc-Regular.otf",
            ):
                shutil.copyfile(a.fonts / f, app / f)
            # Read the same recorded result after the transition has ended.
            source += "<script>setTimeout(()=>console.log('EXPAND '+JSON.stringify(window.__wptResults)),1870)</script>"
        page = app / "index.html"
        page.write_text(source)
        if native:
            events = tmp / "input"
            events.write_bytes(b"".join(map(record, ACTIONS)))
            trace = tmp / "trace"
            cmd = [
                a.binary,
                "--meditation",
                "--app",
                app,
                "--backend",
                a.engine,
                "--viewport",
                "400x240",
                "--budget-mib",
                "unlimited",
                "--timed-replay",
                events,
                "--frame-trace",
                trace,
                "--run-ms",
                "2100",
            ]
        else:
            steps = tmp / "steps"
            steps.write_text(json.dumps(reference_inputs(a.engine, ACTIONS, SHOTS)))
            cmd = (
                [a.binary, page.as_uri(), "--actions", steps, "--background"]
                if a.engine == "webkit"
                else [
                    "node",
                    HERE.parents[1] / "tools/chromium_reference.mjs",
                    a.binary,
                    page.as_uri(),
                    steps,
                ]
            )
        proc = subprocess.run(
            cmd,
            capture_output=True,
            text=True,
            timeout=35,
            env=dict(
                os.environ,
                ASTER_REFERENCE_FRAMES=str(out),
                ASTER_REFERENCE_VIEWPORT="400x240",
            ),
        )
        (out / "host.log").write_text(proc.stdout + "\n" + proc.stderr)
        if proc.returncode:
            raise RuntimeError(proc.stdout[-500:] + proc.stderr[-500:])
        if native:
            if (
                "video=meditation" not in proc.stdout
                or "exceptions=0 " not in proc.stdout
            ):
                raise RuntimeError(proc.stdout)
            state = json.loads(re.search(r"^EXPAND (.+)$", proc.stderr, re.M)[1])
            # Frame records and input records share the monotonic clock. Keep
            # only the most recent *actually submitted* frame before each shot.
            frames = []
            origin = None
            with trace.open("rb") as stream:
                while line := stream.readline():
                    fields = line.split()
                    stamp = int(fields[1]) / 1e6
                    if fields[0] == b"I":
                        if origin is None:
                            origin = stamp
                        continue
                    if fields[0] != b"F" or tuple(map(int, fields[2:])) != SIZE:
                        raise ValueError("invalid frame trace")
                    raw = stream.read(SIZE[0] * SIZE[1] * 4)
                    frames.append((stamp, raw))
            for t, label in SHOTS:
                raw = next(
                    raw for stamp, raw in reversed(frames) if stamp <= origin + t
                )
                Image.frombytes("RGBA", SIZE, raw, "raw", "BGRA").convert("RGB").save(
                    out / (label + ".png")
                )
        else:
            if (
                a.engine == "webkit"
                and "presentation=background visible=0" not in proc.stderr
            ):
                raise ValueError("visible WebKit")
            state = json.loads(proc.stdout)["results"]
    sizes = {}
    for _, label in SHOTS:
        with Image.open(out / (label + ".png")) as img:
            rgb = img.convert("RGB").resize(SIZE, Image.Resampling.LANCZOS)
            rgb.save(out / (label + ".png"))
            sizes[label] = measure(rgb)
    heights = [s["panel"][1] for s in sizes.values()]
    valid = (
        heights[0] == 12
        and 42 < heights[1] < 108
        and heights[2] == 132
        and all(sizes[name]["following"] == (42 + sizes[name]["panel"][1], 36) for name in ("before", "after"))
        # Subpixel motion can mix two colors on a single boundary scanline.
        and sizes["middle"]["following"][0] is not None
        and abs(sizes["middle"]["following"][0] - (42 + heights[1])) <= 1
        and abs(sizes["middle"]["following"][1] - 36) <= 1
        and state.get("visibility") == "visible"
        and state["hit"] == "following"
        and state["events"]
        == [
            ["transitionrun", "height", 0],
            ["transitionstart", "height", 0],
            ["transitionend", "height", 1.2],
        ]
    )
    result = dict(passed=valid, sizes=sizes, observation=state)
    (out / "result.json").write_text(json.dumps(result, indent=2) + "\n")
    print(json.dumps(result))
    return int(not valid)


if __name__ == "__main__":
    raise SystemExit(main())
