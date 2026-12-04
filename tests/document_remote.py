# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Actual remote HTML provenance and redirects, not an injected source label."""
import http.server
import json
from pathlib import Path
import subprocess
import sys
import threading

SCRIPT = '''<!doctype html><meta charset=utf-8><title>Remote Aster</title><script>
Promise.all([
 fetch('data.txt').then(r=>r.text()).then(t=>{if(t!=='REMOTE_DATA')throw Error('wrong final URL base');console.log('REMOTE_RELATIVE_PASS');}),
 fetch('file:///index.html').then(r=>r.text()).then(t=>{if(!t.includes('Aster'))throw Error('wrong local root');console.log('LOCAL_ALLOWED');},e=>console.log('LOCAL_DENIED'))
]).then(()=>console.log('REMOTE_DOCUMENT_PASS'));
</script>'''

class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass
    def do_GET(self):
        if self.path == '/entry':
            self.send_response(302)
            self.send_header('Location', '/pages/index.html')
            self.send_header('Content-Length', '0')
            self.end_headers()
            return
        data = SCRIPT.encode() if self.path == '/pages/index.html' else b'REMOTE_DATA' if self.path == '/pages/data.txt' else b'bad path'
        self.send_response(200 if self.path in ('/pages/index.html', '/pages/data.txt') else 404)
        self.send_header('Content-Type', 'text/html; charset=utf-8' if self.path.endswith('.html') else 'text/plain')
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        self.wfile.write(data)

host, fixtures, example = sys.argv[1:]
server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Handler)
thread = threading.Thread(target=server.serve_forever, daemon=True)
thread.start()
def run(app, entry, flags=(), success=True):
    command = [host, '--app', str(app), '--entry', entry, '--stack-limit', '2097152', '--run-ms', '1000', *flags]
    result = subprocess.run(command, capture_output=True, text=True, timeout=15)
    rows = [json.loads(line) for line in result.stdout.splitlines()]
    terminal = [r for r in rows if r.get('kind') == 'result'][-1]
    assert terminal['closed_live'] == terminal['instance_live'], result.stdout + result.stderr
    assert (result.returncode == 0) == success, result.stdout + result.stderr
    if success:
        assert terminal['status'] == 'ok' and not terminal['exceptions'], result.stdout
    messages = [r['message'] for r in rows if r.get('kind') == 'console']
    print(json.dumps({'entry': entry, 'flags': list(flags), 'status': terminal['status'], 'messages': messages}))
    return messages, terminal
try:
    for app in (Path(fixtures) / 'app', Path(fixtures) / 'app.astp'):
        for denied in (False, True):
            messages, _ = run(app, f'http://127.0.0.1:{server.server_port}/entry', ['--deny-remote-local'] if denied else [])
            assert 'REMOTE_DOCUMENT_PASS' in messages and 'REMOTE_RELATIVE_PASS' in messages
            assert ('LOCAL_DENIED' if denied else 'LOCAL_ALLOWED') in messages
        for flag in ('--deny-network', '--deny-remote-resources'):
            _, result = run(app, f'http://127.0.0.1:{server.server_port}/entry', [flag], success=False)
            assert result['status'] == 'denied'
    # Async file URLs must keep existing local classic/module dependencies working.
    run(example, 'file:///index.html')
finally:
    server.shutdown()
    server.server_close()
    thread.join()
print('PASS real HTTP HTML, final URL relative fetch, local-resource allow/deny, directory/package and local async scripts')
