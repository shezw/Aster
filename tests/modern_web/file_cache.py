# Aster | Persistent HTTP file cache, real navigation and offline pixels | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
from collections import Counter
from contextlib import contextmanager
from email.utils import formatdate
import gzip
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import sqlite3
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
import threading
import time
import zlib

from govuk_task import packet


def png(red, green, blue):
    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', 1, 1, 8, 2, 0, 0, 0)) +
            chunk(b'IDAT', zlib.compress(bytes((0, red, green, blue)))) + chunk(b'IEND', b''))


def page(name):
    return (f'<!doctype html><title>{name}</title><link rel="stylesheet" href="/ui.css">'
            '<body><a href="/two">Next</a><div id="light"></div><img src="/dot.png">'
            '<script src="/script.js"></script>').encode()


class Site(BaseHTTPRequestHandler):
    document = staticmethod(page)

    def versioned(self):
        site = self.server
        modified = 'Mon, 12 Oct 2026 10:20:30 GMT'
        tag = f'"release-{site.version}"'
        data = gzip.compress((f'Version {site.version} ' * 1024).encode(),mtime=0)
        kind = 'text/plain'
        if self.path == '/validate-page':
            kind = 'text/html'
            data = gzip.compress(b'<body style="margin:0;background:#183454"><div id="state" '
                                 b'style="width:60px;height:60px"></div><script src="/repaint.js"></script>')
        elif self.path == '/repaint.js':
            kind = 'text/javascript'
            color = '#34b781' if site.version == 1 else '#de5436'
            script = (f"document.getElementById('state').style.backgroundColor='{color}';"
                      f"console.log('VERSION_PAINTED {site.version}');")
            data = gzip.compress(script.encode())
        date_only = self.path == '/modified'
        etag = self.headers.get('If-None-Match')
        since = self.headers.get('If-Modified-Since')
        # If-None-Match uses weak comparison at the origin.
        match = since == modified if date_only or etag is None else etag.removeprefix('W/') == tag
        status = 304 if match else 200
        site.validation.append((self.path, status, etag, since, 0 if match else len(data)))
        if match and getattr(site,'evict',False):
            site.evict = False
            with sqlite3.connect(site.cache) as db:
                db.execute('delete from files where url=?',(site.base+self.path,))
        self.send_response(status)
        if not date_only:
            self.send_header('ETag', ('W/' if self.path == '/weak' and not match else '') + tag)
        self.send_header('Last-Modified', modified)
        self.send_header('Cache-Control',site.policy)
        self.send_header('X-Generation',str(len(site.validation)))
        if not match:
            self.send_header('Content-Type',kind)
            self.send_header('Content-Encoding','gzip')
            self.send_header('Content-Length',str(len(data)))
        self.end_headers()
        if not match:
            self.wfile.write(data)

    def do_GET(self):
        self.server.counts[self.path] += 1
        if self.path in ('/etag','/modified','/weak','/validate-page','/repaint.js'):
            return self.versioned()
        h = {'Cache-Control': 'max-age=300'}
        if self.path in ('/one', '/two'):
            kind, data = 'text/html', self.document(self.path[1:])
        elif self.path == '/ui.css':
            kind, data = 'text/css', (b'body{margin:0;background:#183454}a{display:block;width:80px;height:30px}'
                b'#light,img{position:absolute;top:40px;width:32px;height:32px}#light{left:12px}img{left:60px}')
        elif self.path == '/script.js':
            kind, data = 'text/javascript', (b"fetch('/data').then(r=>r.text()).then(v=>{if(v==='green'){"
                b"document.querySelector('#light').style.backgroundColor='#34b781';"
                b"console.log('FILE_CACHE_READY',performance.getEntriesByName(location.origin+'/data')[0].transferSize);}});")
        elif self.path == '/data':
            kind, data = 'text/plain', gzip.compress(b'green')
            h.update({'Content-Encoding':'gzip', 'Vary':'Accept-Encoding'})
        elif self.path == '/dot.png':
            kind, data = 'image/png', png(211, 134, 33)
        elif self.path == '/checks':
            kind, data = 'text/html', self.server.script.encode()
            h['Cache-Control'] = 'no-store'
        else:
            kind, data = 'text/plain', str(self.server.counts[self.path]).encode()
            if self.path == '/language':
                data = self.headers['Accept-Language'].encode()
                h['Vary'] = 'Accept-Language'
            elif self.path == '/expires':
                h = {'Expires':formatdate(time.time() + 300, usegmt=True)}
            elif self.path == '/age':
                h['Age'] = '300'
            elif self.path == '/short':
                h['Cache-Control'] = 'max-age=1'
            elif self.path == '/vary':
                h['Vary'] = '*'
            elif self.path == '/variant':
                h['Vary'] = 'Referer'
            elif self.path == '/personal':
                h['Set-Cookie'] = 'a=b; Path=/cookie'
            elif self.path == '/cookie':
                data = self.headers.get('Cookie', 'none').encode()
            elif self.path in ('/private','/no-store','/no-cache'):
                h['Cache-Control'] += ', ' + self.path[1:]
            elif self.path == '/missing':
                self.send_error(404)
                return
        self.send_response(200)
        self.send_header('Content-Type', kind)
        self.send_header('Content-Length', str(len(data)))
        for name,value in h.items():
            self.send_header(name,value)
        self.end_headers()
        self.wfile.write(data)

    def do_POST(self):
        self.server.counts['POST '+self.path] += 1
        self.rfile.read(int(self.headers.get('Content-Length',0)))
        self.send_response(200)
        self.end_headers()

    def log_message(self, *_):
        pass


