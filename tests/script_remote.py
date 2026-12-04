# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Controlled HTTP gates prove parser suspension without blocking the event loop."""
import http.server
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import urllib.parse
import zipfile

host = sys.argv[1]
gates = {name: threading.Event() for name in ('block', 'defer2', 'async', 'adopt')}
def page(base=''):
    return '''<!doctype html><meta charset=utf-8><body><script>
var order=[],base=BASE;
function check(v,m){if(!v){globalThis.__scriptFailed=true;globalThis.__wptResults=[{name:m,passed:false,error:m}];globalThis.__wptFinished=true;throw Error(m)}}
document.addEventListener('DOMContentLoaded',()=>{
 check(order.indexOf('tail')<order.indexOf('defer1'),'defer before parser end');
 check(order.indexOf('defer1')<order.indexOf('defer2'),'defer source order');
 check(!order.includes('async'),'async gate released early');order.push('DCL');fetch(base+'release-async');});
addEventListener('load',()=>{check(order.indexOf('async')>order.indexOf('DCL'),'load await async');check(!globalThis.__scriptFailed,'earlier script assertion');globalThis.__wptResults=[{name:'remote script order',passed:true,order:order.slice()}];globalThis.__wptFinished=true;console.log('REMOTE_SCRIPT_PASS='+JSON.stringify(order));});
setTimeout(()=>{order.push('timer');fetch(base+'release-block');},0);
</script>
<script id=block src="ASSETredirect.js"></script>
<script defer src="ASSETdefer1.js"></script><script defer src="ASSETdefer2.js"></script><script async src="ASSETasync.js"></script>
<!-- PADDING -->
<p id=tail>尾部</p><script>
check(document.getElementById('written') && document.getElementById('deep') && document.getElementById('write2'),'document.write lost');
check(order.indexOf('block')<order.indexOf('nested') && order.indexOf('nested')<order.length,'nested order');
order.push('tail');
</script>'''.replace('BASE', json.dumps(base)).replace('ASSET', base).replace('PADDING', '跨块解析' * 1500)

def script_errors():
    return '''<!doctype html><body><script>
var scriptLoads=[],scriptErrors=[];
document.addEventListener('load',e=>{if(e.target.tagName==='SCRIPT')scriptLoads.push(e.target.id)},true);
document.addEventListener('error',e=>{if(e.target.tagName==='SCRIPT')scriptErrors.push(e.target.id)},true);
addEventListener('load',()=>{
 const passed=JSON.stringify(scriptLoads)==='["throws","syntax"]' && !scriptErrors.length && globalThis.inlineModuleRan===true;
 globalThis.__wptResults=[{name:'script execution errors are not load errors',passed,loads:scriptLoads,errors:scriptErrors}];
 globalThis.__wptFinished=true;
 if(!passed)throw Error(JSON.stringify(globalThis.__wptResults));console.log('SCRIPT_ERROR_EVENTS_PASS');
});</script><script id=throws src="throws.js"></script><script id=syntax src="syntax.js"></script>
<script id=inline type=module>globalThis.inlineModuleRan=true;</script>'''

