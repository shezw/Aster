# Aster | CSS font loading and visible glyphs | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Verify promise cycles, real response boundaries, final layout and presented pixels."""
import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import math
import os
from pathlib import Path
import subprocess
import tempfile
import threading

ROOT=Path(__file__).resolve().parents[2]
VIEWPORT=(400,320)

def audit_pixels(path,output,registration=False):
    from PIL import Image, ImageChops
    if path.suffix=='.argb':
        data=path.read_bytes()
        scale=math.sqrt(len(data)/(4*VIEWPORT[0]*VIEWPORT[1]))
        physical=tuple(round(x*scale) for x in VIEWPORT)
        frame=Image.frombytes('RGBA',physical,data,'raw','BGRA').convert('RGB')
    else:
        frame=Image.open(path).convert('RGB')
    physical=frame.size
    frame=frame.resize(VIEWPORT,Image.Resampling.BOX)
    frame.save(output/'glyphs.png')
    def row(top):return frame.crop((16,top,260,top+64))
    def changed(a,b):return sum(p!=(0,0,0) for p in ImageChops.difference(a,b).getdata())
    observed,expected,fallback=(row(y) for y in (8,88,168))
    extra={}
    if registration:
        a,b=(frame.crop((x,248,x+160,312)) for x in (16,196))
        extra={'canvas_difference':changed(a,b),'canvas_ink':sum(max(p)<128 for p in a.getdata())}
    return {**extra,'physical':physical,'reference_difference':changed(observed,expected),
            'fallback_difference':changed(observed,fallback),'ink':sum(max(p)<128 for p in observed.getdata())}

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('engine',choices=('document','roman','cairo','thorvg','blink','webkit'))
    for arg in ('binary','resources','output'):parser.add_argument(arg,type=Path)
    parser.add_argument('--layout-first',action='store_true',help='Measure the mutated element before reading ready')
    parser.add_argument('--no-optical-sizing',action='store_true',help='Use the default optical size of a variable font')
    parser.add_argument('--registration',action='store_true',help='Exercise FontFace and FontFaceSet with DOM and Canvas')
    fonts=parser.add_mutually_exclusive_group()
    fonts.add_argument('--woff2',choices=('ttf','otf'),help='Compare a bundled WOFF2 face to its uncompressed original')
    fonts.add_argument('--compare-fonts',nargs=2,type=Path,metavar=('WOFF2','ORIGINAL'),
                       help='Use a site font and the same face in uncompressed TTF/OTF form')
    args=parser.parse_args();args.output.mkdir(parents=True,exist_ok=True)
    url_paths=[];release=threading.Event();broken=threading.Event()
    requested={name:threading.Event() for name in ('delayed','broken')}
    if args.registration:args.woff2='ttf'
    assets=ROOT/'tests/assets/icon-fonts'
    original=assets/('AsterIcons.'+(args.woff2 or 'ttf'))
    selected=assets/('AsterIcons-'+args.woff2+'.woff2') if args.woff2 else original
    if args.compare_fonts:
        selected,original=args.compare_fonts
        if selected.suffix!='.woff2' or original.suffix not in ('.ttf','.otf'):
            parser.error('--compare-fonts expects WOFF2 followed by TTF or OTF')
    font=original.read_bytes()
    delayed_font=selected.read_bytes()
    delayed_path='/delayed'+selected.suffix
    reference_path='/reference'+original.suffix
    html=Path(__file__).with_suffix('.html').read_bytes()
    if args.registration:html=Path(__file__).with_name('font_registration.html').read_bytes()
    if args.no_optical_sizing:
        html=html.replace(b'</style>',b'.sample{font-optical-sizing:none}</style>')
    if selected.suffix=='.woff2':
        html=html.replace(b"/reference.ttf",reference_path.encode()).replace(
            b"url('/delayed.ttf')",b"url('/delayed.woff2') format('woff2')")
    class Handler(BaseHTTPRequestHandler):
        def log_message(self,*args):pass
        def do_GET(self):
            path=self.path;url_paths.append(path)
            if path in ('/','/?layout-first'):body=html;mime='text/html;charset=utf-8'
            elif path in ('/seen-delayed','/seen-broken'):
                if not requested[path[6:]].wait(12):
                    self.send_error(504);return
                body=b'seen';mime='text/plain'
            elif path in ('/release','/release-broken'):
                (release if path=='/release' else broken).set();body=b'ok';mime='text/plain'
            elif path in (delayed_path,reference_path,'/broken.ttf','/invalid-first.ttf','/unused.ttf','/binary.ttf'):
                gate=release if path==delayed_path else broken if path=='/broken.ttf' else None
                if gate:
                    requested['delayed' if path==delayed_path else 'broken'].set()
                    if not gate.wait(12):
                        self.send_error(504);return
                if path=='/broken.ttf':body=delayed_font[:24]
                elif path=='/invalid-first.ttf':body=b'corrupt font'
                else:body=delayed_font if path==delayed_path else font
                mime='font/'+path.rsplit('.',1)[1]
            else:self.send_error(404);return
            self.send_response(200);self.send_header('Content-Type',mime)
            self.send_header('Content-Length',str(len(body)));self.end_headers()
            try:self.wfile.write(body)
            except (ConnectionResetError,BrokenPipeError):pass
    with ThreadingHTTPServer(('127.0.0.1',0),Handler) as server,tempfile.TemporaryDirectory() as tmp:
        thread=threading.Thread(target=server.serve_forever,daemon=True);thread.start()
        url=f'http://127.0.0.1:{server.server_port}/'+('?layout-first' if args.layout_first else '')
        env=dict(os.environ);binary=str(args.binary.resolve());resources=str(args.resources.resolve())
        raw=Path(tmp)/'frame.argb'
        if args.engine in ('roman','cairo','thorvg','document'):
            command=[binary,'--app',resources,'--entry',url,'--run-ms','2500']
            if args.engine=='document':command+=['--stack-limit','4194304']
            else:command+=['--backend',args.engine,'--budget-mib','unlimited','--viewport','400x320','--dump',str(raw)]
        else:
            raw=Path(tmp)/'reference.png'
            env.update(ASTER_REFERENCE_PNG=str(raw),ASTER_REFERENCE_VIEWPORT='400x320')
            command=([binary,url,'--window'] if args.engine=='webkit' else ['node',str(ROOT/'tools/chromium_reference.mjs'),binary,url])
        try:proc=subprocess.run(command,capture_output=True,text=True,timeout=40,env=env)
        finally:release.set();broken.set();server.shutdown();thread.join()
        log=proc.stdout+'\n'+proc.stderr
        (args.output/'run.log').write_text(log)
        result={}
        if args.engine=='document':
            records=[json.loads(line) for line in proc.stdout.splitlines()]
            messages=[r['message'] for r in records if r['kind']=='console']
        elif args.engine in ('roman','cairo','thorvg'):messages=proc.stderr.splitlines()
        else:
            messages=[]
            if proc.stdout.strip():result=json.loads(proc.stdout)['results']
        for line in messages:
            if line.startswith('ASTER_FONT_READY='):result=json.loads(line.split('=',1)[1])
        result.update(engine=args.engine,exit=proc.returncode,requests=url_paths)
        if raw.exists():result['pixels']=audit_pixels(raw,args.output,args.registration)
        checks=result.get('checks',{})
        requests_ok=all(url_paths.count(path)==1 for path in (reference_path,'/invalid-first.ttf',delayed_path,'/broken.ttf')) and '/unused.ttf' not in url_paths
        valid=proc.returncode==0 and len(checks)==(19 if args.registration else 12) and all(checks.values()) and requests_ok and 'error' not in result
        if args.engine!='document':
            pixels=result.get('pixels',{})
            valid=valid and pixels.get('reference_difference')==0 and pixels.get('fallback_difference',0)>100 and pixels.get('ink',0)>100
            if args.registration:valid=valid and pixels.get('canvas_difference')==0 and pixels.get('canvas_ink',0)>100
        result['passed']=valid
        (args.output/'result.json').write_text(json.dumps(result,indent=2)+'\n')
        print(json.dumps(result));return int(not valid)

if __name__=='__main__':raise SystemExit(main())
