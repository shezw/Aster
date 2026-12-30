# Aster | A S T E R | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Measure the MDN server-rendered navigation and sidebars with fixed markup and styles."""
import argparse
from functools import partial
from hashlib import sha256
from html.parser import HTMLParser
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile
import threading
from urllib.parse import urljoin
from urllib.request import urlopen

from PIL import Image

URL = 'https://developer.mozilla.org/en-US/docs/Web/CSS/Reference/Properties/display'
ROOT = Path(__file__).resolve().parents[2]
SELECTORS = ['.menu', '.menu__tab', '.menu__tab:nth-child(2)', '.navigation__button',
             '.navigation__popup', '.layout__left-sidebar', '.layout__right-sidebar', 'h1',
             '.baseline-indicator', '.baseline-indicator > summary', '.baseline-indicator > .extra',
             '.layout__header > section', '.layout__header > section p', '.layout__body']


class Dependencies(HTMLParser):
    def __init__(self):
        super().__init__()
        self.paths = []

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        href = a.get('href', '')
        if tag == 'link' and a.get('rel') in ('stylesheet', 'preload') and href.startswith('/static/client/'):
            if not re.fullmatch(r'/static/client/[\w.-]+', href):
                raise ValueError(href)
            self.paths.append(href[1:])


PANEL_SELECTORS = ['.baseline-indicator .indicator', '.baseline-indicator .browsers',
                   '.baseline-indicator .browser.chrome', '.baseline-indicator .icon-chevron',
                   '.baseline-indicator .browser.edge', '.baseline-indicator .browser.firefox',
                   '.baseline-indicator .browser.safari']


def selectors(args):
    return SELECTORS + (PANEL_SELECTORS if args.panel_icons else [])


def digest(data):
    return sha256(data).hexdigest()


def prepare(args, work):
    def asset(path, url):
        source = args.assets / path
        if not source.is_file():
            if not args.download:
                raise ValueError(f'missing {source}')
            source.parent.mkdir(parents=True, exist_ok=True)
            with urlopen(url, timeout=30) as response:
                data = response.read()
            source.write_bytes(data)
        data = source.read_bytes()
        hashes[path] = digest(data)
        return data

    hashes = {}
    html = asset('index.html', URL).decode('utf-8')
    parser = Dependencies()
    parser.feed(html)
    for path in dict.fromkeys(parser.paths):
        data = asset(path, urljoin(URL, '/' + path))
        target = work / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
    if args.manifest and json.loads(args.manifest.read_text()) != hashes:
        raise ValueError('MDN source or assets differ from the frozen hashes')
    if args.panel_icons:
        icons = json.loads(Path(__file__).with_name('mdn-panel-icons.json').read_text())
        for path, expected in icons.items():
            data = asset(path, urljoin(URL, '/' + path))
            if digest(data) != expected:
                raise ValueError(f'MDN icon differs from pinned content: {path}')
            (work / path).write_bytes(data)
    (args.output / 'assets.json').write_text(json.dumps(hashes, indent=2) + '\n')
    # Isolate precisely the layout produced by the server markup and its author CSS.
    # The unmodified live site is exercised separately with public_entry.py.
    static = re.sub(r'<script\b[^>]*>[\s\S]*?</script\s*>', '', html, flags=re.I)
    observer = """<script>
window.addEventListener('load',function(){setTimeout(function(){
  var data=SELECTORS.map(function(selector){
    var e=document.querySelector(selector);
    if(!e)return null;
    var r=e.getBoundingClientRect();
    return [getComputedStyle(e).display,Math.round(r.left),Math.round(r.top),Math.round(r.width),Math.round(r.height)];
  });
  data.push(['.page-layout','.navigation','.reference-layout','.layout__header','.layout__body','.layout__left-sidebar','.layout__right-sidebar'].map(function(selector){
    var n=document.querySelector(selector);
    if(!n)return null;
    var r=n.getBoundingClientRect(),s=getComputedStyle(n);
    return [selector,n.className,[r.left,r.top,r.width,r.height].map(Math.round),
            ['grid-template-columns','grid-template-rows','grid-template-areas','grid-area','--layout-sidebar-gap','--layout-content-max','--layout-sidebar-min'].map(function(k){return s.getPropertyValue(k)})];
  }));
  console.log('MDN_GEOMETRY '+JSON.stringify(data));
  document.querySelector('title').textContent=JSON.stringify(data.slice(0,8));
  globalThis.__wptResults=data;globalThis.__wptFinished=true;
},400);});</script>""".replace('SELECTORS', json.dumps(selectors(args)))
    (work / 'observe.html').write_text(static.replace('</body>', observer + '</body>'))


