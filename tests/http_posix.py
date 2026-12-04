# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Local controlled TCP/HTTP and UDP/TCP DNS; no public network dependency."""
import http.server
import json
import socket
import socketserver
import struct
import subprocess
import sys
import threading
import time

class HTTP(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    def log_message(self, *args):
        pass
    def do_HEAD(self):
        self.send_response(200); self.send_header('Content-Length', '99999'); self.end_headers()
    def do_POST(self):
        body = self.rfile.read(int(self.headers['Content-Length']))
        self.send_response(201); self.send_header('Content-Length', str(len(body))); self.end_headers(); self.wfile.write(body)
    def do_GET(self):
        try:
            if self.path == '/slow':
                time.sleep(.15)
            if self.path == '/chunk':
                self.wfile.write(b'HTTP/1.1 100 Continue\r\n\r\nHTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n2\r\nhi\r\n3\r\nall\r\n0\r\nX-Trailer: done\r\n\r\n')
                self.close_connection = True
            elif self.path == '/eof':
                self.wfile.write(b'HTTP/1.0 200 OK\r\n\r\nbye'); self.close_connection = True
            elif self.path == '/broken':
                self.wfile.write(b'HTTP/1.1 200 OK\r\nContent-Length: 99\r\n\r\nx'); self.close_connection = True
            elif self.path == '/large':
                self.wfile.write(b'HTTP/1.1 200 OK\r\nContent-Length: 99999\r\n\r\n'); self.close_connection = True
            else:
                self.send_response(200); self.send_header('Content-Length', '5'); self.end_headers(); self.wfile.write(b'hello')
        except (BrokenPipeError, ConnectionResetError):
            pass

class HTTPServer(http.server.ThreadingHTTPServer):
    daemon_threads = True

queries = []
def dns_response(query, tcp):
    pos, labels = 12, []
    while query[pos]:
        size = query[pos]; pos += 1; labels.append(query[pos:pos+size].decode()); pos += size
    pos += 1
    name = '.'.join(labels); qtype, qclass = struct.unpack('!HH', query[pos:pos+4]); end = pos+4
    queries.append((name, qtype, tcp))
    if name == 'timeout.test':
        return None
    flags = 0x8180; records = []
    def address(owner=b'\xc0\x0c'):
        kind = 1 if qtype == 1 else 28
        value = socket.inet_pton(socket.AF_INET if kind == 1 else socket.AF_INET6, '127.0.0.1' if kind == 1 else '::1')
        return owner + struct.pack('!HHIH', kind, 1, 60, len(value)) + value
    if name == 'missing.test':
        flags |= 3
    elif name == 'tcp.test' and not tcp:
        flags |= 0x200
    elif name == 'alias.test':
        target = b'\x06target\x04test\x00'
        records = [b'\xc0\x0c'+struct.pack('!HHIH', 5, 1, 60, len(target))+target, address(target)]
    elif name == 'follow.test':
        target = b'\x06target\x04test\x00'; records = [b'\xc0\x0c'+struct.pack('!HHIH', 5, 1, 60, len(target))+target]
    elif name == 'loop.test':
        records = [b'\xc0\x0c'+struct.pack('!HHIH', 5, 1, 60, 2)+b'\xc0\x0c']
    elif name == 'v6.test' and qtype == 1:
        records = []
    else:
        records = [address()]
    return query[:2] + struct.pack('!HHHHH', flags, 1, len(records), 0, 0) + query[12:end] + b''.join(records)

class UDP(socketserver.BaseRequestHandler):
    def handle(self):
        data, sock = self.request; result = dns_response(data, False)
        if data[12:].startswith(b'\x04late\x04test\x00'):
            # Hold the first answer until the retry arrives. The server never
            # answers the duplicate request on its new arrival.
            with self.server.reply_lock:
                if self.server.first_reply is None:
                    self.server.first_reply = (result, self.client_address)
                else:
                    sock.sendto(*self.server.first_reply)
            return
        if result: sock.sendto(result, self.client_address)
class TCP(socketserver.BaseRequestHandler):
    def handle(self):
        self.request.settimeout(2)
        prefix = b''
        while len(prefix) < 2:
            chunk = self.request.recv(2-len(prefix))
            if not chunk: return
            prefix += chunk
        size = struct.unpack('!H', prefix)[0]; query = b''
        while len(query) < size:
            chunk = self.request.recv(size-len(query))
            if not chunk: return
            query += chunk
        result = dns_response(query, True)
        if result:
            # Fragment both DNS TCP length and response to exercise partial reads.
            data = struct.pack('!H', len(result))+result
            for byte in data: self.request.sendall(bytes([byte]))
class DNSUDP(socketserver.ThreadingUDPServer):
    daemon_threads = True
    first_reply = None
    reply_lock = threading.Lock()
class DNSTCP(socketserver.ThreadingTCPServer):
    daemon_threads = True
    allow_reuse_address = True

servers = []
def serve(server):
    servers.append(server); threading.Thread(target=server.serve_forever, daemon=True).start(); return server.server_address[1]

try:
    port = serve(HTTPServer(('127.0.0.1', 0), HTTP))
    dns_port = serve(DNSUDP(('127.0.0.1', 0), UDP))
    serve(DNSTCP(('127.0.0.1', dns_port), TCP))
    v6port = None
    try:
        class IPv6HTTP(HTTPServer): address_family = socket.AF_INET6
        v6port = serve(IPv6HTTP(('::1', 0), HTTP))
    except OSError:
        print('IPv6 loopback unavailable; explicit IPv6 cases skipped')
    count = 0
    def run(host, path='/', status=0, code=200, body=b'hello', args=(), use_port=None):
        global count
        command = [sys.argv[1], f'http://{host}:{use_port or port}{path}', '--dns', '127.0.0.1', '--dns-port', str(dns_port), *args]
        result = subprocess.run(command, capture_output=True, text=True, timeout=20)
        assert result.returncode == 0, (command, result.stdout, result.stderr)
        rows = [json.loads(line) for line in result.stdout.splitlines()]
        assert rows[-1]['clean'] and rows[-1]['closed_live'] == rows[-1]['instance_live'], rows
        for row in rows[:-1]:
            assert row['status'] == status and bytes.fromhex(row['hex']) == body, rows
            if status == 0: assert row['http_status'] == code, rows
        count += 1
        print(json.dumps({'case':count,'host':host,'path':path,'status':status,'summary':rows[-1]}))
    run('127.0.0.1'); run('localhost')
    run('127.0.0.1', args=('--post','echo'), code=201, body=b'echo')
    run('127.0.0.1', args=('--head',), body=b'')
    run('127.0.0.1','/chunk', body=b'hiall'); run('127.0.0.1','/eof',body=b'bye')
    run('127.0.0.1','/broken',status=6,body=b'')
    run('127.0.0.1','/large',status=11,body=b'',args=('--limit','100'))
    run('127.0.0.1','/slow',status=13,body=b'',args=('--timeout-ms','20'))
    run('127.0.0.1','/slow',status=12,body=b'',args=('--cancel-ms','10'))
    for host in ('direct.test','alias.test','follow.test','tcp.test'): run(host)
    run('missing.test',status=5,body=b'');run('loop.test',status=6,body=b'')
    run('late.test',args=('--dns-timeout-ms','100'))
    assert queries.count(('late.test',1,False)) == 2
    run('timeout.test',status=13,body=b'',args=('--dns-timeout-ms','10'))
    run('direct.test',args=('--cycles','100'))
    if v6port:
        run('[::1]',use_port=v6port);run('v6.test',use_port=v6port)
    assert ('tcp.test',1,True) in queries and ('target.test',1,False) in queries
    print(f'PASS: {count} controlled HTTP/DNS cases, including 100 load/close cycles')
finally:
    for server in servers: server.shutdown(); server.server_close()
