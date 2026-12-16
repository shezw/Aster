# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Real HTTP module graphs, redirects, cache identity, cycles and dynamic imports."""
import base64
import hashlib
import collections
import http.server
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import time
import urllib.parse
import zipfile

counts=collections.Counter()
order_gate=threading.Event()
helper_requested=threading.Event()
release_root=threading.Event()
release_child=threading.Event()
sources={
 'signed.js': "signedRuns++",
 'slow.mjs': "trace.push('deferred')",
 'fast.mjs': "trace.push('async');fetch(BASE+'release')",
 'local-reference.mjs': "import {value} from 'file:///local.mjs';export {value}",
 'main.mjs': '''import {answer} from './barrel.mjs';import {token} from './shared.mjs';
globalThis.roots=(globalThis.roots||0)+1;globalThis.answer=answer;globalThis.token=token;
globalThis.rootMeta=import.meta.url;globalThis.imports.push(import('./dynamic.mjs'));''',
 'barrel.mjs': "export {answer} from './cycle-a.mjs';export * from './shared.mjs';",
 'cycle-a.mjs': "import {b} from './cycle-b.mjs';export function a(){return 20}export const answer=b()+21;",
 'cycle-b.mjs': "import {a} from './cycle-a.mjs';export function b(){return a()+1}",
 'shared.mjs': "globalThis.sharedRuns=(globalThis.sharedRuns||0)+1;export const token={id:42};",
 'dynamic.mjs': "import {token} from './shared.mjs';globalThis.dynamicRuns=(globalThis.dynamicRuns||0)+1;export {token};export const url=import.meta.url;",
 'throw.mjs': "globalThis.throwRuns=(globalThis.throwRuns||0)+1;throw Error('cached evaluation failure')",
 'syntax.mjs': 'export const = ;',
 'missing-export.mjs': "import {absent} from './shared.mjs';export const result=absent;",
 'attr.mjs': "import x from './data.json' with {type:'unsupported'};",
 'json-import.mjs': "import cfg from './config.json' with {type:'json'};export const version=cfg.version;export const ok=cfg.features.includes('json');",
 'config.json': '{"version":2,"features":["esm","json"]}',
 'tla.mjs': "await new Promise(r=>setTimeout(r,30));export const answer=42;globalThis.tlaRuns=(globalThis.tlaRuns||0)+1;",
 'tla-events.mjs': "trace.push('start');await new Promise(r=>setTimeout(r,30));trace.push('end');finishEvents();",
 'wide.mjs': '\n'.join("import {v as v%d} from './leaf%d.mjs';"%(i,i) for i in range(24))+'\nexport const total='+ '+'.join('v%d'%i for i in range(24))+';',
}
for i in range(24):sources['leaf%d.mjs'%i]='export const v=%d;'%i

def harness(body):
    return '''<!doctype html><script>
function check(v,m){if(!v)throw Error(m)}
function finish(name,detail){globalThis.__wptResults=[{name,passed:true,detail}];globalThis.__wptFinished=true;console.log('MODULE_PASS:'+name);if(detail)console.log('MODULE_DETAIL:'+JSON.stringify(detail))}
function failed(e){globalThis.__wptResults=[{name:String(e),passed:false}];globalThis.__wptFinished=true;console.log('MODULE_FAIL:'+e)}
</script>'''+body

def graph_page():
    return harness('''<script>var imports=[],loads=0,events=[];
document.addEventListener('load',e=>{if(e.target.tagName==='SCRIPT')loads++},true);
document.addEventListener('DOMContentLoaded',()=>events.push('DCL'));
addEventListener('load',()=>{(async()=>{
 var result=await Promise.all(imports);check(roots===2 && sharedRuns===1 && dynamicRuns===1,'execution/cache counts');
 check(answer===42 && loads===3 && result.length===2,'root results/events');
 check(result[0]===result[1] && result[0].token===token,'module namespace identity');
 check(rootMeta===BASE+'pkg/main.mjs' && result[0].url===BASE+'pkg/dynamic.mjs','redirect relative/meta URL');
 finish('redirect cycle reexport and module identity',events);
})().catch(failed)});
</script><script type=module src="ASSETalias.mjs"></script><script type=module src="ASSETalias.mjs"></script>
<script type=module src="ASSETpkg/main.mjs"></script><p id=tail>after</p>'''.replace('BASE',json.dumps(base)).replace('ASSET',base))

