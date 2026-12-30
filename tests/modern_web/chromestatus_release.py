# Aster | ChromeStatus release page and native structured clone | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Replay a recorded release document with its original first-party modules and styles."""
import argparse
import gzip
import hashlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile
import threading
from urllib.parse import urlsplit

from govuk_task import packet

ROOT = Path(__file__).resolve().parents[2]
ENTRY = '/release-notes/155'
ASSETS = {
    ENTRY: ('release.html', 'text/html'),
    '/static/dist/components.js': ('components.js', 'text/javascript'),
    '/static/dist/cs-client.js': ('cs-client.js', 'text/javascript'),
    '/static/dist/SummarySuggestion-BnXJhYTm.js': ('SummarySuggestion-BnXJhYTm.js', 'text/javascript'),
    '/static/dist/shared.js': ('shared.js', 'text/javascript'),
    '/static/dist/styles.css': ('styles.css', 'text/css'),
    '/static/css/main.css': ('main.css', 'text/css'),
    '/static/img/chrome_logo.svg': ('chrome_logo.svg', 'image/svg+xml'),
    '/static/img/crstatus_192.png': ('crstatus_192.png', 'image/png'),
    '/static/img/crstatus_128.png': ('crstatus_128.png', 'image/png'),
    '/static/shoelace/assets/material-icons/menu_20px.svg': ('menu_20px.svg', 'image/svg+xml'),
    '/static/shoelace/assets/icons/info-circle.svg': ('info-circle.svg', 'image/svg+xml'),
    '/api/v0/currentuser/permissions': ('permissions.body', 'application/json'),
    '/static/img/ring.svg': ('ring.svg', 'image/svg+xml'),
}
OBSERVE = b"""<script>
setTimeout(()=>{
 const header=document.querySelector('chromedash-header'), article=document.querySelector('h1');
 const toolbar=header?.shadowRoot?.querySelector('h1');
 const sample=e=>e?{text:e.textContent.trim(),x:e.getBoundingClientRect().x,y:e.getBoundingClientRect().y}:null;
 const result={registered:!!customElements.get('chromedash-header'),toolbar:sample(toolbar),article:sample(article),
    section:sample(document.querySelector('h2')),clone:typeof structuredClone,locale:typeof Intl.Locale};
 globalThis.__wptResults=result;globalThis.__wptFinished=true;
 console.log('ASTER_RELEASE_SCENE='+JSON.stringify(result));
},2200);
</script>"""

# All three engines receive pointer input from the host. The page only
# observes the original component and records its state after each click.
MENU_OBSERVE = b"""<script>
globalThis.__inputReady=true;
const states=[], motions=[];
function menuState() {
 const el=document.querySelector('chromedash-drawer')?.shadowRoot?.querySelector('sl-drawer');
 const control=document.querySelector('chromedash-header')?.shadowRoot?.querySelector('[data-testid=menu]');
 const icon=control?.shadowRoot?.querySelector('sl-icon')?.shadowRoot?.querySelector('svg[part~=svg] path');
 const panel=el?.shadowRoot?.querySelector('[part~=panel]');
 const rect=panel?.getBoundingClientRect();
 const link=el?.querySelector('a[href="/roadmap"]');
 const heading=el?.shadowRoot?.querySelector('[part~=header]');
 const links=el?.open && rect?.width ? Array.from(el.querySelectorAll('a[href]')).slice(0,5).map(a=>{
   const r=a.getBoundingClientRect(), style=getComputedStyle(a);
   return {text:a.textContent.trim(),y:r.y,height:r.height,font:style.fontSize,family:style.fontFamily,
       lineHeight:style.lineHeight,paddingTop:style.paddingTop,paddingBottom:style.paddingBottom};
 }):[];
 return {open:el?.open??null,icon:!!icon,links,panel:rect?[rect.x,rect.y,rect.width,rect.height]:null,
     headerDisplay:heading?getComputedStyle(heading).display:null,
     roadmapY:rect?.width && link?link.getBoundingClientRect().y:null,
     roadmap:!!(link && link.getBoundingClientRect().width>0 && link.textContent.trim()==='Roadmap')};
}
let clicks=0;
document.addEventListener('drawer-clicked',()=>++clicks);
for(const type of ['sl-show','sl-hide']){
 document.addEventListener(type,event=>{
   if(!event.composedPath().some(n=>n?.localName==='sl-drawer'))return;
   const run={type,samples:[]};motions.push(run);
   const since=performance.now();
   function capture(){
     const el=document.querySelector('chromedash-drawer')?.shadowRoot?.querySelector('sl-drawer');
     const panel=el?.shadowRoot?.querySelector('[part~=panel]');
     const rect=panel?.getBoundingClientRect(), ms=performance.now()-since;
     if(panel)run.samples.push([Math.round(ms),rect.x,rect.width,Number(getComputedStyle(panel).opacity)]);
     if(ms<420)requestAnimationFrame(capture);
   }
   requestAnimationFrame(capture);
 });
}
for(const ms of [1600,3200,4900])setTimeout(()=>states.push(menuState()),ms);
</script>"""

