#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Compare RK samples with an independent projected-unit-square footprint."""
import argparse
import csv
import math
from pathlib import Path
from PIL import Image, ImageChops, ImageDraw, ImageFont

W, H = 320, 112
DARK, GOLD, BRIGHT, RIGHT = (24, 36, 53), (239, 183, 116), (242, 189, 116), (37, 52, 67)
CASES = ("05", "07")
METHODS = ("procedural", "brush", "paths", "procedural4", "brush4", "procedural8", "brush8")


def reference(case):
    angle = math.radians(30 if case == "05" else 31)
    a, b = math.sin(angle), math.cos(angle)
    length = W * a + H * b
    half = (a + b) / 2
    lo, hi = length * .498, length * .502

    def cdf(offset):
        # Projection of a uniformly covered square is the sum of two
        # uniforms. Its CDF is triangular at the ends and linear in between.
        u = offset + half
        if u <= 0:
            return 0.0
        if u >= a + b:
            return 1.0
        return (u*u - max(0, u-a)**2 - max(0, u-b)**2) / (2*a*b)

    def pixel(t):
        if case == "05":
            left, end = cdf(lo-t), cdf(hi-t)
            fractions = ((left, DARK), (end-left, BRIGHT), (1-end, RIGHT))
        else:
            bright = 0.0
            for k in range(math.floor((t-half)/1.2), math.floor((t+half)/1.2)+1):
                bright += cdf((k+1)*1.2-t) - cdf((k+.5)*1.2-t)
            fractions = ((1-bright, DARK), (bright, GOLD))
        return tuple(round(sum(f * color[c] for f, color in fractions)) for c in range(3))

    def center(x, y):
        return (x+.5-W/2)*a - (y+.5-H/2)*b + length/2

    image = Image.new("RGB", (W, H))
    image.putdata([pixel(center(x, y)) for y in range(H) for x in range(W)])
    # Additional witness: count colors at 256x256 centered positions, with no CDF.
    for x, y in [(0, 0), (319, 111), (37, 54), (71, 109), (83, 11),
                 (144, 46), (147, 48), (158, 55), (159, 55), (160, 56), (161, 57)]:
        n = 256
        counts = [0, 0, 0]
        for sy in range(n):
            for sx in range(n):
                t = (x+(sx+.5)/n-W/2)*a - (y+(sy+.5)/n-H/2)*b + length/2
                i = (0 if t < lo else 1 if t < hi else 2) if case == "05" else int(t % 1.2 >= .6)
                counts[i] += 1
        colors = (DARK, BRIGHT, RIGHT) if case == "05" else (DARK, GOLD, RIGHT)
        check = [round(sum(c * col[k] for c, col in zip(counts, colors))/(n*n)) for k in range(3)]
        assert max(abs(i-j) for i, j in zip(check, image.getpixel((x, y)))) <= 1
    return image


def unpack(path, count):
    size = W*H*4
    raw = path.read_bytes()
    if len(raw) != count*size:
        raise ValueError(f"{path}: expected {count*size}, got {len(raw)}")
    for offset in range(0, len(raw), size):
        image = Image.frombytes("RGBA", (W, H), raw[offset:offset+size], "raw", "BGRA")
        assert image.getchannel("A").getextrema() == (255, 255)
        yield image.convert("RGB")