def dynamic_page():
    return harness('''<script>
var base=BASE;
(async()=>{
 var modules=await Promise.all(Array.from({length:40},()=>import(base+'pkg/dynamic.mjs')));
 check(modules.every(m=>m===modules[0]) && dynamicRuns===1 && sharedRuns===1,'concurrent dynamic cache');
 var wide=await import(base+'pkg/wide.mjs');check(wide.total===276,'wide graph');
 var tla=await import(base+'pkg/tla.mjs');check(tla.answer===42 && tlaRuns===1,'top level await');
 for(var name of ['missing.mjs','wrong.mjs','syntax.mjs','missing-export.mjs','attr.mjs','throw.mjs']){
   var one,two;try{await import(base+'pkg/'+name);throw Error('unexpected success '+name)}catch(e){one=e}
   try{await import(base+'pkg/'+name);throw Error('unexpected success '+name)}catch(e){two=e}
   check(one && two && one.message.indexOf('unexpected success')<0 && two.message.indexOf('unexpected success')<0,'failure missing '+name+': '+String(one)+' / '+String(two));
 }
 check(throwRuns===1,'failed module evaluated twice');
 var good=await import(base+'pkg/shared.mjs');check(good.token===modules[0].token,'link error poisoned valid dependency');
 var jstat=await import(base+'pkg/json-import.mjs');check(jstat.version===2 && jstat.ok,'static json module');
 var jdyn=await import(base+'pkg/config.json',{with:{type:'json'}});check(jdyn.default.version===2,'dynamic json module');
 var jdata=await import('data:application/json,%7B%22n%22%3A7%7D',{with:{type:'json'}});check(jdata.default.n===7,'data url json module');
 try{await import(base+'pkg/wrong.mjs',{with:{type:'json'}});throw Error('wrong json mime accepted')}catch(e){check(e.message!=='wrong json mime accepted','json mime rejection')}
 try{await import(base+'pkg/shared.mjs',{with:{type:'unsupported'}});throw Error('attributes accepted')}catch(e){check(e.message!=='attributes accepted','attributes rejection')}
 try{await import(base+'pkg/shared.mjs',{with:{unknown:'1'}});throw Error('unknown attribute accepted')}catch(e){check(e.message!=='unknown attribute accepted','unknown attribute rejection')}
 finish('concurrent import wide graph TLA cached errors');
})().catch(failed);
</script>'''.replace('BASE',json.dumps(base)))

def events_page():
    return harness('''<script>
var loads=[],errors=[];document.addEventListener('load',e=>{if(e.target.tagName==='SCRIPT')loads.push(e.target.id)},true);
document.addEventListener('error',e=>{if(e.target.tagName==='SCRIPT')errors.push(e.target.id)},true);
addEventListener('load',()=>{var detail={loads,errors};
 globalThis.__wptResults=[{name:'module element events',passed:JSON.stringify(detail)===JSON.stringify({loads:['syntax','link','throw'],errors:['missing','wrong']}),detail}];
 globalThis.__wptFinished=true;console.log((__wptResults[0].passed?'MODULE_PASS:':'MODULE_FAIL:')+'module element events');console.log('MODULE_DETAIL:'+JSON.stringify(detail));});
</script><script id=missing type=module src="ASSETpkg/missing.mjs"></script>
<script id=wrong type=module src="ASSETpkg/wrong.mjs"></script>
<script id=syntax type=module src="ASSETpkg/syntax.mjs"></script>
<script id=link type=module src="ASSETpkg/missing-export.mjs"></script>
<script id=throw type=module src="ASSETpkg/throw.mjs"></script>
<script id=inline type=module>throw Error('inline module exception')</script>'''.replace('ASSET',base))

