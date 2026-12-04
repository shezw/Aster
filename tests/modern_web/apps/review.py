# Aster | Compare actual text, row geometry and dialogs against both references | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
from pathlib import Path

from PIL import Image, ImageChops, ImageFilter

from build import CASES
from journeys import journey

ENGINES = ("mac-cairo", "mac-thorvg", "linux-cairo", "linux-thorvg")


def regions(app, name):
    # Fixed viewport coordinates retain differences in caret and focus appearance.
    result = {"heading": (8, 10, 290, 41)}
    if name == "dialog":
        # Compare in viewport coordinates so a misplaced dialog cannot score as aligned.
        return {
            "dialog title": (92, 84, 207, 115),
            "dialog button": (112, 121, 195, 152),
        }
    result["summary"] = (22, 50, 300, 82)
    if name in ("typed", "retained", "station"):
        result["field"] = (19, 98, 145, 121)
    if (app == "react" and name != "album") or app == "live":
        result["rows"] = (18, 94, 155, 188)
    if app == "vue":
        result["rows"] = (18, 137, 154, 199)
    return result


def mask(im, rect):
    return im.crop(rect).convert("L").point(lambda v: 255 if v < 142 else 0)


def alignment(a, b):
    """Ink position and a symmetric 1px antialias allowance, measured in both directions."""
    if a is None or b is None or not a.getbbox() or not b.getbbox():
        return {"passed": False, "missing": True}

    def unsupported(x, y):
        unmatched = ImageChops.subtract(x, y.filter(ImageFilter.MaxFilter(3)))
        return round(unmatched.histogram()[255] / x.histogram()[255], 4)

    fractions = [unsupported(a, b), unsupported(b, a)]
    edges = max(abs(x - y) for x, y in zip(a.getbbox(), b.getbbox()))
    return {
        "passed": edges <= 2 and max(fractions) <= 0.04,
        "max_edge_delta_px": edges,
        "unmatched_ink": fractions,
    }


def main():
    p = argparse.ArgumentParser()
    p.add_argument("runs", type=Path)
    p.add_argument("output", type=Path)
    args = p.parse_args()
    summary = {}
    controls = {}
    for app in CASES:
        _, states = journey(app)
        for _, name, _, _ in states:
            ref_masks = {}
            for ref in ("blink", "webkit"):
                with Image.open(
                    args.runs / ref / app / "directory" / (name + ".png")
                ) as original:
                    im = original.convert("RGB")
                ref_masks[ref] = {
                    k: mask(im, r) if r else None for k, r in regions(app, name).items()
                }
            for engine in ENGINES:
                a = args.runs / engine / app
                with Image.open(a / "directory" / (name + ".png")) as pic:
                    im = pic.convert("RGB")
                with Image.open(a / "astp" / (name + ".png")) as packed:
                    # Caret blink phase may differ on two independent visits. Compare each to both references.
                    delta = ImageChops.difference(im, packed.convert("RGB")).getbbox()
                formats = {}
                for fmt in ("directory", "astp"):
                    with Image.open(a / fmt / (name + ".png")) as pic:
                        frame = pic.convert("RGB")
                    detail = {}
                    for key, rect in regions(app, name).items():
                        ink = mask(frame, rect) if rect else None
                        detail[key] = {
                            r: alignment(ink, v.get(key)) for r, v in ref_masks.items()
                        }
                    formats[fmt] = {
                        "aligned_with_both": all(
                            report["passed"]
                            for v in detail.values()
                            for report in v.values()
                        ),
                        "regions": detail,
                    }
                summary[engine + "/" + app + "/" + name] = {
                    "same_pixels": delta is None,
                    "difference_bounds": delta,
                    "formats": formats,
                }
            if app == "react" and name == "album":
                ref = ref_masks["blink"]["summary"]
                controls["missing_ink_rejected"] = not alignment(
                    Image.new("L", ref.size), ref
                )["passed"]
                controls["shift_by_8_rejected"] = not alignment(
                    ImageChops.offset(ref, 8, 0), ref
                )["passed"]
    passed = all(controls.values()) and all(
        row["same_pixels"]
        and all(fmt["aligned_with_both"] for fmt in row["formats"].values())
        for row in summary.values()
    )
    args.output.write_text(
        json.dumps(
            {"passed": passed, "states": summary, "negative_controls": controls},
            indent=2,
        )
        + "\n"
    )
    for e in ENGINES:
        for fmt in ("directory", "astp"):
            rows = [(k, v) for k, v in summary.items() if k.startswith(e + "/")]
            print(
                e,
                fmt,
                sum(v["formats"][fmt]["aligned_with_both"] for k, v in rows),
                "/",
                len(rows),
                [
                    k.split("/", 1)[1]
                    for k, v in rows
                    if not v["formats"][fmt]["aligned_with_both"]
                ],
            )
    return int(not passed)


if __name__ == "__main__":
    raise SystemExit(main())
