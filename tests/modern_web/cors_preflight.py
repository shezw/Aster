# Aster | Two-origin preflight, cache and stock UI regression | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
from collections import Counter
from contextlib import ExitStack
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from math import isqrt
from pathlib import Path
import re
import subprocess
import threading
import time


class Site(BaseHTTPRequestHandler):
    def serve(self):
        if self.server.page:
            if self.path != '/':
                self.send_error(404)
                return
            page = Path(__file__).with_suffix('.html').read_text().replace('REMOTE_ORIGIN', self.server.other)
            self.reply(200, [('Content-Type','text/html')], page.encode())
            return
        h, path, method = self.headers, self.path, self.command
        probe = method == 'OPTIONS' and 'Access-Control-Request-Method' in h
        kind = 'preflight' if probe else method
        self.server.events.append(dict(path=path,kind=kind,origin=h.get('Origin'),requested=h.get('Access-Control-Request-Method'),
            names=h.get('Access-Control-Request-Headers'),cookie=h.get('Cookie'),authorization=h.get('Authorization'),
            platform=h.get('X-Client-Platform')))
        origin = self.server.other
        status, body = 200, b'stock:12'
        auth = [('Access-Control-Allow-Origin',origin),('Access-Control-Allow-Credentials','true')]
        if probe:
            status, body = 204, b''
            methods = h['Access-Control-Request-Method']
            names = h.get('Access-Control-Request-Headers','')
            if path == '/wildcard' or path == '/auth':
                names = methods = '*'
            if path == '/refused-header':
                names = 'x-zone'
            if path == '/malformed':
                names += ', invalid token'
            if path == '/wrong-method':
                methods = methods.upper()
            if path == '/refused-origin':
                auth = [('Access-Control-Allow-Origin','https://elsewhere.invalid')]
            if path == '/duplicate-origin':
                auth += [('Access-Control-Allow-Origin',origin)]
            if path == '/bad-status':
                status = 403
            if path == '/redirect':
                status = 302
                auth.append(('Location','/never'))
            if path == '/cancel':
                time.sleep(.2)
            auth.extend([('Access-Control-Allow-Methods',methods),('Access-Control-Allow-Headers',names),
                         ('Access-Control-Max-Age','0' if path == '/fresh' else '600'),
                         ('Set-Cookie','preflight=wrong; Path=/')])
        elif path == '/actual-refuses':
            auth = []
        elif path == '/custom':
            body = method.encode()
        elif path == '/explicit':
            body = ('method:'+method).encode()
        elif path in ('/update','/recovered'):
            payload = self.rfile.read(int(h.get('Content-Length','0')))
            body = payload.hex().encode() if path == '/update' else payload
        self.reply(status,auth,body)

    do_GET = do_POST = do_PUT = do_OPTIONS = do_sToCk = serve

    def reply(self,status,headers,body):
        self.send_response(status)
        for k,v in headers:
            self.send_header(k,v)
        self.send_header('Content-Length',str(len(body)))
        self.end_headers()
        try:
            self.wfile.write(body)
        except (BrokenPipeError,ConnectionResetError):
            pass

    def log_message(self,*_):
        pass


def check_wire(events,origin):
    counts = Counter((e['path'],e['kind']) for e in events)
    expected = {}
    def expect(path,*kinds):
        for kind,n in Counter(kinds).items():
            expected[path,kind]=n
    expect('/simple','GET')
    expect('/range-forward','GET')
    expect('/range-reversed','preflight','GET')
    expect('/stock','preflight','GET','GET')
    expect('/update','preflight','PUT')
    expect('/custom','preflight','sToCk')
    expect('/explicit','preflight','OPTIONS')
    for name in ('refused-origin','refused-header','malformed','bad-status','redirect','duplicate-origin','auth','wrong-method'):
        expect('/'+name,'preflight')
    expect('/actual-refuses','preflight','GET')
    expect('/wildcard','preflight','GET','preflight')
    expect('/fresh','preflight','GET','preflight','GET')
    expect('/credential-change','preflight','GET','preflight','GET')
    expect('/recovered','preflight','POST')
    expect('/cancel','preflight')
    options = [e for e in events if e['kind']=='preflight']
    stock = [e for e in events if e['path']=='/stock']
    return dict(counts=counts==expected,origin=all(e['origin']==origin for e in events),
        preflight_anonymous=all(not (e['cookie'] or e['authorization'] or e['platform']) for e in options),
        header_list=bool(stock) and stock[0]['requested']=='GET' and stock[0]['names']=='x-client-platform,x-zone',
        cookie_modes=[e['cookie'] for e in stock if e['kind']=='GET']==['region=north',None])


