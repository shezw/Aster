# Aster | Window Promise rejection events across classic script origins | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
from collections import Counter
from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
from threading import Thread


SCRIPT = """
const prefix = document.currentScript.dataset.mode;
function rejectHere(s) { Promise.reject(prefix + s); }
rejectHere('/direct');
setTimeout(() => rejectHere('/timer'), 10);
Promise.resolve().then(() => rejectHere('/callback'));
Promise.resolve().then(() => { throw prefix + '/reaction-throw'; });
(async () => { await 0; throw prefix + '/async-throw'; })();
globalThis['invoke_' + prefix] = () => rejectHere('/called');
globalThis['handle_' + prefix] = p => p.catch(() => {});
"""
# Each script has its own lexical scope, even when two URLs share source text.
SCRIPT = '(() => {' + SCRIPT + '})()'
PAGE = """<!doctype html><meta charset=utf-8>
<script>
const events=[], loads=[];
function record(e) { events.push([e.type,String(e.reason)]); e.preventDefault(); }
addEventListener('unhandledrejection', record);
addEventListener('rejectionhandled', record);
</script>
<script src="/code.js" data-mode="local" onload="loads.push('local')"></script>
<script src="PEER_ORIGIN/code.js" data-mode="opaque" onload="loads.push('opaque')"></script>
<script src="PEER_ORIGIN/code.js" crossorigin="anonymous" data-mode="cors" onload="loads.push('cors')"></script>
<script src="PEER_ORIGIN/denied.js" crossorigin="anonymous" onerror="loads.push('denied')"></script>
<script>
invoke_local();invoke_opaque();invoke_cors();
const later = ['local','opaque','cors'].map(mode=>Promise.reject(mode+'/later'));
setTimeout(()=>{handle_local(later[0]);handle_opaque(later[1]);handle_cors(later[2]);},100);
setTimeout(()=>{
    const report={loads:loads.sort(),events:events.sort()};
    console.log('ORIGINS '+JSON.stringify(report));
    window.__wptResults=report;window.__wptFinished=true;
},500);
</script>"""


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        self.server.requests[self.path] += 1
        script = self.path in ('/code.js', '/denied.js')
        body = (SCRIPT if script else PAGE.replace('PEER_ORIGIN', self.server.peer)).encode()
        self.send_response(200)
        self.send_header('Content-Type', 'application/javascript' if script else 'text/html')
        self.send_header('Content-Length', str(len(body)))
        if self.path == '/code.js':
            self.send_header('Access-Control-Allow-Origin', '*')
            self.send_header('Cache-Control','public, max-age=600')
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *_):
        pass


@contextmanager
def serve():
    with ThreadingHTTPServer(('127.0.0.1', 0), Handler) as server:
        server.requests = Counter()
        worker = Thread(target=server.serve_forever); worker.start()
        try:
            yield server
        finally:
            server.shutdown(); worker.join()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('engine', choices=['aster','blink'])
    parser.add_argument('binary', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--reference', type=Path)
    parser.add_argument('--fonts', type=Path)
    args = parser.parse_args()
    with serve() as origin, serve() as peer, tempfile.TemporaryDirectory() as tmp:
        origin.peer = f'http://127.0.0.1:{peer.server_port}'
        url = f'http://127.0.0.1:{origin.server_port}/'
        if args.engine == 'blink':
            runner = Path(__file__).resolve().parents[2]/'tools/chromium_reference.mjs'
            result = subprocess.run(['node',runner,args.binary.resolve(),url],capture_output=True,text=True,check=True,timeout=40)
            observed = json.loads(result.stdout)['results']
        else:
            if args.fonts:
                shutil.copyfile(args.fonts/'NotoSans-Regular.ttf',Path(tmp)/'NotoSans-Regular.ttf')
            (Path(tmp)/'index.html').write_text('<!doctype html>')
            cmd = [args.binary.resolve(),'--app',tmp,'--entry',url,'--cache-dir',str(Path(tmp)/'cache'),'--run-ms','1300']
            counts = []
            runs = []
            for _ in range(2):
                proc = subprocess.run(cmd,capture_output=True,text=True,timeout=15)
                records = [json.loads(line) for line in proc.stdout.splitlines()]
                rows = [r['message'][8:] for r in records if r.get('message','').startswith('ORIGINS ')]
                assert len(rows)==1,(proc.returncode,records,proc.stderr[-800:])
                observed = json.loads(rows[0])
                observed['exceptions'] = [r['message'] for r in records if r['kind']=='exception']
                runs.append(observed)
                counts.append([origin.requests['/code.js'],peer.requests['/code.js']])
            assert runs[0]==runs[1],runs
            assert min(counts[0])>0 and counts[0]==counts[1],counts
            observed['script_requests_cumulative']=counts
    args.output.write_text(json.dumps(observed,indent=2)+'\n')
    assert observed['loads']==['cors','denied','local','opaque'],observed
    shared = {'direct','timer','callback','called','async-throw','reaction-throw','later'}
    expected = [['unhandledrejection',mode+'/'+tag] for mode in ('local','cors') for tag in shared]
    expected += [['unhandledrejection','opaque/later'],['unhandledrejection','opaque/reaction-throw']]
    expected += [['rejectionhandled',mode+'/later'] for mode in ('local','cors')]
    # HTML suppresses the handle operation if the running classic script is muted.
    if args.engine == 'aster':
        assert observed['events']==sorted(expected),observed
        assert observed['exceptions']==['script load /denied.js: denied'],observed
    if args.reference:
        reference=json.loads(args.reference.read_text())
        extra=[event for event in reference['events'] if event not in expected]
        assert extra in ([],[['rejectionhandled','opaque/later']]),reference
        assert [e for e in reference['events'] if e not in extra]==sorted(expected),reference


if __name__=='__main__':
    main()
