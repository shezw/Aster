# Aster | Resource timing over two HTTP origins and submitted UI | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
from contextlib import ExitStack
import base64
import gzip
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import math
from pathlib import Path
import subprocess
import threading
from tempfile import TemporaryDirectory
from govuk_task import packet


class Handler(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def do_GET(self):
        path = self.path.split('?')[0]
        status, kind, headers = 200, 'text/plain', {}
        if path == '/':
            body = Path(__file__).with_suffix('.html').read_text().replace('__PEER__', self.server.peer).encode()
            kind = 'text/html'
        elif path == '/theme.css':
            body = (b'body{margin:0;background:#334e68;color:white;font:18px sans-serif}'
                    b'button{margin:8px;width:160px;height:36px}h2{margin:6px 12px;font:20px sans-serif}'
                    b'.pass{background:#216846}.fail{background:#942e39}')
            kind = 'text/css'
        elif path == '/initial.js':
            body, kind = b'/* loaded */', 'text/javascript'
        elif path == '/redirect':
            status, body, headers = 302, b'', {'Location':'/body'}
        elif path == '/body':
            body = gzip.compress(b'ab' * 768)
            headers['Content-Encoding'] = 'gzip'
        else:
            body = b'entry'
            if path in ['/allowed','/hidden']:
                kind = 'image/png'
                body = base64.b64decode('iVBORw0KGgoAAAANSUhEUgAAAAIAAAACCAIAAAD91JpzAAAAEklEQVR4nGMUCj3DwMDAxAAGAA3UATfQshz4AAAAAElFTkSuQmCC')
            if path == '/allowed':
                headers['Timing-Allow-Origin'] = self.server.origin
            elif path == '/cors':
                headers['Access-Control-Allow-Origin'] = self.server.origin
        self.send_response(status)
        self.send_header('Content-Type', kind)
        self.send_header('Content-Length', str(len(body)))
        self.send_header('Cache-Control', 'no-store')
        for name, value in headers.items():
            self.send_header(name, value)
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *_):
        pass


def main():
    p = argparse.ArgumentParser()
    for name in ['binary','app','output']:
        p.add_argument(name,type=Path)
    p.add_argument('--backend',default='cairo',choices=['roman','cairo','thorvg'])
    p.add_argument('--window',action='store_true')
    p.add_argument('--webkit',type=Path)
    p.add_argument('--blink',type=Path)
    args = p.parse_args()
    out = args.output
    out.mkdir(exist_ok=True,parents=True)
    with ExitStack() as stack, TemporaryDirectory() as tmp:
        page, peer = [stack.enter_context(ThreadingHTTPServer(('127.0.0.1',0),Handler)) for _ in range(2)]
        base = f'http://127.0.0.1:{page.server_port}'
        for server in [page,peer]:
            server.peer = f'http://127.0.0.1:{peer.server_port}'
            server.origin = base
            thread = threading.Thread(target=server.serve_forever,daemon=True)
            thread.start()
            stack.callback(thread.join)
            stack.callback(server.shutdown)
        refs = {}
        reference_checks = {}
        if args.webkit:
            refs['webkit'] = [args.webkit]
        if args.blink:
            refs['blink'] = ['node',Path(__file__).resolve().parents[2]/'tools/chromium_reference.mjs',args.blink]
        for engine,driver in refs.items():
            raw = subprocess.check_output([*driver,base+'/?auto'],text=True,timeout=30)
            data = json.loads(raw)
            (out/(engine+'.json')).write_text(json.dumps(data,indent=2)+'\n')
            reference_checks[engine] = data['results']['checks']
        work = Path(tmp)
        inputs = packet(1,4,4,0)+packet(0,45,25,1200)+packet(2,45,25,1300)+packet(1,4,4,3800)
        (work/'input').write_bytes(inputs)
        cmd = [args.binary.resolve(),'--app',args.app.resolve(),'--entry',base+'/','--backend',args.backend,
               '--viewport','320x132','--budget-mib','8','--run-ms','4100','--timed-replay',work/'input',
               '--replay-checkpoints',work,'--dump',work/'final.argb']
        if not args.window:
            cmd.append('--headless')
        run = subprocess.run(cmd,capture_output=True,text=True,timeout=30)
        log = run.stdout+run.stderr
        (out/'session.log').write_text(log)
        reports = [json.loads(line.removeprefix('RESOURCECHECK ')) for line in log.splitlines() if line.startswith('RESOURCECHECK ')]
        frames = []
        for name,expected in [('1',(51,78,104)),('final',(33,104,70))]:
            raw = (work/(name+'.argb')).read_bytes()
            scale = math.isqrt(len(raw)//(320*132*4))
            assert len(raw) == 320*132*4*scale**2
            width = 320*scale
            hits = sum(tuple(raw[(y*width+x)*4:(y*width+x)*4+3][::-1])==expected
                       for y in range(84*scale,110*scale) for x in range(186*scale,286*scale))
            frames.append({'frame':name,'scale':scale,'matching':hits,'total':26*100*scale**2})
            if args.window:
                from PIL import Image
                Image.frombytes('RGBA',(width,132*scale),raw,'raw','BGRA').convert('RGB').save(out/(name+'.png'))
        (out/'result.json').write_text(json.dumps({'reports':reports,'frames':frames},indent=2)+'\n')
        if not (len(reports)==1 and 'error' not in reports[0]['observations'] and all(reports[0]['checks'].values())
                and all(f['matching']==f['total'] for f in frames) and not run.returncode and 'exceptions=0' in log):
            raise AssertionError((reports,frames,log[-1500:]))
        for engine, checks in reference_checks.items():
            if checks != reports[0]['checks']:
                raise AssertionError((engine, checks, reports[0]['checks']))
        print(f"{len(reports[0]['checks'])} checks passed, {frames[-1]['matching']} confirmed result pixels")


if __name__ == '__main__':
    main()
