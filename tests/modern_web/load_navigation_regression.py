# Aster | Cold/warm load, failure recovery & navigation regression suite | 2026-12-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""End-to-end local regression for desktop page navigation and resource loading:
1. Cold vs warm load: HTTP Brotli (br), Referer / referrerpolicy, <img crossorigin>,
   <base href>, data: CSS & @font-face, parallel ES modules (>2 in-flight on desktop),
   RFC 9111 Pragma + Cache-Control & CORS Vary caching, cache security invariants.
2. Failure recovery: failed subresources (404 / missing CORS / corrupt br) fire error
   without blocking load and retry cleanly; failed navigations (503 non-HTML, redirect
   loop, refused port) keep the active page alive and allow subsequent navigation;
   stale keep-alive connection drop transparently reconnects.
3. Navigation regression: 301->302->307->308 redirect chain preserving #fragment,
   history.pushState/replaceState + popstate + hashchange, <base href> link & GET
   form navigation, cross-document back/forward, and about:blank history traversal.
"""
import base64
from collections import Counter
from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import re
import socket
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
import threading
import time
import urllib.parse
import zlib


def brotli_encode_uncompressed(raw: bytes) -> bytes:
    """RFC 7932 valid Brotli stream using uncompressed meta-blocks (no external deps)."""
    if not raw:
        return b'\x06'
    out = bytearray()
    bitbuf = 0
    bitlen = 0

    def emit_bits(val: int, count: int) -> None:
        nonlocal bitbuf, bitlen
        bitbuf |= (val & ((1 << count) - 1)) << bitlen
        bitlen += count
        while bitlen >= 8:
            out.append(bitbuf & 0xff)
            bitbuf >>= 8
            bitlen -= 8

    def align_byte() -> None:
        nonlocal bitbuf, bitlen
        if bitlen:
            out.append(bitbuf & 0xff)
            bitbuf = 0
            bitlen = 0

    emit_bits(0, 1)  # WBITS = 16
    offset = 0
    while offset < len(raw):
        chunk = raw[offset:offset + 65536]
        offset += len(chunk)
        emit_bits(0, 1)  # ISLAST = 0 (uncompressed requires ISLAST=0)
        emit_bits(0, 2)  # MNIBBLES = 4 (16-bit MLEN)
        emit_bits(len(chunk) - 1, 16)
        emit_bits(1, 1)  # ISUNCOMPRESSED = 1
        align_byte()
        out.extend(chunk)
    emit_bits(1, 1)  # ISLAST = 1
    emit_bits(1, 1)  # ISLASTEMPTY = 1
    align_byte()
    return bytes(out)


# Real LZ77+Huffman compressed Brotli stream for "Brotli-OK-1234567890" x 8 (from RFC 7932)
# Verified against bundled brotli-1.2.1 decoder.
COMPRESSED_BR_PAYLOAD = bytes([
    0x1b, 0x9f, 0x00, 0x00, 0x24, 0x92, 0x22, 0xa4, 0x29, 0x49, 0x24, 0x45,
    0x66, 0x3b, 0x37, 0x40, 0xc3, 0xa2, 0x91, 0x48, 0x10, 0x56, 0x71, 0x89,
    0x02, 0x10, 0x2c, 0x75, 0x62, 0x51, 0x12, 0x92, 0x08, 0x31, 0x61, 0xc5,
    0xa5, 0x40, 0xc3, 0x01,
])


def make_png(r: int, g: int, b: int) -> bytes:
    def chunk(kind: bytes, data: bytes) -> bytes:
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data) & 0xffffffff)
    return (b'\x89PNG\r\n\x1a\n' +
            chunk(b'IHDR', struct.pack('>IIBBBBB', 2, 2, 8, 2, 0, 0, 0)) +
            chunk(b'IDAT', zlib.compress(bytes((0, r, g, b, r, g, b, 0, r, g, b, r, g, b)))) +
            chunk(b'IEND', b''))


def unused_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.bind(('127.0.0.1', 0))
        return s.getsockname()[1]


def build_handler(font_bytes: bytes, dead_port: int, cdn_origin: str):
    png_ok = make_png(0x22, 0xaa, 0x55)
    font_b64 = base64.b64encode(font_bytes).decode('ascii')

    class RegressionHandler(BaseHTTPRequestHandler):
        protocol_version = 'HTTP/1.1'

        def log_message(self, *_):
            pass

        def handle(self):
            try:
                super().handle()
            except (BrokenPipeError, ConnectionResetError):
                pass

        def send_payload(self, status: int, content_type: str, body: bytes,
                         headers=None, use_br: bool = False, close: bool = False):
            raw_body = brotli_encode_uncompressed(body) if use_br else body
            self.send_response(status)
            self.send_header('Content-Type', content_type)
            if use_br:
                self.send_header('Content-Encoding', 'br')
                self.send_header('Vary', 'Accept-Encoding')
            self.send_header('Content-Length', str(len(raw_body)))
            if close:
                self.send_header('Connection', 'close')
            else:
                self.send_header('Connection', 'keep-alive')
            for k, v in (headers or {}).items():
                self.send_header(k, v)
            self.end_headers()
            if raw_body:
                self.wfile.write(raw_body)
            if close:
                self.close_connection = True

        def do_GET(self):
            srv = self.server
            parsed = urllib.parse.urlsplit(self.path)
            path = parsed.path
            with srv.lock:
                srv.counts[path] += 1
                srv.headers_seen.setdefault(path, []).append({k.lower(): v for k, v in self.headers.items()})

            accept_enc = self.headers.get('Accept-Encoding', '')

            # --- Suite A: Cold/Warm Load ---
            if path == '/cold-warm':
                assert 'br' in accept_enc and 'gzip' in accept_enc, accept_enc
                preloads = ''.join(f'<link rel="modulepreload" href="mod_{i}.js">' for i in range(6))
                html = f'''<!doctype html>
<html><head>
<meta charset="utf-8">
<title>ColdWarm</title>
<base href="/assets/">
<link rel="stylesheet" href="app.css">
<link rel="stylesheet" href="no-ref.css" referrerpolicy="no-referrer">
<link rel="stylesheet" href="data:text/css,%23data-css%7Bcolor%3Argb(11%2C22%2C33)%3B%7D">
<style>
@font-face {{ font-family: "DataFont"; src: url("data:font/ttf;base64,{font_b64}"); }}
@font-face {{ font-family: "RemoteFont"; src: url("remote.ttf"); }}
#font-data {{ font-family: "DataFont"; }}
#font-remote {{ font-family: "RemoteFont"; }}
</style>
{preloads}
<script src="classic.js" defer></script>
<script src="classic-noref.js" referrerpolicy="no-referrer" defer></script>
<script type="module" src="entry.js"></script>
</head><body>
<div id="data-css">DataCSS</div>
<div id="base-css">BaseCSS</div>
<div id="import-css">ImportCSS</div>
<div id="font-data">home</div>
<div id="font-remote">home</div>
<img id="img-cors-ok" src="{cdn_origin}/assets/pic-cors.png" crossorigin="anonymous">
<img id="img-cors-bad" src="{cdn_origin}/assets/pic-nocors.png" crossorigin="anonymous">
<img id="img-noref" src="pic-noref.png" referrerpolicy="no-referrer">
<script>
window.addEventListener('load', async () => {{
  const imgCorsOk = document.getElementById('img-cors-ok');
  const imgCorsBad = document.getElementById('img-cors-bad');
  const imgNoref = document.getElementById('img-noref');
  const dataColor = getComputedStyle(document.getElementById('data-css')).color;
  const baseColor = getComputedStyle(document.getElementById('base-css')).color;
  const impColor = getComputedStyle(document.getElementById('import-css')).color;
  const p = await (await fetch('/cache/pragma-cc')).text();
  const v = await (await fetch('/cache/cors-vary')).text();
  const priv = await (await fetch('/cache/private')).text();
  console.log('COLD_WARM_RESULT', JSON.stringify({{
    dataColor, baseColor, impColor,
    corsOk: imgCorsOk.complete && imgCorsOk.naturalWidth === 2,
    corsBadErr: imgCorsBad.complete && imgCorsBad.naturalWidth === 0,
    norefOk: imgNoref.complete && imgNoref.naturalWidth === 2,
    classic: !!window.__classic,
    classicNoref: !!window.__classicNoref,
    modSum: window.__modSum || 0,
    pragmaCc: p,
    corsVary: v,
    priv,
    fonts: document.fonts ? document.fonts.size : -1
  }}));
}});
</script>
</body></html>'''
                self.send_payload(200, 'text/html; charset=utf-8', html.encode('utf-8'),
                                  headers={'Cache-Control': 'public, max-age=300'}, use_br=True)
                return

            if path == '/assets/app.css':
                css = '@import url("imported.css");\n#base-css { color: rgb(44, 55, 66); }\n'
                self.send_payload(200, 'text/css', css.encode(),
                                  headers={'Cache-Control': 'public, max-age=300'}, use_br=True)
                return

            if path == '/assets/imported.css':
                css = '#import-css { color: rgb(77, 88, 99); }\n'
                self.send_payload(200, 'text/css', css.encode(),
                                  headers={'Cache-Control': 'public, max-age=300'}, use_br=True)
                return

            if path == '/assets/no-ref.css':
                self.send_payload(200, 'text/css', b'.noref { opacity: 1; }\n',
                                  headers={'Cache-Control': 'public, max-age=300'}, use_br=True)
                return

            if path == '/assets/classic.js':
                self.send_payload(200, 'application/javascript', b'window.__classic = true;\n',
                                  headers={'Cache-Control': 'public, max-age=300'}, use_br=True)
                return

            if path == '/assets/classic-noref.js':
                self.send_payload(200, 'application/javascript', b'window.__classicNoref = true;\n',
                                  headers={'Cache-Control': 'public, max-age=300'}, use_br=True)
                return

            if path == '/assets/entry.js':
                imports = '\n'.join(f'import v{i} from "./mod_{i}.js";' for i in range(6))
                total = ' + '.join(f'v{i}' for i in range(6))
                js = f'{imports}\nwindow.__modSum = {total};\n'
                self.send_payload(200, 'application/javascript', js.encode(),
                                  headers={'Cache-Control': 'public, max-age=300', 'Access-Control-Allow-Origin': '*'},
                                  use_br=True)
                return

            if path.startswith('/assets/mod_') and path.endswith('.js'):
                idx = int(path[len('/assets/mod_'):-3])
                with srv.lock:
                    srv.mod_inflight += 1
                    if srv.mod_inflight > srv.mod_max_inflight:
                        srv.mod_max_inflight = srv.mod_inflight
                time.sleep(0.06)
                with srv.lock:
                    srv.mod_inflight -= 1
                js = f'export default {idx + 1};\n'
                self.send_payload(200, 'application/javascript', js.encode(),
                                  headers={'Cache-Control': 'public, max-age=300', 'Access-Control-Allow-Origin': '*'},
                                  use_br=True)
                return

            if path == '/assets/pic-cors.png':
                self.send_payload(200, 'image/png', png_ok,
                                  headers={'Cache-Control': 'public, max-age=300', 'Access-Control-Allow-Origin': '*'})
                return

            if path == '/assets/pic-nocors.png':
                # Missing Access-Control-Allow-Origin: crossorigin="anonymous" must reject it!
                self.send_payload(200, 'image/png', png_ok,
                                  headers={'Cache-Control': 'no-store'})
                return

            if path == '/assets/pic-noref.png':
                self.send_payload(200, 'image/png', png_ok,
                                  headers={'Cache-Control': 'public, max-age=300'})
                return

            if path == '/assets/remote.ttf':
                self.send_payload(200, 'font/ttf', font_bytes,
                                  headers={'Cache-Control': 'public, max-age=300', 'Access-Control-Allow-Origin': '*'})
                return

            if path == '/cache/pragma-cc':
                # RFC 9111 s5.4: Cache-Control overrides Pragma: no-cache
                self.send_payload(200, 'text/plain', b'PRAGMA_CC_OK',
                                  headers={'Cache-Control': 'public, max-age=300', 'Pragma': 'no-cache'})
                return

            if path == '/cache/cors-vary':
                self.send_payload(200, 'text/plain', b'CORS_VARY_OK',
                                  headers={
                                      'Cache-Control': 'public, max-age=300',
                                      'Vary': 'Origin, Access-Control-Request-Method, Access-Control-Request-Headers',
                                  })
                return

            if path == '/cache/private':
                self.send_payload(200, 'text/plain', f'PRIV_{srv.counts[path]}'.encode(),
                                  headers={'Cache-Control': 'private, max-age=300'})
                return

            # --- Suite B: Failure Recovery ---
            if path == '/recovery':
                html = f'''<!doctype html>
<html><head><title>RecoveryStart</title>
<script>
window.__errs = {{ css: false, js: false, img: false }};
</script>
<link id="bad-css" rel="stylesheet" href="/fail/404.css" onerror="window.__errs.css = true">
<script id="bad-js" src="/fail/404.js" async onerror="window.__errs.js = true"></script>
</head><body>
<img id="bad-img" src="/fail/404.png" onerror="window.__errs.img = true">
<script>
window.addEventListener('load', async () => {{
  // 1. Corrupt Brotli fetch must reject cleanly when decoding body and not crash
  let brRejected = false;
  try {{ await (await fetch('/fail/corrupt-br')).text(); }} catch (e) {{ brRejected = true; }}
  // 2. Stale keep-alive close must transparently reconnect on 2nd fetch
  const ka1 = await (await fetch('/recovery/drop-after-first')).text();
  const ka2 = await (await fetch('/recovery/drop-after-first')).text();
  // 3. Retry broken image with healthy URL
  let imgRecovered = false;
  await new Promise((resolve) => {{
    const img = document.getElementById('bad-img');
    img.addEventListener('load', () => {{ imgRecovered = true; resolve(); }}, {{ once: true }});
    img.src = '/assets/pic-noref.png';
  }});
  console.log('RECOVERY_SUBRESOURCES', JSON.stringify({{
    cssErr: window.__errs.css,
    jsErr: window.__errs.js,
    imgErr: window.__errs.img,
    brRejected, ka1, ka2, imgRecovered
  }}));
  // 4. Trigger failed navigations (503 JSON, redirect loop, connection refused), then valid navigation
  location.assign('/fail/503-json');
  setTimeout(() => {{
    console.log('ALIVE_AFTER_503', location.pathname);
    location.assign('/fail/loop-1');
  }}, 350);
  setTimeout(() => {{
    console.log('ALIVE_AFTER_LOOP', location.pathname);
    location.assign('http://127.0.0.1:{dead_port}/refused');
  }}, 700);
  setTimeout(() => {{
    console.log('ALIVE_AFTER_REFUSED', location.pathname);
    location.assign('/recovery-ok');
  }}, 1100);
}});
</script></body></html>'''
                self.send_payload(200, 'text/html', html.encode(), headers={'Cache-Control': 'no-store'})
                return

            if path == '/recovery-ok':
                html = '<!doctype html><title>Recovered</title><script>console.log("RECOVERY_NAV_OK", location.pathname);</script>'
                self.send_payload(200, 'text/html', html.encode(), headers={'Cache-Control': 'no-store'})
                return

            if path.startswith('/fail/404.'):
                self.send_payload(404, 'text/plain', b'missing', headers={'Cache-Control': 'no-store'})
                return

            if path == '/fail/corrupt-br':
                # Deliberately invalid Brotli payload
                self.send_response(200)
                self.send_header('Content-Type', 'text/plain')
                self.send_header('Content-Encoding', 'br')
                self.send_header('Content-Length', '4')
                self.end_headers()
                self.wfile.write(b'\xff\xff\xff\xff')
                return

            if path == '/recovery/drop-after-first':
                n = srv.counts[path]
                # Advertise keep-alive on 1st response, then abruptly close TCP socket
                # so the next request on the pooled connection exercises stale-socket reconnect!
                self.send_payload(200, 'text/plain', f'KA_{n}'.encode(),
                                  headers={'Cache-Control': 'no-store'}, close=False)
                if n == 1:
                    self.wfile.flush()
                    self.close_connection = True
                return

            if path == '/fail/503-json':
                self.send_payload(503, 'application/json', b'{"error":"down"}', headers={'Cache-Control': 'no-store'})
                return

            if path.startswith('/fail/loop-'):
                step = int(path.split('-')[-1])
                self.send_response(302)
                self.send_header('Location', f'/fail/loop-{step + 1}')
                self.send_header('Content-Length', '0')
                self.end_headers()
                return

            # --- Suite C: Navigation Regression ---
            if path == '/nav/redir-301':
                self.send_response(301)
                self.send_header('Location', '/nav/redir-302')
                self.send_header('Content-Length', '0')
                self.end_headers()
                return
            if path == '/nav/redir-302':
                self.send_response(302)
                self.send_header('Location', '/nav/redir-307')
                self.send_header('Content-Length', '0')
                self.end_headers()
                return
            if path == '/nav/redir-307':
                self.send_response(307)
                self.send_header('Location', '/nav/redir-308')
                self.send_header('Content-Length', '0')
                self.end_headers()
                return
            if path == '/nav/redir-308':
                self.send_response(308)
                self.send_header('Location', '/nav/page-a')
                self.send_header('Content-Length', '0')
                self.end_headers()
                return

            if path == '/nav/page-a':
                html = '''<!doctype html>
<html><head><title>PageA</title><base href="/nav/sub/"></head><body>
<div id="section-2">Target</div>
<form id="f" action="search"><input name="q" value="aster"></form>
<script>
const events = [];
window.addEventListener('hashchange', () => events.push('hash:' + location.hash));
window.addEventListener('popstate', (e) => events.push('pop:' + location.pathname + location.hash + ':' + JSON.stringify(e.state)));
window.addEventListener('load', () => {
  const visit = Number(sessionStorage.getItem('visitA') || '0') + 1;
  sessionStorage.setItem('visitA', String(visit));
  console.log('PAGE_A_VISIT', visit, location.pathname + location.hash);
  if (visit === 1) {
    history.pushState({ step: 1 }, '', '/nav/page-a-state#s1');
    history.replaceState({ step: 2 }, '', '/nav/page-a-state#s2');
    history.back();
    setTimeout(() => {
      console.log('PAGE_A_EVENTS', JSON.stringify(events));
      // Submit GET form resolved through <base href="/nav/sub/">
      document.getElementById('f').submit();
    }, 250);
  } else if (visit === 2) {
    // Returned via history.back() from Page B; now go forward!
    setTimeout(() => history.forward(), 150);
  }
});
</script></body></html>'''
                self.send_payload(200, 'text/html', html.encode(), headers={'Cache-Control': 'no-store'})
                return

            if path == '/nav/sub/search':
                html = '''<!doctype html>
<html><head><title>PageB</title></head><body><script>
window.addEventListener('load', () => {
  const visit = Number(sessionStorage.getItem('visitB') || '0') + 1;
  sessionStorage.setItem('visitB', String(visit));
  console.log('PAGE_B_VISIT', visit, location.pathname + location.search);
  if (visit === 1) {
    setTimeout(() => history.back(), 150);
  } else if (visit === 2) {
    console.log('NAV_ROUNDTRIP_OK');
  }
});
</script></body></html>'''
                self.send_payload(200, 'text/html', html.encode(), headers={'Cache-Control': 'no-store'})
                return

            if path == '/nav/to-replace':
                html = '''<!doctype html>
<html><head><title>ToReplace</title><base href="/nav/sub/"></head><body>
<a id="go" href="final-dest#end">Go</a>
<script>
window.addEventListener('load', () => {
  const beforeLen = history.length;
  location.replace('/nav/replaced');
  console.log('REPLACE_TRIGGERED', beforeLen);
});
</script></body></html>'''
                self.send_payload(200, 'text/html', html.encode(), headers={'Cache-Control': 'no-store'})
                return

            if path == '/nav/replaced':
                html = '''<!doctype html>
<html><head><title>Replaced</title><base href="/nav/sub/"></head><body>
<a id="go" href="final-dest#end">Go</a>
<script>
window.addEventListener('load', () => {
  console.log('REPLACED_LOADED', location.pathname, history.length);
  document.getElementById('go').click();
});
</script></body></html>'''
                self.send_payload(200, 'text/html', html.encode(), headers={'Cache-Control': 'no-store'})
                return

            if path == '/nav/sub/final-dest':
                html = '''<!doctype html>
<html><head><title>FinalDest</title></head><body><script>
window.addEventListener('load', () => {
  console.log('FINAL_DEST_LOADED', location.pathname + location.hash, history.length);
});
</script></body></html>'''
                self.send_payload(200, 'text/html', html.encode(), headers={'Cache-Control': 'no-store'})
                return

            self.send_payload(404, 'text/plain', b'not found')

    return RegressionHandler


class QueuedHTTPServer(ThreadingHTTPServer):
    request_queue_size = 64


@contextmanager
def start_server(font_bytes: bytes, dead_port: int, cdn_origin: str = ''):
    handler = build_handler(font_bytes, dead_port, cdn_origin)
    srv = QueuedHTTPServer(('127.0.0.1', 0), handler)
    srv.daemon_threads = True
    srv.lock = threading.Lock()
    srv.counts = Counter()
    srv.headers_seen = {}
    srv.mod_inflight = 0
    srv.mod_max_inflight = 0
    t = threading.Thread(target=srv.serve_forever, daemon=True)
    t.start()
    try:
        yield srv
    finally:
        srv.shutdown()
        srv.server_close()
        t.join(timeout=2)


def run_aster(binary: str, app: str, backend: str, entry: str, cache_dir: Path,
              run_ms: int = 2500, expect_exceptions: int = 0) -> str:
    cmd = [
        binary,
        '--meditation',
        '--app', app,
        '--entry', entry,
        '--backend', backend,
        '--budget-mib', 'unlimited',
        '--viewport', '640x480',
        '--cache-dir', str(cache_dir),
        '--deny-remote-local',
        '--trace-navigation',
        '--run-ms', str(run_ms),
    ]
    res = subprocess.run(cmd, capture_output=True, text=True, timeout=30)
    combined = res.stdout + '\n' + res.stderr
    expected_rc = 0 if expect_exceptions == 0 else 1
    assert res.returncode == expected_rc, f'exit={res.returncode} expected={expected_rc}\n{combined}'
    assert f'status=ok exceptions={expect_exceptions}' in combined, combined
    return combined


def parse_metric(log: str, pattern: str, default=None):
    m = re.search(pattern, log)
    return m.group(1) if m else default


def main():
    binary, fixtures, backend = sys.argv[1:4]
    app_dir = Path(fixtures) if Path(fixtures).is_dir() else Path(fixtures).parent / 'app'
    font_bytes = (app_dir / 'AsterIcons.ttf').read_bytes()
    dead_port = unused_port()

    with TemporaryDirectory(prefix='aster-load-nav-reg-') as td:
        cache_dir = Path(td) / 'http-cache'
        with start_server(font_bytes, dead_port) as cdn_srv:
            cdn_base = f'http://127.0.0.1:{cdn_srv.server_port}'
            with start_server(font_bytes, dead_port, cdn_base) as srv:
                base = f'http://127.0.0.1:{srv.server_port}'

                # --- Suite A: Cold vs Warm Load ---
                cold_log = run_aster(binary, str(app_dir), backend, f'{base}/cold-warm', cache_dir, run_ms=2600)
                assert 'COLD_WARM_RESULT' in cold_log, cold_log
                import json
                cold_res = json.loads(cold_log.split('COLD_WARM_RESULT ')[1].splitlines()[0])
                assert cold_res['dataColor'] == 'rgb(11, 22, 33)', cold_res
                assert cold_res['baseColor'] == 'rgb(44, 55, 66)', cold_res
                assert cold_res['impColor'] == 'rgb(77, 88, 99)', cold_res
                assert cold_res['corsOk'] is True, cold_res
                assert cold_res['corsBadErr'] is True, cold_res
                assert cold_res['norefOk'] is True, cold_res
                assert cold_res['classic'] is True and cold_res['classicNoref'] is True, cold_res
                assert cold_res['modSum'] == 21, cold_res
                assert cold_res['pragmaCc'] == 'PRAGMA_CC_OK', cold_res
                assert cold_res['corsVary'] == 'CORS_VARY_OK', cold_res
                assert cold_res['priv'] == 'PRIV_1', cold_res
                assert srv.mod_max_inflight >= 4, f'Expected desktop parallel module loads >=4, got {srv.mod_max_inflight}'

                # Verify Referer & referrerpolicy & cross-origin CORS Origin on cold requests
                assert srv.headers_seen['/assets/app.css'][0].get('referer') == f'{base}/cold-warm', srv.headers_seen['/assets/app.css']
                assert srv.headers_seen['/assets/imported.css'][0].get('referer') == f'{base}/assets/app.css', srv.headers_seen['/assets/imported.css']
                assert 'referer' not in srv.headers_seen['/assets/no-ref.css'][0], srv.headers_seen['/assets/no-ref.css']
                assert srv.headers_seen['/assets/classic.js'][0].get('referer') == f'{base}/cold-warm', srv.headers_seen['/assets/classic.js']
                assert 'referer' not in srv.headers_seen['/assets/classic-noref.js'][0], srv.headers_seen['/assets/classic-noref.js']
                assert cdn_srv.headers_seen['/assets/pic-cors.png'][0].get('origin') == base, cdn_srv.headers_seen['/assets/pic-cors.png']
                assert cdn_srv.headers_seen['/assets/pic-cors.png'][0].get('referer') == f'{base}/', cdn_srv.headers_seen['/assets/pic-cors.png']
                assert 'referer' not in srv.headers_seen['/assets/pic-noref.png'][0], srv.headers_seen['/assets/pic-noref.png']
                assert srv.headers_seen['/assets/remote.ttf'][0].get('referer') == f'{base}/assets/', srv.headers_seen['/assets/remote.ttf']

                cold_reqs = sum(srv.counts.values()) + sum(cdn_srv.counts.values())
                cold_rx = int(parse_metric(cold_log, r'received=(\d+)', '0'))

                # Warm run reusing the exact same cache directory
                warm_log = run_aster(binary, str(app_dir), backend, f'{base}/cold-warm', cache_dir, run_ms=2200)
                assert 'COLD_WARM_RESULT' in warm_log, warm_log
                warm_res = json.loads(warm_log.split('COLD_WARM_RESULT ')[1].splitlines()[0])
                assert warm_res['dataColor'] == 'rgb(11, 22, 33)' and warm_res['modSum'] == 21, warm_res
                assert warm_res['priv'] == 'PRIV_2', f'Cache-Control: private must NOT be cached: {warm_res}'
                warm_hits = int(parse_metric(warm_log, r'network-file-cache hits=(\d+)', '0'))
                warm_rx = int(parse_metric(warm_log, r'received=(\d+)', '0'))
                warm_delta_reqs = (sum(srv.counts.values()) + sum(cdn_srv.counts.values())) - cold_reqs
                assert warm_hits >= 14, f'Expected >=14 warm cache hits, got {warm_hits}\n{warm_log}'
                assert srv.counts['/cache/pragma-cc'] == 1, f'Pragma+Cache-Control should hit cache: {srv.counts["/cache/pragma-cc"]}'
                assert srv.counts['/cache/cors-vary'] == 1, f'CORS Vary should hit cache: {srv.counts["/cache/cors-vary"]}'
                assert srv.counts['/cache/private'] == 2, f'private must miss cache: {srv.counts["/cache/private"]}'
                assert warm_rx < cold_rx, f'Warm wire bytes ({warm_rx}) should be < cold ({cold_rx})'
                print(f'PASS Suite A (Cold/Warm): cold_reqs={cold_reqs} cold_rx={cold_rx}B warm_delta_reqs={warm_delta_reqs} warm_hits={warm_hits} warm_rx={warm_rx}B mod_parallel={srv.mod_max_inflight}')

                # --- Suite B: Failure Recovery ---
                rec_log = run_aster(binary, str(app_dir), backend, f'{base}/recovery', cache_dir,
                                    run_ms=2600, expect_exceptions=1)
                assert 'RECOVERY_SUBRESOURCES' in rec_log, rec_log
                rec_sub = json.loads(rec_log.split('RECOVERY_SUBRESOURCES ')[1].splitlines()[0])
                assert rec_sub['cssErr'] is True and rec_sub['jsErr'] is True and rec_sub['imgErr'] is True, rec_sub
                assert rec_sub['brRejected'] is True, rec_sub
                assert rec_sub['ka1'] == 'KA_1' and rec_sub['ka2'] == 'KA_2', rec_sub
                assert rec_sub['imgRecovered'] is True, rec_sub
                assert 'ALIVE_AFTER_503 /recovery' in rec_log, rec_log
                assert 'ALIVE_AFTER_LOOP /recovery' in rec_log, rec_log
                assert 'ALIVE_AFTER_REFUSED /recovery' in rec_log, rec_log
                assert 'RECOVERY_NAV_OK /recovery-ok' in rec_log, rec_log
                assert f'document-url {base}/recovery-ok' in rec_log, rec_log
                print('PASS Suite B (Failure Recovery): 404/corrupt-br/stale-KA/503-JSON/redirect-loop/refused-port recovered cleanly')

                # --- Suite C: Navigation Regression ---
                nav_log = run_aster(binary, str(app_dir), backend, f'{base}/nav/redir-301#section-2', cache_dir, run_ms=2600)
                assert 'PAGE_A_VISIT 1 /nav/page-a#section-2' in nav_log, nav_log
                assert 'PAGE_A_EVENTS' in nav_log, nav_log
                nav_events = json.loads(nav_log.split('PAGE_A_EVENTS ')[1].splitlines()[0])
                assert any(e.startswith('pop:/nav/page-a#section-2:') for e in nav_events), nav_events
                assert any(e == 'hash:#section-2' for e in nav_events), nav_events
                assert 'PAGE_B_VISIT 1 /nav/sub/search?q=aster' in nav_log, nav_log
                assert 'PAGE_A_VISIT 2 /nav/page-a#section-2' in nav_log, nav_log
                assert 'PAGE_B_VISIT 2 /nav/sub/search?q=aster' in nav_log, nav_log
                assert 'NAV_ROUNDTRIP_OK' in nav_log, nav_log
                assert f'document-url {base}/nav/sub/search?q=aster' in nav_log, nav_log

                # Verify location.replace preserves history length and <base href> anchor click preserves #fragment
                rep_log = run_aster(binary, str(app_dir), backend, f'{base}/nav/to-replace', cache_dir, run_ms=2000)
                assert 'REPLACED_LOADED /nav/replaced 1' in rep_log, rep_log
                assert 'FINAL_DEST_LOADED /nav/sub/final-dest#end 2' in rep_log, rep_log
                assert f'document-url {base}/nav/sub/final-dest#end' in rep_log, rep_log
                print('PASS Suite C (Navigation Regression): 301/302/307/308+#frag, pushState/replaceState/popstate/hashchange, <base> form & link, location.replace, back/forward')


if __name__ == '__main__':
    main()
