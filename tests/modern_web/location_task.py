# Aster | Document navigation in a rendered storefront | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Drive the same nine visible states with real window inputs on all three engines."""
import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import subprocess
import tempfile
import threading
from urllib.parse import unquote

from PIL import Image, ImageChops
from govuk_task import packet
from history_task import snapshots

CAT='/catalog/index.html?seed=1'
ITEM='/store/item.html?color=blue'
DETAIL='/store/detail.html?color=green'
FRAGMENT='#%E7%AB%A0%E8%8A%82'
# Each action runs from the previous state. Back twice then forward twice
# distinguishes same-document entries from the replaced product and the reload.
STATES=[
    ('catalog',None,CAT+'#intro',0,0,'#b3cde0'),
    ('chapter',0,CAT+FRAGMENT,1,900,'#ffc980'),
    ('item',1,ITEM+'#card',2,0,'#5887ad'),
    ('detail',0,DETAIL+'#badge',2,0,'#56a383'),
    ('reload',0,DETAIL+'#badge',2,0,'#56a383'),
    ('back-chapter',2,CAT+FRAGMENT,2,900,'#ffc980'),
    ('back-catalog',2,CAT+'#intro',2,0,'#b3cde0'),
    ('forward-chapter',3,CAT+FRAGMENT,2,900,'#ffc980'),
    ('forward-detail',3,DETAIL+'#badge',2,0,'#56a383'),
]

TEMPLATE="""<!doctype html><meta charset=utf-8>BASE<title>TITLE</title><style>
body { margin:0; font:20px sans-serif; }
header,section { box-sizing:border-box; height:900px; padding:90px 24px; }
header { background:COLOR; } section { background:#ffc980; height:1400px; }
nav { position:fixed; top:4px; left:0; z-index:2; height:44px; width:600px; }
button { position:absolute; top:0; width:92px; height:40px; }
</style>
<nav><button style="left:0" id=one>ONE</button><button style="left:100px" id=two>Open item</button>
<button style="left:200px" id=back>Back</button><button style="left:300px" id=next>Forward</button>
<button style="left:400px" id=probe>Inspect</button></nav>
<header id="TARGET"><h1>TITLE</h1></header><section id="章节"><h2>Catalog details</h2></section>
<script>
const button=id=>document.getElementById(id);
button('one').onclick=()=>{ACTION};
button('two').onclick=()=>location.assign('item.html?color=blue#card');
button('back').onclick=()=>history.back(); button('next').onclick=()=>history.forward();
button('probe').onclick=()=>{
  let invalid=false;try{location.protocol='?';}catch(err){invalid=err.name==='SyntaxError';}
  const getter=Object.getOwnPropertyDescriptor(document,'location').get;
  const state={url:location.href.slice(location.origin.length),base:document.baseURI.slice(location.origin.length),
    length:history.length,y:scrollY,address:document.URL===location.href && document.documentURI===location.href
        && location===document.location && getter.call(document,1)===location
        && location.origin===location.protocol+'//'+location.host && location.host===location.hostname+':'+location.port
        && location.href===location.origin+location.pathname+location.search+location.hash,
    invalid};
  fetch('/sample?'+encodeURIComponent(JSON.stringify(state)));
};
globalThis.__inputReady=true;globalThis.__wptFinished=true;globalThis.__wptResults=[];
</script>"""


def page(title, color, target, action, label, base=''):
    return (TEMPLATE.replace('TITLE',title).replace('COLOR',color).replace('TARGET',target)
            .replace('ACTION',action).replace('ONE',label).replace('BASE',base)).encode()


PAGES={
    CAT:page('Catalog','#b3cde0','intro',"location.hash='章节'",'Chapter','<base href="/store/">'),
    ITEM:page('Blue item','#5887ad','card',"document.location.replace('detail.html?color=green#badge')",'Replace'),
    DETAIL:page('Green detail','#56a383','badge','location.reload()','Reload'),
}


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        code, redirect, body = 200, None, b''
        if self.path=='/alias':
            code,redirect=302,'/via#intro'
        elif self.path=='/via':
            code,redirect=302,CAT
        elif self.path.startswith('/sample?'):
            self.server.states.append(json.loads(unquote(self.path.split('?',1)[1])))
            code=204
        elif self.path in PAGES:
            self.server.documents.append(self.path)
            body=PAGES[self.path]
        else:
            code=404
        self.send_response(code)
        if redirect: self.send_header('Location',redirect)
        self.send_header('Content-Type','text/html; charset=UTF-8')
        self.send_header('Content-Length',str(len(body)))
        self.end_headers()
        if body:self.wfile.write(body)

    def log_message(self,*args):
        pass


