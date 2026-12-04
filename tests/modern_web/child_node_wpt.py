# Aster | ChildNode, ParentNode and document clone WPT | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import json
from pathlib import Path
from screen_markup_wpt import ScreenMarkupHandler, main

manifest = Path(__file__).resolve().parents[1] / 'child-node-corpus.json'
pages = {}
window_scripts = {}
for row in json.loads(manifest.read_text())['files']:
    path = row['path']
    if path.endswith('.window.js'):
        page = path[:-3]+'.html'
        window_scripts['/'+page] = '/'+path
    else:
        page = path
    pages[page] = row['expected_tests']


class MutationHandler(ScreenMarkupHandler):
    # A missing iframe load can leave asynchronous cases pending after earlier cases finish.
    report_setup = ScreenMarkupHandler.report_setup + b"""
add_result_callback(t=>console.log('WPT_PARTIAL '+JSON.stringify([t.name,t.status,t.message])));
"""

    def do_GET(self):
        script = window_scripts.get(self.path)
        if not script:
            return super().do_GET()
        body = (f'<!doctype html><meta charset="utf-8"><script src="/resources/testharness.js"></script>'
                f'<script src="/resources/testharnessreport.js"></script><div id="log"></div>'
                f'<script src="{script}"></script>').encode()
        self.send_response(200)
        self.send_header('Content-Type','text/html; charset=utf-8')
        self.send_header('Content-Length',str(len(body)))
        self.end_headers()
        self.wfile.write(body)


if __name__=='__main__':
    raise SystemExit(main(pages, 'Run DOM mutation and clone conformance pages', MutationHandler))