class LocalServer(ThreadingHTTPServer):
    request_queue_size = 128


class Handler(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


def article_grid_checks(boxes, width):
    left = boxes['.layout__left-sidebar'][1:]
    right = boxes['.layout__right-sidebar'][1:]
    title = boxes['h1'][1:]
    if width == 1366:
        return {
            'sidebars_start_with_article': left[1] == right[1] == 189,
            'sidebars_respect_viewport_height_limit': left[3] == right[3] == 670,
            'title_width_and_height': title[1:] == [205, 768, 50],
            'both_column_gaps': all(abs(gap - 32) <= 1 for gap in
                                    (title[0] - left[0] - left[2], right[0] - title[0] - title[2])),
        }
    if width == 390:
        return {
            'left_sidebar_hidden': left[2:] == [0, 0],
            'title_before_contents': title[1] == 94 and title[2] > 0 and
                                     right[2] > 0 and right[1] >= title[1] + title[3],
        }
    return {}


def capture(args, url, width):
    name = f'{args.engine}-{width}'
    prefix = args.output / name
    png = prefix.with_suffix('.png')
    raw = prefix.with_suffix('.argb')
    size = (width, 768)
    viewport = f'{width}x768'
    if args.engine == 'blink':
        cmd = ['node', ROOT / 'tools/chromium_reference.mjs', args.binary, url]
    elif args.engine == 'webkit':
        cmd = [args.binary, url]
    else:
        cmd = [args.binary, '--meditation', '--app', args.app, '--entry', url, '--backend', args.engine,
               '--budget-mib', 'unlimited', '--viewport', viewport, '--run-ms', '4000',
               '--trace-navigation', '--dump', raw]
    env = dict(os.environ, ASTER_REFERENCE_VIEWPORT=viewport, ASTER_REFERENCE_PNG=str(png))
    p = subprocess.run(cmd, env=env, capture_output=True, text=True, timeout=65)
    prefix.with_suffix('.log').write_text(p.stdout + '\n' + p.stderr)
    p.check_returncode()
    if args.engine in ('blink', 'webkit'):
        rows = json.loads(p.stdout)['results']
    else:
        match = re.search(r'^MDN_GEOMETRY (.+)$', p.stderr, re.M)
        if not match:
            raise ValueError('missing document witness')
        rows = json.loads(match[1])
        Image.frombytes('RGBA', size, raw.read_bytes(), 'raw', 'BGRA').convert('RGB').save(png)
        raw.unlink()
    grid = rows.pop()
    if len(rows) != len(selectors(args)) or not png.is_file():
        raise ValueError('incomplete capture')
    boxes = dict(zip(selectors(args), rows))
    menu, first, second, button, popup = rows[:5]
    if width > 1044:
        passed = (menu[0] == 'flex' and first[3] > 0 and second[1] >= first[1] + first[3] - 1
                  and abs(second[2] - first[2]) <= 1 and button[3] == 0)
    else:
        passed = popup[0] == 'none' and menu[3] == 0 and first[3] == 0 and button[3] > 0
    checks = article_grid_checks(boxes, width)
    panel, summary, extra, section = (boxes[key] for key in
        ('.baseline-indicator', '.baseline-indicator > summary', '.baseline-indicator > .extra',
         '.layout__header > section'))
    checks['closed_panel_height'] = 0 <= panel[4] - summary[4] <= 2
    checks['hidden_content_geometry'] = extra[3] > 0 and extra[4] > 0
    checks['article_follows_summary'] = abs(section[2] - (panel[2] + panel[4]) - 16) <= 1
    # Probe the straight left edge below the rounded corner. The top edge
    # falls on a fractional pixel in the mobile layout.
    with Image.open(png) as source:
        image = source.convert('RGB')
        scale = image.width // width
        x, y = panel[1], panel[2] + 12
        samples = [image.getpixel(((x + dx)*scale, y*scale)) for dx in (-1, 0, 1, 4, 8)]
    checks['panel_border_and_fill'] = samples == [(255,255,255), (182,233,198)] + [(229,252,236)]*3
    if args.panel_icons:
        _, x, y, w, h = boxes[PANEL_SELECTORS[0]]
        checks['indicator_size'] = [w,h] == [40,22]
        region = image.crop((x*scale,y*scale,(x+w)*scale,(y+h)*scale))
        palette = region.getcolors(max(1,region.width*region.height)) or []
        counts = {color:count / scale**2 for count,color in palette}
        checks['indicator_svg_inks'] = counts.get((15,122,52),0)>=35 and counts.get((196,238,208),0)>=50
        # A solid rectangle would also contain the author's ink color. Check
        # the transparent space and the central strokes of the actual artwork.
        panel_image = image.resize((width,size[1]),Image.Resampling.BOX) if scale!=1 else image
        for selector in PANEL_SELECTORS[2:]:
            _, x, y, w, h = boxes[selector]
            chevron = selector.endswith('icon-chevron')
            if not chevron:
                x += w - 16  # the right-hand ::after follows a separate browser logo
                w = 16
            def ink(col,row):
                return max(abs(a-b) for a,b in zip(panel_image.getpixel((x+col,y+row)),(229,252,236)))>=65
            coverage = sum(ink(col,row) for row in range(h) for col in range(w))
            low,high = (14,50) if chevron else (60,125)
            center = any(ink(col,row) for col in range(5,11) for row in range(7,13))
            checks[selector.split('.')[-1]+'_mask_shape'] = low<=coverage<=high and center and not ink(w-1,0)
    record = dict(panel_edge_rgb=samples, viewport=viewport, menu_breakpoint_pass=passed, boxes=boxes, grid=grid,
                  article_grid_checks=checks)
    prefix.with_suffix('.json').write_text(json.dumps(record, indent=2) + '\n')
    print(name, 'menu breakpoint', passed, 'article grid', checks, flush=True)
    return passed and all(checks.values())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('engine', choices=['roman','cairo','thorvg', 'blink', 'webkit'])
    parser.add_argument('binary', type=Path)
    parser.add_argument('assets', type=Path, help='original index.html, static/client styles and preloaded fonts')
    parser.add_argument('output', type=Path)
    parser.add_argument('--panel-icons', action='store_true', help='include the seven pinned panel SVG assets and verify the status emblem')
    parser.add_argument('--download', action='store_true', help='retrieve missing source files from MDN')
    parser.add_argument('--manifest', type=Path, help='require exact SHA-256 of HTML, styles and preloaded fonts')
    parser.add_argument('--app', type=Path, help='Aster font mount')
    parser.add_argument('--width', type=int, action='append')
    args = parser.parse_args()
    if args.engine in ('roman','cairo','thorvg') and not args.app:
        parser.error('Aster requires --app')
    args.output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp)
        prepare(args, work)
        with LocalServer(('127.0.0.1', 0), partial(Handler, directory=work)) as server:
            threading.Thread(target=server.serve_forever, daemon=True).start()
            try:
                url = f'http://127.0.0.1:{server.server_port}/observe.html'
                results = [capture(args, url, width) for width in args.width or [1366, 390]]
            finally:
                server.shutdown()
    return 0 if all(results) else 1


if __name__ == '__main__':
    raise SystemExit(main())