def run(args, server):
    url='http://127.0.0.1:'+str(server.server_port)+'/alias#discarded'
    output=args.output.resolve()
    output.mkdir(parents=True,exist_ok=True)
    native=args.engine in ('roman','cairo','thorvg')
    blink=args.engine=='blink'
    stream=bytearray(packet(1,442,24,0))
    boundaries,actions={},[]
    def click(at,index):
        x=index*100+42
        for t,kind in ((at,'down'),(at+55,'up')):
            stream.extend(packet(0 if kind=='down' else 2,x,24,t))
            actions.append({'at':t} if blink else ['at',t])
            actions.append(dict(method='Input.dispatchMouseEvent',params=dict(
                type='mousePressed' if kind=='down' else 'mouseReleased',x=x,y=24,
                button='left',buttons=int(kind=='down'),clickCount=1)) if blink else [kind,x,24])
    for i,(name,action,*_) in enumerate(STATES):
        at=400+i*900
        if action is not None:click(at,action)
        click(at+410,4)
        boundaries[len(stream)//156]=name
        actions.extend([{'at':at+650},{'snapshot':name}] if blink else [['at',at+650],['snapshot',name]])
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp)
        env=dict(os.environ,ASTER_REFERENCE_VIEWPORT='1366x768',ASTER_REFERENCE_FRAMES=str(output))
        if native:
            replay,trace=root/'actions.ainp',root/'frames'
            replay.write_bytes(stream)
            cmd=[args.binary,'--app',args.fonts,'--entry',url,'--backend',args.engine,'--budget-mib','unlimited',
                 '--viewport','1366x768','--timed-replay',replay,'--frame-trace',trace,
                 '--trace-navigation','--run-ms','8500']
        else:
            driver=root/'actions.json'
            driver.write_text(json.dumps(actions))
            cmd=(['node',Path(__file__).resolve().parents[2]/'tools/chromium_reference.mjs',args.binary,url,driver]
                 if blink else [args.binary,url,'--actions',driver])
        result=subprocess.run(cmd,env=env,capture_output=True,text=True,timeout=45)
        (output/'host.log').write_text(result.stdout+result.stderr)
        if native and trace.exists():snapshots(trace,boundaries,output)
    observations=server.states
    rows=[]
    headings={}
    for i,(name,_,expected,delta,scroll,color) in enumerate(STATES):
        shot=output/(name+'.png')
        pixel=None
        solid_panel=False
        heading_visible=False
        heading_restored=False
        if shot.exists():
            with Image.open(shot) as image:
                frame=image.convert('RGB').resize((1366,768))
                region=frame.crop((400,320,1000,540))
                rgb=region.getpixel((0,0))
                pixel='#%02x%02x%02x'%rgb
                solid_panel=region.getcolors(1)==[(region.width*region.height,rgb)]
                heading=frame.crop((12,62,390,215))
                heading_visible=sum(max(p)<96 for p in heading.getdata())>100
                if expected not in headings:headings[expected]=heading
                heading_restored=ImageChops.difference(heading,headings[expected]).getbbox() is None
        state=observations[i] if i<len(observations) else {}
        base='/store/' if expected.startswith('/catalog/') else expected
        semantic=bool(observations and state==dict(url=expected,base=base,length=observations[0]['length']+delta,
                                                    y=scroll,address=True,invalid=True))
        rows.append(dict(name=name,pixel=pixel,solid_panel=solid_panel,heading_visible=heading_visible,
                         heading_restored=heading_restored,state=state,
                         passed=semantic and pixel==color and solid_panel and heading_visible and heading_restored))
    passed=(len(observations)==len(rows) and result.returncode==0 and all(r['passed'] for r in rows)
            and server.documents.count(DETAIL)>=2)
    record=dict(engine=args.engine,states=rows,documents=server.documents,exit=result.returncode,passed=passed)
    (output/'result.json').write_text(json.dumps(record,indent=2)+'\n')
    print(json.dumps(record))
    return 0 if passed else 1


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('engine',choices=('roman','cairo','thorvg','blink','webkit'))
    for arg in ('binary','fonts','output'):p.add_argument(arg,type=Path)
    args=p.parse_args()
    with ThreadingHTTPServer(('127.0.0.1',0),Handler) as server:
        server.states=[];server.documents=[]
        thread=threading.Thread(target=server.serve_forever,daemon=True);thread.start()
        try:code=run(args,server)
        finally:server.shutdown();thread.join()
    raise SystemExit(code)
