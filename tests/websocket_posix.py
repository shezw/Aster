#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Independent RFC 6455 peer: real sockets, masks, fragments, close and TLS."""
import base64
import contextlib
import hashlib
import json
from pathlib import Path
import socket
import socketserver
import ssl
import struct
import subprocess
import sys
import tempfile
import threading
import time
import traceback

binary = str(Path(sys.argv[1]))
tls_enabled = sys.argv[2] == 'ON'

# Verify queued bytes reach the peer before CLOSE under the runtime's normal
# five-second close deadline. The independent close-timeout case uses 30 ms.
flush_payload = bytes(i % 251 for i in range(131072))
flush_options = ('--size', str(len(flush_payload)), '--close-after-send', '--close-ms', '5000')


def checksum(data):
    value = 2166136261
    for byte in data:
        value = ((value ^ byte) * 16777619) & 0xffffffff
    return value


def frame(opcode, data=b'', final=True):
    first = (128 if final else 0) | opcode
    n = len(data)
    length = bytes([n]) if n < 126 else b'\x7e' + struct.pack('!H', n) if n < 65536 else b'\x7f' + struct.pack('!Q', n)
    return bytes([first]) + length + data


class Peer:
    def __init__(self, sock, pending=b''):
        self.sock, self.pending = sock, pending

    def read(self, n):
        while len(self.pending) < n:
            part = self.sock.recv(65536)
            if not part:
                raise EOFError('unexpected TCP EOF')
            self.pending += part
        result, self.pending = self.pending[:n], self.pending[n:]
        return result

    def receive(self):
        first, second = self.read(2)
        assert first & 128 and not first & 112, (first, second)
        assert second & 128, 'client must mask every frame'
        size = second & 127
        if size == 126:
            size = struct.unpack('!H', self.read(2))[0]
            assert 126 <= size < 65536
        elif size == 127:
            size = struct.unpack('!Q', self.read(8))[0]
            assert 65536 <= size <= 262144
        mask = self.read(4)
        data = self.read(size)
        return first & 15, bytes(byte ^ mask[i % 4] for i, byte in enumerate(data))


bad_frames = {
    'rsv': (b'\xc1\0', 1002), 'mask': (b'\x81\x80', 1002),
    'nonminimal': (b'\x82\x7e\0\1x', 1002),
    'length-high-bit': (b'\x82\x7f\x80' + bytes(7), 1002),
    'continuation': (b'\x80\0', 1002),
    'nested-fragment': (frame(1,b'x',False) + frame(1,b'y'), 1002),
    'control-fragment': (frame(9,b'',False), 1002),
    'utf8': (frame(1,b'\xed\xa0\x80'), 1007),
    'utf8-incomplete': (frame(1,b'\xe4'), 1007),
    'close-utf8': (frame(8,b'\x03\xe8\xff'), 1007),
    'close-code': (frame(8,b'\x03\xed'), 1002),
    'close-one-byte': (frame(8,b'x'), 1002),
    'too-large': (b'\x82\x7f' + struct.pack('!Q',262145), 1009),
}


