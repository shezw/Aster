# Aster | Window runtime error and origin verification | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
from threading import Thread


class Site(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == '/':
            data = Path(__file__).with_suffix('.html').read_text().replace('PEER_ORIGIN', self.server.peer)
            mime = 'text/html'
        elif self.path == '/actions.js':
            data = "function throwFromListener(){\n  // Throw site differs from the Error construction site.\n\n  throw signals.get('listener');\n}"
            mime = 'text/javascript'
        elif self.path == '/peer.js':
            data = "setTimeout(function remoteCallback(){\n  throw new Error('cors-timer');\n},0);\nreportError(new Error('cors-direct'));"
            mime = 'text/javascript'
        elif self.path == '/bad.js':
            data = 'for (;) {}'
            mime = 'text/javascript'
        else:
            self.send_error(404)
            return
        body = data.encode()
        self.send_response(200)
        self.send_header('Content-Type',mime+'; charset=utf-8')
        self.send_header('Content-Length',str(len(body)))
        self.send_header('Access-Control-Allow-Origin','*')
        self.end_headers()
        self.wfile.write(body)

    def log_message(self,*args):
        pass


@contextmanager
def server():
    with ThreadingHTTPServer(('127.0.0.1',0),Site) as origin:
        thread=Thread(target=origin.serve_forever)
        thread.start()
        try:
            yield origin
        finally:
            origin.shutdown()
            thread.join()


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('engine',choices=['aster','blink'])
    parser.add_argument('binary',type=Path)
    parser.add_argument('fonts',type=Path)
    parser.add_argument('backend',choices=['roman','cairo','thorvg'])
    parser.add_argument('--image',type=Path,help='Save the presented frame as a PNG')
    args=parser.parse_args()
    with server() as origin, server() as peer, TemporaryDirectory() as tmp:
        root=Path(tmp)
        origin.peer=f'http://127.0.0.1:{peer.server_port}'
        url=f'http://127.0.0.1:{origin.server_port}/'
        if args.engine=='blink':
            runner=Path(__file__).resolve().parents[2]/'tools/chromium_reference.mjs'
            env=dict(os.environ, ASTER_REFERENCE_VIEWPORT='160x96')
            if args.image:
                env['ASTER_REFERENCE_PNG']=str(args.image.resolve())
            proc=subprocess.run(['node',runner,args.binary,url],env=env,capture_output=True,text=True,timeout=30,check=True)
            report=json.loads(proc.stdout)['results']
        else:
            pixels=root/'recovery.argb'
            cmd=[args.binary.resolve(),'--meditation','--entry',url,'--app',args.fonts.resolve(),'--cache-dir','',
                 '--viewport','160x96','--backend',args.backend,'--budget-mib','8','--run-ms','850','--trace-navigation','--dump',pixels]
            proc=subprocess.run(cmd,capture_output=True,text=True,timeout=20)
            log=proc.stdout+proc.stderr
            marker='WINDOW_RECOVERY '
            rows=[json.loads(line.split(marker,1)[1]) for line in log.splitlines() if marker in line]
            assert len(rows)==1,log
            report=rows[0]
            assert not report['violations'],report
            assert 'title=Recovered' in log and 'exceptions=1' in log and 'closed_blocks=1' in log,log
            assert 'nested-diagnostic' in log and 'video=meditation' in log,log
            frame=pixels.read_bytes()
            assert len(frame)==160*96*4
            for y in range(56):
                assert frame[y*640:y*640+144*4]==bytes.fromhex('527828ff')*144
            if args.image:
                from PIL import Image
                Image.frombytes('RGBA',(160,96),frame,'raw','BGRA').save(args.image)
        if args.image:
            from PIL import Image
            with Image.open(args.image) as image:
                panel=image.convert('RGB').crop((0,0,144,56))
                assert image.size==(160,96) and panel.getcolors()==[(8064,(40,120,82))]
        print(json.dumps(report,ensure_ascii=False))
        assert not report['violations'] and len(report['seen'])==16 and report['continued']==1,report


if __name__=='__main__':
    main()