class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass
    def do_GET(self):
        name = urllib.parse.urlsplit(self.path).path.rsplit('/', 1)[-1]
        try:
            if name == 'index.html':
                data = page().encode()
            elif name == 'colon-script.html':
                port = self.server.server_port
                data = (f'<!doctype html><script src="//127.0.0.1:{port}/wiki/Special:CentralAutoLogin/start"></script>'
                        '<script src="/assets/tiny.js?next=https://example.org/"></script>'
                        '<script>if(globalThis.runs!==2)throw Error("script URL resolution");'
                        'console.log("COLON_SCRIPT_PASS")</script>').encode()
            elif self.path == '/wiki/Special:CentralAutoLogin/start':
                data = b'globalThis.runs=(globalThis.runs||0)+1;'
            elif name == 'script-errors.html':
                data = script_errors().encode()
            elif name == 'throws.js':
                data = b'throw Error("expected-runtime-error");'
            elif name == 'syntax.js':
                data = b'const = ;'
            elif name in ('local-reference.html','local-base.html'):
                denied = 'deny' in urllib.parse.parse_qs(urllib.parse.urlsplit(self.path).query)
                base_case=name=='local-base.html'
                data = ('''<!doctype html>BASE_ELEMENT<body><script>
var failures=0;document.addEventListener('error',()=>failures++,true);
</script><script src="LOCAL_SOURCE"></script><script>
if(Boolean(globalThis.localRan)!==EXPECTED || failures!==FAILURES)throw Error('remote/local policy');
console.log('REMOTE_LOCAL_POLICY_PASS');</script>'''.replace('EXPECTED', 'false' if denied else 'true')
                    .replace('FAILURES', '1' if denied else '0')
                    .replace('BASE_ELEMENT','<base href="file:///"> ' if base_case else '')
                    .replace('LOCAL_SOURCE','local.js' if base_case else 'file:///local.js')).encode()
            elif name == 'adopt.html':
                data = b'''<!doctype html><body><script async id="move" src="adopt.js"></script><script>
var other=document.implementation.createHTMLDocument();other.adoptNode(document.getElementById('move'));
fetch(''' + json.dumps(base+'release-adopt').encode() + b''');
addEventListener('load',()=>{if(globalThis.adoptedRan)throw Error('adopted script executed');console.log('ADOPTED_SCRIPT_PASS');});
</script><p>after</p>'''
            elif name == 'adopt.js':
                if not gates['adopt'].wait(3):
                    self.send_error(504)
                    return
                data = b'globalThis.adoptedRan=true;'
            elif name == 'release-adopt':
                gates['adopt'].set()
                data = b'ok'
            elif name == 'hold.html':
                data = b'<!doctype html><script src="hold.js"></script><p>after</p>'
            elif name == 'hold.js':
                gates['block'].wait(2)
                data = b'globalThis.runs=(globalThis.runs||0)+1;'
            elif name == 'tiny.js':
                data = b'globalThis.runs=(globalThis.runs||0)+1;'
            elif name in ('redirect.js', 'file-redirect.js'):
                self.send_response(302)
                self.send_header('Location', '/assets/block.js' if name == 'redirect.js' else 'file:///local.js')
                self.send_header('Content-Length', '0')
                self.end_headers()
                return
            elif name == 'release-block':
                gates['block'].set()
                data = b'ok'
            elif name == 'release-async':
                gates['async'].set()
                data = b'ok'
            elif name == 'block.js':
                if not gates['block'].wait(3):
                    self.send_error(504)
                    return
                data = b'''check(!document.getElementById('tail'),'parser ran past blocking script');
check(document.currentScript.id==='block','currentScript');order.push('block');
document.write('<b id="written">write</b><script id="nested" src="'+base+'nested.js"><\\/script><i id="after-nested">after</i>');
document.write('<i id="write2">second</i>');'''
            elif name == 'nested.js':
                data = b'''check(!document.getElementById('after-nested'),'nested parser did not pause');
check(document.currentScript.id==='nested','nested currentScript');order.push('nested');document.write('<em id="deep">deep</em>');'''
            elif name == 'defer1.js':
                if not gates['defer2'].wait(3):
                    self.send_error(504)
                    return
                data = b"check(document.readyState==='interactive','defer readyState');order.push('defer1');"
            elif name == 'defer2.js':
                gates['defer2'].set()
                data = b"order.push('defer2');"
            elif name == 'async.js':
                if not gates['async'].wait(3):
                    self.send_error(504)
                    return
                data = b"order.push('async');"
            else:
                self.send_error(404)
                return
            self.send_response(200)
            self.send_header('Content-Type', 'text/html; charset=utf-8' if name.endswith('.html') else 'text/javascript')
            self.send_header('Content-Length', str(len(data)))
            self.end_headers()
            self.wfile.write(data)
        except (BrokenPipeError, ConnectionResetError):
            pass

server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Handler)
thread = threading.Thread(target=server.serve_forever, daemon=True)
thread.start()
base = f'http://127.0.0.1:{server.server_port}/pages/'
def run(app, entry=None, flags=(), errors=0):
    for gate in gates.values():
        gate.clear()
    command = [host, '--app', str(app), '--run-ms', '5000', '--stack-limit', '4194304', *flags]
    if entry:
        command += ['--entry', entry]
    result = subprocess.run(command, capture_output=True, text=True, timeout=15)
    rows = [json.loads(line) for line in result.stdout.splitlines()]
    terminal = [r for r in rows if r.get('kind') == 'result'][-1]
    assert terminal['status'] == 'ok' and terminal['exceptions'] == errors, result.stdout + result.stderr
    assert (result.returncode == 0) == (errors == 0), result.stdout + result.stderr
    assert terminal['closed_live'] == terminal['instance_live'], result.stdout
    messages = [r['message'] for r in rows if r.get('kind') == 'console']
    print(json.dumps({'entry': entry, 'flags': list(flags), 'messages': messages, 'result': terminal}))
    return rows, messages
