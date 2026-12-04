#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Assemble lossless figures from the two raw outputs of --gradient-gallery."""
import argparse
import csv
import io
import zipfile
from pathlib import Path
from PIL import Image, ImageChops, ImageDraw, ImageFont

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("raw", type=Path)
parser.add_argument("output", type=Path)
parser.add_argument("--font", required=True, type=Path, help="TrueType or OpenType CJK font")
args = parser.parse_args()
args.output.mkdir(parents=True, exist_ok=True)
W, H = 320, 112
samples = [
    ("cover", "01  封面下沿", "transparent → #723b26 · 同一张播放器照片"),
    ("queue", "02  队列背景", "#723b26 → #161613"),
    ("ellipse", "03  三色椭圆径向渐变", "140 × 61 px · 三个不透明停点"),
    ("alpha", "04  彩色半透明停点", "红 90% → 蓝 10% · 相同棋盘底"),
    ("hard", "05  斜向极细亮线", "相邻硬停点 49.8% / 50.2%"),
    ("oklab", "06  Oklab 色带", "相同红蓝端点 · 原生列仅接收两端的 sRGB 值"),
    ("repeat", "07  高频重复条纹", "31° · 周期 1.2 px · 每色宽 0.6 px"),
]
data = {}
rows = []
with zipfile.ZipFile(args.output / "originals.zip", "w", zipfile.ZIP_DEFLATED) as archive:
    for backend in ("cairo", "thorvg"):
        buf = (args.raw / (backend + ".argb")).read_bytes()
        n = W * H * 4
        if len(buf) != n * 2 * len(samples):
            raise ValueError(f"Unexpected {backend} capture length: {len(buf)}")
        for i, (name, _, _) in enumerate(samples):
            for k, route in enumerate(("procedural", "native")):
                start = (i * 2 + k) * n
                rgba = Image.frombytes("RGBA", (W, H), buf[start:start + n], "raw", "BGRA")
                if rgba.getchannel("A").getextrema() != (255, 255):
                    raise ValueError(f"Unexpected transparency in composed sample {name}")
                img = rgba.convert("RGB")
                data[name, backend, route] = img
                stream = io.BytesIO()
                img.save(stream, format="PNG")
                entry = zipfile.ZipInfo(f"{i+1:02}-{name}/{backend}-{route}.png", (1980, 1, 1, 0, 0, 0))
                archive.writestr(entry, stream.getvalue(), compress_type=zipfile.ZIP_DEFLATED)
    for name, _, _ in samples:
        for backend in ("cairo", "thorvg"):
            ref = data[name, backend, "procedural"]
            actual = data[name, backend, "native"]
            diff = ImageChops.difference(ref, actual)
            channel_max = [max(v) for v in diff.getdata()]
            rows.append((name, backend, max(channel_max), f"{sum(channel_max)/len(channel_max):.4f}", sum(v > 2 for v in channel_max)))
        old = ImageChops.difference(data[name, "cairo", "procedural"], data[name, "thorvg", "procedural"])
        if max(high for low, high in old.getextrema()) > 2:
            raise ValueError(f"Procedural reference surfaces differ in {name}")
with (args.output / "pixels.csv").open("w", newline="") as f:
    writer = csv.writer(f, lineterminator="\n")
    writer.writerow(("scene", "native_backend", "max_channel_error", "mean_max_channel_error", "pixels_over_2_of_35840"))
    writer.writerows(rows)

font = lambda size: ImageFont.truetype(str(args.font), size)
large, regular, small = font(27), font(19), font(14)
P, GAP = 20, 12
xs = [P + i * (W + GAP) for i in range(3)]
sheet_w = 2 * P + 3 * W + 2 * GAP
columns = ("Aster 原采样", "Cairo 原生", "ThorVG 原生")
def sheet(filename, title, indices, difference=False):
    row_height = 153
    sheet = Image.new("RGB", (sheet_w, 91 + len(indices) * row_height + 4), "#f6f5f1")
    pen = ImageDraw.Draw(sheet)
    pen.text((P, 9), title, font=large, fill="#202723")
    labels = ("原采样", "|Cairo − 原采样| × 8", "|ThorVG − 原采样| × 8") if difference else columns
    for x, text in zip(xs, labels):
        pen.text((x, 59), text, font=regular, fill="#36423b")
    for row, i in enumerate(indices):
        name, label, info = samples[i]
        y = 91 + row * row_height
        pen.text((P, y), label, font=regular, fill="#202723")
        pen.text((P+232, y+3), info, font=small, fill="#525b55")
        ref = data[name, "cairo", "procedural"]
        images = [ref]
        for backend in ("cairo", "thorvg"):
            native = data[name, backend, "native"]
            if difference:
                native = ImageChops.difference(native, data[name, backend, "procedural"]).point(lambda v: min(255, v * 8))
            images.append(native)
        for x, image in zip(xs, images):
            sheet.paste(image, (x, y+31))
    sheet.save(args.output / filename)
sheet("ordinary.png", "播放器与普通渐变", range(3))
sheet("edge-cases.png", "复杂渐变 · 原生候选对照", range(3, 7))
sheet("differences.png", "逐通道绝对差值 · 放大八倍", range(7), True)
# Same window in the hard-stop scene, enlarged with nearest-neighbor so
# each displayed square corresponds to exactly one captured target pixel.
zoom = Image.new("RGB", (sheet_w, 310), "#f6f5f1")
pen = ImageDraw.Draw(zoom)
pen.text((P, 10), "斜向细线 · 中心 40 × 25 像素放大八倍", font=large, fill="#202723")
for x, title, image in zip(xs, columns, [data["hard", "cairo", "procedural"], data["hard", "cairo", "native"], data["hard", "thorvg", "native"]]):
    pen.text((x, 62), title, font=regular, fill="#36423b")
    zoom.paste(image.crop((140, 44, 180, 69)).resize((320, 200), Image.Resampling.NEAREST), (x, 93))
zoom.save(args.output / "hard-stop-8x.png")
