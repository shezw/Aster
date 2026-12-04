#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Local HTTP/WS demo peer. Optional --cert/--key enable HTTPS/WSS."""
import argparse
import base64
import hashlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import ssl
import struct
import time

class Handler(BaseHTTPRequestHandler):
    protocol_version='HTTP/1.1'
    def reply(self,body):
        self.send_response(200);self.send_header('Content-Length',str(len(body)))
        self.send_header('Content-Type','application/json');self.send_header('Connection','close');self.end_headers()
        self.wfile.write(body);self.close_connection=True
    def do_POST(self): self.reply(self.rfile.read(int(self.headers.get('Content-Length',0))))
    def do_GET(self):
        try:
            if self.headers.get('Upgrade','').lower()=='websocket': return self.websocket()
            if self.path=='/slow':time.sleep(.3)
            self.reply(b'{"device":"Aster demo","value":42}')
        except (ConnectionError,ssl.SSLError):pass
    def websocket(self):
        accept=base64.b64encode(hashlib.sha1((self.headers['Sec-WebSocket-Key']+'258EAFA5-E914-47DA-95CA-C5AB0DC85B11').encode()).digest()).decode()
        self.send_response(101);self.send_header('Connection','Upgrade');self.send_header('Upgrade','websocket');self.send_header('Sec-WebSocket-Accept',accept)
        self.send_header('Sec-WebSocket-Protocol','aster.echo');self.end_headers();self.wfile.flush()
        while True:
            head=self.rfile.read(2)
            if len(head)!=2:break
            first,second=head;n=second&127
            if n==126:n=struct.unpack('!H',self.rfile.read(2))[0]
            elif n==127:n=struct.unpack('!Q',self.rfile.read(8))[0]
            if n>262144 or not second&128:break
            mask=self.rfile.read(4);body=self.rfile.read(n)
            if len(mask)!=4 or len(body)!=n:break
            body=bytes(v^mask[i%4] for i,v in enumerate(body));opcode=first&15
            length=bytes([n]) if n<126 else b'\x7e'+struct.pack('!H',n) if n<65536 else b'\x7f'+struct.pack('!Q',n)
            self.wfile.write(bytes([128|opcode])+length+body);self.wfile.flush()
            if opcode==8:break
        self.close_connection=True

def main():
    parser=argparse.ArgumentParser();parser.add_argument('--port',type=int,default=8765);parser.add_argument('--cert');parser.add_argument('--key');args=parser.parse_args()
    server=ThreadingHTTPServer(('127.0.0.1',args.port),Handler)
    if args.cert:
        context=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER);context.load_cert_chain(args.cert,args.key);server.socket=context.wrap_socket(server.socket,server_side=True)
    print(('https' if args.cert else 'http')+'://127.0.0.1:'+str(server.server_port),flush=True)
    try:server.serve_forever()
    except KeyboardInterrupt:pass
    finally:server.server_close()
if __name__=='__main__':main()
