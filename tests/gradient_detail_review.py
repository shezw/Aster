#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Compose two --gradient-detail captures; keep reference and native samples lossless."""
import argparse
import csv
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("cairo", type=Path)
parser.add_argument("thorvg", type=Path)
parser.add_argument("output", type=Path)
parser.add_argument("--font")
args = parser.parse_args()
args.output.mkdir(exist_ok=True, parents=True)
width, height = 40, 12
labels = ["Translucent diagonal hard stop", "0.25 px hard-edged disc",
          "0.25 px radial ramp", "1.2 px repeating stripe"]
captures = [p.read_bytes() for p in (args.cairo, args.thorvg)]
if any(len(data) != len(labels) * width * height * 8 for data in captures):
    raise ValueError("Unexpected native capture length")
font = ImageFont.truetype(args.font, 16) if args.font else ImageFont.load_default()
card = Image.new("RGB", (790, 565), "#20242b")
draw = ImageDraw.Draw(card)
positions = (16, 276, 536)
for left, text in zip(positions, ("Previous sampler", "Cairo", "ThorVG")):
    draw.text((left, 10), text, font=font, fill="white")
rows = []
stripe_rows = []
for scene, label in enumerate(labels):
    start = scene * width * height * 8
    y = 42 + 130 * scene
    draw.text((16, y), label, font=font, fill="#d6dfe8")
    images = []
    for data in captures:
        pair = []
        for column in range(2):
            pixels = b"".join(data[start + (2*j+column)*width*4:start + (2*j+column+1)*width*4]
                              for j in range(height))
            pair.append(pixels)
        images.append(pair)
    if scene == 3:
        # Two 3/5 px bands repeat every 6/5 px. Five integer cells of 1/5 px
        # tile each destination pixel exactly, independent of either renderer.
        for name, raw in (("previous", images[0][0]), ("cairo", images[0][1]), ("thorvg", images[1][1])):
            errors = []
            for j in range(height):
                for x in range(width):
                    dark = sum(cell % 6 < 3 for cell in range(5*x, 5*x + 5))
                    expected = [(dark*a + (5-dark)*b + 2)//5
                                for a, b in zip((53, 36, 24, 255), (116, 183, 239, 255))]
                    pos = 4*(j*width+x)
                    errors.append(max(abs(v-raw[pos+k]) for k, v in enumerate(expected)))
            stripe_rows.append((name, max(errors), sum(v != 0 for v in errors)))
    if images[0][0] != images[1][0]:
        raise ValueError("Reference depends on selected backend")
    for index, raw in enumerate([images[0][0], images[0][1], images[1][1]]):
        source = Image.frombytes("RGBa", (width, height), raw, "raw", "BGRa").convert("RGBA")
        base = Image.new("RGBA", (width, height))
        base.putdata([(124, 135, 147, 255) if (x//4 + j//4)%2 else (196, 203, 213, 255)
                      for j in range(height) for x in range(width)])
        base = Image.alpha_composite(base, source).convert("RGB")
        card.paste(base.resize((240, 72), Image.Resampling.NEAREST), (positions[index], y + 24))
        if index:
            reference = images[0][0]
            deltas = [max(abs(raw[j+k] - reference[j+k]) for k in range(4))
                      for j in range(0, len(raw), 4)]
            rows.append((label, ("Cairo", "ThorVG")[index-1], max(deltas),
                         sum(d != 0 for d in deltas), sum(d > 2 for d in deltas)))
card.save(args.output / "native-footprints.png")
with (args.output / "native-footprints.csv").open("w", newline="") as out:
    writer = csv.writer(out, lineterminator="\n")
    writer.writerow(("fixture", "backend", "max_channel_delta", "changed_of_480", "pixels_delta_over_2"))
    writer.writerows(rows)

with (args.output / "native-stripe-area.csv").open("w", newline="") as out:
    writer = csv.writer(out, lineterminator="\n")
    writer.writerow(("implementation", "max_channel_delta_from_exact_area", "different_pixels_of_480"))
    writer.writerows(stripe_rows)
