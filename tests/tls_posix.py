#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Exercise the actual client against local OpenSSL-backed TLS servers."""
import contextlib
import http.server
import json
import os
from pathlib import Path
import socket
import socketserver
import ssl
import subprocess
import sys
import tempfile
import threading
import time

sni_names=[]
binary, native = map(str, map(Path, sys.argv[1:3]))

def command(*args):
    subprocess.run(['openssl', *map(str,args)],check=True,stdout=subprocess.DEVNULL,stderr=subprocess.PIPE)

class Server(http.server.ThreadingHTTPServer):
    daemon_threads=True
    request_queue_size=32
    def get_request(self):
        conn, address = self.socket.accept()
        conn.settimeout(3)
        try:
            return self.tls.wrap_socket(conn, server_side=True), address
        except (ssl.SSLError, OSError):
            conn.close()
            raise
    def handle_error(self, *args):
        pass

class HTTP(http.server.BaseHTTPRequestHandler):
    protocol_version='HTTP/1.1'
    def log_message(self, *args):
        pass
    def do_GET(self):
        try:
            if self.path=='/slow': time.sleep(.3)
            if self.path in ('/authenticated-eof','/truncated-eof'):
                self.wfile.write(b'HTTP/1.0 200 OK\r\n\r\nhello');self.wfile.flush();self.close_connection=True
                if self.path=='/authenticated-eof':
                    try: self.connection.unwrap().close()
                    except OSError: pass
                else: os.close(self.connection.detach())
                return
            body=b'x'*20000 if self.path=='/large' else b'hello'
            self.send_response(200);self.send_header('Content-Length',str(len(body)));self.end_headers();self.wfile.write(body)
        except OSError:
            pass
    def do_POST(self):
        try:
            body=self.rfile.read(int(self.headers['Content-Length']))
            self.send_response(201);self.send_header('Content-Length',str(len(body)));self.end_headers();self.wfile.write(body)
        except OSError:
            pass

@contextlib.contextmanager
def server(directory, name, version):
    s=Server(('127.0.0.1',0),HTTP)
    s.tls=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    s.tls.minimum_version=s.tls.maximum_version=version
    s.tls.set_servername_callback(lambda sock,name,context: sni_names.append(name))
    s.tls.load_cert_chain(directory/f'{name}.pem',directory/f'{name}.key')
    thread=threading.Thread(target=s.serve_forever,daemon=True);thread.start()
    try:
        yield f'https://localhost:{s.server_port}'
    finally:
        s.shutdown();s.server_close();thread.join()

def run(label, url, ca, status=0, body=b'hello', code=200, extra=(), diagnostic=None, success=True):
    result=subprocess.run([binary,url,'--ca',str(ca),*extra],text=True,capture_output=True,timeout=30)
    if result.returncode != (0 if success else 1):
        raise AssertionError((label,result.returncode,result.stdout,result.stderr))
    rows=[json.loads(row) for row in result.stdout.splitlines()]
    summary=rows[-1]
    assert summary['clean'] and summary['closed_live']==summary['instance_live'], (label,rows)
    if success:
        for row in rows[:-1]:
            assert row['status']==status, (label,rows,result.stderr)
            if status==0:
                assert row['http_status']==code and bytes.fromhex(row['hex'])==body, (label,row)
            if diagnostic is not None:
                assert row['tls_error']==diagnostic,(label,row)
    else:
        assert summary['status']==status,(label,rows)
    print(label, json.dumps(summary),flush=True)

