# Aster | A S T E R | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Replay native inputs on the published React player and measure its actual pixels."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile

from PIL import Image, ImageChops
from search_task import aster_record, chromium_actions

HERE = Path(__file__).resolve().parent
SIZE = (240, 280)
# Absolute milliseconds from a harmless initial pointer move.
STEPS = [(0, 'move', 38, 250), (300, 'down', 120, 253), (380, 'up', 120, 253),
         (1300, 'wheel', 44, 114, 94), (1930, 'down', 44, 114), (2010, 'up', 44, 114)]
SHOTS = [(260, 'initial'), (470, 'early'), (610, 'middle'), (780, 'late'),
         (1220, 'library'), (1840, 'scrolled'), (2840, 'selected')]
OBSERVER = """
<script>
(function () {
  var hits = [];
  function state() {
    var deck=document.querySelector('.deck'),title=document.querySelector('.title');
    return {page:deck && deck.getAttribute('data-page'),title:title && title.textContent,hits:hits};
  }
  document.addEventListener('pointerdown',function(e) {
    var list=document.querySelector('.list'),node=e.target;
    while(node && node.nodeType===1 && node.className!=='row') node=node.parentNode;
    var title=node && node.nodeType===1 && node.querySelector('.rowtitle');
    hits.push({x:e.clientX,y:e.clientY,row:title && title.textContent,scroll:list && list.scrollTop});
  },true);
  document.addEventListener('click',function(){
    setTimeout(function(){console.log('PLAYER_STATE '+JSON.stringify(state()));},700);
  },true);
  Object.defineProperty(globalThis,'__wptResults',{get:state});
  Object.defineProperty(globalThis,'__inputReady',{get:function(){return !!document.querySelector('.deck');}});
  globalThis.__wptFinished=true;
})();
</script>
"""


def write_input(path):
    packets = bytearray()
    for ms, kind, x, y, *delta in STEPS:
        packet = aster_record([('down' if kind in ('wheel', 'move') else kind, x, y)])
        if kind in ('wheel', 'move'):
            struct.pack_into('<I', packet, 8, 4 if kind == 'wheel' else 1)
            struct.pack_into('<I', packet, 36, 0)
        if kind == 'wheel':
            struct.pack_into('<f', packet, 56, delta[0])
        struct.pack_into('<Q', packet, 16, ms * 1000000)
        packets.extend(packet)
    path.write_bytes(packets)


def reference_steps(engine):
    steps = []
    actions = [s for s in STEPS if s[1] != 'move'] + [(t, 'snapshot', name) for t, name in SHOTS]
    for when, kind, *values in sorted(actions):
        steps.append({'at': when} if engine == 'blink' else ['at', when])
        if kind == 'snapshot':
            steps.append({'snapshot': values[0]} if engine == 'blink' else [kind, *values])
        elif engine == 'webkit':
            steps.append([kind, *values])
        elif kind == 'wheel':
            steps.append({'method': 'Input.dispatchMouseEvent', 'params': {
                'type': 'mouseWheel', 'x': values[0], 'y': values[1], 'deltaX': 0, 'deltaY': values[2]}})
        else:
            steps.extend(chromium_actions([(kind, *values)]))
    return steps


def positions(image):
    def edge(y, rgb):
        for x in range(240):
            if image.getpixel((x, y)) == rgb:
                return x
        return None
    return edge(237, (255, 174, 120)), edge(91, (65, 81, 71))


def aster_frames(trace, output):
    frames, inputs = [], []
    with trace.open('rb') as stream:
        while header := stream.readline():
            fields = header.decode().split()
            ms = int(fields[1])/1e6
            if fields[0] == 'I':
                inputs.append((ms, int(fields[2])))
                continue
            if fields[0] != 'F' or tuple(map(int, fields[2:])) != SIZE:
                raise ValueError('unexpected frame dimensions or record')
            raw = stream.read(SIZE[0]*SIZE[1]*4)
            img = Image.frombytes('RGBA', SIZE, raw, 'raw', 'BGRA').convert('RGB')
            frames.append((ms, positions(img), img))
    if [kind for _,kind in inputs] != [1,0,2,4,0,2] or not frames:
        raise ValueError('incomplete input or frame trace')
    # Use the submission clock for frame durations, including time spent stationary.
    times = [round(ms) for ms,_,_ in frames] + [round(inputs[0][0])+3000]
    durations = [max(1,b-a) for a,b in zip(times,times[1:])]
    images = [im for _,_,im in frames]
    images[0].save(output/'motion.webp',format='WEBP',lossless=True,save_all=True,
                   append_images=images[1:],duration=durations,loop=0)
    for target, name in SHOTS:
        elapsed = inputs[0][0] + target
        candidates = [f for f in frames if f[0] <= elapsed]
        (candidates or frames[:1])[-1][2].save(output / (name+'.png'))
    start, stop = inputs[2][0], inputs[3][0]
    series = [[round(ms-start, 2), *p] for ms, p, _ in frames if start <= ms < stop]
    return series, [[round(t-inputs[0][0], 2), kind] for t, kind in inputs]


