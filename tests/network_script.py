#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""JS fetch/WebSocket against an independent bounded HTTP/TLS/RFC6455 peer."""
import base64
import gzip
import hashlib
import http.server
import json
from pathlib import Path
import socketserver
import ssl
import struct
import subprocess
import sys
import tempfile
import threading
import time
import zipfile

binary=Path(sys.argv[1]).resolve()
http_on,ws_on,tls_on=(arg=='ON' for arg in sys.argv[2:5])
reports=[]

class Server(socketserver.ThreadingMixIn,http.server.HTTPServer):
    daemon_threads=True
    allow_reuse_address=True
    tls=None
    def get_request(self):
        conn,address=self.socket.accept();conn.settimeout(3)
        if self.tls:
            try:conn=self.tls.wrap_socket(conn,server_side=True)
            except (ssl.SSLError,OSError) as e:
                conn.close();raise
        return conn,address
    def handle_error(self,*args):
        self.errors.append('unexpected server failure')

class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version='HTTP/1.1'
    def log_message(self,*args): pass
    def do_HEAD(self): self.reply(200,b'head body')
    def do_POST(self): self.reply(200,self.rfile.read(int(self.headers.get('Content-Length',0))))
    def do_GET(self):
        try: self.get()
        except (BrokenPipeError,ConnectionResetError,ssl.SSLError,TimeoutError): pass
    def reply(self,status,body,headers=()):
        self.send_response(status)
        self.send_header('Content-Length',str(len(body)))
        self.send_header('Connection','close')
        for k,v in headers: self.send_header(k,v)
        self.end_headers()
        if self.command!='HEAD': self.wfile.write(body)
        self.close_connection=True
    def get(self):
        if self.path.startswith('/ws'): return self.websocket()
        if self.path=='/missing':return self.reply(404,b'missing')
        if self.path=='/parts':
            self.send_response(200);self.send_header('Content-Length','6');self.end_headers()
            self.wfile.write(b'abc');self.wfile.flush()
            if not self.server.parts.wait(2):self.server.errors.append('no progress before final body bytes')
            self.wfile.write(b'def');self.close_connection=True;return
        if self.path=='/release-parts':
            self.server.parts.set();return self.reply(200,b'ok')
        if self.path=='/redirect': return self.reply(302,b'',[('Location','/get')])
        if self.path=='/loop': return self.reply(302,b'',[('Location','/loop')])
        if self.path=='/local-redirect': return self.reply(302,b'',[('Location','file:///data.txt')])
        if self.path=='/compressed':
            return self.reply(200,gzip.compress(b'compressed'),[('Content-Encoding','gzip')])
        if self.path=='/bad-coding':
            return self.reply(200,b'compressed',[('Content-Encoding','gzip')])
        if self.path=='/negotiation':
            return self.reply(200,self.headers.get('Accept-Encoding','').encode())
        if self.path=='/release':
            self.server.gate.set();return self.reply(200,b'ok')
        if self.path=='/gate':
            self.server.gate.clear();self.send_response(200);self.send_header('Content-Length','4');self.end_headers();self.wfile.flush()
            if not self.server.gate.wait(3):self.server.errors.append('client waited for body before exposing response headers')
            else:self.wfile.write(b'slow')
            self.close_connection=True;return
        if self.path=='/never-admitted':self.server.errors.append('queued cancellation reached the peer')
        if self.path=='/delay': time.sleep(.4)
        if self.path=='/slow':
            self.send_response(200);self.send_header('Content-Length','4');self.end_headers();self.wfile.flush()
            time.sleep(.3);self.wfile.write(b'slow');self.close_connection=True;return
        if self.path=='/short':
            self.send_response(200);self.send_header('Content-Length','10');self.end_headers();self.wfile.write(b'bad');self.close_connection=True;return
        if self.path=='/large': return self.reply(200,b'x'*262145)
        if self.path=='/chunked':
            self.send_response(200);self.send_header('Transfer-Encoding','chunked');self.send_header('Connection','close');self.end_headers()
            self.wfile.write(b'3\r\nabc\r\n2\r\nde\r\n0\r\n\r\n');self.close_connection=True;return
        self.reply(200,b'{"value":42}',[('Content-Type','application/json'),('X-Test','one'),('X-Test','two'),('Set-Cookie','secret')])
    def websocket(self):
        if self.path=='/ws-reject': return self.reply(403,b'denied')
        accept=base64.b64encode(hashlib.sha1((self.headers['Sec-WebSocket-Key']+'258EAFA5-E914-47DA-95CA-C5AB0DC85B11').encode()).digest()).decode()
        self.send_response(101);self.send_header('Upgrade','websocket');self.send_header('Connection','Upgrade');self.send_header('Sec-WebSocket-Accept',accept)
        if self.headers.get('Sec-WebSocket-Protocol'): self.send_header('Sec-WebSocket-Protocol',self.headers['Sec-WebSocket-Protocol'].split(',')[0].strip())
        self.end_headers();self.wfile.flush();self.connection.settimeout(2)
        while True:
            start=self.rfile.read(2)
            if len(start)!=2: break
            first,second=start;assert second&128 and first&128
            n=second&127
            if n==126:n=struct.unpack('!H',self.rfile.read(2))[0]
            if n==127:n=struct.unpack('!Q',self.rfile.read(8))[0]
            mask=self.rfile.read(4);data=self.rfile.read(n)
            if len(data)!=n:break
            data=bytes(c^mask[i%4] for i,c in enumerate(data))
            op=first&15
            length=bytes([len(data)]) if len(data)<126 else b'\x7e'+struct.pack('!H',len(data))
            self.wfile.write(bytes([128|op])+length+data);self.wfile.flush()
            if op==8:break
        self.close_connection=True

