# Aster | Cookies across document and transport | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Observe a same-origin settings page and request headers on a fresh loopback origin."""
import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading

PAGE="""<!doctype html><meta charset=utf-8><title>Store settings</title>
<style>body{margin:20px;font:18px sans-serif;color:#192d35;background:white}
h1{font-size:24px}#result{box-sizing:border-box;width:260px;height:65px;padding:15px;background:#e9bd87}
#result.updated{background:#65ae91}</style>
<h1>Store settings</h1><p id=result>Loading preferences</p><script>
window.__wptResults=[];
function record(name,passed){__wptResults.push({name,passed});}
function tokens(){return typeof document.cookie==='string'?document.cookie.split(/; */):[];}
(async()=>{
  try{
    record('document.cookie returns a string',typeof document.cookie==='string');
    record('HTML response preference is readable',tokens().includes('language=en'));
    record('only the script-visible response cookie appears',tokens().join(';')==='language=en');
    document.cookie='shade=blue; Path=/shop';
    record('two visible preferences coexist',tokens().includes('shade=blue')&&tokens().includes('language=en'));
    const inspect=async(path,init)=>await (await fetch(path,init)).json();
    const inside=await inspect('/shop/echo');
    record('same-origin GET includes the script preference',inside.includes('shade=blue'));
    record('same-origin GET includes the HTTP-only session',inside.includes('service=ready'));
    const outside=await inspect('/catalog/echo');
    record('path restriction preserves only root cookies',outside.join(';')==='language=en;service=ready');
    const omitted=await inspect('/shop/omit',{credentials:'omit'});
    record('omit drops credentials and its response cookie',omitted.length===0 && !tokens().includes('temp=1'));
    const response=await fetch('/shop/update');
    await response.text();
    record('fetch response updates document.cookie',tokens().includes('edition=2'));
    record('Set-Cookie stays outside readable response headers',response.headers.get('Set-Cookie')===null);
    document.cookie='shade=; Path=/shop; Max-Age=0';
    const end=await inspect('/shop/done');
    record('expiry removes one cookie and retains the others',end.join(';')==='edition=2;language=en;service=ready');
    const indicator=document.querySelector('#result');
    const updated=tokens().includes('edition=2');
    indicator.textContent=updated?'Edition 2':'Edition missing';
    if(updated)indicator.className='updated';
  }catch(error){record('scenario finished without an exception',false);console.log(String(error));}
  window.__wptFinished=true;
  console.log('__COOKIE__'+JSON.stringify(__wptResults));
})();
</script>"""


class Store(BaseHTTPRequestHandler):
    def do_GET(self):
        cookies=sorted(pair.strip() for pair in self.headers.get('Cookie','').split(';') if pair.strip())
        path=self.path
        headers=[]
        if path=='/shop/index.html':
            body=PAGE.encode()
            content_type='text/html; charset=utf-8'
            headers=['language=en; Path=/','service=ready; Path=/; HttpOnly']
        elif path in ('/shop/echo','/catalog/echo','/shop/omit','/shop/update','/shop/done'):
            self.server.requests.append({'path':path,'cookies':cookies})
            body=json.dumps(cookies).encode()
            content_type='application/json'
            if path=='/shop/omit':headers=['temp=1; Path=/']
            if path=='/shop/update':headers=['edition=2; Path=/']
        else:
            self.send_error(404);return
        self.send_response(200)
        for value in headers:self.send_header('Set-Cookie',value)
        self.send_header('Content-Type',content_type)
        self.send_header('Content-Length',str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self,*args):
        pass


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('engine',choices=('aster','blink','webkit'))
    for arg in ('binary','app','output'):p.add_argument(arg,type=Path)
    p.add_argument('--frame',type=Path,help='Save a window screenshot. For Aster, pass aster_view_demo.')
    p.add_argument('--backend',choices=('roman','cairo','thorvg'),default='cairo')
    args=p.parse_args()
    with ThreadingHTTPServer(('127.0.0.1',0),Store) as server,tempfile.TemporaryDirectory() as tmp:
        server.requests=[]
        thread=threading.Thread(target=server.serve_forever,daemon=True);thread.start()
        url='http://127.0.0.1:'+str(server.server_port)+'/shop/index.html'
        env=os.environ.copy()
        if args.frame:
            args.frame.parent.mkdir(parents=True,exist_ok=True)
            env.update(ASTER_REFERENCE_PNG=str(args.frame.resolve()),ASTER_REFERENCE_VIEWPORT='360x180')
        if args.engine=='aster':
            cmd=[args.binary,'--app',args.app,'--entry',url,'--run-ms','5000']
            if args.frame:cmd.extend(['--backend',args.backend,'--viewport','360x180','--dump',Path(tmp)/'frame.argb'])
            else:cmd.extend(['--stack-limit','4194304'])
        elif args.engine=='blink':cmd=['node',Path(__file__).resolve().parents[2]/'tools/chromium_reference.mjs',args.binary,url]
        else:cmd=[args.binary,url]
        try:
            run=subprocess.run(cmd,capture_output=True,text=True,env=env,timeout=40)
        finally:server.shutdown();thread.join()
        if args.engine=='aster' and args.frame:
            from PIL import Image
            frame=Image.frombytes('RGBA',(360,180),(Path(tmp)/'frame.argb').read_bytes(),'raw','BGRA')
            frame.convert('RGB').save(args.frame)
    if args.engine=='aster' and args.frame:
        observations=next((json.loads(line[10:]) for line in run.stderr.splitlines() if line.startswith('__COOKIE__')),[])
    elif args.engine=='aster':
        rows=[json.loads(line) for line in run.stdout.splitlines()]
        reports=[r['message'][10:] for r in rows if r['kind']=='console' and r['message'].startswith('__COOKIE__')]
        observations=json.loads(reports[0]) if reports else []
    else:observations=json.loads(run.stdout)['results'] if run.stdout else []
    result=dict(engine=args.engine,observations=observations,requests=server.requests,exit=run.returncode)
    if args.frame:
        from PIL import Image
        with Image.open(args.frame) as im:
            patch=im.convert('RGB').resize((360,180)).crop((215,90,260,100))
            result['updated_badge']=patch.getcolors(1)==[(patch.width*patch.height,(101,174,145))]
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(result,indent=2)+'\n')
    print(args.engine,sum(r['passed'] for r in observations),'/',len(observations),'observations,',len(server.requests),'requests')
    passed=(len(observations)==11 and all(r['passed'] for r in observations) and
            len(server.requests)==5 and not run.returncode and result.get('updated_badge',True))
    if not passed:print(run.stderr,run.stdout,sep='\n',file=sys.stderr)
    return 0 if passed else 1


if __name__=='__main__':raise SystemExit(main())
