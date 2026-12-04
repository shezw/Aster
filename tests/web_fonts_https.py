# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Font downloads through the configured Mbed TLS resource path."""
import http.server
import json
from pathlib import Path
import ssl
import subprocess
import sys
import tempfile
import threading

binary, fixtures, backend = sys.argv[1:]
fixtures = Path(fixtures)
trace = []
class Server(http.server.ThreadingHTTPServer):
    daemon_threads = True
    def get_request(self):
        connection, address = self.socket.accept()
        connection.settimeout(3)
        try: return self.tls.wrap_socket(connection, server_side=True), address
        except OSError:
            connection.close()
            raise
    def handle_error(self, *args): pass
class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *args): pass
    def do_GET(self):
        trace.append(self.path)
        if self.path == '/redirect.ttf':
            self.send_response(302); self.send_header('Location', '/good.ttf'); self.send_header('Content-Length', '0'); self.end_headers(); return
        assert self.path in ('/good.ttf', '/good.otf'), self.path
        data = (fixtures / ('AsterIcons.otf' if self.path.endswith('otf') else 'AsterIcons.ttf')).read_bytes()
        self.send_response(200); self.send_header('Content-Type', 'font/otf'); self.send_header('Content-Length', str(len(data))); self.end_headers(); self.wfile.write(data)
def openssl(*args):
    subprocess.run(['openssl', *map(str, args)], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, timeout=20)
with tempfile.TemporaryDirectory(prefix='aster-font-tls-') as directory:
    d = Path(directory)
    openssl('req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-keyout', d/'ca.key', '-out', d/'ca.pem', '-days', '2', '-subj', '/CN=Aster font test CA', '-addext', 'basicConstraints=critical,CA:TRUE')
    openssl('req', '-new', '-newkey', 'rsa:2048', '-nodes', '-keyout', d/'server.key', '-out', d/'server.csr', '-subj', '/CN=localhost')
    (d/'ext.cnf').write_text('subjectAltName=DNS:localhost\nextendedKeyUsage=serverAuth\nbasicConstraints=critical,CA:FALSE\n')
    openssl('x509', '-req', '-in', d/'server.csr', '-CA', d/'ca.pem', '-CAkey', d/'ca.key', '-CAcreateserial', '-out', d/'server.pem', '-days', '2', '-extfile', d/'ext.cnf')
    server = Server(('127.0.0.1', 0), Handler)
    server.tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    server.tls.load_cert_chain(d/'server.pem', d/'server.key')
    thread = threading.Thread(target=server.serve_forever, daemon=True); thread.start()
    try:
        base = 'https://localhost:' + str(server.server_port) + '/'
        wrong = 'https://127.0.0.1:' + str(server.server_port) + '/'
        run = subprocess.run([binary, str(fixtures), base, backend, str(d/'ca.pem'), wrong], capture_output=True, text=True, timeout=40)
        print(run.stdout, end=''); print(run.stderr, end='', file=sys.stderr)
        print(json.dumps(dict(requests=trace)), flush=True)
        assert run.returncode == 0, run.returncode
        assert trace == ['/good.ttf', '/good.otf', '/redirect.ttf', '/good.ttf'], trace
    finally:
        server.shutdown(); server.server_close(); thread.join(timeout=3)
