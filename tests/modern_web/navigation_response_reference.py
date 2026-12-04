# Aster | Background browser references for navigation response documents | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
from collections import Counter
from http.server import ThreadingHTTPServer
import json
import os
from pathlib import Path
import subprocess
import threading

from navigation_response import Handler, page


class ReferenceHandler(Handler):
    def do_GET(self):
        if self.path == '/frame':
            body = b'<!doctype html><title>Frame</title><body>Initial document'
            status = 200
        elif self.path == '/notice':
            # The WK host terminates on a provisional top-level policy interruption.
            # A child navigable exposes the retained document to the same-origin parent.
            child = self.server.use_child
            frame = '<iframe hidden src="/frame"></iframe>' if child else ''
            target = 'document.querySelector("iframe").contentWindow' if child else 'window'
            script = """
            <script>onload=()=>{
                const win=TARGET, old=win.document, url=win.location.href, length=history.length, retained=[];
                function sample(){retained.push([old===win.document,url===win.location.href,length===history.length]);}
                win.location.href='/204';
                setTimeout(()=>{sample();win.location.href='/205';setTimeout(()=>{
                    sample();
                    globalThis.__wptResults={title:document.title,code:performance.getEntriesByType('navigation')[0].responseStatus??null,retained};
                    globalThis.__wptFinished=true;
                },400);},400);
            };</script>""".replace('TARGET',target)
            body = page(403) + (frame + script).encode()
            status = 403
        else:
            return super().do_GET()
        self.send_response(status)
        self.send_header('Content-Type', 'text/html')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('engine', choices=['blink', 'webkit'])
    parser.add_argument('binary', type=Path)
    parser.add_argument('out', type=Path)
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, ASTER_REFERENCE_VIEWPORT='400x200',
               ASTER_REFERENCE_PNG=str((args.out / (args.engine + '.png')).resolve()))
    with ThreadingHTTPServer(('127.0.0.1', 0), ReferenceHandler) as server:
        server.use_child = args.engine == 'webkit'
        server.hits = Counter()
        worker = threading.Thread(target=server.serve_forever, daemon=True)
        worker.start()
        try:
            url = f'http://127.0.0.1:{server.server_port}/notice'
            cmd = ([args.binary, url, '--background'] if server.use_child else
                   ['node', Path(__file__).resolve().parents[2]/'tools/chromium_reference.mjs', args.binary, url])
            run = subprocess.run(cmd, env=env, capture_output=True, text=True, timeout=35)
            assert run.returncode == 0, run.stderr
            if server.use_child:
                assert 'presentation=background visible=0' in run.stderr, run.stderr
            result = json.loads(run.stdout)['results']
            assert server.hits['/204'] == server.hits['/205'] == 1, server.hits
            assert result['title'] == 'Response 403' and result['retained'] == [[True]*3]*2, result
            result['navigation_target'] = 'child' if server.use_child else 'top'
            (args.out/(args.engine+'.json')).write_text(json.dumps(result, indent=2)+'\n')
        finally:
            server.shutdown()
            worker.join()


if __name__ == '__main__':
    main()