def assess(output, state):
    imgs = {}
    for _, name in SHOTS:
        with Image.open(output / (name+'.png')) as original:
            imgs[name] = original.convert('RGB').resize(SIZE, Image.Resampling.NEAREST)
    pos = {name: positions(img) for name, img in imgs.items()}
    initial, end = pos['initial'], pos['library']
    inner = [pos[n] for n in ('early','middle','late')]
    rows = [h for h in state.get('hits', []) if h.get('row')]
    # After two 47 px rows scroll away, (44,114) lies inside track four.
    expected = 'Blue Current'
    boxes = {'cover': (15,48,220,114), 'title': (10,122,223,152), 'rows': (15,47,205,227)}
    def changed(first, last, box):
        delta = ImageChops.difference(imgs[first].crop(box), imgs[last].crop(box)).convert('L')
        return sum(delta.histogram()[8:])
    cursors = [x for x,_ in inner if x is not None]
    edges = [x for _,x in inner if x is not None]
    checks = {
        'indicator_endpoints': initial[0] == 10 and end[0] == 90 and pos['selected'][0] == 10,
        'indicator_middle': len({x for x in cursors if 10<x<90}) >= 2 and cursors == sorted(cursors),
        'list_moves': end[1] == 12 and len({x for x in edges if 12<x<=54}) >= 2 and edges == sorted(edges,reverse=True),
        'scroll_visible': changed('library', 'scrolled', boxes['rows']) > 200,
        'selected_under_pointer': bool(rows and rows[-1]['scroll'] == 94 and rows[-1]['row'] == expected
                                      and state.get('page') == 'Player' and state.get('title') == expected),
        'new_title_drawn': changed('initial','selected', boxes['title']) > 150,
        'new_cover_drawn': changed('initial','selected', boxes['cover']) > 150,
    }
    return pos, checks


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('engine', choices=('aster','blink','webkit'))
    parser.add_argument('binary', type=Path)
    parser.add_argument('app', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--fonts', type=Path)
    parser.add_argument('--backend', choices=('roman','cairo','thorvg'), default='cairo')
    display = parser.add_mutually_exclusive_group()
    display.add_argument('--window', action='store_true', help='present the Aster SDL window or WebKit reference window')
    display.add_argument('--headless', action='store_true', help=argparse.SUPPRESS)
    args = parser.parse_args()
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        app = work / 'app'
        shutil.copytree(args.app, app)
        index = app / 'index.html'
        raw = index.read_bytes()
        index.write_bytes(raw + OBSERVER.encode())
        hashes = {p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(args.app.iterdir()) if p.is_file()}
        if args.engine == 'aster':
            if not args.fonts:
                parser.error('Aster needs --fonts pointing to the formal host font files')
            for font in args.fonts.glob('*'):
                if font.suffix in ('.ttf','.otf'):
                    shutil.copyfile(font, app / font.name)
            write_input(work / 'input')
            cmd = [args.binary, '--app', app, '--backend', args.backend, '--viewport', '240x280',
                   '--budget-mib', 'unlimited', '--timed-replay', work/'input', '--frame-trace', work/'trace',
                   '--run-ms', '3000']
            if not args.window:
                cmd.append('--meditation')
        else:
            driver = work/'actions.json'
            driver.write_text(json.dumps(reference_steps(args.engine)))
            cmd = ([args.binary, index.as_uri(), '--actions', driver, '--show-window' if args.window else '--background'] if args.engine == 'webkit' else
                   ['node', HERE.parents[1]/'tools/chromium_reference.mjs', args.binary, index.as_uri(), driver])
        env = dict(os.environ, ASTER_REFERENCE_VIEWPORT='240x280', ASTER_REFERENCE_FRAMES=str(output))
        result = subprocess.run(cmd, capture_output=True, text=True, env=env, timeout=40)
        if result.returncode:
            raise RuntimeError(result.stderr[-2400:]+result.stdout[-1000:])
        if args.engine == 'aster':
            sequence, actions = aster_frames(work/'trace', output)
            states = [json.loads(s[13:]) for s in result.stderr.splitlines() if s.startswith('PLAYER_STATE ')]
            state = states[-1] if states else {}
            host = result.stdout.strip()
        else:
            answer = json.loads(result.stdout)
            state, host = answer['results'], answer['userAgent']
            logs = [line.split()[1:] for line in result.stderr.splitlines() if line.startswith('WITNESS ')]
            start = next(float(v[1]) for v in logs if v[0] in ('up','mouseReleased'))
            actions = [[v[0], *[round(float(t)-start,2) for t in v[1:]]] for v in logs]
            sequence = []
        pos, checks = assess(output,state)
        report = dict(host=host,engine=args.engine,backend=args.backend if args.engine=='aster' else None,
                      package=hashes,states=state,pixel_edges=pos,checks=checks,actions=actions,library_frames=sequence)
        (output/'result.json').write_text(json.dumps(report,indent=2)+'\n')
        print(json.dumps(checks))
        return int(not all(checks.values()))


if __name__ == '__main__':
    raise SystemExit(main())
