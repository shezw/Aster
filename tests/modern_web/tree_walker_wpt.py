# Aster | Original DOM traversal WPT over a loopback origin | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run the complete pinned TreeWalker and NodeFilter group, including iframe failures."""
import argparse
import functools
from http.server import ThreadingHTTPServer
import json
from pathlib import Path
import re
import subprocess
import threading

from line_alignment_wpt import WptHandler


class TraversalHandler(WptHandler):
    def do_GET(self):
        if self.path.endswith('.window.html'):
            script = self.path.removesuffix('.html') + '.js'
            body = (f'<!doctype html><script src="/resources/testharness.js"></script>'
                    f'<script src="/resources/testharnessreport.js"></script><script src="{script}"></script>').encode()
        elif self.path == '/resources/testharnessreport.js':
            body = (Path(self.directory) / self.path[1:]).read_bytes() + b"""
setup({output:false});
add_completion_callback((cases,status)=>{
    for(const c of cases)if(c.status)console.log('TREE_FAIL '+JSON.stringify([c.name,c.status,c.message]));
    console.log('TREE_END '+JSON.stringify([cases.length,status.status,cases.filter(c=>!c.status).length]));
});
"""
        else:
            return super().do_GET()
        self.send_response(200)
        self.send_header('Content-Type', 'text/html' if self.path.endswith('.html') else 'application/javascript')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for key in ('binary','fonts','corpus'):
        p.add_argument(key,type=Path)
    args = p.parse_args()
    manifest = json.loads((Path(__file__).resolve().parents[1]/'tree-walker-corpus.json').read_text())
    rows = {}
    with ThreadingHTTPServer(('127.0.0.1',0),functools.partial(TraversalHandler,directory=str(args.corpus))) as server:
        thread = threading.Thread(target=server.serve_forever,daemon=True)
        thread.start()
        try:
            for page in manifest['files']:
                path = page['path'].replace('.window.js','.window.html')
                command = [args.binary,'--app',args.fonts,'--entry',f'http://127.0.0.1:{server.server_port}/{path}',
                           '--headless','--viewport','800x480','--backend','cairo','--budget-mib','unlimited','--run-ms','2200']
                run = subprocess.run(command,capture_output=True,text=True,timeout=60)
                log = run.stdout + run.stderr
                end = re.search(r'^TREE_END (.+)$',log,re.M)
                ran,status,passed = json.loads(end[1]) if end else (0,None,0)
                failures = [json.loads(row) for row in re.findall(r'^TREE_FAIL (.+)$',log,re.M)]
                clean = run.returncode == 0 and 'status=ok exceptions=0' in log
                expected = page['expected_tests']
                rows[path] = dict(expected=expected,ran=ran,passed=passed,harnessStatus=status,failures=failures,
                                  complete=clean and ran==passed==expected and status==0)
        finally:
            server.shutdown()
            thread.join()
    print(json.dumps(rows,indent=2))
    return int(any(not row['complete'] for row in rows.values()))


if __name__=='__main__':
    raise SystemExit(main())
