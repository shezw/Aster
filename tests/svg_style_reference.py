#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Compare native sparse CSS computation with actual WebKit/Blink SVG styles.

This tests CSS value semantics, not the unfinished Aster SVG page renderer.
Raw browser results are preserved. Only same-document absolute URL prefixes
are normalized; no mismatching values are removed from the comparison.
"""
import argparse
import http.server
import json
from pathlib import Path
import re
import subprocess
import threading

ROOT = Path(__file__).resolve().parents[1]
PROPERTIES = ['fill', 'stroke', 'fill-opacity', 'stroke-opacity', 'fill-rule',
              'clip-rule', 'stroke-width', 'stroke-linecap', 'stroke-linejoin',
              'stroke-miterlimit', 'stop-color', 'stop-opacity', 'clip-path']
# Each tuple gives an SVG <g> parent and <path> child declaration list.
CASES = [
    ('defaults', '', ''),
    ('solid', '', 'fill:#123456;stroke:rgb(20 40 60 / 50%)'),
    ('currentColor', 'fill:currentColor;stroke:currentColor;color:red', 'color:blue'),
    ('url-currentColor', 'fill:url(#paint) currentColor;color:red', 'color:blue'),
    ('inherit-font', 'stroke-width:2em;font-size:20px', 'font-size:10px'),
    ('unitless', '', 'stroke-width:3'),
    ('percent', '', 'stroke-width:12.5%'),
    ('calc', '', 'stroke-width:calc(50% + 2em);font-size:20px'),
    ('calc-number', '', 'stroke-width:calc(2 * 3)'),
    ('zero', '', 'stroke-width:0;fill:none;stroke:none'),
    ('opacity', '', 'fill-opacity:200%;stroke-opacity:-1;stop-opacity:calc(50% + .1)'),
    ('opacity-valid', '', 'fill-opacity:calc(.2 + .3);stroke-opacity:calc(50% + 10%);stop-opacity:calc(30% * 2)'),
    ('opacity-invalid', '', 'fill-opacity:calc(50% + .1);stroke-opacity:calc(50% + .1);stop-opacity:calc(50% + .1)'),
    ('rules', '', 'fill-rule:evenodd;clip-rule:evenodd;stroke-linecap:round;stroke-linejoin:bevel'),
    ('miter', '', 'stroke-miterlimit:3;stroke-miterlimit:.5'),
    ('miter-math', '', 'stroke-miterlimit:calc(.2)'),
    ('stop-reset', 'fill:red;stop-color:green;stop-opacity:.3;clip-path:url(#cut)', ''),
    ('stop-inherit', 'stop-color:currentColor;stop-opacity:.3;color:red;clip-path:url(#cut)',
     'stop-color:inherit;stop-opacity:inherit;clip-path:inherit;color:blue'),
    ('url-none', '', 'fill:url(#paint) none;stroke:url("#outline");clip-path:url(#cut)'),
    ('variable', '--paint:url(#paint) currentColor;fill:var(--paint);color:red', 'color:green'),
    ('invalid-variable', 'fill:currentColor;stroke-width:5px;color:red', 'fill:var(--missing);color:blue;stroke-width:var(--missing)'),
    ('fallback', '', 'fill:var(--missing,rgba(1,2,3,.25));stroke-width:var(--missing,2em)'),
    ('initial', 'fill:red;stroke:blue;stroke-width:8px', 'fill:initial;stroke:initial;stroke-width:initial'),
    ('unset', 'fill:red;stop-color:red;stroke-width:8px', 'fill:unset;stop-color:unset;stroke-width:unset'),
    ('all', 'fill:red;stroke:blue;stroke-width:8px;clip-path:url(#cut)', 'all:initial'),
    ('animation-range', '', 'fill:red;stroke:blue;animation:none;transition:none'),
    ('invalid-list', '', 'fill:red;fill:url(#a) url(#b);stroke-width:2px;stroke-width:-1;clip-path:url(#a);clip-path:url(#b) red'),
    ('important', '', 'fill:red!important;fill:blue;stroke-width:2px!important;stroke-width:8px'),
]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--runner', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--webkit', type=Path)
    parser.add_argument('--chrome', type=Path)
    parser.add_argument('--references', type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    script = '''
const cases=CASES,properties=PROPERTIES,ns='http://www.w3.org/2000/svg';
document.documentElement.style.fontSize='16px';
const results=[];
for(const [id,parentStyle,childStyle] of cases){
 const svg=document.createElementNS(ns,'svg'),parent=document.createElementNS(ns,'g'),child=document.createElementNS(ns,'path');
 svg.setAttribute('width','800');svg.setAttribute('height','480');
 parent.setAttribute('style',parentStyle);child.setAttribute('style',childStyle);
 parent.append(child);svg.append(parent);document.body.append(svg);
 const computed=getComputedStyle(child),values={};
 for(const property of properties)values[property]=computed.getPropertyValue(property);
 results.push({id,values});svg.remove();
}
globalThis.__wptResults={base:location.href,cases:results};globalThis.__wptFinished=true;
'''.replace('CASES', json.dumps(CASES)).replace('PROPERTIES', json.dumps(PROPERTIES))
    document = ('<!doctype html><body><script>' + script + '</script>').encode()
    server = None
    try:
        if not args.references:
            class Handler(http.server.BaseHTTPRequestHandler):
                def log_message(self, *_):
                    pass

                def do_GET(self):
                    self.send_response(200)
                    self.send_header('Content-Type', 'text/html; charset=utf-8')
                    self.send_header('Content-Length', str(len(document)))
                    self.end_headers()
                    self.wfile.write(document)

            server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Handler)
            threading.Thread(target=server.serve_forever, daemon=True).start()
            url = f'http://127.0.0.1:{server.server_port}/reference.html'
            commands = {'webkit': [str(args.webkit.resolve()), url],
                        'blink': ['node', str(ROOT / 'tools/chromium_reference.mjs'), str(args.chrome.resolve()), url]}
            for name, command in commands.items():
                run = subprocess.run(command, text=True, capture_output=True, timeout=60)
                (args.output / f'{name}-stderr.log').write_text(run.stderr)
                if run.returncode:
                    raise RuntimeError(f'{name}: {run.returncode}: {run.stderr}')
                raw = json.loads(run.stdout)
                assert len(raw['results']['cases']) == len(CASES)
                (args.output / f'{name}.json').write_text(json.dumps(raw, indent=2))
        native = []
        for name, parent, child in CASES:
            run = subprocess.run([str(args.runner.resolve()), '--compute', parent, child],
                                 text=True, capture_output=True, timeout=30)
            if run.returncode:
                raise RuntimeError(f'{name}: {run.returncode}: {run.stderr}')
            values = dict(line.split('\t', 1) for line in run.stdout.splitlines())
            assert list(values) == PROPERTIES
            native.append({'id': name, 'values': values})
        (args.output / 'native.json').write_text(json.dumps(native, indent=2))
        report = {'scope': 'Sparse computed SVG style semantics; not page rendering',
                  'cases': len(CASES), 'properties': len(PROPERTIES), 'comparisons': [], 'passed': True}
        for browser in ('webkit', 'blink'):
            raw = json.loads(((args.references or args.output) / f'{browser}.json').read_text())['results']
            assert len(native) == len(raw['cases'])
            for actual, expected in zip(native, raw['cases']):
                assert actual['id'] == expected['id']
                for prop in PROPERTIES:
                    a = actual['values'][prop]
                    e = expected['values'][prop].replace(raw['base'] + '#', '#')
                    # CSS numeric output may differ in insignificant trailing zeroes.
                    def equivalent(x, y):
                        # Blink retains calc() around a single computed
                        # absolute length; WebKit removes it. Preserve both
                        # raw values and compare the same absolute length.
                        simple = r'calc\(([-+]?(?:\d*\.\d+|\d+)px)\)'
                        x = re.sub(simple, r'\1', x)
                        y = re.sub(simple, r'\1', y)
                        numbers = r'(?<![\w#])[-+]?(?:\d*\.\d+|\d+)(?:e[-+]?\d+)?'
                        if re.sub(numbers, '~', x) != re.sub(numbers, '~', y):
                            return False
                        xs, ys = re.findall(numbers, x), re.findall(numbers, y)
                        return len(xs) == len(ys) and all(abs(float(v)-float(w)) <= 1e-6 for v, w in zip(xs, ys))
                    row = {'id': actual['id'], 'browser': browser, 'property': prop,
                           'actual': a, 'expected': e, 'raw_equal': a == e, 'pass': equivalent(a, e)}
                    report['comparisons'].append(row)
                    report['passed'] &= row['pass']
        (args.output / 'comparison.json').write_text(json.dumps(report, indent=2))
        failures = [r for r in report['comparisons'] if not r['pass']]
        print(json.dumps({'passed': report['passed'], 'comparisons': len(report['comparisons']), 'failures': failures}, indent=2))
        raise SystemExit(0 if report['passed'] else 1)
    finally:
        if server:
            server.shutdown()
            server.server_close()


if __name__ == '__main__':
    main()
