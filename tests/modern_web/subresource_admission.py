# Aster | Visible script and image loading under a four-request limit | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run a page whose ready button depends on two queued automatic resources."""
import argparse
import json
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import struct
import subprocess
import tempfile
from threading import Lock, Thread
import time
import zlib

from govuk_task import packet


PAGE = b"""<!doctype html><meta charset=utf-8><title>Waiting</title>
<style>body{background:white;margin:0}img{position:absolute;left:8px;top:8px;width:48px;height:48px}
button{position:absolute;left:68px;top:10px;width:150px;height:44px}#detail{position:absolute;
left:0;top:72px;width:240px;height:24px;background:#444}</style>
<button disabled>Waiting</button><div id="detail"></div>
<script>
const action=document.querySelector('button');let imageReady=false,scriptReady=false;
function ready(){if(imageReady && scriptReady){action.disabled=false;action.textContent='Read article'}}
action.onclick=()=>{document.title='Article opened';document.getElementById('detail').style.backgroundColor='#275a9c'};
for(let i=0;i<4;++i)fetch('/hold/'+i).then(r=>r.text());
setTimeout(()=>{
    const image=document.createElement('img');image.onload=()=>{imageReady=true;ready()};
    image.src='/cover.png';document.body.appendChild(image);
    const script=document.createElement('script');script.src='/article.js';document.head.appendChild(script);
},200);
</script>"""


def cover():
    def chunk(kind, data):
        return struct.pack('!I',len(data))+kind+data+struct.pack('!I',zlib.crc32(kind+data))
    return (b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('!2I5B',1,1,8,2,0,0,0))+
            chunk(b'IDAT',zlib.compress(bytes([0,39,110,89])))+chunk(b'IEND',b''))


class Origin(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_GET(self):
        if self.path == '/':
            body, mime = PAGE, 'text/html'
        elif self.path.startswith('/hold/') or self.path in ('/cover.png','/article.js'):
            with self.server.lock:
                self.server.starts[self.path]=time.monotonic()-self.server.started
            time.sleep(8.5)
            body, mime = b'occupied', 'text/plain'
            if self.path == '/cover.png':
                body, mime = cover(), 'image/png'
            elif self.path == '/article.js':
                body, mime = b'scriptReady=true;ready()', 'text/javascript'
        else:
            self.send_error(404)
            return
        try:
            self.send_response(200)
            self.send_header('Content-Type',mime)
            self.send_header('Content-Length',str(len(body)))
            self.end_headers()
            self.wfile.write(body)
        except (ConnectionResetError,BrokenPipeError):
            pass


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary',type=Path)
    parser.add_argument('app',type=Path)
    parser.add_argument('output',type=Path)
    parser.add_argument('--backend',default='cairo',choices=['roman','cairo','thorvg'])
    args=parser.parse_args()
    args.output.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory() as directory, ThreadingHTTPServer(('127.0.0.1',0),Origin) as server:
        server.starts={}
        server.lock=Lock()
        server.started=time.monotonic()
        thread=Thread(target=server.serve_forever,daemon=True)
        thread.start()
        work=Path(directory)
        replay=work/'events.ainp'
        replay.write_bytes(packet(1,100,30,0)+packet(0,100,30,20500)+packet(2,100,30,20600))
        frame=args.output/'frame.argb'
        try:
            proc=subprocess.run([args.binary.resolve(),'--meditation','--app',args.app.resolve(),
                '--entry',f'http://127.0.0.1:{server.server_port}/','--viewport','240x100',
                '--backend',args.backend,'--budget-mib','unlimited','--cache-dir',work/'cache',
                '--trace-navigation','--timed-replay',replay,'--run-ms','22500','--dump',frame],
                capture_output=True,text=True,timeout=45)
        finally:
            server.shutdown()
            thread.join()
        (args.output/'run.log').write_text(proc.stdout+proc.stderr)
        raw=frame.read_bytes() if frame.exists() else b''
        def pixel(x,y):
            offset=4*(y*240+x)
            return raw[offset:offset+4].hex()
        starts=server.starts
        holds=[starts.get('/hold/'+str(i)) for i in range(4)]
        assets=[starts.get(p) for p in ['/cover.png','/article.js']]
        queued=all(t is not None for t in holds+assets) and min(assets)-max(holds)>7
        result={'backend':args.backend,'status':proc.returncode,'queued':queued,
                'cover_bgra':pixel(24,24),'detail_bgra':pixel(20,82),
                'article_opened':'title=Article opened\n' in proc.stderr,
                'starts_s':{k:round(v,3) for k,v in starts.items()}}
        result['passed']=(proc.returncode==0 and queued and result['article_opened'] and
                          result['cover_bgra']=='596e27ff' and result['detail_bgra']=='9c5a27ff')
        (args.output/'result.json').write_text(json.dumps(result,indent=2)+'\n')
        print(json.dumps(result))
        return int(not result['passed'])


if __name__=='__main__':
    raise SystemExit(main())