def tla_page():
    return harness('''<script>
var trace=[],windowSeen=false;
function finishEvents(){if(windowSeen && trace.includes('end')){check(trace.join(',')==='start,element-load,DCL,window,end','TLA event order '+trace);finish('module TLA events',trace)}}
document.addEventListener('load',e=>{if(e.target.tagName==='SCRIPT')trace.push('element-load')},true);
document.addEventListener('DOMContentLoaded',()=>trace.push('DCL'));
addEventListener('load',()=>{trace.push('window');windowSeen=true;finishEvents()});
</script><script type=module src="ASSETpkg/tla-events.mjs"></script>'''.replace('ASSET',base))

def order_page():
    return harness('''<script>var trace=[];
document.addEventListener('DOMContentLoaded',()=>trace.push('DCL'));
addEventListener('load',()=>{try{check(trace.join(',')==='async,deferred,inline,DCL','module ordering '+trace);finish('async and inline module dependencies',trace)}catch(e){failed(e)}});
</script><script type=module src="ASSETpkg/slow.mjs"></script>
<script type=module async src="ASSETpkg/fast.mjs"></script>
<script type=module>import {token} from 'ASSETpkg/shared.mjs';check(token.id===42,'inline dependency');trace.push('inline')</script>'''.replace('ASSET',base))

def policy_page(allowed):
    return harness("<script>import("+json.dumps(base+'pkg/local-reference.mjs')+")"
       ".then(m=>{check(ALLOWED && m.value===42,'remote local allowed');finish('module policy allowed')},e=>{check(!ALLOWED,'unexpected denial '+e);finish('module policy denied')})</script>".replace('ALLOWED',str(allowed).lower()))

def import_map_page(digests):
    source = sources['shared.mjs'].encode()
    metadata = 'sha384-' + base64.b64encode(hashlib.sha384(source).digest()).decode()
    urls = {name:base+'pkg/'+name+'.mjs' for name in ('mapped','opaque')}
    mapping = {'imports':{**urls, 'local':'file:///local.mjs'}}
    if digests:
        mapping['integrity'] = {url:metadata for url in urls.values()}
    return harness('<script type="importmap">'+json.dumps(mapping)+'</script>'
        + """<script type="module">
        import {token} from 'mapped';
        const dynamic=await import('mapped');
        check(token===dynamic.token && sharedRuns===1,'HTTP namespace identity');
        let loaded=false;
        try { await import('opaque'); loaded=true; } catch(e) { check(e instanceof TypeError,'module failure'); }
        check(loaded===(EXPECTED),'response eligibility');
        if(location.protocol==='http:'){
            let denied=false;try {await import('local')}catch(e){denied=e instanceof TypeError}
            check(denied,'remote-to-local policy for mapped name');
        }
        finish('mapped HTTP modules');
        </script>""".replace('EXPECTED', "location.protocol==='http:'"))

