# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run owned CSSOM behavior witnesses in Aster and optionally actual browsers."""
import argparse
import html
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

parser = argparse.ArgumentParser()
parser.add_argument('binary', type=Path)
parser.add_argument('output', type=Path)
parser.add_argument('--webkit', type=Path)
parser.add_argument('--chromium', type=Path)
parser.add_argument('--stack-limit', default='1048576')
parser.add_argument('--suite', choices=('resize_observer','grid','css_font','css_text_shadow','css_shadow','generated_content','cssom','geometry','boxmetrics','computedstyle','documents','xml','supports','scroll','scroll_methods','scroll_events','scroll_quirks','scroll_promises','interaction','controls','forms','progress','numeric','select','attributes','window','positioning','stacking','transforms','frames'), default='cssom')
parser.add_argument('--fonts', type=Path)
parser.add_argument('--without-svg', action='store_true', help='Run the resize suite for an SVG-disabled build')
args = parser.parse_args()
tests = Path(__file__).resolve().parent
report = {}
reviewed = json.loads((tests/(args.suite+'-browser-differences.json')).read_text())
with tempfile.TemporaryDirectory(prefix='aster-cssom-') as temporary:
    root = Path(temporary)
    if args.fonts: shutil.copyfile(args.fonts/'NotoSans-Regular.ttf',root/'NotoSans-Regular.ttf')
    source = (tests/'wpt_sync_harness.js').read_text() + '\n'
    if args.suite in ('scroll_methods','scroll_promises','frames','resize_observer'): source += (tests/'wpt_promise_harness.js').read_text() + '\n'
    source += (tests/(args.suite+'.js')).read_text()
    if args.suite=='resize_observer' and not args.without_svg:
        source += '\n'+(tests/'resize_observer_svg.js').read_text()
    if args.suite in ('scroll_methods','scroll_promises','frames','resize_observer'): source += '\nglobalThis.__asterAsync=__wptPromiseTail;'
    asynchronous = args.suite in ('scroll_events','scroll_methods','scroll_promises','frames','resize_observer')
    source += ('\nPromise.resolve(globalThis.__asterAsync).then(()=>{\n' if asynchronous else '')
    source += """
window.__wptFinished=true;
const output=document.createElement('pre');output.id='__aster_wpt_output';output.textContent=JSON.stringify(__wptResults);document.body.appendChild(output);
console.log('ASTER_CSSOM_RESULTS='+JSON.stringify(__wptResults));
"""
    if asynchronous: source += '\n});\n'
    setup = '<table id=parser-table><form><input type=hidden value=initial><tr><td><input value=cell></table>' if args.suite=='forms' else ''
    (root/'index.html').write_text(('' if args.suite=='scroll_quirks' else '<!doctype html>')+'<meta charset=utf-8><body>'+setup+'<script src="test.js"></script>')
    (root/'test.js').write_text(source)
    run = subprocess.run([str(args.binary.resolve()), '--app', str(root), '--run-ms', '10000' if asynchronous else '0', '--stack-limit', args.stack_limit],
                         text=True, capture_output=True, timeout=40)
    if run.returncode:
        raise RuntimeError(f'Aster exited {run.returncode}\n{run.stdout}\n{run.stderr}')
    records = [json.loads(line) for line in run.stdout.splitlines()]
    messages = [r['message'] for r in records if r['kind'] == 'console' and r['message'].startswith('ASTER_CSSOM_RESULTS=')]
    assert len(messages) == 1, records
    report['aster'] = dict(results=json.loads(messages[0].split('=', 1)[1]), memory=records[-1])
    if args.webkit:
        run = subprocess.run([str(args.webkit.resolve()), (root/'index.html').as_uri()]+(['--window'] if args.suite in ('interaction','frames','resize_observer') else []), capture_output=True, text=True, timeout=40)
        if run.returncode:
            raise RuntimeError(f'WebKit exited {run.returncode}\n{run.stderr}\n{run.stdout}')
        report['webkit'] = json.loads(run.stdout)
    if args.chromium and asynchronous:
        run = subprocess.run(['node',str(tests.parent/'tools/chromium_reference.mjs'),str(args.chromium),(root/'index.html').as_uri()],capture_output=True,text=True,check=True,timeout=40)
        report['blink'] = json.loads(run.stdout)
    elif args.chromium:
        run = subprocess.run([str(args.chromium), '--headless=new', '--disable-gpu', '--no-first-run', '--disable-background-networking',
                              '--user-data-dir='+str(root/'chrome'), '--dump-dom', (root/'index.html').as_uri()],
                             capture_output=True, text=True, check=True, timeout=40)
        match = re.search(r'<pre id="__aster_wpt_output">(.*?)</pre>', run.stdout, re.S)
        assert match, run.stdout
        report['blink'] = dict(results=json.loads(html.unescape(match.group(1))))
for name, result in report.items():
    result['failures'] = [r for r in result['results'] if not r['passed']]
    result['unreviewed_differences'] = [r for r in result['failures'] if reviewed.get(name, {}).get(r['name']) != r['error']]
    assert [r['name'] for r in result['results']] == [r['name'] for r in report['aster']['results']]
args.output.parent.mkdir(parents=True, exist_ok=True)
args.output.write_text(json.dumps(report, ensure_ascii=False, indent=2)+'\n')
print(json.dumps({k:dict(tests=len(v['results']), raw_failures=len(v['failures']), unreviewed=v['unreviewed_differences']) for k,v in report.items()}, ensure_ascii=False))
raise SystemExit(any(v['unreviewed_differences'] for v in report.values()))
