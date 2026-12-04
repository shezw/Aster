# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Stylesheet fetch order, parser coordination and source replacement witnesses."""
import http.server
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import urllib.parse
import zipfile

gates = {name: threading.Event() for name in ('first', 'stale', 'seen')}
server_trace=[]
view_mode=len(sys.argv)>2 and sys.argv[2]=='--view'
view_flags=()

def ordered_page(base):
    return '''<!doctype html><head><script>
var order=[],beat=false,base=BASE,windowSeen=false,dynamicSeen=false,windowColor;
function check(v,m){if(!v){globalThis.__wptResults=[{name:m,passed:false}];globalThis.__wptFinished=true;throw Error(m)}}
function done(){if(!windowSeen || !dynamicSeen)return;
 check(getComputedStyle(document.getElementById('target')).color==='rgb(0, 128, 0)','dynamic stylesheet not applied '+order);
 check(windowColor==='rgb(0, 128, 0)' && order.indexOf('dynamic')<order.indexOf('window'),'window load did not wait for dynamic stylesheet');
 check(order.indexOf('second')<order.indexOf('inline') && order.indexOf('inline')<order.indexOf('DCL') &&
       order.indexOf('DCL')<order.indexOf('dynamic') && order.indexOf('first')<order.indexOf('window'),'stylesheet partial order '+order);
 if(LAYOUT)check(document.getElementById('target').getBoundingClientRect().width===200,'dynamic CSS did not invalidate layout');
 globalThis.__wptResults=[{name:'stylesheet order and parser progress',passed:true,order:order.slice(),windowColor}];globalThis.__wptFinished=true;
 console.log('CSS_ORDER_PASS');}
document.addEventListener('load',e=>{if(e.target.tagName==='LINK'){
 order.push(e.target.id);if(e.target.id==='second')fetch(base+'release-first');if(e.target.id==='dynamic'){dynamicSeen=true;done();}}},true);
setTimeout(()=>{beat=true},0);
document.addEventListener('DOMContentLoaded',()=>{
 check(order.indexOf('second')>=0 && order.indexOf('inline')>=0,'blocking order '+order);order.push('DCL');
 var n=document.createElement('link');n.id='dynamic';n.setAttribute('rel','stylesheet');n.setAttribute('href',base+'dynamic.css');document.head.appendChild(n);
});
addEventListener('load',()=>{
 windowSeen=true;windowColor=getComputedStyle(document.getElementById('target')).color;order.push('window');done();
});</script><link id=first rel=stylesheet href="ASSETfirst.css"><link id=second rel=stylesheet href="ASSETsecond.css">
</head><body><p id=target>styled</p><script>
check(beat,'event loop blocked');check(getComputedStyle(document.getElementById('target')).color==='rgb(255, 0, 0)','completion order changed cascade');order.push('inline');
if(LAYOUT)check(document.getElementById('target').getBoundingClientRect().width===123,'blocking CSS geometry');
</script>'''.replace('BASE', json.dumps(base)).replace('ASSET', base).replace('LAYOUT','true' if view_mode else 'false')

