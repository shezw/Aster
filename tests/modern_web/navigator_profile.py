# Aster | Compare document and fetch request identity to the Window profile | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import subprocess
import threading

PAGE="""<!doctype html><meta charset=utf-8><title>Catalog preferences</title>
<h1>Catalog preferences</h1><p id=edition>Loading edition</p>
<script>(async()=>{
 const rows=[],check=(name,passed,details)=>rows.push({name,passed:Boolean(passed),details});
 try{
   const n=window.navigator;
   check('Navigator is available',n && n instanceof Navigator && Object.prototype.toString.call(n)==='[object Navigator]');
   const reply=await (await fetch('/profile')).json();
   check('entry and fetch identify the same client',n.userAgent.length && reply.agent===n.userAgent && reply.entry.agent===n.userAgent);
   const first=s=>s.split(',')[0].split(';')[0].toLowerCase();
   check('entry and fetch negotiate the preferred language',first(reply.language)===n.language.toLowerCase() &&
     first(reply.entry.language)===n.language.toLowerCase());
   const languages=n.languages;
   const languageState={first:languages[0]===n.language,frozen:Object.isFrozen(languages),stable:n.languages===languages};
   check('frozen language preference',languageState.first && languageState.frozen && languageState.stable,languageState);
   const desc=Object.getOwnPropertyDescriptor(Navigator.prototype,'userAgent');
   let denied=false;try{desc.get.call({});}catch(e){denied=e instanceof TypeError;}
   check('branded readonly userAgent getter',denied && desc.enumerable && desc.configurable && desc.set===undefined);
   let illegal=false;try{new Navigator();}catch(e){illegal=e instanceof TypeError;}
   check('Navigator constructor rejects direct construction',illegal);
   const win=Object.getOwnPropertyDescriptor(window,'navigator');
   check('Window keeps the original navigator',win && win.get.call(window)===n && win.set===undefined);
   const original=n;globalThis.clientInformation=12;
   check('replacing clientInformation preserves navigator',window.clientInformation===12 && window.navigator===original);
   document.getElementById('edition').textContent='Catalog / '+n.language;
 }catch(e){rows.push({name:'profile completed',passed:false,error:String(e)});}
 globalThis.__wptResults=rows;globalThis.__wptFinished=true;
 console.log('__PROFILE__'+JSON.stringify(rows));
})();</script>"""

class Site(BaseHTTPRequestHandler):
    def do_GET(self):
        values=dict(agent=self.headers.get('user-agent',''),language=self.headers.get('accept-language',''))
        if self.path=='/':
            self.server.entry=values
            mime='text/html';body=PAGE.encode()
        elif self.path=='/profile':
            self.server.request_profile=values
            mime='application/json';body=json.dumps({**values,'entry':self.server.entry}).encode()
        else:
            self.send_error(404);return
        self.send_response(200);self.send_header('Content-Type',mime)
        self.send_header('Content-Length',str(len(body)));self.end_headers();self.wfile.write(body)
    def log_message(self,*args):pass

def main():
    p=argparse.ArgumentParser()
    p.add_argument('engine',choices=['aster','blink','webkit'])
    for name in ('binary','app','output'):p.add_argument(name,type=Path)
    p.add_argument('--language')
    a=p.parse_args()
    with ThreadingHTTPServer(('127.0.0.1',0),Site) as server:
        server.entry=server.request_profile=None
        worker=threading.Thread(target=server.serve_forever,daemon=True);worker.start()
        url='http://127.0.0.1:'+str(server.server_port)+'/'
        if a.engine=='aster':
            cmd=[a.binary,'--app',a.app,'--entry',url,'--stack-limit','4194304','--run-ms','3000']
            if a.language:cmd+=['--language',a.language]
        elif a.engine=='blink':cmd=['node',Path(__file__).resolve().parents[2]/'tools/chromium_reference.mjs',a.binary,url]
        else:cmd=[a.binary,url]
        try:run=subprocess.run(cmd,capture_output=True,text=True,timeout=35)
        finally:server.shutdown();worker.join()
    if a.engine=='aster':
        events=[json.loads(line) for line in run.stdout.splitlines()]
        rows=next((json.loads(e['message'][11:]) for e in events if e['kind']=='console' and e['message'].startswith('__PROFILE__')),[])
    else:rows=json.loads(run.stdout)['results'] if run.stdout else []
    passed=len(rows)==8 and all(item['passed'] for item in rows) and not run.returncode
    if a.language:passed=passed and server.entry and server.entry['language']==a.language
    info=dict(engine=a.engine,entry=server.entry,fetch=server.request_profile,rows=rows,exit=run.returncode)
    a.output.parent.mkdir(parents=True,exist_ok=True);a.output.write_text(json.dumps(info,indent=2)+'\n')
    print(a.engine,sum(r['passed'] for r in rows),'/',len(rows))
    if not passed:print(info,run.stderr)
    return 0 if passed else 1

if __name__=='__main__':raise SystemExit(main())