def main():
    p=argparse.ArgumentParser()
    p.add_argument('engine',choices=('aster','blink','webkit'))
    for name in ('binary','app','output'):
        p.add_argument(name,type=Path)
    p.add_argument('--view',choices=('roman','cairo','thorvg'))
    p.add_argument('--window',action='store_true')
    args=p.parse_args()
    args.output.mkdir(parents=True,exist_ok=True)
    with ExitStack() as stack:
        sites=[stack.enter_context(ThreadingHTTPServer(('127.0.0.1',0),Site)) for _ in range(2)]
        urls=[f'http://127.0.0.1:{s.server_port}' for s in sites]
        for i,server in enumerate(sites):
            server.page=i==0;server.other=urls[1-i];server.events=[]
            t=threading.Thread(target=server.serve_forever,daemon=True);t.start()
            stack.callback(t.join);stack.callback(server.shutdown)
        url=urls[0]+'/'
        if args.engine=='aster':
            cmd=[args.binary,'--app',args.app,'--entry',url,'--run-ms','3200']
            if args.view:
                cmd+=['--backend',args.view,'--trace-navigation','--viewport','216x68','--dump',args.output/'stock.argb']
                if not args.window:
                    cmd+=['--headless']
            else:
                cmd+=['--stack-limit','4194304']
        elif args.engine=='blink':
            cmd=['node',Path(__file__).resolve().parents[2]/'tools/chromium_reference.mjs',args.binary,url]
        else:
            cmd=[args.binary,url,'--window']
        run=subprocess.run(cmd,capture_output=True,text=True,timeout=35)
    log=run.stdout+'\n'+run.stderr
    (args.output/'host.log').write_text(log)
    if args.view:
        found=re.search(r'^CORS_RESULT (\[.*\])$',log,re.M)
        checks=json.loads(found[1]) if found else []
    elif args.engine=='aster':
        entries=[json.loads(s) for s in run.stdout.splitlines()]
        checks=next((json.loads(r['message'][12:]) for r in entries if r['kind']=='console' and r['message'].startswith('CORS_RESULT ')),[])
    else:
        checks=json.loads(run.stdout)['results']
    events=sites[1].events
    wire=check_wire(events,urls[0])
    result=dict(engine=args.engine,checks=checks,wire=wire,events=events,exit=run.returncode)
    if args.view:
        raw=(args.output/'stock.argb').read_bytes()
        scale=isqrt(len(raw)//(216*68*4));offset=(40*216*scale*scale+180*scale)*4
        pixel=raw[offset:offset+4].hex()
        result.update(scale=scale,bgra=pixel,ui=pixel=='596e25ff' and 'title=Stock 12\n' in log and 'exceptions=0' in log)
        if args.window:
            from PIL import Image
            Image.frombytes('RGBA',(216*scale,68*scale),raw,'raw','BGRA').convert('RGB').save(args.output/'stock.png')
    ok=len(checks)==26 and all(c['passed'] for c in checks) and all(wire.values()) and result.get('ui',True) and not run.returncode
    result['passed']=ok
    (args.output/'results.json').write_text(json.dumps(result,indent=2)+'\n')
    print(args.engine,len(checks),[c['name'] for c in checks if not c['passed']],wire, result.get('ui'),flush=True)
    return int(not ok)


if __name__=='__main__':
    raise SystemExit(main())
