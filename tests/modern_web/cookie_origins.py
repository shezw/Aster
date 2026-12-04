# Aster | Observe credential modes across two loopback origins | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Use two ports on one host to distinguish cookie site, origin, and path rules."""
import argparse
from contextlib import ExitStack
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import subprocess
import sys
import threading

HTML="""<!doctype html><title>Catalog preference</title><link rel=stylesheet href=/catalog/theme.css>
<script>
(async()=>{
 const remote='PARTNER',results=[];
 const check=(name,passed)=>results.push({name,passed});
 try{
   check('redirect response stored before document script',document.cookie==='pref=blue');
   const anon=await fetch(remote+'/read');
   check('default credentials excluded at another port',anon.type==='cors' && (await anon.text())==='none');
   const shared=await fetch(remote+'/share',{credentials:'include'});
   check('credentialed CORS GET uses the host cookie',shared.type==='cors' && (await shared.text())==='blue');
   check('CORS exposes declared headers only',shared.headers.get('x-label')==='catalog' && shared.headers.get('x-private')===null);
   check('credentialed response updates document cookie',document.cookie.includes('edition=2'));
   let denied=false;try{await fetch(remote+'/refuse',{credentials:'include'});}catch(e){denied=e instanceof TypeError;}
   check('unapproved credentialed response is unreadable',denied);
   const opaque=await fetch(remote+'/public',{mode:'no-cors',credentials:'include'});
   check('opaque response has no visible metadata or body',opaque.type==='opaque' && opaque.url==='' &&
     opaque.status===0 && opaque.headers.get('x-label')===null && (await opaque.text())==='');
   const anonymous=await fetch(remote+'/wildcard',{credentials:'omit'});
   check('anonymous CORS allows wildcard origin and exposure',anonymous.type==='cors' &&
     anonymous.headers.get('x-label')==='catalog' && anonymous.headers.get('set-cookie')===null);
   let wildcard=false;try{await fetch(remote+'/wildcard',{credentials:'include'});}catch(e){wildcard=e instanceof TypeError;}
   check('credentialed CORS requires an explicit origin',wildcard);
   let absent=false;try{await fetch(remote+'/refuse');}catch(e){absent=e instanceof TypeError;}
   check('anonymous CORS also checks response permission',absent);
   const req=new Request(remote+'/probe',{mode:'no-cors',headers:{Accept:'text/plain','X-Label':'no',Range:'bytes=0-5'}});
   req.headers.set('content-type','application/json');req.headers.set('content-language','en');
   req.headers.append('accept','a'.repeat(127));req.headers.set('x-label','other');
   let method=false;try{new Request(req,{method:'PUT'});}catch(e){method=e instanceof TypeError;}
   check('no-cors method and header guard',method && req.headers.get('accept')==='text/plain' &&
     req.headers.get('content-type')===null && req.headers.get('x-label')===null &&
     req.headers.get('range')===null && req.clone().headers.get('content-language')==='en');
   const bare=await fetch(req);
   check('opaque filtering also applies without included credentials',bare.type==='opaque' && bare.body===null);
   const redirect=await fetch(remote+'/relay',{credentials:'include'});
   check('credentialed redirect follows to an approved final resource',redirect.redirected &&
     redirect.type==='cors' && redirect.url===remote+'/share' && (await redirect.text())==='blue');
   const hidden=await fetch(remote+'/relay',{mode:'no-cors'});
   check('opaque redirect hides the final URL and redirect count',hidden.type==='opaque' && !hidden.redirected && hidden.url==='');
   const echo=await fetch('/catalog/check');
   check('same-origin document and resource share preferences',(await echo.text())==='blue');
 }catch(e){results.push({name:'scenario completed',passed:false,error:String(e)});}
 globalThis.__wptResults=results;globalThis.__wptFinished=true;console.log('__ORIGINS__'+JSON.stringify(results));
})();
</script>"""