def run(root,code,expected,extra=(),package=False,name='case'):
    (root/'index.html').write_text('<!doctype html><script src="test.js"></script>')
    (root/'test.js').write_text(code)
    (root/'data.txt').write_text('local-file')
    app=root
    if package:
        app=root.parent/'test.astp'
        with zipfile.ZipFile(app,'w',compression=zipfile.ZIP_DEFLATED) as z:
            for p in root.iterdir():z.write(p,p.name)
    result=subprocess.run([str(binary),'--app',str(app),'--run-ms','5000','--stack-limit','2097152',*extra],text=True,capture_output=True,timeout=15)
    records=[json.loads(line) for line in result.stdout.splitlines() if line.startswith('{')]
    messages=[r.get('message') for r in records if r.get('kind')=='console']
    assert result.returncode==0 and expected in messages,(name,result.returncode,result.stdout,result.stderr)
    summary=records[-1];assert summary['closed_live']==summary['instance_live'],summary
    reports.append({'case':name,'packaged':package,'result':summary})
    print(json.dumps(reports[-1]),flush=True)

PREFIX='''
const eq=(a,b)=>{if(!Object.is(a,b))throw Error(String(a)+' != '+b);};
const reject=async(p,name='TypeError')=>{try{await p;}catch(e){eq(e.name,name);return;}throw Error('missing rejection');};
const wait=ms=>new Promise(r=>setTimeout(r,ms));
(async()=>{
'''
SUFFIX="console.log('NETWORK PASS');})().catch(e=>console.error(String(e)+' '+e.stack));"
HTTP='''
let r=await fetch(BASE+'/get');eq(r.status,200);eq(r.headers.get('x-test'),'one, two');eq(r.headers.get('set-cookie'),null);eq((await r.json()).value,42);
let caught=false;try{r.headers.set('x','y');}catch(e){caught=e instanceof TypeError||e.name==='TypeError';}eq(caught,true);
eq(await (await fetch(BASE+'/post',{method:'POST',body:'你好'})).text(),'你好');
eq((await (await fetch(BASE+'/post',{method:'POST',body:new Uint8Array([0,255,1]).subarray(1)})).bytes()).join(','),'255,1');
r=await fetch(BASE+'/get',{method:'HEAD'});eq(r.body,null);eq(await r.text(),'');
eq(await(await fetch(BASE+'/chunked')).text(),'abcde');
r=await fetch(BASE+'/redirect');eq(r.redirected,true);eq(r.url,BASE+'/get');eq((await r.json()).value,42);
eq((await fetch(BASE+'/redirect',{redirect:'manual'})).type,'opaqueredirect');
await reject(fetch(BASE+'/redirect',{redirect:'error'}));await wait(5);await reject(fetch(BASE+'/loop'));await wait(5);
await reject(fetch(BASE+'/local-redirect'));await wait(5);const gz=await fetch(BASE+'/compressed');eq(gz.headers.get('content-encoding'),'gzip');eq(await gz.text(),'compressed');
const badCoding=await fetch(BASE+'/bad-coding');await reject(badCoding.text());
const negotiated=await (await fetch(BASE+'/negotiation')).text();eq(negotiated==='gzip, deflate'||negotiated==='gzip, deflate, br',true);
eq(await (await fetch(BASE+'/negotiation',{headers:{Range:'bytes=0-4'}})).text(),'identity');await wait(5);
let c=new AbortController(),reason={cancel:true},promise=fetch(BASE+'/delay',{signal:c.signal});c.abort(reason);
await promise.then(()=>{throw Error('not aborted');},e=>eq(e,reason));await wait(5);
r=await fetch(BASE+'/gate');eq(await(await fetch(BASE+'/release')).text(),'ok');eq(await r.text(),'slow');
c=new AbortController();r=await fetch(BASE+'/slow',{signal:c.signal});
const reading=r.text();c.abort(reason);await reading.then(()=>{throw Error('body not aborted');},e=>eq(e,reason));await wait(5);
r=await fetch(BASE+'/slow');let copy=r.clone();await r.body.cancel();eq(await copy.text(),'slow');
r=await fetch(BASE+'/slow');let reader=r.body.getReader(),pending=reader.read();await reader.cancel();eq((await pending).done,true);await wait(5);
r=await fetch(BASE+'/slow');reader=r.body.getReader();pending=reader.read();reader.releaseLock();await reject(pending);eq(await r.body.getReader().read().then(x=>x.value.length),4);
r=await fetch(BASE+'/short');await reject(r.text());
r=await fetch(BASE+'/large');await reject(r.text());
await reject(fetch(BASE+'/delay',{signal:AbortSignal.timeout(5)}),'TimeoutError');await wait(5);
for(let i=0;i<20;i++)eq((await(await fetch(BASE+'/get')).json()).value,42);
'''
WS='''
await new Promise((resolve,reject)=>{
 const s=new WebSocket(WS,['aster.echo']);eq(s.readyState,0);let step=0;
 s.onerror=()=>reject(Error('socket error'));
 s.onopen=()=>{eq(s.protocol,'aster.echo');s.send('你好');};
 s.onmessage=async e=>{try{eq(e.isTrusted,true);
  if(step++===0){eq(e.data,'你好');s.send(new Uint8Array([9,0,255]).subarray(1));}
  else if(step===2){eq(e.data instanceof Blob,true);eq((await e.data.bytes()).join(','),'0,255');s.binaryType='arraybuffer';s.send(new Uint8Array([3,4]));}
  else {eq(e.data instanceof ArrayBuffer,true);eq(new Uint8Array(e.data).join(','),'3,4');s.close(3001,'done');}
 }catch(e){reject(e);}};
 s.onclose=e=>{try{eq(e.wasClean,true);eq(e.code,3001);eq(e.reason,'done');eq(s.readyState,3);resolve();}catch(e){reject(e);}};
});
await new Promise((resolve,reject)=>{const s=new WebSocket(WS+'-reject');let errors=0;s.onerror=()=>errors++;s.onclose=e=>{try{eq(errors,1);eq(e.code,1006);eq(e.wasClean,false);resolve();}catch(e){reject(e);}};});
for(const code of [0,1001,2000,5000]){const s=new WebSocket(WS);let caught=false;try{s.close(code);}catch(e){caught=e.name==='InvalidAccessError';}eq(caught,true);s.close();await wait(5);}
'''
with tempfile.TemporaryDirectory(prefix='aster-network-js-') as temp:
    folder=Path(temp);root=folder/'app';root.mkdir()
    interfaces=Path(__file__).with_name('network_interfaces.js').read_text()
    run(root,interfaces,'COMPLETE 13',name='interfaces-directory')
    run(root,interfaces,'COMPLETE 13',package=True,name='interfaces-package')
    if http_on or ws_on:
        server=Server(('127.0.0.1',0),Handler);server.errors=[];server.gate=threading.Event();server.parts=threading.Event()
        threading.Thread(target=server.serve_forever,daemon=True).start()
        base=f'http://127.0.0.1:{server.server_port}'
        globals_='const BASE='+json.dumps(base)+';const WS='+json.dumps(base.replace('http:','ws:')+'/ws')+';'
        try:
            run(root,globals_+PREFIX+(HTTP if http_on else '')+(WS if ws_on else '')+SUFFIX,'NETWORK PASS',name='http-websocket')
            run(root,globals_+PREFIX+(HTTP if http_on else '')+(WS if ws_on else '')+SUFFIX,'NETWORK PASS',package=True,name='package-network')
            if http_on:
                xhr=Path(__file__).with_name('network_xhr.js').read_text()
                run(root,globals_+PREFIX+xhr+SUFFIX,'NETWORK PASS',name='xhr-lifecycle')
            else:
                run(root,"console.log(typeof XMLHttpRequest)",'undefined',name='xhr-not-compiled')
            denied=PREFIX+('await reject(fetch(BASE+"/get"));' if http_on else '')
            if ws_on:denied+="let caught=false;try{new WebSocket(WS);}catch(e){caught=e.name==='SecurityError';}eq(caught,true);"
            run(root,globals_+denied+SUFFIX,'NETWORK PASS',extra=['--deny-network'],name='network-policy')
            if http_on:run(root,globals_+PREFIX+"await reject(fetch(BASE+'/delay'));"+SUFFIX,'NETWORK PASS',extra=['--network-timeout-ms','10'],name='native-timeout')
            if http_on:
                # Four active slots, each batch takes 400 ms. A queued caller
                # can still abort; the two transport batches each fit in 680 ms.
                queue_case="""
const tasks=Array.from({length:8},()=>fetch(BASE+'/delay').then(r=>r.json()));
const c=new AbortController(), rejected=fetch(BASE+'/never-admitted',{signal:c.signal}).catch(e=>e);
c.abort('queued');eq(await rejected,'queued');
const timed=fetch(BASE+'/never-admitted',{signal:AbortSignal.timeout(40)}).catch(e=>e.name);
eq(await timed,'TimeoutError');
await new Promise((resolve,reject)=>{
    const x=new XMLHttpRequest();x.open('GET',BASE+'/never-admitted');x.timeout=40;
    x.ontimeout=resolve;x.onload=x.onerror=()=>reject(Error('expected queued XHR timeout'));x.send();
});
const values=await Promise.all(tasks);eq(values.length,8);
for(const obj of values)eq(obj.value,42);
"""
                run(root,globals_+PREFIX+queue_case+SUFFIX,'NETWORK PASS',
                    extra=['--network-timeout-ms','680'],name='fetch-admission-budget')
            if tls_on:
                def command(*args):subprocess.run(['openssl',*map(str,args)],check=True,stdout=subprocess.DEVNULL,stderr=subprocess.PIPE)
                command('req','-x509','-newkey','rsa:2048','-nodes','-keyout',folder/'ca.key','-out',folder/'ca.pem','-days','2','-subj','/CN=Aster test CA','-addext','basicConstraints=critical,CA:TRUE')
                command('req','-new','-newkey','ec','-pkeyopt','ec_paramgen_curve:prime256v1','-pkeyopt','ec_param_enc:named_curve','-nodes','-keyout',folder/'server.key','-out',folder/'server.csr','-subj','/CN=localhost')
                (folder/'ext').write_text('subjectAltName=IP:127.0.0.1\nbasicConstraints=critical,CA:FALSE\nkeyUsage=critical,digitalSignature\nextendedKeyUsage=serverAuth\n')
                command('x509','-req','-in',folder/'server.csr','-CA',folder/'ca.pem','-CAkey',folder/'ca.key','-CAcreateserial','-out',folder/'server.pem','-days','1','-extfile',folder/'ext')
                secure=Server(('127.0.0.1',0),Handler);secure.errors=[]
                ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER);ctx.load_cert_chain(folder/'server.pem',folder/'server.key');secure.tls=ctx
                threading.Thread(target=secure.serve_forever,daemon=True).start()
                https=f'https://127.0.0.1:{secure.server_port}'
                secureglobals='const BASE='+json.dumps(https)+';const WS='+json.dumps(https.replace('https:','wss:')+'/ws')+';'
                try:
                    run(root,secureglobals+PREFIX+("eq((await(await fetch(BASE+'/get')).json()).value,42);" if http_on else '')+(WS if ws_on else '')+SUFFIX,'NETWORK PASS',extra=['--ca',str(folder/'ca.pem')],name='https-wss')
                    if http_on:run(root,secureglobals+PREFIX+"await reject(fetch(BASE+'/get'));"+SUFFIX,'NETWORK PASS',name='unconfigured-ca-rejected')
                finally:secure.shutdown();secure.server_close()
                assert not secure.errors,secure.errors
        finally:server.shutdown();server.server_close()
        assert not server.errors,server.errors
    else:
        run(root,PREFIX+"await reject(fetch('http://127.0.0.1:1/'));eq(typeof WebSocket,'undefined');eq(typeof XMLHttpRequest,'undefined');eq(await(await fetch('data.txt')).text(),'local-file');"+SUFFIX,'NETWORK PASS',name='network-disabled-local-works')
print('PASS: '+str(len(reports))+' network JS scenarios')
