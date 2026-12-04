# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Real local HTTP fixture for the bounded native resource loader."""
import gzip
import http.server
import struct
import zlib
from pathlib import Path
import subprocess
import sys
import threading
import time

def coding_samples():
    plain=b'hello'
    zipped=gzip.compress(plain,mtime=0)
    # Optional extra data, filename, comment and header CRC on a valid member.
    head=zipped[:3]+bytes([30])+zipped[4:10]+b'\x02\x00abname\0note\0'
    optional=head+struct.pack('<H',zlib.crc32(head)&65535)+zipped[10:]
    return {
        '/gzip':(['gzip'],zipped), '/deflate':(['deflate'],zlib.compress(plain)),
        '/members':(['X-Gzip'],gzip.compress(b'he')+gzip.compress(b'llo')),
        '/optional':(['gzip'],optional), '/stacked':(['GZip, DeFlaTe'],zlib.compress(zipped)),
        '/repeated':(['gzip','deflate'],zlib.compress(zipped)),
        '/unknown-chain':(['untested, gzip'],plain),
        '/crc':(['gzip'],zipped[:-8]+b'0'+zipped[-7:]),
        '/size':(['gzip'],zipped[:-4]+b'0'+zipped[-3:]),
        '/truncated':(['gzip'],zipped[:-1]),
        '/header-crc':(['gzip'],optional[:len(head)]+b'xy'+optional[len(head)+2:]),
        '/no-filename-end':(['gzip'],head[:3]+b'\x08'+head[4:10]+b'abc'),
        '/damaged-zlib':(['deflate'],zlib.compress(plain)[:-1]),
        '/expanded-limit':(['gzip'],gzip.compress(b'Z'*1025)),
        '/exact-limit':(['gzip'],gzip.compress(b'Z'*1024)),
    }


SAMPLES=coding_samples()


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    def log_message(self, *args):
        pass
    def do_GET(self):
        try:
            if self.path == '/slow':
                time.sleep(.1)
            if self.path in ('/redirect', '/loop', '/file'):
                self.send_response(302)
                self.send_header('Location', {'/redirect': './ok', '/loop': '/loop', '/file': 'file:///index.html'}[self.path])
                self.send_header('Content-Length', '0')
                self.end_headers()
            elif self.path in SAMPLES:
                encodings,body=SAMPLES[self.path]
                self.send_response(200)
                for encoding in encodings: self.send_header('Content-Encoding',encoding)
                self.send_header('Content-Length',str(len(body)))
                self.end_headers()
                self.wfile.write(body)
            elif self.path == '/broken':
                self.wfile.write(b'HTTP/1.1 200 OK\r\nContent-Length: 99\r\n\r\nx')
                self.close_connection = True
            elif self.path == '/large':
                self.wfile.write(b'HTTP/1.1 200 OK\r\nContent-Length: 999999\r\n\r\n')
                self.close_connection = True
            else:
                self.send_response(404 if self.path == '/missing' else 200)
                self.send_header('Content-Type', 'text/plain')
                self.send_header('Content-Length', '5')
                self.end_headers()
                self.wfile.write(b'hello')
        except (BrokenPipeError, ConnectionResetError):
            pass

host, fixtures = sys.argv[1:]
server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Handler)
thread = threading.Thread(target=server.serve_forever, daemon=True)
thread.start()
try:
    subprocess.run([host, str(Path(fixtures) / 'app'), str(Path(fixtures) / 'app.astp'),
                    f'http://127.0.0.1:{server.server_port}/'], check=True, timeout=90)
finally:
    server.shutdown()
    server.server_close()
    thread.join()
