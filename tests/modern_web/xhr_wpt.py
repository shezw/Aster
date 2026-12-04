# Aster | XMLHttpRequest Window conformance | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import json
from pathlib import Path
import re
from screen_markup_wpt import ScreenMarkupHandler, main

def corpus(name):
    manifest = Path(__file__).resolve().parents[1] / name
    pages, scripts = {}, {}
    for row in json.loads(manifest.read_text())['files']:
        page = row['path']
        if page.endswith('.any.js'):
            script = page
            page = page[:-3] + '.html'
            scripts['/'+page] = script
        pages[page] = row['expected_tests']
    return pages,scripts


pages,scripts=corpus('xhr-corpus.json')


class XhrHandler(ScreenMarkupHandler):
    any_scripts=scripts

    def do_GET(self):
        script = self.any_scripts.get(self.path)
        if not script:
            return super().do_GET()
        source = (Path(self.directory)/script).read_text()
        deps = re.findall(r'^// META: script=(.+)$', source, re.M)
        body = ('<!doctype html><meta charset="utf-8"><script src="/resources/testharness.js"></script>'
                '<script src="/resources/testharnessreport.js"></script><div id="log"></div>'
                '<script>self.GLOBAL={isWindow:()=>true}</script>' +
                ''.join(f'<script src="{path}"></script>' for path in deps+[script.split('/')[-1]])).encode()
        self.send_response(200)
        self.send_header('Content-Type','text/html; charset=utf-8')
        self.send_header('Content-Length',str(len(body)))
        self.end_headers()
        self.wfile.write(body)


if __name__ == '__main__':
    raise SystemExit(main(pages, 'Run XMLHttpRequest lifecycle and Web IDL pages', XhrHandler))
