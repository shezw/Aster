# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""CSS import trees: same fixtures from directory, ZIP, HTTP and browser engines."""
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

local_only=len(sys.argv)>2 and sys.argv[2]=='--local-only'
counts=collections.Counter()
assets={
 'root-blue.css':"@import 'child.css';p{width:100px}",
 'child.css':"@import 'leaf.css';p{height:20px}",
 'leaf.css':'p{color:blue}',
 'dynamic.css':'p{color:green}',
 'styles/root.css': '''@import url('nested/one.css'); @import "two.css";
@import "no-fetch.css" supports(display:aster-invalid);
@import 'supported.css' supports(display:block) screen;
@import 'print.css' print;
#target {color:green;animation:tone 1s linear -.5s both paused}
@import 'late.css';''',
 'styles/nested/one.css': '''@import '../shared.css';#target{width:101px;color:blue}
@keyframes tone {from{opacity:.25}to{opacity:.75}}''',
 'styles/two.css': '@import "shared.css";#target{color:orange}',
 'styles/shared.css':'#target{width:90px;height:21px}',
 'styles/supported.css':'#target{background-color:rgb(1,2,3)}',
 'styles/print.css':'#target{color:purple}',
 'cycle/a.css':'@import "b.css";#target{color:green}',
 'cycle/b.css':'@import "a.css#again";#target{width:75px}',
 'failure.css':'@import "missing.css";@import "wrong.css";@import "styles/shared.css";#target{color:green}',
 'inline.css':'#target{color:blue}',
 'remote-policy.css':"@import 'file:///leaf.css';#target{width:81px}",
 'hold-root.css':'@import "hold-child.css";#target{color:red}',
 'hold-child.css':'#target{width:72px}',
 'replacement.css':'@import "styles/shared.css";#target{color:blue}',
}

def harness(body):
 return '''<!doctype html><script>
function check(value,message){if(!value)throw Error(message)}
function done(name,detail){globalThis.__wptResults=[{name,passed:true,detail}];globalThis.__wptFinished=true;console.log('IMPORT_PASS:'+name);if(detail)console.log('IMPORT_DETAIL:'+JSON.stringify(detail))}
function fail(e){globalThis.__wptResults=[{name:String(e),passed:false}];globalThis.__wptFinished=true;console.log('IMPORT_FAIL:'+String(e))}
</script>'''+body

def basic(prefix='',inline=False):
 style='<style id=sheet>@import "'+prefix+'styles/root.css";</style>' if inline else '<link id=sheet rel=stylesheet href="'+prefix+'styles/root.css">'
 return harness('''<script>var events=[];document.addEventListener('load',e=>{if(e.target.id==='sheet')events.push('sheet')},true);
document.addEventListener('DOMContentLoaded',()=>events.push('DCL'));
addEventListener('load',()=>{try{var s=getComputedStyle(document.getElementById('target'));
check(s.color==='rgb(0, 128, 0)' && s.width==='90px' && s.height==='21px','cascade '+s.color+' '+s.width+' '+s.height);
check(s.backgroundColor==='rgb(1, 2, 3)','supports import '+s.backgroundColor);
check(Math.abs(Number(s.opacity)-.5)<.01,'imported keyframes '+s.opacity);
check(events.includes('sheet') && events.includes('sync') && events.indexOf('sync')<events.indexOf('DCL'),'events '+events);
done('import tree, conditions, duplicate sources and keyframes',events)}catch(e){fail(e)}});
</script>'''+style+'''<p id=target>imported</p><script>try{check(getComputedStyle(document.getElementById('target')).width==='90px','parser did not wait for imports');events.push('sync')}catch(e){fail(e)}</script>''')

def cycle_page(prefix=''):
 return harness('<link rel=stylesheet href="'+prefix+'cycle/a.css"><p id=target>cycle</p><script>addEventListener("load",()=>{try{var s=getComputedStyle(document.getElementById("target"));check(s.width==="75px" && s.color==="rgb(0, 128, 0)","cycle content");done("cyclic stylesheet imports")}catch(e){fail(e)}})</script>')