class Origin(BaseHTTPRequestHandler):
    def do_GET(self):
        path=self.path
        cookies={s.strip() for s in self.headers.get('cookie','').split(';') if s.strip()}
        event=dict(path=path,cookies=sorted(cookies),origin=self.headers.get('origin'))
        if path=='/probe':
            event.update({k:self.headers.get(k) for k in ('accept','content-language','range','x-label')})
        self.server.events.append(event)
        code=200;body=b'';mime='text/plain';headers=[]
        if path=='/entry':
            code=302;headers=[('Location','/catalog/index.html'),('Set-Cookie','pref=blue; Path=/')]
        elif path=='/catalog/index.html':
            body=HTML.replace('PARTNER',self.server.partner).encode();mime='text/html'
        elif path=='/catalog/theme.css':
            body=b'body{color:#176349}';mime='text/css'
        elif path=='/relay':
            code=302;headers=[('Location','/share'),('Access-Control-Allow-Origin',self.server.partner),
                              ('Access-Control-Allow-Credentials','true')]
        elif path=='/wildcard':
            headers=[('Access-Control-Allow-Origin','*'),('Access-Control-Expose-Headers','*'),('x-label','catalog')]
        elif path in ('/read','/share','/refuse','/public','/catalog/check','/probe'):
            body=b'blue' if 'pref=blue' in cookies else b'none'
            if path in ('/share','/read'):
                headers=[('Access-Control-Allow-Origin',self.server.partner),('Access-Control-Allow-Credentials','true'),
                         ('Access-Control-Expose-Headers','x-label'),('x-label','catalog'),('x-private','internal')]
            if path=='/share':headers.append(('Set-Cookie','edition=2; Path=/'))
        else:code=404
        self.send_response(code)
        for key,value in headers:self.send_header(key,value)
        self.send_header('Content-Type',mime);self.send_header('Content-Length',str(len(body)));self.end_headers()
        if body:self.wfile.write(body)

    def log_message(self,*args):pass


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('engine',choices=('aster','blink','webkit'))
    for key in ('binary','app','output'):p.add_argument(key,type=Path)
    args=p.parse_args()
    with ExitStack() as stack:
        servers=[stack.enter_context(ThreadingHTTPServer(('127.0.0.1',0),Origin)) for _ in range(2)]
        urls=['http://127.0.0.1:'+str(s.server_port) for s in servers]
        for i,s in enumerate(servers):
            s.events=[];s.partner=urls[1-i]
            thread=threading.Thread(target=s.serve_forever,daemon=True);thread.start()
            stack.callback(thread.join);stack.callback(s.shutdown)
        url=urls[0]+'/entry'
        cmd=([args.binary,'--app',args.app,'--entry',url,'--run-ms','5000','--stack-limit','4194304'] if args.engine=='aster' else
             ['node',Path(__file__).resolve().parents[2]/'tools/chromium_reference.mjs',args.binary,url]
             if args.engine=='blink' else [args.binary,url])
        run=subprocess.run(cmd,capture_output=True,text=True,timeout=45)
    if args.engine=='aster':
        log=[json.loads(s) for s in run.stdout.splitlines()]
        observations=next((json.loads(r['message'][11:]) for r in log
                           if r['kind']=='console' and r['message'].startswith('__ORIGINS__')),[])
    else:observations=json.loads(run.stdout)['results']
    first,second=[[dict(e,origin='document' if e['origin']==urls[0] else e['origin']) for e in s.events] for s in servers]
    # The stylesheet may start after the scripted updates and still carries pref.
    def has(events,path,cookie):
        return any(e['path']==path and cookie in e['cookies'] for e in events)
    wire=(has(first,'/catalog/theme.css','pref=blue') and has(second,'/share','pref=blue') and
          any(e['path']=='/share' and e['origin']=='document' for e in second) and
          any(e['path']=='/read' and not e['cookies'] and e['origin']=='document' for e in second) and
          any(e['path']=='/probe' and not e['cookies'] and e['accept']=='text/plain' and
              e['content-language']=='en' and e['range'] is None and e['x-label'] is None for e in second))
    result=dict(engine=args.engine,observations=observations,servers=[first,second],wire=wire,exit=run.returncode)
    args.output.parent.mkdir(parents=True,exist_ok=True);args.output.write_text(json.dumps(result,indent=2)+'\n')
    print(args.engine,sum(r['passed'] for r in observations),'/',len(observations),'wire',wire)
    passed=wire and len(observations)==15 and all(r['passed'] for r in observations) and not run.returncode
    if not passed:print(run.stderr,run.stdout,sep='\n',file=sys.stderr)
    return 0 if passed else 1


if __name__=='__main__':raise SystemExit(main())
