# Aster | Navigation response, retained documents and submitted frames | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
from collections import Counter
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import struct
import subprocess
import threading
from tempfile import TemporaryDirectory
import zlib


def page(code):
    return (f'<!doctype html><meta charset="utf-8"><title>Response {code}</title>'
            '<style>body{margin:0}header{height:65px;background:#244b63;color:white;padding:12px}</style>'
            f'<header><h1>Response {code}</h1></header><p>Read the notice or return to the guide.</p>'
            '<a href="/go#anchor">Open guide</a>').encode()


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        self.server.hits[self.path] += 1
        if self.path == '/broken':
            self.close_connection = True
            return
        routes = {
            '/go': (302, b'discard redirect body', 'text/html'),
            '/doc': (200, b'\xef\xbb\xbf<title>Remote</title><script src="/blocking.js"></script><p id="anchor">tail</p>', 'text/html'),
            '/blocking.js': (200, b'globalThis.parsedTitle=document.title;', 'text/javascript'),
            '/plain': (404, b'\xef\xbb\xbf\n<em>literal</em> &amp;\r\nend', 'Text/Plain; charset=utf-8'),
            '/binary': (500, b'<b>binary payload</b>', 'application/octet-stream'),
            '/asset-page': (200, b'<script src="/asset.js" onerror="document.documentElement.dataset.missing=1"></script>', 'text/html'),
            '/asset.js': (404, b'globalThis.missingAssetRan=true', 'text/javascript'),
            '/attachment': (200, b'<title>attachment</title>', 'text/html'),
        }
        code, body, mime = routes.get(self.path, (404, page(404), 'text/html'))
        if self.path[1:].isdigit():
            code = int(self.path[1:])
            body = b'' if code in (204, 205) else page(code)
        self.send_response(code)
        if self.path == '/go':
            self.send_header('Location', '/doc')
        if self.path == '/attachment':
            self.send_header('Content-Disposition', 'AtTaChMeNt ; filename="notice.html"')
        self.send_header('Content-Type', mime)
        self.send_header('Content-Length', str(len(body)))
        self.send_header('Cache-Control', 'no-store')
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        pass


def check_notice(path):
    data = path.read_bytes()
    chunks = []
    offset = 8
    while offset < len(data):
        size, kind = struct.unpack_from('>I4s', data, offset)
        chunk = data[offset+8:offset+8+size]
        if kind == b'IHDR':
            assert struct.unpack('>IIBBBBB', chunk) == (400, 200, 8, 6, 0, 0, 0)
        if kind == b'IDAT':
            chunks.append(chunk)
        offset += size+12
    pixels = zlib.decompress(b''.join(chunks))
    stride = 1+400*4
    assert len(pixels) == stride*200 and all(pixels[y*stride] == 0 for y in range(200))
    def color(x, y):
        start = y*stride+1+4*x
        return pixels[start:start+3]
    assert color(380, 50) == bytes.fromhex('244b63')
    assert sum(color(x,y) == b'\xff\xff\xff' for x in range(12,230) for y in range(10,70)) > 60


def check(binary, backend, origin, work):
    args = [binary,'--meditation','--console','--viewport','400x200',
            '--budget-mib','unlimited','--trace-navigation','--cache-dir',work/'cache']
    if backend:
        args.extend(['--backend',backend])
    def console(entry, lines, missing_script=False):
        run = subprocess.run([*args,'--entry',origin+entry],input='\n'.join([*lines,'.exit','']),
                             cwd=work,text=True,capture_output=True,timeout=40)
        log = run.stdout + '\n' + run.stderr
        assert run.returncode == int(missing_script) and 'video=meditation ' in log,log
        assert f'status=ok exceptions={int(missing_script)} ' in log and 'closed_blocks=1 ' in log,log
        if missing_script:
            assert [s for s in log.splitlines() if s.startswith('JS:')] == ['JS: script load /asset.js: not found'],log
        return [json.loads(s[6:]) for s in log.splitlines() if s.startswith('CHECK ')],log
    def probe(expression):
        return f'console.log("CHECK "+JSON.stringify({expression}))'
    def navigate(path):
        return f'location.href="{origin}{path}"'
    keep = probe('[document.body===root,history.length===count,location.pathname]')
    doc = probe('[document.title,location.pathname,performance.getEntriesByType("navigation")[0].responseStatus]')
    lines = ['const root=document.body, count=history.length', doc, 'aster.capture({path:"notice.png"})']
    for path in ('/204','/205','/attachment','/broken','/binary'):
        lines.extend([navigate(path),keep])
    lines += ['document.querySelector("a").click()',probe('[parsedTitle,document.querySelector("p").textContent,location.hash]'),
              'history.back()',doc,navigate('/404'),doc,navigate('/503'),doc,navigate('/302'),doc,navigate('/plain'),
              probe('[document.contentType,document.compatMode,document.doctype===null,document.body.firstChild.localName,document.querySelector("pre").textContent,document.querySelector("em")===null,document.cloneNode().contentType]')]
    rows, log = console('/403',lines)
    expected = [['Response 403','/403',403], *([[True,True,'/403']]*5), ['Remote','tail','#anchor'],
                ['Response 403','/403',403], ['Response 404','/404',404], ['Response 503','/503',503],
                ['Response 302','/302',302], ['text/plain','CSS1Compat',True,'pre','\n<em>literal</em> &amp;\nend',True,'text/plain']]
    assert rows == expected,(rows,expected,log)
    check_notice(work/'notice.png')
    initial,_ = console('/204',[probe('[location.href,document.body!==null]')])
    assert initial == [['about:blank', True]],initial
    assets,_ = console('/asset-page',[probe('[document.documentElement.dataset.missing,typeof missingAssetRan]')],missing_script=True)
    assert assets == [['1','undefined']],assets
    plain,_ = console('/plain',[probe('[document.contentType,document.body.firstChild.textContent]')])
    assert plain == [['text/plain','\n<em>literal</em> &amp;\nend']],plain
    return rows


def main():
    p=argparse.ArgumentParser()
    p.add_argument('binary',type=Path)
    p.add_argument('backend',nargs='?',choices=['roman','cairo','thorvg'])
    p.add_argument('--export',type=Path)
    args=p.parse_args()
    with ThreadingHTTPServer(('127.0.0.1',0),Handler) as server, TemporaryDirectory() as tmp:
        server.hits=Counter()
        worker=threading.Thread(target=server.serve_forever,daemon=True)
        worker.start()
        try:
            work=Path(tmp)
            rows=check(args.binary.resolve(),args.backend,f'http://127.0.0.1:{server.server_port}',work)
            assert server.hits['/go']==server.hits['/doc']==server.hits['/blocking.js']==1,server.hits
            if args.export:
                args.export.mkdir(exist_ok=True,parents=True)
                (args.export/'notice.png').write_bytes((work/'notice.png').read_bytes())
                (args.export/'result.json').write_text(json.dumps(dict(states=rows,hits=server.hits),indent=2)+'\n')
            print(args.backend or 'default','HTTP error documents rendered, navigated and restored; no-content and transport failures preserved source')
        finally:
            server.shutdown()
            worker.join()


if __name__=='__main__':
    main()