def preload_page():
    return harness('''<script>
const observed=[], windowLoaded=new Promise(r=>addEventListener('load',r,{once:true}));
function outcome(el){
  return new Promise(resolve=>{
    const done=e=>{el.removeEventListener('error',done);el.removeEventListener('load',done);
      resolve([e.type,e.target===el,!e.bubbles,e.isTrusted])};
    el.addEventListener('load',done);el.addEventListener('error',done);
  });
}
function expect(event,kind){check(event.join(',')===[kind,true,true,true].join(','),'link event '+event)}
for(const kind of ['load','error'])document.addEventListener(kind,e=>{
  if(e.target.id==='declaration')observed.push(e.type);
},true);
</script><script type=module src="/preload/main.mjs"></script>
<link id=declaration rel=MoDuLePrElOaD href="/preload/helper.mjs">
<script>
(async()=>{
  check(document.createElement('link').relList.supports('modulepreload'),'feature discovery');
  await windowLoaded;
  check(globalThis.mainToken && globalThis.helperRuns===1,'static import ran once');
  check((await import('/preload/helper.mjs')).token===mainToken,'static/dynamic share module');
  const a=document.createElement('link');a.rel='modulepreload';a.href='/preload/pending.mjs';
  const b=a.cloneNode();const events=[outcome(a),outcome(b)];
  const fragment=document.createDocumentFragment();fragment.append(a,b);document.head.appendChild(fragment);
  b.remove();
  for(const event of await Promise.all(events))expect(event,'load');
  check(!globalThis.pendingRuns,'preload evaluated author code');
  const [x,y]=await Promise.all([import(a.href),import(b.href)]);
  check(x===y && pendingRuns===1,'preload module identity');
  let incidental=0;a.onload=()=>++incidental;
  a.crossOrigin='anonymous';a.as='script';a.referrerPolicy='origin';a.rel+=' alternate';
  a.setAttribute('href',a.getAttribute('href'));
  const changed=outcome(a);a.href='/preload/changed.mjs';expect(await changed,'load');
  check(incidental===1,'only href reprocesses the existing link');
  const c=document.createElement('link');c.href='/preload/late.mjs';document.head.append(c);
  const attr=document.createAttribute('rel');attr.value='modulepreload';
  const late=outcome(c);c.setAttributeNode(attr);expect(await late,'load');
  for(const [as,path,kind] of [['image','unused.mjs','error'],['script','wrong.mjs','error'],
                               ['script','syntax.mjs','load'],['script','missing.mjs','error']]){
    const el=document.createElement('link');el.as=as;el.href='/preload/'+path;el.rel='modulepreload';
    const event=outcome(el);document.head.appendChild(el);expect(await event,kind);
  }
  for(const action of ['change','remove']){
    const el=document.createElement('link');el.rel='modulepreload';el.media='not all';el.href='/preload/media-'+action+'.mjs';
    const event=outcome(el);document.head.append(el);
    await fetch('/preload/activate-'+action);
    if(action==='change')el.media='all';else el.removeAttribute('media');
    expect(await event,'load');
  }
  check(observed.join(',')==='load','parser-created link events '+observed);
  finish('modulepreload request reuse, events and evaluation');
})().catch(failed);
</script>''')

def preload_cors_page():
    return harness('''<script>
const peer=PEER;
async function hint(name,mode){
  const link=document.createElement('link');link.rel='modulepreload';link.href=peer+name;
  link.crossOrigin=mode;link.referrerPolicy='origin';
  const event=new Promise(resolve=>{link.onload=link.onerror=e=>resolve(e.type)});
  document.head.append(link);return event;
}
(async()=>{
  const denied=await hint('wild.mjs','use-credentials');
  check(denied==='error','credentialed wildcard');
  check((await import(peer+'wild.mjs')).default===1,'retry denied preload with anonymous import');
  check(await hint('anonymous.mjs','anonymous')==='load','anonymous wildcard');
  check(await hint('parent.mjs','use-credentials')==='load','credentialed root');
  const a=await import(peer+'parent.mjs');
  check(a.value===42 && await a.later()===43,'static and dynamic children');
  finish('modulepreload CORS, retry and referrer inheritance');
})().catch(failed)
</script>'''.replace('PEER',json.dumps(peer_base+'preload/')))

def nonblocking_preload():
    return harness('''<script>
const pageLoad=new Promise(r=>addEventListener('load',r,{once:true}));
const hintLoad=new Promise((resolve,reject)=>{
  document.addEventListener('load',e=>{if(e.target.id==='hint')resolve()},true);
  document.addEventListener('error',e=>{if(e.target.id==='hint')reject(Error('hint failed'))},true);
});
</script><link id=hint rel=modulepreload href="/preload/held.mjs">
<script>
(async()=>{
  await pageLoad;
  await fetch('/preload/release-root');
  await hintLoad;
  check(!globalThis.heldRuns,'root not evaluated');
  await fetch('/preload/release-child');
  const m=await import('/preload/held.mjs');check(m.value===42 && heldRuns===1,'wait for child at import');
  finish('preload does not block window load or wait on descendants');
})().catch(failed);
</script>''')

