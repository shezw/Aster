# Aster | Chapter alignment before and after document load | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import re
import struct
import subprocess
from tempfile import TemporaryDirectory
import threading

from file_cache import png
from govuk_task import packet

CASES = ('initial','loading','inset','finish','complete','explicit','nested','switch','removed','missing','wheel')
ROOT = Path(__file__).resolve().parent
GREEN = bytes.fromhex('6a982e')


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == '/pending.png':
            self.server.release.wait(6)
            mime, data = 'image/png', png(255,255,255)
        elif self.path == '/release':
            self.server.release.set()
            mime, data = 'text/plain', b'ok'
        else:
            mime, data = 'text/html', (ROOT/'loading_fragment.html').read_bytes()
        self.send_response(200)
        self.send_header('Content-Type', mime)
        self.send_header('Content-Length', str(len(data)))
        self.send_header('Cache-Control','no-store')
        self.end_headers()
        self.wfile.write(data)

    def log_message(self,*args):
        pass


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('binary',type=Path)
    parser.add_argument('app',type=Path)
    parser.add_argument('backend',choices=('roman','cairo','thorvg'))
    parser.add_argument('--webkit')
    parser.add_argument('--blink')
    parser.add_argument('--output',type=Path)
    args = parser.parse_args()
    result = {}
    with TemporaryDirectory() as tmp, ThreadingHTTPServer(('127.0.0.1',0),Handler) as server:
        tmp = Path(tmp)
        server.release = threading.Event()
        thread = threading.Thread(target=server.serve_forever,daemon=True)
        thread.start()
        refs = {}
        if args.webkit: refs['webkit'] = [args.webkit]
        if args.blink: refs['blink'] = ['node',ROOT.parents[1]/'tools/chromium_reference.mjs',args.blink]
        try:
            for engine,driver in {'aster':None,**refs}.items():
                rows = result[engine] = {}
                for case in CASES:
                    if driver and case == 'wheel': continue
                    server.release.clear()
                    url = f'http://127.0.0.1:{server.server_port}/?case={case}'
                    if case == 'initial': url += '#chapter'
                    if driver:
                        row = json.loads(subprocess.check_output([*driver,url],text=True,timeout=32))['results']
                    else:
                        frame = tmp/'final.bgra'
                        cmd = [args.binary,'--meditation','--app',args.app,'--entry',url,'--backend',args.backend,
                               '--viewport','320x240','--cache-dir','','--run-ms','1650','--dump',frame]
                        if case == 'wheel':
                            wheel = packet(4,110,80,450)
                            struct.pack_into('<f',wheel,56,120)
                            events = tmp/'wheel.ain'
                            events.write_bytes(packet(1,110,80,0)+wheel)
                            cmd.extend(['--timed-replay',events])
                        run = subprocess.run(cmd,capture_output=True,text=True,timeout=15)
                        raw = run.stdout+run.stderr
                        match = re.search(r'^CHAPTER_RESULT (.+)$',raw,re.M)
                        if not match or run.returncode:
                            raise RuntimeError(case+' '+raw[-1500:])
                        row = json.loads(match[1])
                        pixels = frame.read_bytes()
                        assert len(pixels) == 320*240*4
                        y = int(row['end']['top'])+10
                        if 0<=y<240:
                            index=(y*320+210)*4
                            row['headingPainted']=pixels[index:index+3]==GREEN
                    rows[case]=row
        finally:
            server.release.set();server.shutdown();thread.join()
    if args.output:
        args.output.write_text(json.dumps(result,indent=2)+'\n')
    for engine,rows in result.items():
        for case,r in rows.items():
            a,b=r['before'],r['end']
            follow = case in ('initial','loading','inset','nested','switch','missing')
            shift = 8 if case=='inset' else 0 if follow else 200
            assert abs(b['top']-a['top']-shift)<1.1,(engine,case,r)
            assert abs(r['presented']['top']-b['top'])<1.1,(engine,case,r)
            if follow:
                assert abs(a['top']-(33 if case=='nested' else 24))<1.1,(engine,case,r)
                assert b['hit']==('second' if case=='switch' else 'chapter'),(engine,case,r)
            assert a['ready']==('complete' if case in ('complete','finish') else 'interactive') and b['ready']=='complete',(engine,case,r)
            assert r['focusBefore']==r['focusAfter'] and r['hashBefore']==r['hashAfter'] and r['historyBefore']==r['historyAfter'],(engine,case,r)
            assert r.get('headingPainted',True),(engine,case,r)
    print(', '.join(f'{engine} {len(rows)} scenarios' for engine,rows in result.items()))


if __name__=='__main__':
    main()
