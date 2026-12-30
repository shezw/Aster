# Aster | Wire-format and submitted pixels after an intersection notification | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
import json
import math
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory
import threading
from PIL import Image
from govuk_task import packet

class Handler(BaseHTTPRequestHandler):
    def send(self,status,body,mime):
        self.send_response(status);self.send_header('Content-Type',mime)
        self.send_header('Content-Length',str(len(body)));self.end_headers();self.wfile.write(body)
    def do_GET(self):
        if self.path=='/':self.send(200,Path(__file__).with_name('intersection_form.html').read_bytes(),'text/html')
        else:self.send(404,b'','text/plain')
    def do_POST(self):
        body=self.rfile.read(int(self.headers['Content-Length']))
        m=re.fullmatch(r'multipart/form-data;\s*boundary=([a-zA-Z0-9\x27+_-]{27,70})',self.headers.get('Content-Type',''))
        ok=False
        if m:
            boundary=m[1].encode()
            parts=[(b'q',b'grid'),(b'event',b'ok'),(b'q',b'second'),(b'n%22%0D%0Ax',b'a\r\nb\r\nc\r\nd')]
            pieces=[b'Content-Disposition: form-data; name="'+k+b'"\r\n\r\n'+v for k,v in parts]
            pieces.append(b'Content-Disposition: form-data; name="file"; filename="f%22%0Dx.bin"\r\nContent-Type: application/octet-stream\r\n\r\n\x00\xff\r\n')
            expected=b''.join(b'--'+boundary+b'\r\n'+p+b'\r\n' for p in pieces)+b'--'+boundary+b'--\r\n'
            ok=expected==body
        self.server.requests.append(dict(path=self.path,bytes=len(body),exactBody=ok,boundary=m[1] if m else None))
        self.send(200 if ok else 400,b'{}','application/json')
    def log_message(self,*args):pass

def main():
    p=argparse.ArgumentParser()
    for name in ('binary','app','output'):p.add_argument(name,type=Path)
    p.add_argument('--backend',choices=('roman','cairo','thorvg'),required=True)
    args=p.parse_args();args.output.mkdir(parents=True,exist_ok=True)
    with ThreadingHTTPServer(('127.0.0.1',0),Handler) as server,TemporaryDirectory() as tmp:
        server.requests=[];thread=threading.Thread(target=server.serve_forever,daemon=True);thread.start()
        root=Path(tmp);replay=root/'input'
        replay.write_bytes(packet(1,15,13,0)+packet(0,25,15,650)+packet(2,25,15,700)+packet(1,26,16,2000))
        try:
            proc=subprocess.run([args.binary,'--app',args.app,'--entry',f'http://127.0.0.1:{server.server_port}/',
                '--viewport','200x95','--backend',args.backend,'--budget-mib','8','--timed-replay',replay,
                '--run-ms','2200','--trace-navigation','--replay-checkpoints',root],capture_output=True,text=True,timeout=30)
        finally:server.shutdown();thread.join()
        log=proc.stdout+proc.stderr;(args.output/'session.log').write_text(log)
        result=dict(requests=server.requests,frames={})
        for n,label in [(1,'before'),(4,'after')]:
            raw=(root/f'{n}.argb').read_bytes();scale=math.isqrt(len(raw)//(200*95*4))
            frame=Image.frombytes('RGBA',(200*scale,95*scale),raw,'raw','BGRA').convert('RGB')
            frame.save(args.output/(label+'.png'))
            result['frames'][label]=[frame.getpixel((115*scale,y*scale)) for y in (17,53)]
        match=re.search(r'^IO_FORM (.+)$',log,re.M)
        result['observations']=json.loads(match[1]) if match else []
        result['passed']=(proc.returncode==0 and 'title=Delivered' in log and 'exceptions=0' in log and
            [r['path'] for r in server.requests]==['/fetch','/xhr'] and all(r['exactBody'] for r in server.requests) and
            len(set(r['boundary'] for r in server.requests))==2 and
            result['observations']==[[False,0],[True,1]] and
            result['frames']=={'before':[(204,204,204)]*2,'after':[(185,61,44),(42,132,54)]})
        print(json.dumps(result));return int(not result['passed'])

if __name__=='__main__':raise SystemExit(main())