def signed_classics(remote_document):
    body=sources['signed.js'].encode()
    good='sha256-'+base64.b64encode(hashlib.sha256(body).digest()).decode()
    bad='sha256-'+base64.b64encode(bytes(32)).decode()
    urls=[('signed.js',good,''),(base+'signed.js',good,''),(base+'signed.js',good,'crossorigin'),
          (base+'signed.js',bad,'crossorigin'),(base+'csv.js','','')]
    outcomes=([True,remote_document,True,False,False] if digests else [False]*5)
    expected=','.join('load' if ok else 'error' for ok in outcomes)
    tags=''.join(f'<script src="{url}" integrity="{sig}" {attr} onload="events.push(1)" onerror="events.push(0)"></script>'
                 for url,sig,attr in urls)
    return harness('<script>let signedRuns=0,events=[];</script>'+tags+'<script>'
                   f'check(signedRuns==={sum(outcomes)} && events.map(x=>x?"load":"error").join(",")==="{expected}",'
                   '"classic integrity and response eligibility "+events);finish("signed scripts");</script>')

class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self,*args):pass
    def handle(self):
        try:super().handle()
        except (BrokenPipeError,ConnectionResetError):pass
    def do_GET(self):
        path=urllib.parse.urlsplit(self.path).path;name=path.rsplit('/',1)[-1];counts[path]+=1
        kind='text/javascript'
        if name=='alias.mjs':
            self.send_response(302);self.send_header('Access-Control-Allow-Origin','*');self.send_header('Location','/pkg/main.mjs');self.send_header('Content-Length','0');self.end_headers();return
        if name in ('mapped.mjs','opaque.mjs'):
            data=sources['shared.mjs'].encode()
            self.send_response(200)
            if name=='mapped.mjs' and self.headers.get('Origin')=='null':
                self.send_header('Access-Control-Allow-Origin','null')
            self.send_header('Content-Type',kind);self.send_header('Content-Length',str(len(data)))
            self.end_headers();self.wfile.write(data);return
        if path.startswith('/preload/'):
            body=None
            if name=='preload.html':body=preload_page();kind='text/html'
            elif name=='cors.html':body=preload_cors_page();kind='text/html'
            elif name in ('wild.mjs','anonymous.mjs','parent.mjs','static.mjs','dynamic.mjs'):
                script={
                    'parent.mjs':"export {value} from './static.mjs';export async function later(){return (await import('./dynamic.mjs')).value}",
                    'static.mjs':'export const value=42','dynamic.mjs':'export const value=43'
                }.get(name,'export default 1').encode()
                expected_referrer=None if name in ('static.mjs','dynamic.mjs') else base
                if self.headers.get('Origin')!=base.rstrip('/') or self.headers.get('Referer')!=expected_referrer:
                    self.send_error(400,'unexpected Origin or Referer');return
                self.send_response(200)
                self.send_header('Access-Control-Allow-Origin','*' if name in ('wild.mjs','anonymous.mjs') else base.rstrip('/'))
                self.send_header('Access-Control-Allow-Credentials','true')
                if name=='parent.mjs':self.send_header('Referrer-Policy','no-referrer')
                self.send_header('Cache-Control','no-store');self.send_header('Content-Type',kind)
                self.send_header('Content-Length',str(len(script)));self.end_headers();self.wfile.write(script);return
            elif name=='nonblocking.html':body=nonblocking_preload();kind='text/html'
            elif name=='main.mjs':
                if helper_requested.wait(2):body="import {token} from './helper.mjs';globalThis.mainToken=token"
            elif name=='helper.mjs':
                helper_requested.set();body="globalThis.helperRuns=(globalThis.helperRuns||0)+1;export const token={}"
            elif name in ('activate-change','activate-remove'):body='ok'
            elif name.startswith('media-'):
                action=name.removeprefix('media-').removesuffix('.mjs')
                if not counts['/preload/activate-'+action]:counts['@unmatched-media']+=1
                body='export default true'
            elif name=='pending.mjs':body="globalThis.pendingRuns=(globalThis.pendingRuns||0)+1;export default {}"
            elif name in ('changed.mjs','late.mjs'):body='export default 1'
            elif name=='release-root':release_root.set();body='ok'
            elif name=='release-child':release_child.set();body='ok'
            elif name=='held.mjs':
                if release_root.wait(2):body="export {value} from './child.mjs';globalThis.heldRuns=(globalThis.heldRuns||0)+1"
            elif name=='child.mjs':
                if not release_child.is_set():counts['@speculative-child']+=1
                if release_child.wait(2):body='export const value=42'
            elif name=='wrong.mjs':body='export default 1';kind='text/plain'
            elif name=='syntax.mjs':body='export const ='
            else:self.send_error(404);return
            if body is None:self.send_error(504);return
            data=body.encode();self.send_response(200);self.send_header('Cache-Control','no-store')
            self.send_header('Content-Type',kind);self.send_header('Content-Length',str(len(data)));self.end_headers()
            self.wfile.write(data);return
        if name=='map.html':body=import_map_page(digests);kind='text/html'
        elif name=='signed.html':body=signed_classics(True);kind='text/html'
        elif name=='csv.js':body=sources['signed.js'];kind='text/csv'
        elif name=='index.html':body=graph_page();kind='text/html'
        elif name=='dynamic.html':body=dynamic_page();kind='text/html'
        elif name=='events.html':body=events_page();kind='text/html'
        elif name=='tla.html':body=tla_page();kind='text/html'
        elif name=='order.html':body=order_page();kind='text/html'
        elif name=='policy.html':body=policy_page(False);kind='text/html'
        elif name=='slow.mjs':
            if not order_gate.wait(5):counts['@slow-gate-timeout']+=1;self.send_error(504);return
            body=sources[name]
        elif name=='fast.mjs':body=sources[name].replace('BASE',json.dumps(base))
        elif name=='release':order_gate.set();body=''
        elif name=='hold.mjs':time.sleep(.2);body='export const held=true'
        elif name=='wrong.mjs':body='export const x=1';kind='text/plain'
        elif name=='config.json':body=sources[name];kind='application/json; charset=utf-8'
        elif name in sources:body=sources[name]
        else:self.send_error(404);return
        data=body.encode();self.send_response(200)
        if name.endswith('.mjs') or name.endswith('.json') or name=='signed.js':self.send_header('Access-Control-Allow-Origin','*')
        self.send_header('Content-Type',kind);self.send_header('Content-Length',str(len(data)));self.end_headers();self.wfile.write(data)