def failure_page(prefix=''):
 return harness('''<script>var events=[];for(var kind of ['load','error'])document.addEventListener(kind,e=>{if(e.target.id==='sheet')events.push(e.type)},true);
addEventListener('load',()=>{try{var s=getComputedStyle(document.getElementById('target'));check(s.color==='rgb(0, 128, 0)' && s.width==='90px','import failure discarded valid rules');done('failed import preserves parent and siblings',events)}catch(e){fail(e)}});
</script><link id=sheet rel=stylesheet href="'''+prefix+'failure.css"><p id=target>failure</p>')

def mutation_page():
 return harness('''<p id=target>mutation</p><script>
var base=BASE;function wait(n,type){return new Promise(r=>n.addEventListener(type,r,{once:true}))}
function delay(){return new Promise(r=>setTimeout(r,20))}
addEventListener('load',()=>{(async()=>{
 var style=document.createElement('style');style.textContent='@import "'+base+'hold-root.css";';var count=0;style.addEventListener('load',()=>count++);document.head.appendChild(style);
 for(var i=0;i<100 && await(await fetch(base+'seen')).text()!=='yes';i++)await delay();check(i<100,'child request not started');
 var ready=wait(style,'load');style.textContent='@import "'+base+'replacement.css";';await ready;
 for(var j=0;j<100 && getComputedStyle(document.getElementById('target')).color!=='rgb(0, 0, 255)';j++)await delay();check(j<100,'replacement never applied');
 await fetch(base+'release');await delay();
 check(getComputedStyle(document.getElementById('target')).color==='rgb(0, 0, 255)','inline replacement');
 style.remove();check(getComputedStyle(document.getElementById('target')).color==='rgb(0, 0, 0)','removed imported rules');
 done('inline import replacement and cancellation',{events:count});
})().catch(fail)});
</script>'''.replace('BASE',json.dumps(base)))

def policy_page(allowed):
 return harness("<script>var seen=[];document.addEventListener('error',e=>{if(e.target.id==='sheet')seen.push('error')},true);"
  "addEventListener('load',()=>{try{var c=getComputedStyle(document.getElementById('target')).color;check(c===COLOR,'policy '+c);check(seen.length===ERRORS,'policy event '+seen);done('CSS import resource policy')}catch(e){fail(e)}})</script>"
  "<link id=sheet rel=stylesheet href='"+base+"remote-policy.css'><p id=target>policy</p>").replace('COLOR',json.dumps('rgb(0, 0, 255)' if allowed else 'rgb(0, 0, 0)')).replace('ERRORS','0' if allowed else '1')

hold=threading.Event();seen=threading.Event()
class Handler(http.server.BaseHTTPRequestHandler):
 def log_message(self,*args):pass
 def handle(self):
  try:super().handle()
  except (BrokenPipeError,ConnectionResetError):pass
 def do_GET(self):
  path=urllib.parse.urlsplit(self.path).path.lstrip('/');counts[path]+=1;kind='text/css'
  if path=='alias.css':
   self.send_response(302);self.send_header('Location','/styles/root.css');self.send_header('Content-Length','0');self.end_headers();return
  if path=='index.html':body=basic();kind='text/html'
  elif path=='inline.html':body=basic(inline=True);kind='text/html'
  elif path=='cycle.html':body=cycle_page();kind='text/html'
  elif path=='failure.html':body=failure_page();kind='text/html'
  elif path=='mutation.html':body=mutation_page();kind='text/html'
  elif path=='seen':body='yes' if seen.is_set() else 'no';kind='text/plain'
  elif path=='release':hold.set();body='released';kind='text/plain'
  elif path=='held-direct.css':time.sleep(.15);body='p{color:blue}'
  elif path=='wrong.css':body='#target{width:999px}';kind='text/plain'
  elif path in assets:
   body=assets[path]
   if path=='hold-child.css':seen.set();hold.wait(5)
   if path=='styles/nested/one.css':time.sleep(.08)
  else:self.send_error(404);return
  data=body.encode();self.send_response(200);self.send_header('Content-Type',kind);self.send_header('Content-Length',str(len(data)));self.end_headers();self.wfile.write(data)