def menu_actions(engine, count, path):
    times = [2200, 3850][:count]
    if engine == 'aster':
        data = packet(1, 0, 0, 0)
        for ms in times:
            data += packet(0, 42, 26, ms) + packet(2, 42, 26, ms+80)
        path.write_bytes(data)
        return
    actions = []
    for ms in times:
        if engine == 'webkit':
            actions.extend([['at',ms],['down',42,26],['up',42,26]])
        else:
            actions.append({'at':ms})
            for kind,buttons in [('mousePressed',1),('mouseReleased',0)]:
                actions.append({'method':'Input.dispatchMouseEvent','params':{
                    'type':kind,'x':42,'y':26,'clickCount':1,'button':'left','buttons':buttons}})
    path.write_text(json.dumps(actions))

def read_response(path):
    data=path.read_bytes()
    return gzip.decompress(data) if data.startswith(b'\x1f\x8b') else data

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('binary','assets','output'):parser.add_argument(name,type=Path)
    parser.add_argument('--app',type=Path)
    parser.add_argument('--backend',choices=('roman','cairo','thorvg'),default='cairo')
    parser.add_argument('--engine',choices=('aster','blink','webkit'),default='aster')
    parser.add_argument('--without-intl-locale',action='store_true',help='Reference-only control for the missing menu icon')
    parser.add_argument('--menu-clicks',type=int,choices=(0,1,2),help='Measure the drawer after real button clicks')
    args=parser.parse_args()
    if args.without_intl_locale and args.engine=='aster':parser.error('Use this control with a reference engine')
    if args.engine=='aster' and not args.app:parser.error('Aster requires --app')
    args.output.mkdir(parents=True,exist_ok=True)
    assets={url:read_response(args.assets/file) for url,(file,_) in ASSETS.items()}
    hashes={url:hashlib.sha256(data).hexdigest() for url,data in assets.items()}
    # Isolate third-party login, analytics and preconnects. First-party script
    # bytes, DOM, CSS and the module dependency graph are shared by every run.
    html=assets[ENTRY]
    for host in (b'accounts.google.com',b'www.googletagmanager.com',b'www.google-analytics.com',
                 b'fonts.googleapis.com',b'fonts.gstatic.com'):
        html=html.replace(b'https://'+host,b'/_external/'+host)
    if args.without_intl_locale:
        html=html.replace(b'<head>',b'<head><script>delete Intl.Locale</script>',1)
        if b'delete Intl.Locale' not in html:raise ValueError('missing head boundary')
    observe=OBSERVE
    if args.menu_clicks is not None:
        observe=MENU_OBSERVE+OBSERVE.replace(b'globalThis.__wptResults=result;',
            b'result.menu={states,clicks,motions};globalThis.__wptResults=result;').replace(b'},2200)',b'},5200)')
    assets[ENTRY]=html.replace(b'</body>',observe+b'</body>')
    if observe not in assets[ENTRY]:raise ValueError('missing body boundary')
    unrecorded=set()
    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):
            path=urlsplit(self.path).path
            if path.startswith('/_external/'):
                self.send_response(204);self.end_headers();return
            if path not in assets:
                unrecorded.add(path)
                self.send_error(404);return
            data=assets[path]
            self.send_response(200);self.send_header('Content-Type',ASSETS[path][1])
            self.send_header('Content-Length',str(len(data)));self.end_headers();self.wfile.write(data)
        def log_message(self,*args):pass
    env={**os.environ,'ASTER_REFERENCE_VIEWPORT':'1366x768','ASTER_REFERENCE_PNG':str((args.output/'screen.png').resolve())}
    with tempfile.TemporaryDirectory() as temp, ThreadingHTTPServer(('127.0.0.1',0),Handler) as server:
        url=f'http://127.0.0.1:{server.server_port}'+ENTRY
        thread=threading.Thread(target=server.serve_forever,daemon=True);thread.start()
        exe=str(args.binary.resolve())
        if args.engine=='aster':
            cmd=[exe,'--meditation','--app',args.app.resolve(),'--entry',url,'--budget-mib','unlimited',
                 '--backend',args.backend,'--viewport','1366x768','--cache-dir',temp,'--run-ms','4000',
                 '--trace-navigation','--trace-boxes','h1,h2','--dump',args.output/'screen.argb']
        elif args.engine=='blink':cmd=['node',ROOT/'tools/chromium_reference.mjs',exe,url]
        else:cmd=[exe,url,'--window','--background']
        if args.menu_clicks is not None:
            path=Path(temp)/'input'
            menu_actions(args.engine,args.menu_clicks,path)
            if args.engine=='aster':
                cmd[cmd.index('--run-ms')+1]='6000'
                cmd.extend(['--timed-replay',path])
            elif args.engine=='blink':cmd.append(path)
            else:cmd=[exe,url,'--actions',path,'--background']
        try:proc=subprocess.run(cmd,capture_output=True,text=True,env=env,timeout=40)
        finally:server.shutdown();thread.join()
    log=proc.stdout+proc.stderr
    (args.output/'run.log').write_text(log)
    if args.engine=='aster':
        match=re.search(r'ASTER_RELEASE_SCENE=([^\n]+)',log)
        scene=json.loads(match[1]) if match else {}
    else:
        output=json.loads(proc.stdout) if proc.stdout.strip() else {}
        scene=output.get('results',output)
    passed=bool(scene.get('registered') and (scene.get('toolbar') or {}).get('text')=='Chrome Platform Status'
                and (scene.get('article') or {}).get('text')=='Chrome 155 Release Notes'
                and (scene.get('section') or {}).get('text')=='Capabilities (Fugu)')
    if args.menu_clicks is not None:
        menu=scene.get('menu',{})
        states=menu.get('states',[])
        interaction_passed=bool(len(states)==3 and menu.get('clicks')==args.menu_clicks
                    and all(state['icon'] and isinstance(state['open'],bool) for state in states)
                    and all(state['open']==(states[0]['open'] ^ (min(i,args.menu_clicks)%2))
                            for i,state in enumerate(states))
                    and all(state['roadmap']==state['open'] for state in states)
                    and all(not state['open'] or (state['headerDisplay']=='none' and
                            isinstance(state['roadmapY'],(int,float)) and abs(state['roadmapY']-75.390625)<0.5)
                            for state in states)
                    and all(bool(state['panel'] and state['panel'][2]>0 and state['panel'][3]>0)
                            == state['open'] for state in states))
    result={'engine':args.engine,'without_intl_locale':args.without_intl_locale,'backend':args.backend if args.engine=='aster' else None,'process_exit':proc.returncode,
            'scene':scene,'component_and_body':passed,'inputs':hashes,'unrecorded_paths':sorted(unrecorded)}
    if args.menu_clicks is not None:
        result.update(expected_clicks=args.menu_clicks, visible_menu_task=interaction_passed)
        passed=passed and interaction_passed
    (args.output/'result.json').write_text(json.dumps(result,indent=2)+'\n')
    print(json.dumps(scene))
    return int(not passed or proc.returncode!=0)
if __name__=='__main__':raise SystemExit(main())
