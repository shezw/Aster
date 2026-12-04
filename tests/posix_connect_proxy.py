# Aster | Validate a nonblocking host tunnel against fixed loopback responses | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
from pathlib import Path
import socketserver
import ssl
import subprocess
import tempfile
from threading import Event, Thread
from time import sleep
from loopback_tls import certificate_pair


def read_headers(conn):
    blob=b''
    while b'\r\n\r\n' not in blob:
        block=conn.recv(1024)
        if not block or len(blob)>8192:
            raise ValueError('incomplete request headers')
        blob+=block
    return blob


BODY=b'HTTP/1.1 200 OK\r\nContent-Length: 5\r\nConnection: close\r\n\r\nhello'


class Server(socketserver.ThreadingTCPServer):
    allow_reuse_address=True
    daemon_threads=True


class Endpoint(socketserver.BaseRequestHandler):
    def handle(self):
        conn=self.request
        try:
            conn.settimeout(3)
            request=read_headers(conn)
            authority=request.split(b' ',2)[1]
            self.server.connects.append((authority,request))
            case=self.server.case
            if case=='denied' or case=='auth':
                status=b'403 Forbidden' if case=='denied' else b'407 Proxy Authentication Required'
                conn.sendall(b'HTTP/1.1 '+status+b'\r\n\r\n');return
            if case=='stall':
                sleep(0.3);return
            if case=='malformed':
                conn.sendall(b'This is not HTTP\r\n\r\n');return
            if case=='oversize':
                conn.sendall(b'HTTP/1.1 200 OK\r\nX-Pad: '+(b'a'*18000)+b'\r\n\r\n');return
            if case=='incomplete':
                conn.sendall(b'HTTP/1.1 200 OK\r\nX: a');return
            for part in [b'HTTP/1.1 103 Early Hints\r\n\r\nHT', b'TP/1.1 200 OK\r\nX-Proxy: test\r\n', b'\r']:
                conn.sendall(part);sleep(0.005)
            conn.sendall(b'\n'+(BODY if case=='coalesced' else b''))
            if case.startswith('tls'):
                conn=self.server.tls.wrap_socket(conn,server_side=True)
            self.server.requests.append(read_headers(conn))
            self.server.origin_request_seen.set()
            if case!='coalesced':conn.sendall(BODY)
        except (BrokenPipeError,ConnectionResetError,ssl.SSLError):
            pass
        finally:
            if conn is not self.request:conn.close()


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('binary',type=Path)
    p.add_argument('--tls',action='store_true')
    args=p.parse_args()
    with tempfile.TemporaryDirectory() as tmp,Server(('127.0.0.1',0),Endpoint) as server:
        root=Path(tmp);proxy=f'http://127.0.0.1:{server.server_address[1]}'
        if args.tls:
            certificate_pair(root)
            server.tls=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            server.tls.load_cert_chain(root/'server.pem',root/'server.key')
        server.origin_request_seen=Event()
        th=Thread(target=server.serve_forever,daemon=True);th.start()
        def run(case,url,expected,authority,extra=()):
            server.case=case;server.connects=[];server.requests=[]
            server.origin_request_seen.clear()
            proc=subprocess.run([args.binary.resolve(),url,'--connect-proxy',proxy,*extra],
                                text=True,capture_output=True,timeout=8)
            records=[json.loads(line) for line in proc.stdout.splitlines()]
            assert proc.returncode==0 and records[-1]['clean'],(case,proc.stdout,proc.stderr)
            assert records[0]['status']==expected,(case,records)
            assert len(server.connects)==1 and server.connects[0][0]==authority,(case,server.connects)
            assert server.connects[0][1]==b'CONNECT '+authority+b' HTTP/1.1\r\nHost: '+authority+b'\r\n\r\n'
            if expected==0:
                assert server.origin_request_seen.wait(2),case
                assert records[0]['hex']==b'hello'.hex() and server.requests[0].startswith(b'GET /page?q=1 HTTP/1.1\r\n')
            elif case=='tls-wrong-name':assert records[0]['tls_error']==1,records
        try:
            url='http://unresolved.invalid:8080/page?q=1';authority=b'unresolved.invalid:8080'
            run('normal',url,0,authority)
            run('coalesced','http://[2001:db8::12]:8181/page?q=1',0,b'[2001:db8::12]:8181')
            for case,expected in [('denied',8),('auth',8),('malformed',6),('oversize',11),('incomplete',4)]:
                run(case,url,expected,authority)
            run('stall',url,13,authority,['--timeout-ms','85'])
            run('stall',url,12,authority,['--cancel-ms','70'])
            if args.tls:
                run('tls','https://127.0.0.1/page?q=1',0,b'127.0.0.1:443',['--ca',root/'ca.pem'])
                run('tls-wrong-name','https://wrong.invalid/page?q=1',8,b'wrong.invalid:443',['--ca',root/'ca.pem'])
            for invalid in ['http://','http://user@host','http://[broken]:1','https://host','http://host:65536','http://host/path']:
                proc=subprocess.run([args.binary.resolve(),url,'--connect-proxy',invalid],capture_output=True,text=True,timeout=3)
                assert proc.returncode!=0 and json.loads(proc.stdout.splitlines()[-1])['status']==2,invalid
        finally:
            server.shutdown();th.join()
    print('PASS CONNECT origin bytes, fragmented/interim headers, limits, failures, deadline and cancellation'+
          (', origin TLS identity' if args.tls else ''))


if __name__=='__main__':
    main()
