# Aster | Pinned WPT CSS table cells, spacing and spans | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run against a WPT checkout at 049a18c650baf0c98541fa043188514f7452c08b."""
import functools
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import threading
from http.server import ThreadingHTTPServer

from line_alignment_wpt import WptHandler

binary, app, corpus, backend = sys.argv[1:]
pages = ['border-spacing-included-in-sizes-001', *(f'colspan-{i:03d}' for i in range(1, 5))]
expected_counts = dict(zip(pages, (4, 5, 5, 5, 1)))
results = {}
with ThreadingHTTPServer(('127.0.0.1', 0), functools.partial(WptHandler, directory=corpus)) as http, tempfile.TemporaryDirectory() as temp:
    thread = threading.Thread(target=http.serve_forever, daemon=True)
    thread.start()
    try:
        for name in pages:
            url = f'http://127.0.0.1:{http.server_port}/css/css-tables/{name}.html'
            dump = Path(temp) / 'frame.argb'
            proc = subprocess.run([binary, '--app', app, '--entry', url, '--meditation', '--backend', backend,
                                   '--viewport', '800x600', '--budget-mib', 'unlimited', '--run-ms', '650', '--dump', dump],
                                  capture_output=True, text=True, timeout=25)
            log = proc.stdout + proc.stderr
            if name != 'colspan-004':
                record = re.search(r'^ALIGN_WPT (.+)$', log, re.M)
                results[name] = json.loads(record[1]) if record else {'diagnostic': log[-1000:]}
                results[name]['host_exit'] = proc.returncode
                continue
            # The source reftest specifies exactly one 100px green square and zero red pixels.
            frame = dump.read_bytes()
            green, red = bytes.fromhex('008000ff'), bytes.fromhex('0000ffff')
            rows = [[x for x in range(800) if frame[4*(800*y+x):4*(800*y+x+1)] == green] for y in range(600)]
            ys = [y for y, row in enumerate(rows) if row]
            square = len(ys) == 100 and ys[-1]-ys[0] == 99 and len(rows[ys[0]]) == 100 and all(
                rows[y] == list(range(rows[ys[0]][0], rows[ys[0]][0]+100)) for y in ys)
            red_count = sum(frame[i:i+4] == red for i in range(0, len(frame), 4))
            results[name] = dict(status=proc.returncode, tests=[['100x100 green square, no red',
                0 if square and red_count == 0 else 1, f'{sum(map(len, rows))} green and {red_count} red pixels']])
    finally:
        http.shutdown()
        thread.join()
print(json.dumps(results, indent=2))
sys.exit(int(any(r.get('status') != 0 or r.get('host_exit', 0) != 0 or
                 len(r.get('tests', ())) != expected_counts[name] or any(t[1] for t in r['tests'])
                 for name, r in results.items())))