server=http.server.ThreadingHTTPServer(('127.0.0.1',0),Handler)
base=f'http://127.0.0.1:{server.server_port}/'
thread=threading.Thread(target=server.serve_forever,daemon=True);thread.start()

peer=http.server.ThreadingHTTPServer(('127.0.0.1',0),Handler)
peer_base=f'http://127.0.0.1:{peer.server_port}/'
peer_thread=threading.Thread(target=peer.serve_forever,daemon=True);peer_thread.start()

def run(root,entry=None,*,errors=0,cache=False,flags=()):
    counts.clear();order_gate.clear();command=[sys.argv[1],'--app',str(root),'--stack-limit','4194304','--run-ms','10000',*flags]
    if entry:command+=['--entry',entry]
    p=subprocess.run(command,capture_output=True,text=True,timeout=20)
    assert p.returncode==(1 if errors else 0),p.stdout+p.stderr
    rows=[json.loads(line) for line in p.stdout.splitlines()];result=next(r for r in reversed(rows) if r.get('kind')=='result')
    messages=[r['message'] for r in rows if r.get('kind')=='console']
    assert result['status']=='ok' and result['exceptions']==errors and result['closed_live']==result['instance_live'],result
    assert any(m.startswith('MODULE_PASS:') for m in messages) and not any(m.startswith('MODULE_FAIL:') for m in messages),p.stdout
    if cache:assert counts['/pkg/shared.mjs']==1 and counts['/pkg/dynamic.mjs']==1,counts
    print(json.dumps({'entry':entry,'messages':messages,'result':result,'requests':dict(counts)}))
    return rows

