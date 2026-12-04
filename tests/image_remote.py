# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Real remote PNG and document provenance; deterministic local HTTP server."""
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

host, native, fixtures = sys.argv[1:]
fixtures = Path(fixtures)
SCRIPT = '''<!doctype html><meta charset=utf-8><body><img id=initial src="slow.png"><script>
function check(v,m){if(!v)throw Error(m)}
addEventListener('load',()=>{check(initial.complete && initial.naturalWidth===2,'load must await image');console.log('WINDOW_IMAGE_PASS')});
function loadImage(path,ok=true){return new Promise((resolve,reject)=>{let image=new Image();
 image.onload=()=>ok?resolve(image):reject(Error('unexpected image load '+path));
 image.onerror=()=>ok?reject(Error('failed image '+path)):resolve(image);image.src=path;});}
(async()=>{
 let first=await loadImage('redirect.png');check(first.naturalWidth===2 && first.naturalHeight===2,'PNG dimensions');
 let jpeg=await loadImage('progressive.jpg');check(jpeg.naturalWidth===32 && jpeg.naturalHeight===24,'progressive JPEG');
 let oriented=await loadImage('orient-6-le.jpg');check(oriented.naturalWidth===24 && oriented.naturalHeight===32,'EXIF natural dimensions');
 let sniffed=await loadImage('misnamed.png');check(sniffed.naturalWidth===32,'content sniffing');
 await loadImage('no-eoi.jpg',false);await loadImage('image.gif',false);
 let cached=await loadImage('redirect.png');check(cached.complete && cached.naturalWidth===2,'cached image');
 await loadImage('missing.png',false);await loadImage('invalid.png',false);await loadImage('file-redirect.png',false);
 await new Promise((resolve,reject)=>{let i=new Image(),count=0;i.onload=()=>{++count;
   if(i.naturalWidth!==80 || count!==1)reject(Error('stale src completion'));else resolve();};i.onerror=reject;
   i.src='slow.png?replacement';setTimeout(()=>i.src='wide.png',10);});
 let local=await loadImage('file:///pixels.png',LOCAL_ALLOWED);
 check(local.naturalWidth===(LOCAL_ALLOWED?2:0),'local resource permission');
 console.log('REMOTE_IMAGE_PASS');
})().catch(e=>console.error(e.message));
</script>'''

class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass
    def do_GET(self):
        path = urllib.parse.urlsplit(self.path).path
        name = path.rsplit('/', 1)[-1]
        try:
            if name in ('redirect.png', 'file-redirect.png'):
                self.send_response(302)
                self.send_header('Location', 'pixels.png' if name == 'redirect.png' else 'file:///pixels.png')
                self.send_header('Content-Length', '0')
                self.end_headers()
                return
            if name == 'slow.png':
                time.sleep(.1)
                name = 'pixels.png'
            if name in ('index.html', 'denied.html'):
                data = SCRIPT.replace('LOCAL_ALLOWED', 'false' if name == 'denied.html' else 'true').encode()
                content_type = 'text/html; charset=utf-8'
            elif (fixtures / name).is_file():
                data = (fixtures / name).read_bytes()
                content_type = 'image/jpeg' if name.endswith('.jpg') else 'image/png'
            else:
                self.send_error(404)
                return
            self.send_response(200)
            self.send_header('Content-Type', content_type)
            self.send_header('Content-Length', str(len(data)))
            self.end_headers()
            self.wfile.write(data)
        except (BrokenPipeError, ConnectionResetError):
            pass

server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Handler)
thread = threading.Thread(target=server.serve_forever, daemon=True)
thread.start()
base = f'http://127.0.0.1:{server.server_port}/pages/'
def run(app, entry=None, flags=(), expected=()):
    command = [host, '--app', str(app), '--run-ms', '3000', '--stack-limit', '2097152', *flags]
    if entry:
        command += ['--entry', entry]
    result = subprocess.run(command, capture_output=True, text=True, timeout=15)
    rows = [json.loads(line) for line in result.stdout.splitlines()]
    terminal = [r for r in rows if r.get('kind') == 'result'][-1]
    messages = [r['message'] for r in rows if r.get('kind') == 'console']
    assert result.returncode == 0 and terminal['status'] == 'ok' and not terminal['exceptions'], result.stdout + result.stderr
    assert terminal['closed_live'] == terminal['instance_live'], result.stdout
    assert all(message in messages for message in expected), result.stdout
    print(json.dumps({'entry': entry, 'flags': list(flags), 'messages': messages, 'result': terminal}))
try:
    subprocess.run([native, str(fixtures), base], check=True, timeout=90)
    with tempfile.TemporaryDirectory(prefix='aster-remote-image-') as tmp:
        app = Path(tmp) / 'app'
        shutil.copytree(fixtures, app)
        package = Path(tmp) / 'app.astp'
        with zipfile.ZipFile(package, 'w', compression=zipfile.ZIP_DEFLATED) as archive:
            for file in app.iterdir():
                archive.write(file, file.name)
        for root in (app, package):
            run(root, base + 'index.html', expected=('REMOTE_IMAGE_PASS', 'WINDOW_IMAGE_PASS'))
            run(root, base + 'denied.html', flags=('--deny-remote-local',), expected=('REMOTE_IMAGE_PASS', 'WINDOW_IMAGE_PASS'))
        # A local document can request an HTTP image; the same URL is denied by either policy.
        for flags in ((), ('--deny-network',), ('--deny-remote-resources',)):
            event = 'error' if flags else 'load'
            (app / 'index.html').write_text(f'''<!doctype html><body><script>
let i=new Image();i.on{event}=()=>console.log('LOCAL_REMOTE_IMAGE_PASS');
i.on{'load' if flags else 'error'}=()=>console.error('wrong policy outcome');
i.src={json.dumps(base + 'pixels.png')};</script>''')
            run(app, flags=flags, expected=('LOCAL_REMOTE_IMAGE_PASS',))
finally:
    server.shutdown()
    server.server_close()
    thread.join()
print('PASS remote PNG,redirect,cache,src replacement,window load,local permission,directory/package')