with tempfile.TemporaryDirectory(prefix='aster-tls-') as td:
    d=Path(td)
    for ca in ('ca','other'):
        command('req','-x509','-newkey','rsa:2048','-nodes','-keyout',d/f'{ca}.key','-out',d/f'{ca}.pem','-days','2','-subj',f'/CN=Aster {ca}', '-addext','basicConstraints=critical,CA:TRUE')
    command('x509','-in',d/'ca.pem','-outform','DER','-out',d/'ca.der')
    for name,host,ec in (('rsa','localhost',False),('ecdsa','localhost',True),('wrong','wrong.test',False),('explicit','localhost',True)):
        keyargs=['ec','-pkeyopt','ec_paramgen_curve:prime256v1','-pkeyopt','ec_param_enc:'+('explicit' if name=='explicit' else 'named_curve')] if ec else ['rsa:2048']
        command('req','-new','-newkey',*keyargs,'-nodes','-keyout',d/f'{name}.key','-out',d/f'{name}.csr','-subj',f'/CN={host}')
        (d/f'{name}.ext').write_text(f'subjectAltName=DNS:{host},IP:127.0.0.1\nbasicConstraints=critical,CA:FALSE\nkeyUsage=critical,digitalSignature\nextendedKeyUsage=serverAuth\n')
        command('x509','-req','-in',d/f'{name}.csr','-CA',d/'ca.pem','-CAkey',d/'ca.key','-CAcreateserial','-out',d/f'{name}.pem','-days','1','-extfile',d/f'{name}.ext')
    for name in ('rsa','ecdsa'):
        for version in (ssl.TLSVersion.TLSv1_2,ssl.TLSVersion.TLSv1_3):
            with server(d,name,version) as base:
                run(f'{name}-{version.name}-get',base+'/',d/'ca.pem')
                assert sni_names[-1]=='localhost',sni_names
                run(f'{name}-{version.name}-post',base+'/',d/'ca.pem',body=b'payload',code=201,extra=('--post','payload'))
                run(f'{name}-{version.name}-16KiB-record',base+'/large',d/'ca.pem',body=b'x'*20000)
                run(f'{name}-{version.name}-ip-san',base.replace('localhost','127.0.0.1')+'/',d/'ca.pem')
                assert sni_names[-1] is None,sni_names
                run(f'{name}-{version.name}-authenticated-eof',base+'/authenticated-eof',d/'ca.pem')
                run(f'{name}-{version.name}-truncation-rejected',base+'/truncated-eof',d/'ca.pem',status=4,diagnostic=5)
    with server(d,'explicit',ssl.TLSVersion.TLSv1_2) as base:
        run('explicit-EC-parameters-unsupported',base+'/',d/'ca.pem',status=4,diagnostic=2)
    with server(d,'wrong',ssl.TLSVersion.TLSv1_3) as base:
        run('hostname-rejected',base+'/',d/'ca.pem',status=8,diagnostic=1)
    class Silent(socketserver.BaseRequestHandler):
        def handle(self): time.sleep(.2)
    silent=socketserver.ThreadingTCPServer(('127.0.0.1',0),Silent)
    silent.daemon_threads=True
    silent_thread=threading.Thread(target=silent.serve_forever,daemon=True);silent_thread.start()
    base=f'https://127.0.0.1:{silent.server_address[1]}'
    run('handshake-cancel',base+'/',d/'ca.pem',status=12,extra=('--cancel-ms','30'))
    run('handshake-timeout',base+'/',d/'ca.pem',status=13,extra=('--timeout-ms','30'))
    silent.shutdown();silent.server_close();silent_thread.join()
    with server(d,'rsa',ssl.TLSVersion.TLSv1_3) as base:
        run('untrusted-rejected',base+'/',d/'other.pem',status=8,diagnostic=1)
        run('cancel',base+'/slow',d/'ca.pem',status=12,extra=('--cancel-ms','75'))
        run('timeout',base+'/slow',d/'ca.pem',status=13,extra=('--timeout-ms','75'))
        run('100-request-reuse',base+'/',d/'ca.pem',extra=('--cycles','100'))
        # Use separate ports for distinct origins, all on loopback with the same CA.
        with contextlib.ExitStack() as stack:
            origins=[base] + [stack.enter_context(server(d,'rsa',ssl.TLSVersion.TLSv1_3)) for _ in range(2)]
            result=subprocess.run([native,str(d/'ca.pem'),str(d/'ca.der'),base+'/',
                                   *(url+'/slow' for url in origins)],
                                  text=True,capture_output=True,timeout=90)
        print(result.stdout,flush=True)
        assert result.returncode==0, result.stderr
    print('PASS: TLS local interoperability and native lifecycle suite',flush=True)
