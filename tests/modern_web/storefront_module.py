# Aster | Replay a captured storefront bootstrap and encoded module | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Isolate the public entry module from CDN timing; report the first JS frame reached."""
import argparse
import gzip
import hashlib
from html.parser import HTMLParser
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
import json
from pathlib import Path
import re
import subprocess
import threading


class Bootstrap(HTMLParser):
    def __init__(self):
        super().__init__(convert_charrefs=False)
        self.inline=False
        self.config=None

    def handle_starttag(self,tag,attrs):
        if tag=='script':
            self.inline='src' not in dict(attrs) and 'type' not in dict(attrs)

    def handle_endtag(self,tag):
        if tag=='script':self.inline=False

    def handle_data(self,text):
        if self.inline and 'window.__NUXT__.config=' in text:self.config=text


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('binary','fonts','html','module_gzip','output'):
        p.add_argument(key,type=Path)
    args=p.parse_args()
    html=args.html.read_bytes()
    parsed=Bootstrap();parsed.feed(html.decode())
    if not parsed.config:raise ValueError('Nuxt bootstrap config missing')
    page=('<!doctype html><meta charset=utf-8><div id="__nuxt"></div><script>'+
          parsed.config+'</script><script type="module" src="/entry.js"></script>').encode()
    # Keep this independent of module success: a later exception must not erase
    # evidence that the real module registered its constructor.
    page+=b'''<script>addEventListener("load",()=>{
      document.title="registry:"+typeof globalThis.customElements?.get("heat-map-filter");
    });</script>'''
    module=args.module_gzip.read_bytes()
    requests=[]
    missing=[]
    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):
            if self.path not in ('/','/entry.js'):
                missing.append(self.path);self.send_error(404);return
            main=self.path=='/entry.js'
            data=module if main else page
            self.send_response(200);self.send_header('Content-Type','text/javascript' if main else 'text/html')
            if main:self.send_header('Content-Encoding','gzip')
            self.send_header('Content-Length',str(len(data)));self.end_headers()
            self.wfile.write(data);requests.append(self.path)
        def log_message(self,*_):pass
    server=ThreadingHTTPServer(('127.0.0.1',0),Handler)
    thread=threading.Thread(target=server.serve_forever,daemon=True);thread.start()
    try:
        run=subprocess.run([args.binary,'--app',args.fonts,'--entry',f'http://127.0.0.1:{server.server_port}/',
                    '--budget-mib','unlimited','--backend','cairo','--headless','--viewport','320x176',
                    '--run-ms','3500','--trace-navigation'],capture_output=True,text=True,timeout=25)
    finally:
        server.shutdown();server.server_close();thread.join()
    if '/entry.js' not in requests:raise ValueError('Module response was not delivered')
    log=run.stderr+run.stdout
    args.output.mkdir(parents=True,exist_ok=True)
    (args.output/'host.log').write_text(log)
    if run.returncode not in (0,1) or not re.search(r'^status=ok ',log,re.M):
        raise RuntimeError(log)
    first=re.search(r'^JS: (.+)(?:\n\s+at ([^\n]+))?',log,re.M)
    row={'page_sha256':hashlib.sha256(html).hexdigest(),'config_sha256':hashlib.sha256(parsed.config.encode()).hexdigest(),
         'transfer_bytes':len(module),'decoded_bytes':len(gzip.decompress(module)),
         'module_sha256':hashlib.sha256(gzip.decompress(module)).hexdigest(),'requests':requests,
         'registered_constructor':bool(re.search(r'^document nodes=.* title=registry:function$',log,re.M)),
         'missing_resources':missing,'first_error':first[1] if first else None,'frame':first[2] if first else None}
    (args.output/'results.json').write_text(json.dumps(row,indent=2)+'\n')
    print(json.dumps(row))


if __name__=='__main__':
    main()
