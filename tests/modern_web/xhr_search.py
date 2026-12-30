# Aster | HTTP response to submitted search-result pixels | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import contextlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import math
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import threading
from PIL import Image
from govuk_task import packet


class Handler(BaseHTTPRequestHandler):
    def reply(self,status,body,kind='application/json',headers=()):
        self.send_response(status)
        self.send_header('Content-Type',kind)
        self.send_header('Content-Length',str(len(body)))
        for key,value in headers:self.send_header(key,value)
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        self.server.events.append(('GET',self.path))
        if self.path=='/':
            page=Path(__file__).with_name('xhr_search.html').read_text()
            self.reply(200,page.replace('__PEER__',self.server.peer).encode(),'text/html')
        elif self.path=='/restricted':self.reply(200,b'{"private":true}')
        elif self.path=='/api/search?q=grid':self.reply(200,b'{"name":"CSS Grid Layout"}')
        else:self.reply(404,b'{}')

    def do_OPTIONS(self):
        self.server.events.append(('OPTIONS',self.path))
        self.reply(204,b'',headers=[('Access-Control-Allow-Origin',self.server.page_origin),
                                    ('Access-Control-Allow-Methods','POST')])

    def do_POST(self):
        self.server.events.append(('POST',self.path))
        data=self.rfile.read(int(self.headers.get('Content-Length',0)))
        self.reply(200,json.dumps({'accepted':self.path=='/accept' and data==b'grid'}).encode(),
                   headers=[('Access-Control-Allow-Origin',self.server.page_origin)])

    def log_message(self,*_):
        pass


@contextlib.contextmanager
def origin():
    with ThreadingHTTPServer(('127.0.0.1',0),Handler) as server:
        server.events=[]
        thread=threading.Thread(target=server.serve_forever,daemon=True)
        thread.start()
        try:yield server,f'http://127.0.0.1:{server.server_port}'
        finally:server.shutdown();thread.join()


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for arg in ('binary','fonts','output'):p.add_argument(arg,type=Path)
    p.add_argument('--backend',choices=['roman','cairo','thorvg'],default='cairo')
    args=p.parse_args()
    args.output.mkdir(parents=True,exist_ok=True)
    with origin() as (page,url),origin() as (api,peer),TemporaryDirectory() as tmp:
        page.peer=peer;api.page_origin=url
        work=Path(tmp)
        replay=packet(1,4,3,0)+packet(0,80,30,900)+packet(2,80,30,980)+packet(1,81,31,2200)
        (work/'input').write_bytes(replay)
        run=subprocess.run([args.binary,'--app',args.fonts,'--entry',url+'/','--backend',args.backend,
                            '--budget-mib','8','--viewport','320x132','--run-ms','2700','--trace-navigation',
                            '--timed-replay',work/'input','--replay-checkpoints',work],
                           capture_output=True,text=True,timeout=30)
        log=run.stdout+run.stderr
        (args.output/'session.log').write_text(log)
        if run.returncode or 'title=CSS Grid Layout' not in log or 'exceptions=0' not in log:raise ValueError(log)
        if api.events!=[('GET','/restricted'),('OPTIONS','/accept'),('POST','/accept')]:raise ValueError(api.events)
        if page.events.count(('GET','/api/search?q=grid'))!=1:raise ValueError(page.events)
        for index,state,color in [(1,'initial',(221,221,221)),(4,'loaded',(21,100,82))]:
            data=(work/f'{index}.argb').read_bytes()
            dpr=math.isqrt(len(data)//(4*320*132))
            frame=Image.frombytes('RGBA',(320*dpr,132*dpr),data,'raw','BGRA').convert('RGB')
            frame.save(args.output/f'{state}.png')
            if frame.getpixel((270*dpr,82*dpr))!=color:raise ValueError('Result card color: '+state)
            if frame.getpixel((298*dpr,82*dpr))!=(255,255,255):raise ValueError('Card boundary: '+state)
            ink=frame.crop((24*dpr,72*dpr,200*dpr,104*dpr)).getcolors(1<<24)
            if sum(count for count,c in ink if c!=color)<70*dpr*dpr:raise ValueError('Missing result text')
        print(json.dumps(dict(backend=args.backend,dpr=dpr,peer=api.events,requests=page.events,title='CSS Grid Layout')))


if __name__=='__main__':
    main()
