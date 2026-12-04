# Aster | Performance Timeline window WPT | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Use an upstream checkout at 049a18c650baf0c98541fa043188514f7452c08b."""
from pathlib import Path
import re
from screen_markup_wpt import ScreenMarkupHandler, main

FILES = {
    'buffered-does-not-sync-invoke.html':1, 'buffered-flag-after-timeout.any.js':1,
    'buffered-flag-observer.any.js':1, 'buffered-flag-with-entryTypes-observer.tentative.any.js':1,
    'case-sensitivity.any.js':3, 'droppedentriescount.any.js':5, 'get-invalid-entries.html':1,
    'multiple-buffered-flag-observers.any.js':1, 'observer-buffered-false.any.js':1,
    'performanceentry-tojson.any.js':1, 'po-callback-mutate.any.js':1,
    'po-disconnect-removes-observed-types.any.js':1, 'po-disconnect.any.js':5,
    'po-entries-sort.any.js':1, 'po-getentries.any.js':1, 'po-mark-measure.any.js':3,
    'po-observe-repeated-type.any.js':1, 'po-observe-type.any.js':6, 'po-observe.any.js':6,
    'po-observe.html':1, 'po-resource.html':1, 'po-takeRecords.any.js':1, 'supportedEntryTypes.any.js':2,
}


class Handler(ScreenMarkupHandler):
    def do_GET(self):
        name = self.path.removeprefix('/performance-timeline/').removesuffix('.html')+'.js'
        if not self.path.endswith('.any.html') or name not in FILES:
            return super().do_GET()
        source = (Path(self.directory)/'performance-timeline'/name).read_text()
        scripts = ['/resources/testharness.js','/resources/testharnessreport.js',
                   *re.findall(r'^// META: script=(\S+)', source, re.M), name]
        body = ('<!doctype html><meta charset=utf-8>'+''.join(f'<script src="{s}"></script>' for s in scripts)).encode()
        self.send_response(200)
        self.send_header('Content-Type','text/html')
        self.send_header('Content-Length',str(len(body)))
        self.end_headers()
        self.wfile.write(body)


if __name__ == '__main__':
    pages = {'performance-timeline/'+name.replace('.any.js','.any.html'):count for name,count in FILES.items()}
    raise SystemExit(main(pages, __doc__, Handler, durations={p:3000 if p.endswith('/po-disconnect.any.html') else 1500 for p in pages}, host='localhost'))
