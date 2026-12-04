# Aster | Script element WPT and its two synchronized HTTP fixtures | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import json
from pathlib import Path
import threading
import time
from urllib.parse import urlsplit, parse_qs
from screen_markup_wpt import ScreenMarkupHandler, main

manifest = Path(__file__).resolve().parents[1] / 'script-element-corpus.json'
pages = {row['path']: row['expected_tests'] for row in json.loads(manifest.read_text())['files']}
durations = {p: 4700 for p in pages if p.endswith(('async_003.htm','async_004.htm'))}

durations.update({p:2500 for p in pages if p.endswith("change-src-attr-prepare-a-script.html")})

class ScriptHandler(ScreenMarkupHandler):
    released = set()
    condition = threading.Condition()

    def stylesheet(self, release):
        query = parse_qs(urlsplit(self.path).query)
        token = query.get('token', [''])[0]
        if not token:
            self.send_error(400)
            return
        self.send_response(200)
        self.send_header('Cache-Control','no-store')
        self.send_header('Content-Type','text/css')
        self.end_headers()
        if release:
            with self.condition:
                self.released.add(token)
                self.condition.notify_all()
        else:
            with self.condition:
                self.condition.wait_for(lambda: token in self.released, timeout=8)
                self.released.discard(token)

    def do_POST(self):
        if urlsplit(self.path).path.endswith('/resources/controlled-stylesheet.py'):
            return self.stylesheet(True)
        self.send_error(404)

    def do_GET(self):
        path = urlsplit(self.path)
        if path.path.endswith('/resources/controlled-stylesheet.py'):
            return self.stylesheet(False)
        if not path.path.endswith('/log.py'):
            return super().do_GET()
        query = parse_qs(path.query)
        delay, number = int(query['sec'][0]), int(query['id'][0])
        time.sleep(delay)
        body = f"log('{number}')".encode()
        self.send_response(200)
        self.send_header('Content-Type','text/javascript')
        self.send_header('Content-Length',str(len(body)))
        self.end_headers()
        self.wfile.write(body)

if __name__=='__main__':
    errors={p:['invalid argument']*4 for p in pages if p.endswith('src-empty-or-invalid-error-event-queued.html')}
    raise SystemExit(main(pages,'HTML script element WPT',ScriptHandler,durations,errors))