@contextmanager
def origin(handler=Site):
    with ThreadingHTTPServer(('127.0.0.1',0),handler) as server:
        server.counts = Counter()
        worker = threading.Thread(target=server.serve_forever)
        worker.start()
        try:
            yield server
        finally:
            server.shutdown()
            worker.join()


def main():
    binary,app = [Path(p).resolve() for p in sys.argv[1:3]]
    backend = sys.argv[3] if len(sys.argv)>3 else 'cairo'
    with TemporaryDirectory() as tmp:
        work = Path(tmp)
        frame = work/'actual.argb'
        taps = work/'input'
        taps.write_bytes(packet(0,12,12,250) + packet(2,12,12,300))
        def run(path, *args, fail=False):
            command = [binary,'--app',app,'--meditation','--entry',base+path,'--backend',backend,
                       '--viewport','120x88','--trace-navigation','--run-ms','650','--dump',frame,*args]
            proc = subprocess.run(command,cwd=work,capture_output=True,text=True,timeout=20)
            log = proc.stdout+proc.stderr
            assert (proc.returncode!=0)==fail and 'video=meditation ' in log, (command,log)
            return log

        def pixels():
            raw = frame.read_bytes()
            for x, y, color in [(20,50,'34b781'),(75,50,'d38621'),(110,80,'183454')]:
                rgb = raw[(y*120+x)*4:(y*120+x)*4+3][::-1].hex()
                assert rgb==color,(x,y,color,rgb)
            return raw

        def check(script,*options):
            server.script = ('<script>(async()=>{'+script+
                ";console.log('FILE_CHECK_OK')})().catch(e=>console.log('FILE_CHECK_FAIL',String(e)))</script>")
            log = run('/checks',*options)
            assert 'FILE_CHECK_OK' in log and 'FILE_CHECK_FAIL' not in log,log

        with origin() as server:
            base = f'http://127.0.0.1:{server.server_port}'
            shared = ['/ui.css','/dot.png','/script.js','/data']
            log = run('/one','--timed-replay',taps)
            assert f'document-url {base}/two' in log and 'FILE_CACHE_READY' in log,log
            cold = pixels()
            expected = {p:1 for p in ['/one','/two',*shared]}
            assert server.counts==expected,server.counts
            cache = work/'aster_cache'/'http-cache-v1.sqlite3'
            assert cache.is_file()
            assert 'FILE_CACHE_READY 0' in run('/two') and pixels()==cold
            assert server.counts==expected,server.counts

            server.cache, server.base = cache, base
            server.validation = []
            server.version, server.policy = 1, 'max-age=0'
            def versioned(path,mode='default',transfer=None):
                timing = '' if transfer is None else (
                    f"if(performance.getEntriesByName(location.origin+'{path}').at(-1).transferSize!={transfer})"
                    "throw Error('transfer size');")
                check(f"const r=await fetch('{path}',{{cache:'{mode}'}}),t=await r.text();"
                      f"if(r.status!==200 || t!=='Version {server.version} '.repeat(1024) || "
                      "!r.headers.get('content-type').includes('text/plain'))throw Error('representation');"+timing)
            versioned('/etag')
            server.policy = 'max-age=300'
            versioned('/etag',transfer=300)
            assert server.validation[-1][1:4]==(304,'"release-1"','Mon, 12 Oct 2026 10:20:30 GMT'),server.validation
            versioned('/etag',transfer=0)
            assert len(server.validation)==2
            check("const r=await fetch('/etag');if(r.headers.get('x-generation')!=='2')throw Error('304 headers');")
            server.version, server.policy = 2, 'no-cache'
            versioned('/etag','no-cache')
            versioned('/etag',transfer=300)
            versioned('/modified')
            versioned('/modified',transfer=300)
            assert [r[1] for r in server.validation]==[200,304,200,304,200,304],server.validation
            assert server.validation[-1][2] is None
            with sqlite3.connect(cache) as db:
                db.execute("update files set body=zeroblob(length(body)) where url=?",(base+'/etag',))
            versioned('/etag')
            assert [r[1] for r in server.validation[-2:]]==[304,200],server.validation
            server.policy = 'no-store'
            versioned('/etag')
            versioned('/etag')
            assert [r[1] for r in server.validation[-2:]]==[304,200],server.validation
            server.policy = 'max-age=0'
            versioned('/etag')
            server.evict = True
            versioned('/etag')
            assert [r[1] for r in server.validation[-2:]]==[304,200],server.validation
            versioned('/etag','reload')
            assert server.validation[-1][1:4]==(200,None,None),server.validation
            check("""const r=await fetch('/etag',{headers:{'If-None-Match':'"release-2"'}});
                  if(r.status!==304 || (await r.text())!=='')throw Error('explicit conditional GET');""")
            versioned('/weak')
            versioned('/weak')
            assert [(r[1],r[2]) for r in server.validation[-3:]]==[
                (200,None),(304,'W/"release-2"'),(200,None)],server.validation
            print('Validation exchanges:',server.validation)

            server.validation = []
            server.policy, server.version = 'no-cache', 1
            assert 'VERSION_PAINTED 1' in run('/validate-page')
            online = frame.read_bytes()
            sample = (20*120+20)*4
            assert online[sample:sample+4] == bytes.fromhex('81b734ff')
            log = run('/validate-page')
            assert 'VERSION_PAINTED 1' in log and 'validated=2' in log and frame.read_bytes()==online,log
            server.version = 2
            log = run('/validate-page')
            assert 'VERSION_PAINTED 2' in log and frame.read_bytes()[sample:sample+4]==bytes.fromhex('3654deff'),log
            assert [r[1] for r in server.validation]==[200,200,304,304,200,200],server.validation
            print('HTML and script restart exchanges:',server.validation)


            checks = ['/private','/no-store','/no-cache','/vary','/variant','/age','/personal','/cookie','/missing']
            script = (f"for(const path of {checks!r})await (await fetch(path)).text();"
                      "await (await fetch('/expires')).text();"
                      "if((await (await fetch('/cookie')).text())!=='a=b')throw Error('cookie');"
                      "await (await fetch('/authorization',{headers:{Authorization:'Bearer demo'}})).text();"
                      "await (await fetch('/mode',{cache:'no-store'})).text();")
            check(script)
            check(script)
            for p in [*checks,'/mode','/authorization']:
                assert server.counts[p]==(4 if p=='/cookie' else 2),(p,server.counts)
            assert server.counts['/expires']==1

            check("await fetch('/mutation');await fetch('/mutation',{method:'POST'});await fetch('/mutation');"
                  "await fetch('/reload');await fetch('/reload',{cache:'reload'});await fetch('/reload');"
                  "await fetch('/reload',{cache:'no-cache'});await fetch('/reload');"
                  "await fetch('/short');await fetch('/query?id=1');await fetch('/query?id=2');")
            assert server.counts['/mutation']==2 and server.counts['POST /mutation']==1
            assert server.counts['/reload']==3 and server.counts['/query?id=1']==server.counts['/query?id=2']==1
            for lang in ['en','fr','en']:
                check(f"if((await (await fetch('/language')).text())!=='{lang}')throw Error('language');",
                      '--language',lang)
            assert server.counts['/language']==2
            check("await fetch('/short')")
            assert server.counts['/short']==2

            with sqlite3.connect(cache) as db:
                db.execute("update files set body=zeroblob(length(body)) where url=?",(base+'/data',))
            run('/two')
            assert pixels()==cold and server.counts['/data']==2
            before = server.counts.copy()
            custom = work/'profiles'/'two'
            run('/two','--cache-dir',custom)
            run('/two','--cache-dir',custom)
            assert server.counts-before=={p:1 for p in ['/two',*shared]},(server.counts-before,custom)
            assert (custom/cache.name).is_file()
            # Fill the remaining slots without issuing thousands of HTTP requests.
            # Reloading an existing representation at capacity must preserve its neighbours.
            with sqlite3.connect(custom/cache.name) as db:
                free = 2048 - db.execute('select count(*) from files').fetchone()[0]
                db.executemany('''insert into files
                    select ?,variant,1,expires,reason,headers,body,encoded,checksum,cost
                    from files where url=? limit 1''',
                    [(base+f'/filler/{i}', base+'/data') for i in range(free)])
                assert db.execute('select count(*) from files').fetchone()[0] == 2048
            before = server.counts.copy()
            check("await (await fetch('/data',{cache:'reload'})).text()", '--cache-dir', custom)
            assert server.counts-before == {'/checks':1, '/data':1}
            with sqlite3.connect(custom/cache.name) as db:
                assert db.execute('select count(*) from files').fetchone()[0] == 2048
            check("await (await fetch('/extra')).text()", '--cache-dir', custom)
            check("await (await fetch('/extra')).text()", '--cache-dir', custom)
            assert server.counts['/extra'] == 1
            with sqlite3.connect(custom/cache.name) as db:
                assert db.execute('select count(*) from files').fetchone()[0] <= 2048
                db.execute('delete from files where rowid=(select rowid from files where url like ? limit 1)',
                           (base+'/filler/%',))
                count, used = db.execute('select count(*),sum(cost) from files').fetchone()
                assert count < 2048
                # Set only a synthetic row's metered size to exercise the byte
                # limit independently, without allocating a 64 MiB fixture.
                db.execute('update files set cost=cost+? where rowid=(select rowid from files '
                           'where url like ? order by saved,rowid limit 1)',
                           (64*1024*1024-used, base+'/filler/%'))
            check("await (await fetch('/data',{cache:'reload'})).text()", '--cache-dir', custom)
            with sqlite3.connect(custom/cache.name) as db:
                assert db.execute('select count(*),sum(cost) from files').fetchone() == (count, 64*1024*1024)
            check("await (await fetch('/last')).text()", '--cache-dir', custom)
            with sqlite3.connect(custom/cache.name) as db:
                assert db.execute('select sum(cost) from files').fetchone()[0] <= 64*1024*1024
                assert db.execute('select 1 from files where url=?',(base+'/last',)).fetchone()
            before = server.counts.copy()
            run('/two','--cache-dir','')
            run('/two','--cache-dir',work/'actual.argb'/'impossible')
            assert server.counts-before=={p:2 for p in ['/two',*shared]},server.counts-before
            # Exercise both schema-open failure and corruption first encountered by a row read.
            for damage in ('header', 'table-page'):
                folder = work/damage
                dbpath = folder/cache.name
                run('/two','--cache-dir',folder)
                with sqlite3.connect(dbpath) as db:
                    page_size = db.execute('pragma page_size').fetchone()[0]
                    root = db.execute("select rootpage from sqlite_master where name='files'").fetchone()[0]
                offset = 0 if damage == 'header' else (root-1)*page_size
                with dbpath.open('r+b') as output:
                    output.seek(offset)
                    output.write(b'corrupt test fixture')
                before = server.counts.copy()
                run('/two','--cache-dir',folder)
                assert pixels()==cold and server.counts-before=={p:1 for p in ['/two',*shared]}
                before = server.counts.copy()
                run('/two','--cache-dir',folder)
                assert pixels()==cold and server.counts==before
                with sqlite3.connect(dbpath) as db:
                    assert db.execute('pragma quick_check').fetchall()==[('ok',)]
            print('Cold navigation: 2 HTML, 4 shared files. Restart: 0 origin requests.')
        assert 'FILE_CACHE_READY 0' in run('/two') and pixels()==cold
        run('/two','--deny-network',fail=True)
        run('/two','--cache-dir',work/'empty',fail=True)
        print('Offline restart: identical framebuffer. Freshness, isolation, mutation, corruption and fallback passed.')

if __name__=='__main__':
    main()
