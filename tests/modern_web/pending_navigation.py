# Aster | Input and submitted frames during provisional navigation | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Hold a main-document response while actual pointer input reaches the outgoing page."""
import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from math import isqrt
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import threading
import time

from govuk_task import marker, packet


ROOT = b'''<!doctype html><title>Outgoing</title><style>
body{margin:0;background:#354867} a,button{position:absolute;top:0;width:90px;height:40px}
#first{left:0}button{left:94px}#next{left:190px}</style>
<a id="first" href="/slow">Open slow</a>
<button onclick="document.body.style.background='#287944';console.log('outgoing input')">Mark</button>
<a id="next" href="/fast">Open fast</a>'''
COLORS = {'outgoing':'354867', 'marked':'287944', 'slow':'855136', 'fast':'394da3'}


class Site(BaseHTTPRequestHandler):
    def do_GET(self):
        self.server.observe(self.path)
        if self.path=='/':
            body=ROOT
        elif self.path in ('/fast','/slow'):
            if self.path=='/slow':
                self.server.release.wait(2.0)
            name=self.path[1:]
            body=f'<title>{name}</title><body style="margin:0;background:#{COLORS[name]}">{name}</body>'.encode()
        else:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header('Content-Length',str(len(body)))
        self.send_header('Content-Type','text/html')
        self.send_header('Cache-Control','no-store')
        self.end_headers()
        try:
            self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError):
            pass

    def log_message(self,*args):
        pass


def click(x,ms):
    return packet(0,x,18,ms)+packet(2,x,18,ms+35)


def feedback_time(path):
    # Both the input markers and frame submissions use the host monotonic clock.
    releases=[]
    with path.open('rb') as trace:
        while line:=trace.readline():
            fields=line.split()
            if fields[0]==b'I' and fields[2]==b'2':
                releases.append(int(fields[1]))
            elif fields[0]==b'F':
                assert fields[2:]==[b'1',b'1']
                color=trace.read(4)[:3][::-1].hex()
                if color==COLORS['marked'] and len(releases)>=2:
                    return round((int(fields[1])-releases[1])/1e6,2)
    return None


def scene(binary,app,backend,scenario,out):
    with TemporaryDirectory() as folder, ThreadingHTTPServer(('127.0.0.1',0),Site) as server:
        work=Path(folder)
        requests=[]
        server.release=threading.Event()
        server.observe=lambda path: requests.append((path,time.monotonic()))
        worker=threading.Thread(target=server.serve_forever,daemon=True)
        worker.start()
        replay=work/'input'
        events=packet(1,12,18,0)+click(22,100)+click(125,450)+marker(620)
        if scenario=='supersede':
            events+=click(212,750)
        replay.write_bytes(events)
        runtime=880 if scenario=='close' else 2500
        origin=f'http://127.0.0.1:{server.server_port}'
        try:
            proc=subprocess.run([binary,'--app',app,'--entry',origin+'/','--meditation','--budget-mib','8',
                '--cache-dir',work/'cache','--viewport','280x100','--backend',backend,'--trace-navigation',
                '--timed-replay',replay,'--run-ms',str(runtime),'--frame-trace',work/'timing',
                '--frame-trace-region','140,70,1,1','--replay-checkpoints',work,'--dump',work/'final.argb'],
                text=True,capture_output=True,timeout=12)
        finally:
            server.release.set()
            server.shutdown()
            worker.join()
        def color(filename):
            data=(work/filename).read_bytes()
            scale=isqrt(len(data)//(280*100*4))
            assert scale and len(data)==280*100*scale*scale*4
            offset=(70*scale*280*scale+140*scale)*4
            return data[offset:offset+3][::-1].hex()
        point_frame=work/'5.argb'
        assert (work/'final.argb').is_file(),proc.stdout+proc.stderr
        final=color('final.argb')
        pending=color(point_frame.name) if point_frame.exists() else None
        phases=[(path,round((stamp-requests[0][1])*1000)) for path,stamp in requests]
        paths=[p for p,_ in phases]
        log=proc.stdout+proc.stderr
        committed={'supersede':[origin+'/fast'],'close':[],'finish':[origin+'/slow']}[scenario]
        result=dict(requests=phases,marked=pending,final=final,
                    input_to_green_ms=feedback_time(work/'timing'),
                    input='outgoing input' in log,clean='closed_blocks=1 ' in log,
                    committed=[s.split(' target=')[-1].split()[0] for s in log.splitlines()
                               if s.startswith('navigation status=ok ')])
        expected={'finish':'slow','supersede':'fast','close':'marked'}[scenario]
        result['passed']=(proc.returncode==0 and result['clean'] and result['input']
                          and result['input_to_green_ms'] is not None and pending==COLORS['marked'] and final==COLORS[expected]
                          and paths.count('/slow')==1
                          and result['committed']==committed
                          and (scenario!='supersede' or paths.count('/fast')==1))
        if out:
            from PIL import Image
            out.mkdir(parents=True,exist_ok=True)
            for file,name in ((point_frame,'pending'),(work/'final.argb','final')):
                if file.exists():
                    data=file.read_bytes()
                    scale=isqrt(len(data)//(280*100*4))
                    Image.frombytes('RGBA',(280*scale,100*scale),data,'raw','BGRA').convert('RGB').save(out/(name+'.png'))
            (out/'session.log').write_text(log)
        return result


if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('binary',type=Path)
    cli.add_argument('app',type=Path)
    cli.add_argument('backend',choices=('roman','cairo','thorvg'))
    cli.add_argument('--out',type=Path)
    args=cli.parse_args()
    results={name:scene(args.binary.resolve(),args.app.resolve(),args.backend,name,args.out/name if args.out else None)
             for name in ('finish','supersede','close')}
    print(json.dumps(results))
    if args.out:
        (args.out/'result.json').write_text(json.dumps(results,indent=2)+'\n')
    raise SystemExit(int(not all(r['passed'] for r in results.values())))
