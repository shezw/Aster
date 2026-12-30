# Aster | Coded document, script, stylesheet and Fetch body | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Serve compressed assets, render the result, optionally replay a captured CDN response."""
import argparse
import gzip
import hashlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from math import isqrt
from pathlib import Path
import re
import subprocess
import tempfile
import threading
import zlib


HTML=b"""<!doctype html><meta charset=utf-8><title>Loading</title>
<link rel=stylesheet href=/catalog.css>
<h1 id="title">Catalog</h1><section id="panel">Loading details</section>
<script src="/library.js"></script><script type="module" src="/catalog.js"></script>"""
CSS=b"""body{margin:0;background:#faf9f4;font:18px sans-serif;color:#233532}
h1{margin:12px 16px}section{position:absolute;left:16px;top:64px;width:260px;height:64px;padding:8px}
section.ready{background-color:#247452;color:white}"""
MODULE=b"""const panel=document.getElementById('panel');
(async()=>{const reply=await fetch('/stock.json'),data=await reply.json();
const version=globalThis.Hls.version;
panel.textContent=data.description;panel.className='ready';
document.title='Ready '+version+' '+data.stock;
const color=getComputedStyle(panel).backgroundColor;
globalThis.__wptResults=[{name:'Decoded script, CSS, module and stock JSON',passed:
  typeof Hls==='function' && typeof version==='string' && data.stock===12 && color==='rgb(36, 116, 82)',
  version,color}];globalThis.__wptFinished=true;})()"""
STOCK=b'{"stock":12,"description":"12 items available"}'


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('engine',choices=('roman','cairo','thorvg','blink','webkit'))
    p.add_argument('binary',type=Path)
    p.add_argument('fonts',type=Path)
    p.add_argument('output',type=Path)
    p.add_argument('--library',type=Path,help='gzip-encoded original library response')
    p.add_argument('--window',action='store_true')
    args=p.parse_args()
    library=args.library.read_bytes() if args.library else gzip.compress(b'window.Hls=class {static get version(){return "fixture"}}')
    routes={'/':('text/html','gzip',gzip.compress(HTML)),
            '/catalog.css':('text/css','gzip',gzip.compress(CSS)),
            '/library.js':('application/javascript','gzip',library),
            '/catalog.js':('text/javascript','deflate',zlib.compress(MODULE)),
            '/stock.json':('application/json','gzip',gzip.compress(STOCK))}
    requests=[]
    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):
            if self.path not in routes:
                self.send_error(404);return
            mime,coding,body=routes[self.path]
            requests.append([self.path,self.headers.get('Accept-Encoding','')])
            self.send_response(200);self.send_header('Content-Type',mime)
            self.send_header('Content-Encoding',coding);self.send_header('Content-Length',str(len(body)))
            self.end_headers()
            try:self.wfile.write(body)
            except (ConnectionResetError,BrokenPipeError):pass
        def log_message(self,*_):pass
    server=ThreadingHTTPServer(('127.0.0.1',0),Handler)
    thread=threading.Thread(target=server.serve_forever,daemon=True);thread.start()
    url=f'http://127.0.0.1:{server.server_port}/'
    out=args.output;out.mkdir(parents=True,exist_ok=True)
    result={'engine':args.engine,'library_sha256':hashlib.sha256(library).hexdigest()}
    try:
        if args.engine in ('blink','webkit'):
            cmd=[args.binary,url] if args.engine=='webkit' else ['node',Path(__file__).resolve().parents[2]/'tools/chromium_reference.mjs',args.binary,url]
            run=subprocess.run(cmd,capture_output=True,text=True,timeout=40,check=True)
            reference=json.loads(run.stdout)
            result['rows']=reference['results'];ok=all(x['passed'] for x in result['rows']) and len(result['rows'])==1
        else:
            with tempfile.TemporaryDirectory() as work:
                frame=Path(work)/'frame.argb'
                cmd=[args.binary,'--app',args.fonts,'--entry',url,'--backend',args.engine,
                     '--run-ms','650','--viewport','320x176','--budget-mib','unlimited',
                     '--trace-navigation','--dump',frame]
                if not args.window:cmd.append('--headless')
                run=subprocess.run(cmd,capture_output=True,text=True,timeout=30,check=True)
                log=run.stderr+run.stdout
                title=re.search(r'^document nodes=.* title=(.*)$',log,re.M)
                result['title']=title[1] if title else ''
                raw=frame.read_bytes()
                scale=isqrt(len(raw)//(320*176*4))
                if scale<1 or len(raw)!=320*176*4*scale*scale:raise ValueError('Invalid drawable')
                width=320*scale;height=176*scale
                result['size']=[width,height]
                # Interior below text, away from antialiased edges.
                pixel=bytes((82,116,36,255))
                left,top,right,bottom=(n*scale for n in (25,106,250,122))
                result['expected_pixels']=(right-left)*(bottom-top)
                result['green_pixels']=sum(raw[(y*width+x)*4:(y*width+x+1)*4]==pixel
                    for y in range(top,bottom) for x in range(left,right))
                result['video']=re.search(r' video=(\S+)',log)[1]
                ok=(bool(re.fullmatch(r'Ready \S+ 12',result['title'])) and 'exceptions=0' in log
                    and result['green_pixels']==result['expected_pixels']
                    and (not args.window or result['video']!='headless'))
                if args.window:
                    from PIL import Image
                    Image.frombytes('RGBA',(width,height),raw,'raw','BGRA').convert('RGB').save(out/'frame.png')
                (out/'host.log').write_text(log)
        result['requests']=requests
        result['passed']=ok and {x[0] for x in requests}==set(routes)
        (out/'results.json').write_text(json.dumps(result,indent=2)+'\n')
        print(json.dumps(result))
        return 0 if result['passed'] else 1
    finally:
        server.shutdown();server.server_close();thread.join()


if __name__=='__main__':
    raise SystemExit(main())