class Handler(socketserver.BaseRequestHandler):
    def handle(self):
        try:
            self.exchange()
        except (ConnectionError, EOFError, ssl.SSLError, socket.timeout):
            # Only these paths intentionally close before a protocol exchange.
            if getattr(self, 'path', '') not in ('/idle','/slow','/close-app','/abrupt','/partial','/close-timeout') and not getattr(self, 'path', '').startswith('/handshake/'):
                self.server.errors.append(traceback.format_exc())
        except Exception:
            self.server.errors.append(traceback.format_exc())

    def exchange(self):
        self.request.settimeout(3)
        data = b''
        while b'\r\n\r\n' not in data:
            part = self.request.recv(8192)
            if not part: return  # certificate rejection before HTTP
            data += part
            assert len(data) <= 16384
        head, pending = data.split(b'\r\n\r\n',1)
        lines = head.decode('ascii').split('\r\n')
        method, self.path, version = lines[0].split(' ')
        assert method == 'GET' and version == 'HTTP/1.1'
        headers = dict(line.split(': ',1) for line in lines[1:])
        assert headers['Upgrade'] == 'websocket' and headers['Connection'] == 'Upgrade'
        assert headers['Sec-WebSocket-Version'] == '13' and headers['Origin'] == 'null'
        nonce = headers['Sec-WebSocket-Key']
        assert len(base64.b64decode(nonce, validate=True)) == 16
        accept = base64.b64encode(hashlib.sha1((nonce+'258EAFA5-E914-47DA-95CA-C5AB0DC85B11').encode()).digest()).decode()
        protocol = headers.get('Sec-WebSocket-Protocol')
        response = f'HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: {accept}\r\n'
        if protocol: response += 'Sec-WebSocket-Protocol: '+protocol.split(', ')[-1]+'\r\n'
        if self.path == '/slow': time.sleep(.2)
        if self.path.startswith('/handshake/'):
            case = self.path.rsplit('/',1)[-1]
            if case == 'accept': response = response.replace(accept, 'bad')
            elif case == 'duplicate': response += f'Sec-WebSocket-Accept: {accept}\r\n'
            elif case == 'upgrade': response = response.replace('Upgrade: websocket\r\n','')
            elif case == 'status': response = response.replace('101 Switching Protocols','200 OK')
            elif case == 'extensions': response += 'Sec-WebSocket-Extensions: permessage-deflate\r\n'
            elif case == 'protocol': response += 'Sec-WebSocket-Protocol: unexpected\r\n'
            elif case == 'missing-protocol': response = response.replace('Sec-WebSocket-Protocol: aster.v1\r\n','')
            self.request.sendall((response+'\r\n').encode())
            assert not self.request.recv(1)
            return
        first = frame(1,b'early') if self.path == '/early' else b''
        self.request.sendall((response+'\r\n').encode()+first)
        peer = Peer(self.request,pending)
        if self.path in ('/idle','/slow','/close-app'):
            assert not self.request.recv(1)
            return
        if self.path == '/abrupt': return
        if self.path == '/partial': self.request.sendall(b'\x81\x05ab'); return
        if self.path.startswith('/invalid/'):
            wire, expected = bad_frames[self.path.rsplit('/',1)[-1]]
            self.request.sendall(wire)
            op, body = peer.receive()
            assert op == 8 and struct.unpack('!H',body[:2])[0] == expected, (op,body,expected)
            return
        if self.path == '/fragment':
            self.request.sendall(frame(1,b'\xe4',False)+frame(9,b'ping')+frame(0,b'\xb8\xad'))
            assert peer.receive() == (10,b'ping')
        elif self.path == '/messages':
            self.request.sendall(frame(1,b'one')+frame(2,b'\0\xff')+frame(1)+frame(2))
        elif self.path not in ('/early','/empty-close'):
            op, body = peer.receive()
            assert op in (1,2), (op,len(body))
            if self.path == '/close-timeout':
                assert peer.receive() == (8,b'\x03\xe8done')
                time.sleep(.3)
                return
            if self.path == '/client-close':
                assert op == 2 and body == flush_payload
                assert peer.receive() == (8,b'\x03\xe8done')
                self.request.sendall(frame(8,b'\x03\xe8done'))
                return
            self.request.sendall(frame(op,body))
        closing = b'' if self.path == '/empty-close' else b'\x03\xe8bye'
        self.request.sendall(frame(8,closing))
        assert peer.receive() == (8,closing)


class Server(socketserver.ThreadingTCPServer):
    allow_reuse_address=True
    daemon_threads=True
    def get_request(self):
        conn, address = self.socket.accept()
        conn.settimeout(3)
        if self.tls:
            try: conn = self.tls.wrap_socket(conn,server_side=True)
            except (ssl.SSLError,OSError):
                conn.close()
                raise
        return conn,address
    def handle_error(self,*args):
        self.errors.append(traceback.format_exc())


@contextlib.contextmanager
def server(directory=None, version=None):
    s=Server(('127.0.0.1',0),Handler);s.errors=[];s.tls=None
    if directory:
        s.tls=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        s.tls.minimum_version=s.tls.maximum_version=version
        s.tls.load_cert_chain(directory/'server.pem',directory/'server.key')
    thread=threading.Thread(target=s.serve_forever,daemon=True);thread.start()
    try: yield ('wss' if directory else 'ws')+f'://localhost:{s.server_address[1]}'
    finally:
        s.shutdown();s.server_close();thread.join()
        assert not s.errors,s.errors


def run(label,url,expected=(),status=0,code=1000,extra=(),protocol='',cycles=1,opened=True,closed=True,start_error=0,diagnostic=None):
    result=subprocess.run([binary,url,*extra],text=True,capture_output=True,timeout=30)
    assert result.returncode==(1 if start_error else 0),(label,result.returncode,result.stdout,result.stderr)
    rows=[json.loads(line) for line in result.stdout.splitlines()];summary=rows.pop()
    assert summary['clean'] and summary['closed_live']==summary['instance_live'],(label,summary)
    if start_error:
        assert summary['status']==start_error and rows==[{'start_status':start_error}],(label,rows,summary)
    else:
        assert summary['cycles']==cycles and summary['status']==0,(label,summary)
        events=[row['event'] for row in rows]
        one=([0] if opened else [])+[1]*len(expected)+([2] if status else [])+([3] if closed else [])
        assert events==one*cycles,(label,rows,one)
        for i in range(cycles):
            batch=rows[i*len(one):(i+1)*len(one)]
            messages=[r for r in batch if r['event']==1]
            for r,(binary_data,body) in zip(messages,expected):
                assert r['binary']==binary_data and r['length']==len(body) and r['hash']==checksum(body),(label,r)
            if opened: assert batch[0]['protocol']==protocol,(label,batch[0])
            if closed:
                last=batch[-1]
                assert last['status']==status and last['code']==code and last['clean']==(status==0),(label,last)
                if diagnostic is not None: assert last['tls_error']==diagnostic,(label,last)
    print(label,json.dumps(summary),flush=True)


