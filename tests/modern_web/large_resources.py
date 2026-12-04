# Aster | A S T E R | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Check desktop resource and execution budgets through the normal entry point."""
import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import subprocess
import tempfile
import threading


def page(length):
    start = b'<!doctype html><title>Resource budget</title><!--'
    end = b'--><style>body{margin:0;background:#307050}</style><p>Document complete</p>'
    return start + b'x'*(length-len(start)-len(end))+end


class Site(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path=='/assets':
            kind='text/html'
            body=(b'<!doctype html><title>Large assets</title><link rel="stylesheet" href="style.css">'
                  b'<body><p id="message">Waiting</p><script src="script.js"></script>')
        elif self.path=='/style.css':
            kind='text/css'
            body=b'/*'+b'x'*818659+b'*/body{margin:0;background:#307050}'
        elif self.path=='/script.js':
            kind='text/javascript'
            body=b'/*'+b'x'*321448+b'*/document.getElementById("message").textContent="Blue"; console.log("SCRIPT_COMPLETE");'
        elif self.path.startswith('/header-bytes/'):
            # Send exactly this many bytes of parsed field names, values and
            # their two delimiters. The status line is accounted separately.
            target=int(self.path.rsplit('/',1)[1])
            body=page(200)
            fields=[('Content-Type','text/html'),('Content-Length',str(len(body))),('X-Padding','')]
            used=sum(len(name)+len(value)+2 for name,value in fields)
            fields[-1]=('X-Padding','x'*(target-used))
            self.send_response_only(200)
            for name,value in fields:
                self.send_header(name,value)
            self.end_headers()
            self.wfile.write(body)
            return
        elif self.path=='/header-count':
            kind='text/html'
            body=page(200)
        elif self.path=='/checkpoint':
            kind='text/html'
            body=b'''<!doctype html><style>body{margin:0}</style><body><script>
              const start=Date.now();let complete=false;
              setTimeout(()=>{if(!complete)console.error("timer ran inside checkpoint")},0);
              function step(){
                const slice=Date.now();while(Date.now()-slice<8){}
                if(Date.now()-start<1250)queueMicrotask(step);
                else{complete=true;document.body.style.backgroundColor="#307050";console.log("SCRIPT_COMPLETE")}
              }
              queueMicrotask(step);
            </script>'''
        elif self.path=='/too-large':
            self.send_response(200)
            self.send_header('Content-Length',str(16*1024*1024+1));self.end_headers();return
        elif self.path[1:].isdigit():
            kind='text/html'
            body=page(int(self.path[1:]))
        else:
            self.send_error(404);return
        self.send_response(200);self.send_header('Content-Type',kind)
        if self.path=='/header-count':
            for i in range(36):self.send_header(f'X-Field-{i}','small')
        self.send_header('Content-Length',str(len(body)));self.end_headers()
        try:
            self.wfile.write(body)
        except (ConnectionResetError,BrokenPipeError):
            pass

    def log_message(self,*_):
        pass


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('binary');p.add_argument('app');p.add_argument('--backend',default='cairo')
    p.add_argument('--baseline',action='store_true',help='expect the original 256 KiB desktop cap')
    p.add_argument('--output',type=Path)
    args=p.parse_args()
    results=[]
    cases=[('8','262144',True),('8','262145',False),('unlimited','373248',not args.baseline),
           ('unlimited','818659',not args.baseline),('unlimited','assets',not args.baseline),
           ('unlimited','too-large',False)]
    if not args.baseline:
        cases.extend((budget,path,budget=='unlimited') for path in ('header-count','checkpoint')
                     for budget in ('8','unlimited'))
        for budget,limit in [('8',8192),('16',8192),('unlimited',65536)]:
            cases.extend([(budget,f'header-bytes/{limit}',True),(budget,f'header-bytes/{limit+1}',False)])
        cases.append(('unlimited','header-bytes/9500',True))
    with tempfile.TemporaryDirectory() as temp, ThreadingHTTPServer(('127.0.0.1',0),Site) as server:
        thread=threading.Thread(target=server.serve_forever,daemon=True);thread.start()
        try:
            for i,(budget,path,want) in enumerate(cases):
                dump=Path(temp)/str(i)
                proc=subprocess.run([args.binary,'--app',args.app,'--entry',f'http://127.0.0.1:{server.server_port}/{path}',
                    '--meditation','--backend',args.backend,'--budget-mib',budget,'--viewport','200x100','--run-ms','280',
                    '--cache-dir','', '--dump',str(dump)],capture_output=True,text=True,timeout=15)
                pixel=None
                if dump.is_file():
                    data=dump.read_bytes();pixel=int.from_bytes(data[-4:],'little')
                loaded=proc.returncode==0 and pixel==0xff307050 and (path not in ('assets','checkpoint') or 'SCRIPT_COMPLETE' in proc.stderr)
                refused=proc.returncode==1 and 'status=limit exceeded' in proc.stdout and not dump.exists()
                results.append(dict(budget=budget,path=path,expected_loaded=want,loaded=loaded,
                                    refused=refused,pixel=pixel,passed=loaded if want else refused,
                                    host=proc.stdout.strip()))
        finally:
            server.shutdown();thread.join()
    if args.output:args.output.write_text(json.dumps(results,indent=2)+'\n')
    for row in results:print(row['budget'],row['path'],row['passed'],row['host'].split(' exceptions=')[0])
    return int(not all(r['passed'] for r in results))


if __name__=='__main__':
    raise SystemExit(main())
