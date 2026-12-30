#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Compare shared SVG conversion with native WebKit/Blink SVG, not Aster DOM."""
import argparse
import base64
from functools import partial
import http.server
import json
from pathlib import Path
import subprocess
import threading

from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--runtime', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--webkit', type=Path)
    parser.add_argument('--chrome', type=Path)
    parser.add_argument('--references', type=Path,
                        help='Reuse captured reference JSON/PNG on another OS')
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    fixtures = args.runtime / 'svg-geometry-fixtures'
    server = None
    try:
        if not args.references:
            class Handler(http.server.SimpleHTTPRequestHandler):
                def log_message(self, *_):
                    pass
            server = http.server.ThreadingHTTPServer(('127.0.0.1', 0),
                partial(Handler, directory=str(fixtures.resolve())))
            threading.Thread(target=server.serve_forever, daemon=True).start()
            url = f'http://127.0.0.1:{server.server_port}/reference.html'
            commands = {'webkit': [str(args.webkit.resolve()), url],
                        'blink': ['node', str(ROOT / 'tools/chromium_reference.mjs'),
                                  str(args.chrome.resolve()), url]}
            for name, command in commands.items():
                run = subprocess.run(command, text=True, capture_output=True, timeout=60)
                (args.output / f'{name}-stderr.log').write_text(run.stderr)
                if run.returncode:
                    raise RuntimeError(f'{name}: {run.returncode}: {run.stderr}')
                raw = json.loads(run.stdout)
                result = raw['results']
                if 'error' in result:
                    raise RuntimeError(f'{name}: {result}')
                encoded = result.pop('png')
                (args.output / f'{name}.png').write_bytes(base64.b64decode(encoded.split(',', 1)[1]))
                (args.output / f'{name}.json').write_text(json.dumps(raw, indent=2))
        reference = args.references or args.output
        differences = json.loads((ROOT / 'tests/svg_geometry-browser-differences.json').read_text())
        report = {'scope': 'Shared geometry conversion and CPU render only; not page SVG integration',
                  'tolerance': {'bounds_absolute': .003, 'matrix_absolute': .00002,
                                'per_case_rgb_mean': 1.8, 'per_case_rgb_fraction_over_64': .015},
                  'comparisons': [], 'passed': True}
        for backend in ('roman','cairo','thorvg'):
            native = json.loads((args.runtime / f'svg-{backend}.json').read_text())
            raw = (args.runtime / f'svg-{backend}.argb').read_bytes()
            im = Image.frombytes('RGBA', (512, 896), raw, 'raw', 'BGRA')
            im.save(args.output / f'{backend}.png')
            pixels = im.convert('RGB')
            for browser in ('webkit', 'blink'):
                witness = json.loads((reference / f'{browser}.json').read_text())['results']['cases']
                ref = Image.open(reference / f'{browser}.png').convert('RGB')
                assert len(native) == len(witness)
                for i, (actual, expected) in enumerate(zip(native, witness)):
                    assert actual['id'] == expected['id']
                    x, y = i % 4 * 128, i // 4 * 112
                    rect = (x, y, x+128, y+112)
                    histogram = ImageChops.difference(pixels.crop(rect), ref.crop(rect)).histogram()
                    bounds = max(abs(a-b) for a, b in zip(actual['bounds'], expected['bounds']))
                    matrix = max(abs(a-b) for a, b in zip(actual['matrix'], expected['matrix']))
                    total = sum(histogram)
                    mean = sum((i % 256) * n for i, n in enumerate(histogram)) / total
                    fraction = sum(n for i, n in enumerate(histogram) if i % 256 > 64) / total
                    row = {'backend': backend, 'browser': browser, 'id': actual['id'],
                           'bounds_error': bounds, 'matrix_error': matrix,
                           'rgb_mean': mean, 'rgb_fraction_over_64': fraction,
                           'pass': bounds <= .003 and matrix <= .00002 and mean <= 1.8 and fraction <= .015}
                    row['raw_pass'] = row['pass']
                    known = next((d for d in differences if d['browser'] == browser and d['id'] == actual['id']), None)
                    if known:
                        analytic = max(abs(a-b) for a, b in zip(actual['bounds'], known['native_bounds']))
                        witness_error = max(abs(a-b) for a, b in zip(expected['bounds'], known['witness_bounds']))
                        row.update(reviewed_bounds_difference=known['reason'],
                                   analytic_bounds_error=analytic, witness_change=witness_error)
                        row['pass'] = analytic <= .0003 and witness_error <= .0001 and matrix <= .00002 and mean <= 1.8 and fraction <= .015
                    report['comparisons'].append(row)
                    report['passed'] &= row['pass']
        (args.output / 'comparison.json').write_text(json.dumps(report, indent=2))
        failed = [row for row in report['comparisons'] if not row['pass']]
        print(json.dumps({'passed': report['passed'], 'comparisons': len(report['comparisons']),
                          'raw_pass': sum(r['raw_pass'] for r in report['comparisons']),
                          'reviewed_bounds_differences': sum('reviewed_bounds_difference' in r for r in report['comparisons']),
                          'failed': failed}, indent=2))
        return 0 if report['passed'] else 1
    finally:
        if server:
            server.shutdown()
            server.server_close()


if __name__ == '__main__':
    raise SystemExit(main())