server=http.server.ThreadingHTTPServer(('127.0.0.1',0),Handler);base=f'http://127.0.0.1:{server.server_port}/'
thread=threading.Thread(target=server.serve_forever,daemon=True);thread.start()
def run(app,entry=None,flags=()):
 counts.clear();seen.clear();hold.clear();command=[sys.argv[1],'--app',str(app),'--stack-limit','4194304','--run-ms','10000',*flags]
 if entry:command+=['--entry',entry]
 p=subprocess.run(command,capture_output=True,text=True,timeout=20);assert p.returncode==0,p.stdout+p.stderr
 rows=[json.loads(line) for line in p.stdout.splitlines()];result=rows[-1];messages=[r['message'] for r in rows if r.get('kind')=='console']
 assert result['status']=='ok' and not result['exceptions'] and result['closed_live']==result['instance_live'],result
 assert any(m.startswith('IMPORT_PASS:') for m in messages) and not any(m.startswith('IMPORT_FAIL:') for m in messages),p.stdout
 if entry and entry.endswith('mutation.html'):assert 'IMPORT_DETAIL:{"events":1}' in messages,messages
 assert not counts['styles/no-fetch.css'] and not counts['styles/late.css'],counts
 print(json.dumps({'entry':entry,'messages':messages,'result':result,'requests':dict(counts)}),flush=True)
try:
 if len(sys.argv)>2 and sys.argv[2]=='--references-only':
  failures=[]
  for engine,command in [('blink',['node',str(Path(__file__).resolve().parents[1]/'tools/chromium_reference.mjs'),sys.argv[3]]),('webkit',[sys.argv[4]])]:
   for page in ('index.html','inline.html','cycle.html','failure.html','mutation.html'):
    counts.clear();seen.clear();hold.clear();p=subprocess.run([*command,base+page],capture_output=True,text=True,timeout=40)
    result=json.loads(p.stdout) if p.returncode==0 else {'error':p.stderr}
    print(json.dumps({'engine':engine,'page':page,**result,'requests':dict(counts)}),flush=True)
    if p.returncode or not result['results'][0]['passed'] or counts['styles/no-fetch.css'] or counts['styles/late.css']:failures.append((engine,page))
  assert not failures,failures
 else:
  with tempfile.TemporaryDirectory(prefix='aster-imports-') as temp:
   app=Path(temp)
   for name,source in assets.items():
    path=app/name;path.parent.mkdir(parents=True,exist_ok=True);path.write_text(source)
   for inline in (False,True):
    (app/'index.html').write_text(basic(inline=inline));run(app)
    archive=app/'app.astp'
    with zipfile.ZipFile(archive,'w',compression=zipfile.ZIP_DEFLATED) as z:
     for path in app.rglob('*'):
      if path.is_file() and path!=archive:z.write(path,path.relative_to(app))
    run(archive)
   if local_only:
    (app/'index.html').write_text(policy_page(False));run(app)
    print('PASS local directory/ZIP imports and remote rejection with NET OFF');raise SystemExit(0)
   (app/'index.html').write_text(policy_page(True));run(app)
   (app/'index.html').write_text(policy_page(False))
   for flag in ('--deny-network','--deny-remote-resources','--deny-remote-local'):run(app,flags=(flag,))
   (app/'index.html').write_text(basic(base).replace(base+'styles/root.css',base+'alias.css'));run(app)
   for page in ('index.html','inline.html','cycle.html','failure.html','mutation.html'):run(app,base+page)
   if len(sys.argv)>2:
    p=subprocess.run([sys.argv[2],base],capture_output=True,text=True,timeout=120)
    assert p.returncode==0,p.stdout+p.stderr
    print(p.stdout,flush=True)
finally:hold.set();server.shutdown();server.server_close();thread.join()
print('PASS CSS import graphs')
