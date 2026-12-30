# Aster | Visible stylesheet and action over a persistent TLS connection | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Verify rendered CSS, a real button action, and the server-side TLS connection IDs."""
import argparse
import http.server
import json
from pathlib import Path
import ssl
import struct
import subprocess
import sys
import tempfile
import threading
import time

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from loopback_tls import certificate_pair

HTML=b'''<!doctype html><meta charset=utf-8><title>Catalog</title><link rel=stylesheet href="/shop.css">
<button id="button" style="position:absolute;left:22px;top:22px;width:116px;height:48px">Show price</button>
<div id="swatch"></div><div id="result"></div>
<script>document.getElementById('button').addEventListener('click',async()=>{
const reply=await fetch('/price');if((await reply.text())==='59.99'){
document.getElementById('result').className='ready';document.title='Price 59.99';}});</script>'''
CSS=b'''#swatch,#result{position:absolute;top:96px;width:80px;height:60px}
#swatch{left:24px;background:#23694f}#result{left:132px;background:#914235}
#result.ready{background:#e9ae37}'''
ROUTES={'/':('text/html',HTML),'/shop.css':('text/css',CSS),'/price':('text/plain',b'59.99')}
SIZE=(320,180)

class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version='HTTP/1.1'
    def log_message(self,*args):pass
    def do_GET(self):
        if self.path not in ROUTES:self.send_error(404);return
        content,body=ROUTES[self.path]
        self.server.seen.append((self.path,self.client_address[1]))
        self.send_response(200)
        self.send_header('Content-Type',content)
        self.send_header('Content-Length',str(len(body)))
        self.end_headers();self.wfile.write(body)

class Server(http.server.ThreadingHTTPServer):
    daemon_threads=True
    def finish_request(self,request,address):
        # A second accept is independent of the first connection's handshake.
        time.sleep(0.12)
        try:
            with self.tls.wrap_socket(request,server_side=True) as stream:
                super().finish_request(stream,address)
        except (OSError,ssl.SSLError):pass

def mouse(kind,ms):
    data=bytearray(156)
    struct.pack_into('<4sIIIQQIIiff',data,0,b'AIN1',156,kind,0,ms*1000000,1,0,int(kind==0),0,72,47)
    return data

def run(args,folder):
    certificate_pair(folder)
    server=Server(('127.0.0.1',0),Handler)
    server.seen=[];server.tls=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    server.tls.load_cert_chain(folder/'server.pem',folder/'server.key')
    thread=threading.Thread(target=server.serve_forever,daemon=True);thread.start()
    raw=folder/'frame.argb';events=folder/'click.ainp'
    events.write_bytes(mouse(1,800)+mouse(0,900)+mouse(2,970))
    try:
        cmd=[args.binary,'--app',args.app,'--entry',f'https://127.0.0.1:{server.server_port}/',
             '--backend',args.backend,'--budget-mib','unlimited','--viewport','320x180','--deny-remote-local',
             '--ca',str(folder/'ca.pem'),'--trace-navigation','--timed-replay',str(events),
             '--run-ms','2200','--dump',str(raw)]
        if not args.window:cmd.append('--headless')
        proc=subprocess.run(cmd,capture_output=True,text=True,errors='replace',timeout=25)
    finally:
        server.shutdown();server.server_close();thread.join()
    if not raw.is_file():raise AssertionError((proc.stdout,proc.stderr))
    pixels=raw.read_bytes()
    scale=next(n for n in (1,2,3,4) if len(pixels)==4*SIZE[0]*SIZE[1]*n*n)
    def sample(x,y):
        start=4*(y*SIZE[0]*scale*scale+x*scale);b,g,r,_=pixels[start:start+4];return [r,g,b]
    ports=list(dict.fromkeys(port for _,port in server.seen))
    rows=[[path,ports.index(port)+1] for path,port in server.seen]
    result={'routesAndConnections':rows,'scale':scale,'stylesheetSwatch':sample(60,120),
            'actionSwatch':sample(170,120),'titleReached':'title=Price 59.99' in proc.stderr,
            'host':proc.stdout.strip()}
    if args.dump:Path(args.dump).write_bytes(pixels)
    print(json.dumps(result),flush=True)
    assert [p for p,_ in rows]==list(ROUTES) and result['titleReached'], result
    assert result['stylesheetSwatch']==[35,105,79] and result['actionSwatch']==[233,174,55], result
    assert proc.returncode==0 and 'status=ok ' in proc.stdout,result
    if not args.baseline:assert len(ports)==1,result

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('binary');p.add_argument('app');p.add_argument('backend',choices=('roman','cairo','thorvg'))
    p.add_argument('--window',action='store_true');p.add_argument('--baseline',action='store_true')
    p.add_argument('--dump')
    with tempfile.TemporaryDirectory() as folder:run(p.parse_args(),Path(folder))
