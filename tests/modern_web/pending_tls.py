# Aster | Pooled HTTPS during concurrent TLS setup | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Keep one authenticated connection serving while three TLS handshakes wait."""
import argparse
from collections import Counter
import http.server
import json
from pathlib import Path
import ssl
import subprocess
import sys
import tempfile
import threading

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from loopback_tls import certificate_pair

COUNT = 4
HTML = b'''<!doctype html><body style="margin:0">
<div id="result" style="width:100px;height:50px;background:#ad352b"></div>
<script>
const done = new Set();
function loaded(n) {
  done.add(n);
  if (done.size === 4) {
    document.getElementById('result').style.backgroundColor='#25814f';
    console.log('All four scripts ran');
  }
}
for (let i=0;i<4;i++) {
  const s=document.createElement('script');
  s.src='/part'+i+'.js';
  document.head.appendChild(s);
}
</script>'''


class Site(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def log_message(self, *args):
        pass

    def do_GET(self):
        self.server.requests.append((self.path, self.client_address[1]))
        if self.path == '/':
            body, kind = HTML, 'text/html'
        elif self.path in self.server.parts:
            # Only make the usable socket available once all competing TLS
            # handshakes have sent a ClientHello.
            self.server.hellos_seen.wait(timeout=2)
            body = f'loaded({self.server.parts.index(self.path)});'.encode()
            kind = 'text/javascript'
        else:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header('Content-Type', kind)
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)


class Server(http.server.ThreadingHTTPServer):
    def __init__(self, folder):
        super().__init__(('127.0.0.1', 0), Site)
        self.tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        self.tls.load_cert_chain(folder/'server.pem', folder/'server.key')
        self.parts = [f'/part{i}.js' for i in range(COUNT)]
        self.requests = []
        self.hellos = 0
        self.hellos_seen = threading.Event()
        self.stopped = threading.Event()
        self.lock = threading.Lock()
        self.serving_port = None

    def finish_request(self, connection, address):
        with self.lock:
            if self.serving_port is None:
                self.serving_port = address[1]
        if address[1] == self.serving_port:
            with self.tls.wrap_socket(connection, server_side=True) as stream:
                super().finish_request(stream, address)
        else:
            connection.settimeout(3)
            if connection.recv(1) == b'\x16':
                with self.lock:
                    self.hellos += 1
                    if self.hellos == COUNT - 1:
                        self.hellos_seen.set()
            self.stopped.wait(timeout=10)


def run(args):
    with tempfile.TemporaryDirectory() as temp:
        folder = Path(temp)
        certificate_pair(folder)
        raw = folder/'frame.argb'
        with Server(folder) as server:
            worker = threading.Thread(target=server.serve_forever, daemon=True)
            worker.start()
            try:
                command = [args.binary, '--app', args.app, '--entry', f'https://127.0.0.1:{server.server_port}/',
                           '--backend', args.backend, '--budget-mib', 'unlimited', '--viewport', '160x80',
                           '--ca', str(folder/'ca.pem'), '--deny-remote-local', '--run-ms', '4000', '--dump', str(raw)]
                if not args.window:
                    command.append('--headless')
                proc = subprocess.run(command, capture_output=True, text=True, errors='replace', timeout=25)
            finally:
                server.stopped.set()
                server.shutdown()
                worker.join()
        pixels = raw.read_bytes() if raw.exists() else b''
        color = list(pixels[2::-1]) if len(pixels)>=4 else []
        expected = Counter(['/'] + server.parts)
        counts = Counter(p for p, _ in server.requests)
        result = dict(clientHellosWithheld=server.hellos, httpRequests=counts,
                      servingConnections=len(set(port for _, port in server.requests)),
                      allExecuted='All four scripts ran' in proc.stdout+proc.stderr, rgb=color, exit=proc.returncode)
        print(json.dumps(result))
        return (proc.returncode==0 and result['allExecuted'] and color==[37,129,79] and
                counts==expected and server.hellos==COUNT-1 and result['servingConnections']==1)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary')
    parser.add_argument('app')
    parser.add_argument('backend', choices=('roman','cairo','thorvg'))
    parser.add_argument('--window', action='store_true')
    raise SystemExit(int(not run(parser.parse_args())))