digests = len(sys.argv)>3 and sys.argv[3]=='ON'
try:
    if len(sys.argv)>2 and sys.argv[2]=='--references-only':
        failures=[]
        for engine,command in [('blink',['node',str(Path(__file__).resolve().parents[1]/'tools/chromium_reference.mjs'),sys.argv[3]]),('webkit',[sys.argv[4]])]:
            for page in sys.argv[5:] or ('index.html','events.html','tla.html','order.html','dynamic.html',
                                        'preload/preload.html','preload/nonblocking.html','preload/cors.html'):
                counts.clear();order_gate.clear();helper_requested.clear();release_root.clear();release_child.clear();p=subprocess.run([*command,base+page,*(["--background"] if engine=="webkit" else [])],capture_output=True,text=True,timeout=40)
                if p.returncode or (engine=='webkit' and 'presentation=background visible=0' not in p.stderr):
                    failures.append((engine,page,p.stderr));print(json.dumps({'engine':engine,'page':page,'error':p.stderr,'requests':dict(counts)}));continue
                result=json.loads(p.stdout)
                if not result['results'][0]['passed']:failures.append((engine,page))
                print(json.dumps({'engine':engine,'page':page,**result,'requests':dict(counts)}))
        assert not failures,failures
        raise SystemExit(0)
    with tempfile.TemporaryDirectory(prefix='aster-modules-') as tmp:
        app=Path(tmp);(app/'index.html').write_text(graph_page());package=app/'app.astp'
        with zipfile.ZipFile(package,'w',compression=zipfile.ZIP_DEFLATED) as archive:archive.write(app/'index.html','index.html')
        for root,entry in ((app,None),(package,None),(app,base+'index.html')):run(root,entry,cache=True)
        helper_requested.clear();run(app,base+'preload/preload.html')
        for path in ('main','helper','pending','changed','late','wrong','syntax','missing'):
            assert counts['/preload/'+path+'.mjs']==1,(path,counts)
        assert not counts['/preload/unused.mjs'] and not counts['@unmatched-media'],counts
        assert counts['/preload/media-change.mjs']==counts['/preload/media-remove.mjs']==1,counts
        run(app,base+'preload/cors.html')
        assert counts['/preload/wild.mjs']==2,counts
        assert all(counts['/preload/'+n+'.mjs']==1 for n in ('anonymous','parent','static','dynamic')),counts
        release_root.clear();release_child.clear();run(app,base+'preload/nonblocking.html')
        assert counts['/preload/held.mjs']==counts['/preload/child.mjs']==1 and not counts['@speculative-child'],counts
        (app/'index.html').write_text(dynamic_page());run(app,cache=True)
        (app/'index.html').write_text(events_page());run(app,errors=6)
        (app/'index.html').write_text(tla_page());run(app)
        (app/'index.html').write_text(order_page());run(app)
        (app/'local.mjs').write_text('export const value=42')
        (app/'index.html').write_text(import_map_page(digests));run(app)
        run(app,base+'map.html',flags=('--deny-remote-local',))
        (app/'index.html').write_text(policy_page(True));run(app)
        (app/'index.html').write_text(policy_page(False))
        for flag in ('--deny-network','--deny-remote-resources','--deny-remote-local'):run(app,flags=(flag,))
        run(app,base+'policy.html',flags=('--deny-remote-local',))
        (app/'signed.js').write_text(sources['signed.js'])
        (app/'index.html').write_text(signed_classics(False));run(app,errors=3 if digests else 5)
        run(app,base+'signed.html',errors=2 if digests else 5)
        if len(sys.argv)>2:
            p=subprocess.run([sys.argv[2],str(app),base],capture_output=True,text=True,timeout=120)
            assert p.returncode==0,p.stdout+p.stderr
            print(p.stdout)
finally:
    server.shutdown();server.server_close();thread.join()
    peer.shutdown();peer.server_close();peer_thread.join()
print('PASS remote module graphs and dynamic imports')
