# Aster | Visible route transition after out-of-order script downloads | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import json
from math import isqrt
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
import threading
from urllib.parse import urlsplit
from zipfile import ZipFile, ZIP_DEFLATED
from govuk_task import packet


ASSETS = {
    'model.js': """
        check(document.currentScript instanceof HTMLScriptElement,'model element');
        trace.push('model');
    """,
    'view.js': """
        const active=document.currentScript;
        check(trace.join()==='model','dependency order');
        const nested=document.createElement('script');
        nested.text="check(document.currentScript===nested,'nested element');trace.push('nested')";
        document.head.append(nested);
        document.head.append(nested.cloneNode(true),nested);
        check(document.currentScript===active && trace.join()==='model,nested','restore');
        trace.push('view');
        const module=document.createElement('script');
        module.type='module';
        module.text="import {title} from './label.js';check(document.currentScript===null,'module');"+
            "trace.push('module');panel.textContent=title;panel.style.background='#247046';"+
            "document.title=title;console.log('SCRIPT_ROUTE '+trace.join());"+
            "globalThis.__wptResults=trace;globalThis.__wptFinished=true";
        document.head.append(module);
    """,
    'label.js': "export const title='Night Ferry';"
}


class Handler(SimpleHTTPRequestHandler):
    def do_GET(self):
        path = urlsplit(self.path).path
        if path == '/assets/model.js' and not self.server.view_delivered.wait(4):
            self.send_error(504, 'Second request did not arrive')
            return
        super().do_GET()
        if path == '/assets/view.js':
            self.server.view_delivered.set()

    def log_message(self, *_):
        pass


def populate(app):
    shutil.copyfile(Path(__file__).with_suffix('.html'), app/'index.html')
    (app/'assets').mkdir()
    for name, code in ASSETS.items():
        (app/'assets'/name).write_text(code)


def main():
    parser=argparse.ArgumentParser()
    for name in ('binary','fonts','output'):
        parser.add_argument(name,type=Path)
    parser.add_argument('--backend',choices=('roman','cairo','thorvg'),required=True)
    parser.add_argument('--mode',choices=('http','directory','package'),default='http')
    parser.add_argument('--headless',action='store_true')
    args=parser.parse_args()
    args.output.mkdir(parents=True,exist_ok=True)
    with TemporaryDirectory() as tmp:
        root=Path(tmp)
        app=root/'app'
        app.mkdir()
        populate(app)
        for font in [*args.fonts.glob('*.ttf'),*args.fonts.glob('*.otf')]:
            shutil.copyfile(font,app/font.name)
        entry=[]
        package=root/'app.astp'
        if args.mode=='package':
            with ZipFile(package,'w') as archive:
                for path in sorted(app.rglob('*')):
                    if path.is_file():
                        archive.write(path,path.relative_to(app),0 if path.suffix in {'.ttf','.otf'} else ZIP_DEFLATED)
        server=None
        if args.mode=='http':
            server=ThreadingHTTPServer(('127.0.0.1',0),partial(Handler,directory=str(app)))
            server.view_delivered=threading.Event()
            thread=threading.Thread(target=server.serve_forever,daemon=True)
            thread.start()
            entry=['--entry',f'http://127.0.0.1:{server.server_port}/index.html']
        replay=root/'input'
        replay.write_bytes(packet(1,15,13,0)+packet(0,25,15,400)+packet(2,25,15,450)+packet(1,26,16,2150))
        try:
            run=subprocess.run([args.binary,'--app',package if args.mode=='package' else app,*entry,
                '--backend',args.backend,'--budget-mib','8','--viewport','200x95','--trace-navigation',
                *(['--headless'] if args.headless else []),'--timed-replay',replay,'--run-ms','2400','--replay-checkpoints',root],
                capture_output=True,text=True,timeout=25)
        finally:
            if server:
                server.shutdown()
                thread.join()
                server.server_close()
        log=run.stdout+run.stderr
        (args.output/'session.log').write_text(log)
        colors=[]
        for num,name in ((1,'before'),(4,'after')):
            raw=(root/f'{num}.argb').read_bytes()
            scale=isqrt(len(raw)//(200*95*4))
            assert scale and len(raw)==200*95*4*scale*scale
            offset=(65*scale*200*scale+153*scale)*4
            colors.append(tuple(raw[offset:offset+3][::-1]))
            if not args.headless:
                from PIL import Image
                frame=Image.frombytes('RGBA',(200*scale,95*scale),raw,'raw','BGRA')
                frame.convert('RGB').save(args.output/(name+'.png'))
        order='model,nested,view,module'
        result=dict(mode=args.mode,colors=colors,order=order if 'SCRIPT_ROUTE '+order in log else None,
                    passed=(run.returncode==0 and 'title=Night Ferry' in log and 'exceptions=0' in log
                    and 'SCRIPT_ROUTE '+order in log and colors==[(85,85,85),(36,112,70)]))
        (args.output/'result.json').write_text(json.dumps(result,indent=2)+'\n')
        print(json.dumps(result))
        return int(not result['passed'])


if __name__=='__main__':raise SystemExit(main())