def mutation_page(base):
    return '''<!doctype html><style>#target{color:red}</style><p id=target>styled</p><script>
var base=BASE,trace=[];
function check(v,m){if(!v)throw Error(m)}
function color(){return getComputedStyle(document.getElementById('target')).color}
function sleep(){return new Promise(r=>setTimeout(r,20))}
function event(n,k){return new Promise(r=>n.addEventListener(k,r,{once:true}))}
function result(ok,name){globalThis.__wptResults=[{name,passed:ok,trace}];globalThis.__wptFinished=true;console.log(ok?'CSS_MUTATION_PASS':name)}
addEventListener('load',()=>{(async()=>{
 var n=document.createElement('link');n.setAttribute('rel','stylesheet');n.setAttribute('href',base+'blue.css');
 var ready=event(n,'load');document.head.appendChild(n);await ready;
 check(color()==='rgb(0, 0, 255)','initial stylesheet');
 var original=n.sheet;
 ready=event(n,'load');n.setAttribute('href',base+'hold.css');
 check(n.sheet===original && n.sheet.href.endsWith('/blue.css'),'pending replacement lost CSSOM identity');
 trace.push(color());check(color()==='rgb(0, 0, 255)','old sheet disappeared before replacement');
 await fetch(base+'release-stale');await ready;check(n.sheet!==original && original.ownerNode===null && color()==='rgb(0, 128, 0)','replacement');
 ready=event(n,'error');n.setAttribute('href',base+'missing.css');await ready;
 check(color()==='rgb(255, 0, 0)','failed replacement retained old sheet');
 ready=event(n,'load');n.setAttribute('href',base+'blue.css');await ready;
 n.setAttribute('media','print');check(color()==='rgb(255, 0, 0)','media print');
 n.setAttribute('media','screen');trace.push({screenImmediately:color()});await sleep();check(color()==='rgb(0, 0, 255)','media screen');
 n.removeAttribute('href');check(color()==='rgb(255, 0, 0)','empty href');n.remove();
 // A pending response must not overwrite a new href or dispatch its stale event.
 await fetch(base+'reset-stale');n=document.createElement('link');n.setAttribute('rel','stylesheet');n.setAttribute('href',base+'hold.css');
 var loads=0;n.addEventListener('load',()=>loads++);document.head.appendChild(n);
 for(var i=0;i<100;i++){if(await (await fetch(base+'seen')).text()==='yes')break;await sleep()}
 check(i<100,'held request not started');ready=event(n,'load');n.setAttribute('href',base+'blue.css');await ready;
 await fetch(base+'release-stale');await sleep();check(loads===1 && color()==='rgb(0, 0, 255)','stale response applied');n.remove();
 // Cross-document adoption must remove the stylesheet from the source document.
 // Blink can still deliver load on the adopted node; record that separately.
 await fetch(base+'reset-stale');n=document.createElement('link');n.setAttribute('rel','stylesheet');n.setAttribute('href',base+'hold.css');
 loads=0;n.addEventListener('load',()=>loads++);document.head.appendChild(n);
 for(var i=0;i<100;i++){if(await (await fetch(base+'seen')).text()==='yes')break;await sleep()}
 check(i<100,'adoption request not started');document.implementation.createHTMLDocument('').head.appendChild(n);
 await fetch(base+'release-stale');await sleep();trace.push({adoptedLoadEvents:loads});check(color()==='rgb(255, 0, 0)','adopted sheet remained active');
 result(true,'replacement, stale response, media, removal and adoption');
})().catch(e=>result(false,String(e)))})
</script>'''.replace('BASE',json.dumps(base))

def coordination_page(base,mode):
    setup='''<!doctype html><style>#target{color:red}</style><script>
var base=BASE,events=[],errors=[],mode=MODE;
function check(v,m){if(!v)throw Error(m)}
addEventListener('error',e=>errors.push(e.message || e.target.getAttribute('src')),true);
document.addEventListener('DOMContentLoaded',()=>{events.push('DCL');if(mode==='dcl')fetch(base+'release-first')});
addEventListener('load',()=>{try{
 check(getComputedStyle(document.getElementById('target')).color===(mode==='media'?'rgb(255, 0, 0)':'rgb(0, 0, 255)'),'style on load');
 check(events.includes('DCL'),'missing DCL');
 if(mode==='defer')check(events.indexOf('async')<events.indexOf('defer') && events.indexOf('defer')<events.indexOf('DCL'),'defer order '+events);
 globalThis.__wptResults=[{name:mode+' stylesheet coordination',passed:true,events}];globalThis.__wptFinished=true;console.log('CSS_COORDINATION_PASS');
}catch(e){globalThis.__wptResults=[{name:String(e),passed:false,errors}];globalThis.__wptFinished=true;throw e}});
</script>'''.replace('BASE',json.dumps(base)).replace('MODE',json.dumps(mode))
    setup+='<link rel=stylesheet '+('media=print ' if mode=='media' else '')+'href="'+base+'first.css"><p id=target>target</p>'
    if mode=='defer':setup+='<script async src="'+base+'unblock.js"></script><script defer src="'+base+'defer.js"></script>'
    if mode=='media':setup+='<script>check(getComputedStyle(document.getElementById("target")).color==="rgb(255, 0, 0)","nonmatching CSS");fetch(base+"release-first")</script>'
    return setup

