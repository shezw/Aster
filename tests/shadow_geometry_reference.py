#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Independent ellipse membership / 64x64 area oracle, then float Gaussian.

Does not call the production rasterizer or use its scanline integration.
"""
import argparse
import json
import math
from pathlib import Path
import subprocess
from blur_reference import gaussian


def coverage(width, height, radii):
    constraints = [(width, radii[0][0]+radii[1][0]),
                   (width, radii[3][0]+radii[2][0]),
                   (height, radii[0][1]+radii[3][1]),
                   (height, radii[1][1]+radii[2][1])]
    scale = min([1]+[extent/total for extent, total in constraints if total])
    radii = [(rx*scale, ry*scale) for rx, ry in radii]

    def inside(x, y):
        if x < 0 or x > width or y < 0 or y > height:
            return False
        for (rx, ry), u, v in zip(radii, (x, width-x, width-x, x),
                                  (y, y, height-y, height-y)):
            if rx and ry and u < rx and v < ry:
                if ((u-rx)/rx)**2+((v-ry)/ry)**2 > 1:
                    return False
        return True

    rows = []
    for y in range(math.ceil(height)):
        row = []
        for x in range(math.ceil(width)):
            # Convexity proves full coverage if all four corners lie inside.
            if all(inside(x+u, y+v) for u, v in ((0,0),(1,0),(0,1),(1,1))):
                row.append(255.)
            else:
                hits = sum(inside(x+(u+.5)/64, y+(v+.5)/64)
                           for v in range(64) for u in range(64))
                row.append(hits*255/4096)
        rows.append(row)
    return rows


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('runner', type=Path)
    p.add_argument('output', type=Path)
    a = p.parse_args()
    a.output.mkdir(parents=True, exist_ok=True)
    shapes = [
        ('fractional', 31.25, 19.75, [(0,0)]*4),
        ('elliptical', 31.25, 19.75, [(2,9),(12,3),(8,7),(3,4)]),
        ('overlap', 31.25, 19.75, [(50,90),(2,50),(12,20),(6,11)]),
        ('thin', 3.25, 20.5, [(1,9),(2,4),(2,2),(1,10)]),
        ('tiny', .25, .75, [(0,0)]*4),
        ('circle', 19.5, 19.5, [(9.75,9.75)]*4),
    ]
    results = []
    for name, width, height, radii in shapes:
        area = coverage(width, height, radii)
        for sigma in (0, .5, 2, 6):
            tag = f'{name}-{sigma}'
            output = a.output/(tag+'.a8')
            command = [str(a.runner.resolve()), '--oracle', str(width), str(height), str(sigma),
                       *(str(v) for pair in radii for v in pair), str(output)]
            run = subprocess.run(command, capture_output=True, text=True)
            assert run.returncode == 0, run.stdout+run.stderr
            w, h, pad = map(int, run.stdout.split())
            raw = [0.]*(w*h)
            for y, row in enumerate(area):
                raw[(y+pad)*w+pad:(y+pad)*w+pad+len(row)] = row
            expected = gaussian(raw, w, h, 1, sigma)
            actual = output.read_bytes()
            assert len(actual) == len(expected)
            error = max(abs(x-y) for x,y in zip(actual, expected))
            limit = 1.5 if sigma <= 3 else 12.75
            results.append(dict(scene=name, sigma=sigma, max_error=error, limit=limit))
            print(tag, 'max_error', round(error, 5), flush=True)
            assert error <= limit, results[-1]
    (a.output/'results.json').write_text(json.dumps(results, indent=2)+'\n')
    print(f'PASS {len(results)} independent shape-area / Gaussian comparisons')


if __name__ == '__main__':
    main()
