# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Backend acceptance tolerances for the fixed geometry and shared-text scenes."""
from pathlib import Path
import json
import sys

root = Path(sys.argv[1])
results = {}

def compare(name, first, second, expected_size, maximum, average, outlier_limit):
    a, b = (root / first).read_bytes(), (root / second).read_bytes()
    assert len(a) == len(b) == expected_size, (name, len(a), len(b))
    differences = [abs(x-y) for x, y in zip(a, b)]
    outliers = sum(max(differences[i:i+4]) > 16 for i in range(0, len(a), 4))
    metrics = dict(max_channel_error=max(differences), mean_channel_error=sum(differences)/len(a),
                   pixels_over_16=outliers)
    results[name] = metrics
    assert metrics["max_channel_error"] <= maximum, (name, metrics)
    assert metrics["mean_channel_error"] <= average, (name, metrics)
    assert outliers <= outlier_limit, (name, metrics)

# The C scene checks exact interior colors, clipping, opacity and lifecycle.
# These additional bounds allow only the measured antialiasing-edge differences.
compare("geometry", "cairo.argb", "thorvg.argb", 128*128*4, 40, 1.0, 64)
compare("shared_text", "text-cairo.argb", "text-thorvg.argb", 800*480*4, 1, .02, 0)
for backend in ("cairo", "thorvg"):
    assert (root / ("text-" + backend + ".argb")).read_bytes() == \
           (root / ("text-" + backend + "-package.argb")).read_bytes()
print(json.dumps(results, indent=2))