class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass
    def handle(self):
        try:
            super().handle()
        except (BrokenPipeError, ConnectionResetError):
            pass
    def do_GET(self):
        name = urllib.parse.urlsplit(self.path).path.rsplit('/', 1)[-1]
        server_trace.append((name,round(time.monotonic(),3)))
        kind = 'text/css'
        if name == 'index.html':
            data = ordered_page(base).encode();kind = 'text/html'
        elif name == 'catalog.html':
            foreign = base.replace('127.0.0.1', 'localhost')
            data = ('''<!doctype html>
<link id="same" rel="stylesheet" href="blue.css">
<link id="opaque" rel="stylesheet" href="FOREIGNblue.css">
<link id="allowed" rel="stylesheet" crossorigin href="FOREIGNpublic.css">
<link id="blocked" rel="stylesheet" crossorigin href="FOREIGNblue.css">
<link id="redirected" rel="stylesheet" href="return-through-foreign.css">
<link id="creds" rel="stylesheet" crossorigin="use-credentials" href="FOREIGNcredentialed.css">
<link id="wildcard" rel="stylesheet" crossorigin="use-credentials" href="FOREIGNpublic.css">
<p>Test</p><script>
addEventListener('load',()=>{
 const sheet=id=>document.getElementById(id).sheet;
 function secure(fn){try{fn();return false}catch(e){return e.name==='SecurityError'}}
 if(document.styleSheets.length!==5 || !sheet('same').cssRules.length || !sheet('allowed').cssRules.length ||
    !sheet('creds').cssRules.length || sheet('wildcard')!==null || sheet('blocked')!==null ||
    !secure(()=>sheet('opaque').cssRules) || !secure(()=>sheet('opaque').insertRule('p {}')) ||
    !secure(()=>sheet('opaque').deleteRule(0)) || !secure(()=>sheet('redirected').cssRules))
     throw Error('Incorrect stylesheet origin or membership');
 console.log('CSS_CATALOG_ORIGINS_PASS');
});
</script>'''.replace('FOREIGN',foreign)).encode()
            kind = 'text/html'
        elif name in ('return-through-foreign.css','return-to-origin.css'):
            self.send_response(302)
            target = (base.replace('127.0.0.1','localhost')+'return-to-origin.css'
                      if name=='return-through-foreign.css' else base+'blue.css')
            self.send_header('Location',target);self.end_headers();return
        elif name in ('public.css','credentialed.css'):
            data = b'p{color:green}'
        elif name == 'mutation.html':
            data = mutation_page(base).encode();kind = 'text/html'
        elif name in ('dcl.html','media.html','defer.html'):
            data = coordination_page(base,name[:-5]).encode();kind='text/html'
        elif name == 'local-css.html':
            denied='deny' in urllib.parse.parse_qs(urllib.parse.urlsplit(self.path).query)
            data=('''<!doctype html><style>#target{color:red}</style><script>
var errors=0;document.addEventListener('error',e=>{if(e.target.tagName==='LINK')errors++},true);
addEventListener('load',()=>{if(errors!==ERRORS || getComputedStyle(document.getElementById('target')).color!==COLOR)throw Error('remote/local CSS policy');console.log('CSS_LOCAL_POLICY_PASS')});
</script><link rel=stylesheet href="file:///local.css"><p id=target>target</p>'''.replace('ERRORS','1' if denied else '0').replace('COLOR',json.dumps('rgb(255, 0, 0)' if denied else 'rgb(0, 0, 255)'))).encode();kind='text/html'
        elif name == 'unblock.js':
            data = b'events.push("async");fetch(base+"release-first");';kind='text/javascript'
        elif name == 'defer.js':
            data = b'check(getComputedStyle(document.getElementById("target")).color==="rgb(0, 0, 255)","defer before CSS");events.push("defer");';kind='text/javascript'
        elif name == 'release-first':
            gates['first'].set();data = b'ok';kind = 'text/plain'
        elif name == 'first.css':
            if not gates['first'].wait(4):
                self.send_error(504);return
            data = b'p{color:blue}#target{color:blue}'
        elif name == 'second.css':
            data = b'#target{color:red;width:123px;height:45px;padding:0;margin:0}'
        elif name == 'dynamic.css':
            data = b'#target{color:green;width:200px}'
        elif name == 'blue.css':
            data = b'p{color:blue}#target{color:blue}'
        elif name == 'hold.css':
            gates['seen'].set()
            if not gates['stale'].wait(4):
                self.send_error(504);return
            data = b'#target{color:green}'
        elif name == 'seen':
            data = b'yes' if gates['seen'].is_set() else b'no';kind = 'text/plain'
        elif name == 'release-stale':
            gates['stale'].set();data=b'ok';kind='text/plain'
        elif name == 'reset-stale':
            gates['stale'].clear();gates['seen'].clear();data=b'ok';kind='text/plain'
        elif name == 'wrong.css':
            data = b'#target{color:blue}';kind = 'text/html'
        else:
            self.send_error(404);return
        self.send_response(200);self.send_header('Content-Type',kind)
        if name=='public.css':self.send_header('Access-Control-Allow-Origin','*')
        if name=='credentialed.css':
            self.send_header('Access-Control-Allow-Origin',base.split('/assets')[0])
            self.send_header('Access-Control-Allow-Credentials','true')
        self.send_header('Content-Length',str(len(data)));self.end_headers()
        self.wfile.write(data)

server = http.server.ThreadingHTTPServer(('127.0.0.1',0),Handler)
base = f'http://127.0.0.1:{server.server_port}/assets/'
thread = threading.Thread(target=server.serve_forever,daemon=True);thread.start()

def reset():
    for gate in gates.values():gate.clear()
    server_trace.clear()