try:
    if len(sys.argv) > 2 and sys.argv[2] == '--references-only':
        for label, command in (
            ('blink', ['node', str(Path(__file__).resolve().parents[1] / 'tools/chromium_reference.mjs'), sys.argv[3]]),
            ('webkit', [sys.argv[4]])
        ):
            for entry in ('index.html', 'script-errors.html'):
                for gate in gates.values():
                    gate.clear()
                result = subprocess.run([*command, base+entry], capture_output=True, text=True, timeout=40)
                assert result.returncode == 0, result.stdout + result.stderr
                record = json.loads(result.stdout)
                assert record['results'][0]['passed'], record
                if entry == 'index.html':
                    assert record['results'][0]['order'] == ['timer', 'block', 'nested', 'tail', 'defer1', 'defer2', 'DCL', 'async'], record
                print(json.dumps({'engine': label, 'entry':entry, **record}))
        raise SystemExit(0)
    with tempfile.TemporaryDirectory(prefix='aster-script-') as tmp:
        app = Path(tmp)
        (app / 'index.html').write_text(page(base))
        (app / 'local.js').write_text("globalThis.localRan=true;")
        package = app / 'app.astp'
        with zipfile.ZipFile(package, 'w', compression=zipfile.ZIP_DEFLATED) as archive:
            archive.write(app / 'index.html', 'index.html')
            archive.write(app / 'local.js', 'local.js')
        for root, entry in ((app, None), (package, None), (app, 'file:///index.html'), (app, base+'index.html')):
            rows, messages = run(root, entry)
            assert any(m.startswith('REMOTE_SCRIPT_PASS=') for m in messages), rows
            dom = next(r['html'] for r in rows if r.get('kind') == 'dom')
            assert dom.index('<em id="deep">') < dom.index('<i id="after-nested">') < dom.index('<i id="write2">') < dom.index('<p id="tail">'), dom
        # Both locally-read resources are ready in the same task. The window
        # load handler must see the element load events before any later timer.
        (app/'first.js').write_text("calls.push('first');setTimeout(()=>calls.push('timer'),0)")
        (app/'second.js').write_text("calls.push('second')")
        for mode,expected in [('ordered','first,first-load,second,second-load'),('async','second,second-load')]:
            (app/'index.html').write_text("""<!doctype html><body><script>
            const calls=[];
            for(const name of NAMES){
                const s=document.createElement('script');s.async=ASYNC;s.src=name+'.js';
                s.onload=()=>calls.push(name+'-load');document.head.append(s);
            }
            addEventListener('load',()=>console.log('READY_ORDER '+calls.join()));
            </script>""".replace('NAMES',"['first','second']" if mode=='ordered' else "['second']")
                         .replace('ASYNC','false' if mode=='ordered' else 'true'))
            _,messages=run(app)
            assert 'READY_ORDER '+expected in messages,messages
        (app / 'index.html').write_text('''<!doctype html><body><script>
var errors=[];document.addEventListener('error',e=>errors.push(e.target.id),true);
</script><script id=missing src="'''+base+'''missing.js"></script><script id=redirect src="'''+base+'''file-redirect.js"></script>
<script>if(JSON.stringify(errors)!=='["missing","redirect"]')throw Error('script error propagation');console.log('ERROR_RECOVERY_PASS');</script>''')
        _, messages = run(app, errors=2)
        assert 'ERROR_RECOVERY_PASS' in messages
        (app / 'index.html').write_text('<!doctype html><script src="'+base+'tiny.js"></script><script>if(globalThis.runs)throw Error("policy bypass");console.log("DENIED_SCRIPT_PASS")</script>')
        for flag in ('--deny-network', '--deny-remote-resources'):
            _, messages = run(app, flags=(flag,), errors=1)
            assert 'DENIED_SCRIPT_PASS' in messages
        for denied in (False, True):
            for policy_page in ('local-reference.html','local-base.html'):
                _, messages = run(app, base+policy_page+('?deny=1' if denied else ''),
                                  flags=('--deny-remote-local',) if denied else (), errors=int(denied))
                assert 'REMOTE_LOCAL_POLICY_PASS' in messages
        _, messages = run(app, base+'colon-script.html')
        assert 'COLON_SCRIPT_PASS' in messages
        _, messages = run(app, base+'adopt.html')
        assert 'ADOPTED_SCRIPT_PASS' in messages
        _, messages = run(app, base+'script-errors.html', errors=2)
        assert 'SCRIPT_ERROR_EVENTS_PASS' in messages
        if len(sys.argv) > 2:
            for gate in gates.values():
                gate.clear()
            subprocess.run([sys.argv[2], str(app), base], check=True, timeout=120)
finally:
    for gate in gates.values():
        gate.set()
    server.shutdown()
    server.server_close()
    thread.join()
print('PASS blocking/async/defer,live event loop,nested document.write,local/ZIP/remote,error,policies and adoption')