def compare(a, b):
    diff = ImageChops.difference(a, b)
    values = [max(rgb) for rgb in diff.getdata()]
    return (sum(v != 0 for v in values), sum(values)/len(values), max(values), sum(v > 2 for v in values))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("raw", type=Path)
    p.add_argument("output", type=Path)
    p.add_argument("--gallery", type=Path, help="Previous RK --gradient-gallery output")
    p.add_argument("--chrome", type=Path, help="DPR 1, both CSS fixtures stacked at (0,0)")
    p.add_argument("--font", type=Path, required=True)
    args = p.parse_args()
    args.output.mkdir(exist_ok=True, parents=True)
    samples = {}
    rows = []
    for backend in ("cairo", "thorvg"):
        for quality in ("off", "adapter", "high"):
            methods = METHODS if quality == "high" else METHODS[:3]
            captures = unpack(args.raw / f"{backend}-{quality}.argb", 2*len(methods))
            for case in CASES:
                for route in methods:
                    samples[case, backend, quality, route] = next(captures)
        if args.gallery:
            old = list(unpack(args.gallery / f"{backend}.argb", 14))
            for case, offset in (("05", 8), ("07", 12)):
                for i, route in enumerate(METHODS[:2]):
                    # Report any band-transform or fixed-point differences.
                    print("old gallery vs adapter", case, backend, route,
                          compare(old[offset+i], samples[case, backend, "adapter", route]))
                    samples[case, backend, "gallery", route] = old[offset+i]
    for filename, mode in (("boundary.argb", "boundary-check"), ("filter-best.argb", "filter-best"),
                           ("filter-nearest.argb", "filter-nearest")):
        path = args.raw / filename
        if path.is_file():
            frames = unpack(path, 6)
            for case in CASES:
                for method in METHODS[:3]:
                    samples[case, "cairo", mode, method] = next(frames)
    font = lambda n: ImageFont.truetype(str(args.font), n)
    title, label, small = font(24), font(18), font(14)
    for case in CASES:
        ref = reference(case)
        for (scene, backend, quality, route), image in samples.items():
            if scene == case:
                rows.append((case, backend, quality, route, *compare(ref, image)))
        for backend in ("cairo", "thorvg"):
            for route in ("brush", "paths"):
                off = samples[case, backend, "off", route]
                for mode in ("adapter", "high"):
                    print("vs AA off", case, backend, route, mode,
                          compare(off, samples[case, backend, mode, route]))
        def get(backend, route):
            return samples[case, backend, "high", route]
        tiles = [("独立面积参考", ref), ("Aster 原采样", get("cairo", "procedural")),
                 ("Chrome · DPR 1", None),
                 ("Cairo · 原生画刷", get("cairo", "brush")), ("Cairo · 原生路径", get("cairo", "paths")),
                 ("Cairo · 画刷 8×8", get("cairo", "brush8")),
                 ("ThorVG · 原生画刷", get("thorvg", "brush")), ("ThorVG · 原生路径", get("thorvg", "paths")),
                 ("ThorVG · 画刷 8×8", get("thorvg", "brush8"))]
        if args.chrome:
            top = 0 if case == "05" else H
            browser = Image.open(args.chrome).convert("RGB").crop((0, top, W, top+H))
            tiles[2] = ("Chrome · DPR 1", browser)
            rows.append((case, "chrome", "DPR1", "css", *compare(ref, browser)))
        sheet = Image.new("RGB", (1016, 625), "#faf9f6")
        pen = ImageDraw.Draw(sheet)
        pen.text((16, 8), case + ("　约 1.03 px 斜亮线" if case == "05" else "　1.2 px 周期的斜条纹"), font=title, fill="#17201b")
        pen.text((17, 43), "每格上图为原始 320 × 112 像素，下条为同位置 6 倍近邻放大。", font=small, fill="#46554e")
        for i, (name, image) in enumerate(tiles):
            if image is None:
                continue
            x, y = 16+(i%3)*332, 68+(i//3)*185
            pen.text((x, y), name, font=label, fill="#29362f")
            sheet.paste(image, (x, y+25))
            crop = image.crop((134, 52, 186, 59)).resize((312, 42), Image.Resampling.NEAREST)
            sheet.paste(crop, (x+4, y+140))
        sheet.save(args.output / f"aa-{case}.png")
    with (args.output / "aa-reference.csv").open("w") as out:
        writer = csv.writer(out, lineterminator="\n")
        writer.writerow(("case","backend","shape_aa","route","nonidentical_px","mean_max_RGB_error","max_RGB_error","px_over_2"))
        writer.writerows(rows)


if __name__ == "__main__":
    main()