with server() as base:
    run('text',base+'/echo',[(False,b'Aster WS')])
    run('unicode',base+'/echo',[(False,'中文'.encode())],extra=('--text','中文'))
    for n in (0,125,126,65535,65536,131072):
        run('binary-'+str(n),base+'/echo',[(True,bytes(i%251 for i in range(n)))],extra=('--size',str(n)))
    run('subprotocol',base+'/echo',[(False,b'Aster WS')],extra=('--protocol','fallback','--protocol','aster.v1'),protocol='aster.v1')
    run('coalesced-upgrade',base+'/early',[(False,b'early')],extra=('--passive',))
    run('fragmented-utf8-ping',base+'/fragment',[(False,'中'.encode())],extra=('--passive',))
    run('multiple-empty-messages',base+'/messages',[(False,b'one'),(True,b'\0\xff'),(False,b''),(True,b'')],extra=('--passive',))
    run('empty-close',base+'/empty-close',code=1005,extra=('--passive',))
    run('client-close-flushes-large-send',base+'/client-close',extra=flush_options)
    run('close-timeout',base+'/close-timeout',status=13,code=1006,extra=('--close-after-send','--close-ms','30'))
    for case in bad_frames:
        run('invalid-'+case,base+'/invalid/'+case,status=11 if case=='too-large' else 6,code=1006,extra=('--passive',))
    for case in ('accept','duplicate','upgrade','status','extensions','protocol','missing-protocol'):
        extra=('--protocol','aster.v1') if case=='missing-protocol' else ()
        run('bad-handshake-'+case,base+'/handshake/'+case,status=6,code=1006,opened=False,extra=extra)
    run('upgrade-timeout',base+'/slow',status=13,code=1006,opened=False,extra=('--passive','--timeout-ms','30'))
    run('upgrade-cancel',base+'/slow',status=12,code=1006,opened=False,extra=('--passive','--cancel-ms','30'))
    run('open-cancel',base+'/idle',status=12,code=1006,extra=('--passive','--cancel-ms','75'))
    run('close-in-open-callback',base+'/close-app',closed=False,extra=('--close-app',))
    for case in ('abrupt','partial'):
        run('tcp-'+case,base+'/'+case,status=4,code=1006,extra=('--passive',))
    run('100-connect-close',base+'/echo',[(False,b'Aster WS')],cycles=100,extra=('--cycles','100'))
    if not tls_enabled:
        run('wss-disabled',base.replace('ws:','wss:')+'/echo',start_error=7)

if tls_enabled:
    def command(*args):
        subprocess.run(['openssl',*map(str,args)],check=True,stdout=subprocess.DEVNULL,stderr=subprocess.PIPE)
    with tempfile.TemporaryDirectory(prefix='aster-wss-') as td:
        d=Path(td)
        for name in ('ca','other'):
            command('req','-x509','-newkey','rsa:2048','-nodes','-keyout',d/f'{name}.key','-out',d/f'{name}.pem','-days','2','-subj',f'/CN=Aster {name}','-addext','basicConstraints=critical,CA:TRUE')
        command('req','-new','-newkey','ec','-pkeyopt','ec_paramgen_curve:prime256v1','-pkeyopt','ec_param_enc:named_curve','-nodes','-keyout',d/'server.key','-out',d/'server.csr','-subj','/CN=localhost')
        (d/'server.ext').write_text('subjectAltName=DNS:localhost,IP:127.0.0.1\nbasicConstraints=critical,CA:FALSE\nkeyUsage=critical,digitalSignature\nextendedKeyUsage=serverAuth\n')
        command('x509','-req','-in',d/'server.csr','-CA',d/'ca.pem','-CAkey',d/'ca.key','-CAcreateserial','-out',d/'server.pem','-days','1','-extfile',d/'server.ext')
        for version in (ssl.TLSVersion.TLSv1_2,ssl.TLSVersion.TLSv1_3):
            with server(d,version) as base:
                trust=('--ca',str(d/'ca.pem'))
                run(version.name+'-wss',base+'/echo',[(False,b'Aster WS')],extra=trust)
                run(version.name+'-wss-large',base+'/echo',[(True,bytes(i%251 for i in range(131072)))],extra=(*trust,'--size','131072'))
                run(version.name+'-wss-fragments',base+'/fragment',[(False,'中'.encode())],extra=(*trust,'--passive'))
                run(version.name+'-wss-close-flush',base+'/client-close',extra=(*trust,*flush_options))
                run(version.name+'-wss-100-cycles',base+'/echo',[(False,b'Aster WS')],cycles=100,extra=(*trust,'--cycles','100'))
                run(version.name+'-wss-untrusted',base+'/echo',status=8,code=1006,opened=False,diagnostic=1,extra=('--ca',str(d/'other.pem')))
                run(version.name+'-wss-no-trust',base+'/echo',start_error=8)
print('PASS: independent WS/WSS socket peer, framing, masking, close and bounded lifecycle')