def run(root,entry=None,flags=()):
    reset()
    command=[sys.argv[1],'--app',str(root),'--stack-limit','4194304','--run-ms','6000',*view_flags,*flags]
    if entry:command+=['--entry',entry]
    p=subprocess.run(command,capture_output=True,text=True,timeout=15)
    rows=[json.loads(line) for line in p.stdout.splitlines()]
    assert any(r.get('kind')=='result' for r in rows),p.stdout+p.stderr
    result=next(r for r in reversed(rows) if r.get('kind')=='result')
    assert p.returncode==0 and result['status']=='ok' and not result['exceptions'],p.stdout+p.stderr
    assert result['closed_live']==result['instance_live'],result
    messages=[r['message'] for r in rows if r.get('kind')=='console']
    print(json.dumps({'entry':entry,'flags':flags,'messages':messages,'result':result}))
    return messages

try:
    if len(sys.argv)>2 and sys.argv[2]=='--references-only':
        for engine,command in (
            ('blink',['node',str(Path(__file__).resolve().parents[1]/'tools/chromium_reference.mjs'),sys.argv[3]]),
            ('webkit',[sys.argv[4]])
        ):
            for page in ('index.html','mutation.html','dcl.html','media.html','defer.html'):
                reset();p=subprocess.run([*command,base+page],capture_output=True,text=True,timeout=40)
                assert p.returncode==0,p.stdout+p.stderr
                result=json.loads(p.stdout);assert result['results'][0]['passed'],(result,server_trace)
                print(json.dumps({'engine':engine,'page':page,**result}))
        raise SystemExit(0)
    with tempfile.TemporaryDirectory(prefix='aster-css-') as tmp:
        app=Path(tmp);(app/'index.html').write_text(ordered_page(base))
        package=app/'app.astp'
        if view_mode:shutil.copy(sys.argv[3],app/'NotoSans-Regular.ttf')
        with zipfile.ZipFile(package,'w',compression=zipfile.ZIP_DEFLATED) as archive:
            archive.write(app/'index.html','index.html')
            if view_mode:archive.write(app/'NotoSans-Regular.ttf','NotoSans-Regular.ttf',compress_type=zipfile.ZIP_STORED)
        if view_mode:
            for backend in ('cairo','thorvg'):
                view_flags=('--backend',backend)
                for root,entry in ((app,None),(package,None),(app,base+'index.html')):
                    assert 'CSS_ORDER_PASS' in run(root,entry)
            print('PASS both-backend external CSS geometry, dynamic layout invalidation, directory/ZIP/HTTP')
            raise SystemExit(0)
        for root,entry in ((app,None),(package,None),(app,base+'index.html')):
            assert 'CSS_ORDER_PASS' in run(root,entry)
        (app/'index.html').write_text('''<!doctype html><script>
var failures=0;document.addEventListener('error',e=>{if(e.target.tagName==='LINK')failures++},true);
addEventListener('load',()=>{if(failures!==2)throw Error('stylesheet error events '+failures);console.log('CSS_ERROR_PASS')});
</script><link rel=stylesheet href="'''+base+'''missing.css"><link rel=stylesheet href="'''+base+'''wrong.css"><p>after</p>''')
        assert 'CSS_ERROR_PASS' in run(app)
        assert 'CSS_CATALOG_ORIGINS_PASS' in run(app,base+'catalog.html')
        (app/'index.html').write_text(mutation_page(base))
        assert 'CSS_MUTATION_PASS' in run(app)
        for mode in ('dcl','media','defer'):
            (app/'index.html').write_text(coordination_page(base,mode))
            assert 'CSS_COORDINATION_PASS' in run(app)
        (app/'index.html').write_text('''<!doctype html><script>
var errors=0;document.addEventListener('error',e=>{if(e.target.tagName==='LINK')errors++},true);
addEventListener('load',()=>{if(errors!==1)throw Error('denied CSS events '+errors);console.log('CSS_POLICY_PASS')});
</script><link rel=stylesheet href="'''+base+'''blue.css">''')
        for flag in ('--deny-network','--deny-remote-resources'):
            assert 'CSS_POLICY_PASS' in run(app,flags=(flag,))
        (app/'local.css').write_text('#target{color:blue}')
        assert 'CSS_LOCAL_POLICY_PASS' in run(app,base+'local-css.html')
        assert 'CSS_LOCAL_POLICY_PASS' in run(app,base+'local-css.html?deny=1',flags=('--deny-remote-local',))
        if len(sys.argv)>2:
            p=subprocess.run([sys.argv[2],base],capture_output=True,text=True,timeout=90)
            assert p.returncode==0,p.stdout+p.stderr
            print(p.stdout)
finally:
    for gate in gates.values():gate.set()
    server.shutdown();server.server_close();thread.join()
print('PASS CSS source order, parser suspension, dynamic load and resource errors')
