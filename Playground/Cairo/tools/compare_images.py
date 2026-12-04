# Aster | A S T E R
# Playground/Cairo/tools/compare_images.py | 2026-11-15
# @link: https://shezw.com
# @author: shezw
# @email: hello@shezw.com
"""Render identical frames, quantify differences and export Cairo-left/ThorVG-right PNGs."""
import argparse
import json
import pathlib
import subprocess
import tempfile
from sample import ppm_to_png

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", type=pathlib.Path, default=pathlib.Path("build/Playground"))
    parser.add_argument("--output", type=pathlib.Path, default=pathlib.Path("Playground/Cairo/reports/local/comparison"))
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    cairo = args.build / "Cairo/cairo_play_native"
    thorvg = args.build / "ThorVG/thorvg_play_native"
    specs = subprocess.check_output([str(cairo), "--list"], text=True).splitlines()
    results = []
    with tempfile.TemporaryDirectory(prefix="aster-cairo-compare-") as directory:
        directory = pathlib.Path(directory)
        for spec in specs:
            name = spec.split("\t")[0]
            pair = []
            for engine, binary in (("cairo", cairo), ("thorvg", thorvg)):
                ppm = directory / (name + engine + ".ppm")
                data = ppm.with_suffix(".json")
                subprocess.run([str(binary), "--headless", "--scene", name, "--width", "800", "--height", "480",
                    "--frames", "120", "--warmup", "12", "--json", str(data), "--image", str(ppm)],
                    check=True, capture_output=True, text=True)
                pair.append(ppm.read_bytes().split(b"\n", 3)[3])
            a, b = pair
            assert len(a) == len(b) == 800 * 480 * 3
            histogram = [0] * 256
            for x, y in zip(a, b):
                histogram[abs(x - y)] += 1
            different = sum(a[i:i+3] != b[i:i+3] for i in range(0, len(a), 3))
            result = {"scene": name, "width": 800, "height": 480,
                "rgb_mae": sum(i * count for i, count in enumerate(histogram)) / len(a),
                "different_pixels_percent": 100 * different / (800 * 480),
                "max_channel_difference": max(i for i, count in enumerate(histogram) if count),
                "channel_error_histogram": histogram}
            if name in ("empty", "rects"):
                assert a == b, "Solid geometry mismatch: " + name
            results.append(result)
            joined = b"".join(a[y*2400:(y+1)*2400] + b[y*2400:(y+1)*2400] for y in range(480))
            image = args.output / (name + ".ppm")
            image.write_bytes(b"P6\n1600 480\n255\n" + joined)
            ppm_to_png(image)
            print(name, "RGB MAE", round(result["rgb_mae"], 3), flush=True)
    (args.output / "verification.json").write_text(json.dumps(results, indent=2) + "\n")

if __name__ == "__main__":
    main()
