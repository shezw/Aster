# Aster | CSS image mask rendering, mutation and CORS | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Exercise complete stacking contexts through a real pointer and two HTTP origins."""
from collections import Counter
from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
from threading import Thread
import struct
import zlib
from govuk_task import packet


PAGE = b"""<!doctype html><style>
* { margin:0 }
body { background:white }
.box { position:absolute; width:40px; height:20px; background:red }
#group { top:4px; left:2px; transform:translateX(2px); opacity:.5; mask-image:url('/alpha.png');
         mask-size:40px 20px; mask-repeat:no-repeat }
#child { display:block; width:100%; height:100%; background:blue }
#denied { top:28px; left:4px; mask-image:url('ORIGIN/deny.png'); mask-size:100% 100% }
#allowed { top:28px; left:50px;mask-image:url('ORIGIN/allow.png');mask-size:100% 100% }
#plain { position:absolute; top:28px; left:100px; width:40px; height:20px }
#layers { top:52px; left:4px; mask-image:linear-gradient(black,black),linear-gradient(black,black);
          mask-size:8px 100%; mask-position:left top,right top; mask-repeat:no-repeat }
#tile { top:52px; left:50px; mask-image:linear-gradient(to right,black 50%,transparent 50%);
        mask-size:20px 100%;mask-repeat:repeat-x }
#broken { top:52px; left:100px; mask-image:url('/missing.png') }
#clip { top:76px;left:4px; padding:4px;border:2px solid blue;mask-image:linear-gradient(black,black);
        mask-clip:content-box;mask-origin:content-box }
#flip { top:76px;left:66px;mask-image:linear-gradient(black,black);mask-size:50% 100%;mask-repeat:no-repeat }
#outer {top:112px;left:4px;mask-size:50% 100%;mask-repeat:no-repeat;mask-image:linear-gradient(black,black)}
#inner {display:block;width:100%;height:100%;background:blue;mask-size:100% 50%;mask-repeat:no-repeat;mask-image:linear-gradient(black,black)}
#filtered {top:112px;left:52px;filter:opacity(.5);-webkit-mask-image:url('/alpha.png');mask-size:100% 100%;mask-repeat:no-repeat}
</style><img id="plain" src="ORIGIN/deny.png"><div id="group" class="box"><b id="child"></b></div>
<div class="box" id="denied"></div><div class="box" id="allowed"></div><div class="box" id="layers"></div>
<div class="box" id="tile"></div><div class="box" id="broken"></div><div class="box" id="clip"></div><div class="box" id="flip"></div>
<div class="box" id="outer"><b id="inner"></b></div><div class="box" id="filtered"></div>
<script>document.getElementById('flip').onclick=function(){
 this.style.maskPosition='right top'; document.getElementById('denied').style.maskImage='none';
 console.log('MASK_CLICK');
};</script>"""


class Origin(BaseHTTPRequestHandler):
    def do_GET(self):
        self.server.requests[(self.path, self.headers.get('Origin'))] += 1
        if self.path == '/':
            body, mime = self.server.page, 'text/html'
        elif self.path in ('/alpha.png', '/deny.png', '/allow.png'):
            body, mime = self.server.mask, 'image/png'
        else:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header('Content-Type', mime)
        if self.path == '/allow.png':
            self.send_header('Access-Control-Allow-Origin', '*')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *_):
        pass


@contextmanager
def origin(mask):
    with ThreadingHTTPServer(('127.0.0.1', 0), Origin) as server:
        server.requests = Counter()
        server.mask = mask
        server.url = f'http://127.0.0.1:{server.server_port}'
        thread = Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            yield server
        finally:
            server.shutdown()
            thread.join()


def main():
    binary, fonts = [Path(a).resolve() for a in sys.argv[1:3]]
    backend = sys.argv[3]
    def chunk(kind, body):
        return struct.pack('>I',len(body))+kind+body+struct.pack('>I',zlib.crc32(kind+body))
    scanline = b'\0'+b''.join(bytes((0,0,0,alpha)) for alpha in [255]*10+[128]*10+[0]*20)
    mask = (b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',40,20,8,6,0,0,0))+
            chunk(b'IDAT',zlib.compress(scanline*20))+chunk(b'IEND',b''))
    with TemporaryDirectory() as directory, origin(mask) as page, origin(mask) as other:
        page.page = PAGE.replace(b'ORIGIN', other.url.encode())
        tmp = Path(directory)
        replay = tmp/'taps'
        # The last coordinate is fully masked out. CSS masks leave the hit region intact.
        replay.write_bytes(packet(1, 0, 0, 600) + packet(0, 97, 84, 800) + packet(2, 97, 84, 850))
        cmd = [binary, '--meditation', '--app', fonts, '--entry', page.url+'/', '--viewport', '150x140',
               '--backend', backend, '--budget-mib', '8', '--cache-dir', '', '--run-ms', '1100',
               '--timed-replay', replay, '--replay-checkpoints', tmp, '--dump', tmp/'final.argb']
        run = subprocess.run(cmd, capture_output=True, text=True, timeout=20)
        log = run.stdout + run.stderr
        assert run.returncode == 0 and 'MASK_CLICK' in log and 'status=ok exceptions=0' in log, log[-1600:]
        assert other.requests[('/deny.png', None)] and other.requests[('/deny.png', page.url)], other.requests
        assert other.requests[('/allow.png', page.url)], other.requests
        white, red = (255,255,255), (255,0,0)
        expected = {(8,10):(127,127,255), (18,10):(191,191,255), (37,10):white,
                    (8,34):white, (54,34):red, (82,34):white, (104,34):(0,0,0),
                    (6,58):red, (20,58):white, (41,58):red, (52,58):red, (65,58):white,
                    (72,58):red, (85,58):white, (104,58):white, (5,80):white, (15,86):red,
                    (8,116):(0,0,255), (8,128):red, (39,116):white, (56,116):(255,127,127),
                    (66,116):(255,191,191), (85,116):white}
        for name, flipped in (('1.argb', False), ('final.argb', True)):
            frame = (tmp/name).read_bytes()
            assert len(frame) == 150*140*4
            probes = dict(expected)
            probes.update({(8,34):red if flipped else white, (70,84):white if flipped else red, (97,84):red if flipped else white})
            for point, color in probes.items():
                offset = (point[1]*150+point[0])*4
                actual = tuple(reversed(frame[offset:offset+3]))
                assert max(abs(a-b) for a,b in zip(actual,color))<=2, (name,point,color,actual)
        print(f'{backend}: both frames match, transparent area received click, CORS requests verified')


if __name__ == '__main__':
    main()
