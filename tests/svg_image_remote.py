#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""HTTP SVG MIME, redirect, resource isolation, policy and C/JS lifecycle."""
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

host, native, fixtures, *backends = sys.argv[1:]
fixtures = Path(fixtures)
requests = []
svg = (fixtures / 'isolation.svg').read_text().replace('href="#half"', 'href="icon.svg#half"').encode()
script = '''<!doctype html><body><script>
function check(v,m){if(!v)throw Error(m)}
function image(url,success=true){return new Promise((resolve,reject)=>{let i=new Image();
 i.onload=()=>success?resolve(i):reject(Error('unexpected load '+url));
 i.onerror=()=>success?reject(Error('image error '+url)):resolve(i);i.src=url})}
(async()=>{
 let base=BASE;
 let first=await image(base+'redirect.svg#chosen');check(first.naturalWidth===40&&first.naturalHeight===20,'SVG natural size');
 check(first.currentSrc===base+'redirect.svg#chosen','currentSrc is requested URL');
 let cached=await image(base+'redirect.svg#chosen');check(cached.complete,'cache completion');
 for(const type of ['image/svg+xml','IMAGE/SVG+XML','image/svg+xml; charset=utf-8'])await image(base+'mime.svg?type='+encodeURIComponent(type));
 for(const type of ['application/xml','text/xml','image/png','application/octet-stream',''])await image(base+'mime.svg?type='+encodeURIComponent(type),false);
 await image(base+'broken.svg',false);await image(base+'missing.svg',false);await image(base+'file-redirect.svg',false);
 await new Promise((resolve,reject)=>{let i=new Image();i.onload=()=>i.naturalWidth===60?resolve():reject(Error('stale image'));i.onerror=reject;
   i.src=base+'slow.svg';setTimeout(()=>i.src=base+'responsive.svg',5)});
 let local=await image('file:///badge.svg',LOCAL_ALLOWED);check(local.naturalWidth===(LOCAL_ALLOWED?40:0),'local policy');
 console.log('REMOTE_SVG_PASS');
})().catch(e=>console.error(e.message));</script>'''

class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass
    def do_GET(self):
        url = urllib.parse.urlsplit(self.path)
        requests.append(url.path)
        name = url.path.rsplit('/', 1)[-1]
        try:
            if name in ('redirect.svg', 'file-redirect.svg'):
                self.send_response(302)
                self.send_header('Location', '/assets/icon.svg' if name == 'redirect.svg' else 'file:///badge.svg')
                self.send_header('Content-Length', '0')
                self.end_headers()
                return
            content_type = 'image/svg+xml'
            if name in ('index.html', 'denied.html'):
                body = script.replace('BASE', json.dumps(base)).replace('LOCAL_ALLOWED', 'false' if name == 'denied.html' else 'true').encode()
                content_type = 'text/html; charset=utf-8'
            elif name in ('icon.svg', 'mime.svg', 'slow.svg'):
                body = svg
                if name == 'slow.svg':
                    time.sleep(.1)
                if name == 'mime.svg':
                    content_type = urllib.parse.parse_qs(url.query, keep_blank_values=True)['type'][0]
            elif name in ('responsive.svg', 'broken.svg'):
                body = (fixtures / name).read_bytes()
            else:
                self.send_error(404)
                return
            self.send_response(200)
            if content_type:
                self.send_header('Content-Type', content_type)
            self.send_header('Content-Length', str(len(body)))
            self.end_headers()
            self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError):
            pass

server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Handler)
base = f'http://127.0.0.1:{server.server_port}/pages/'
thread = threading.Thread(target=server.serve_forever, daemon=True)
thread.start()
def run(app, entry=None, flags=(), marker='REMOTE_SVG_PASS'):
    command = [host, '--app', str(app), '--run-ms', '1200', '--stack-limit', '2097152', *flags]
    if entry:
        command += ['--entry', entry]
    process = subprocess.run(command, capture_output=True, text=True, timeout=15)
    rows = [json.loads(line) for line in process.stdout.splitlines()]
    terminal = [r for r in rows if r.get('kind') == 'result'][-1]
    messages = [r['message'] for r in rows if r.get('kind') == 'console']
    assert process.returncode == 0 and terminal['status'] == 'ok' and not terminal['exceptions'], process.stdout + process.stderr
    assert terminal['closed_live'] == terminal['instance_live'] and marker in messages, process.stdout
    print(json.dumps({'entry': entry, 'flags': flags, 'messages': messages, 'result': terminal}))
try:
    for backend in backends:
        subprocess.run([native, str(fixtures), base, backend], check=True, timeout=45)
    with tempfile.TemporaryDirectory(prefix='aster-svg-http-') as tmp:
        app = Path(tmp) / 'app'
        shutil.copytree(fixtures, app)
        (app / 'index.html').write_text(script.replace('BASE', json.dumps(base)).replace('LOCAL_ALLOWED', 'true'))
        package = Path(tmp) / 'app.astp'
        with zipfile.ZipFile(package, 'w', compression=zipfile.ZIP_DEFLATED) as archive:
            for file in app.iterdir():
                if file.is_file():
                    archive.write(file, file.name)
        for path in (app, package):
            run(path)
            run(path, base+'denied.html', ('--deny-remote-local',))
        for flags in (('--deny-network',), ('--deny-remote-resources',)):
            (app / 'index.html').write_text('<script>let i=new Image();i.onerror=()=>console.log("DENIED_SVG_PASS");i.src='+json.dumps(base+'mime.svg?type=image/svg+xml')+'</script>')
            run(app, flags=flags, marker='DENIED_SVG_PASS')
    assert not any('forbidden' in path for path in requests), requests
finally:
    server.shutdown()
    server.server_close()
    thread.join()
print('PASS remote SVG: MIME gating, requested/final URL semantics, no nested requests, cache/replacement/close and local/network policies')
