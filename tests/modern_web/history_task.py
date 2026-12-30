# Aster | A S T E R | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Check that host back/forward returns to the same visible fragment and viewport."""
import argparse
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile

from PIL import Image, ImageChops
from govuk_task import packet

MDN = 'https://developer.mozilla.org/en-US/docs/Web/CSS/Reference/Properties/display'
EXPECTED = [[480, False], [1250, True], [480, False], [1250, True], [480, False]]


def shortcut(direction, at, *, dedicated=False, repeat=False):
    if dedicated:
        key = code = 'BrowserBack' if direction < 0 else 'BrowserForward'
        mods = 0
    elif sys.platform == 'darwin':
        key, code = ('[', 'BracketLeft') if direction < 0 else (']', 'BracketRight')
        mods = 8
    else:
        key = code = 'ArrowLeft' if direction < 0 else 'ArrowRight'
        mods = 4
    data = bytearray()
    for kind, offset in ((5, 0), (6, 60)):
        buf = packet(kind, 0, 0, at + offset)
        struct.pack_into('<I', buf, 12, mods)
        struct.pack_into('<I', buf, 76, int(repeat and kind == 5))
        for position, text in ((92, key), (124, code)):
            encoded = text.encode('ascii')
            buf[position:position+len(encoded)] = encoded
        data.extend(buf)
    return data


def inputs(local, link=None, scroll=None):
    stream = bytearray(packet(1, 800, 550, 0))
    at = 700 if local else 2600
    wheel = packet(4, 860, 620, at)
    struct.pack_into('<f', wheel, 56, scroll if scroll is not None else 480)
    stream += wheel
    x, y = link if link else ((70, 118) if local else (57, 457))
    # Move the pointer over the visible link before taking the first reference.
    # This keeps hover styling comparable when the same viewport returns.
    stream += packet(1, x, y, at + 350)
    boundaries = {3: 'contents'}
    stream += packet(0, x, y, at + 1100) + packet(2, x, y, at + 1175)
    boundaries[5] = 'section'
    count = 5
    at += 2150
    if local:
        # The fixture prevents the first dedicated back key in its keydown listener.
        stream += shortcut(-1, at, dedicated=True)
        count += 2
        boundaries[count] = 'cancelled'
        at += 700
    stream += shortcut(-1, at)
    count += 2
    boundaries[count] = 'back'
    stream += shortcut(1, at + 900)
    count += 2
    boundaries[count] = 'forward'
    stream += shortcut(-1, at + 1800, dedicated=True, repeat=True)
    count += 2
    boundaries[count] = 'repeat'
    stream += shortcut(-1, at + 2700, dedicated=True)
    count += 2
    boundaries[count] = 'back-again'
    return stream, boundaries, at + 4600


def snapshots(trace, boundaries, out):
    """Keep the last presented frame before the next input, including unchanged frames."""
    found = {}
    def save():
        if current in boundaries and last is not None:
            name = boundaries[current]
            img = Image.frombytes('RGBA', size, last, 'raw', 'BGRA').convert('RGB')
            img.save(out / (name + '.png'))
            found[name] = img

    current, size, last = 0, None, None
    with trace.open('rb') as f:
        while line := f.readline():
            fields = line.split()
            if fields[0] == b'I':
                save()
                current += 1
            elif fields[0] == b'F':
                size = tuple(map(int, fields[2:]))
                if size != (1366, 768):
                    raise ValueError(f'unexpected viewport {size}')
                length = size[0]*size[1]*4
                last = f.read(length)
                if len(last) != length:
                    raise ValueError('partial frame')
            else:
                raise ValueError('invalid trace')
        save()
    if current != max(boundaries) or set(found) != set(boundaries.values()):
        raise ValueError('incomplete native input or frame sequence')
    return found


def changed(a, b, box):
    diff = ImageChops.difference(a.crop(box), b.crop(box)).split()
    mask = ImageChops.lighter(diff[0], ImageChops.lighter(diff[1], diff[2]))
    return box_area(box) - mask.histogram()[0]


def box_area(box):
    return (box[2]-box[0])*(box[3]-box[1])

def reference(args):
    """Traverse from the reference browser host, leaving the page's History API untouched."""
    blink = args.reference == 'blink'
    steps = []
    for at, name in [(400,'wheel'), (1000,'contents'), (1250,'down'), (1310,'up'),
                     (2000,'section'), (2200,'back'), (3000,'returned'), (3200,'forward'),
                     (4000,'revisited'), (4250,'back'), (5000,'end')]:
        steps.append({'at':at} if blink else ['at',at])
        if name in ('wheel','down','up'):
            if blink:
                params = (dict(type='mouseWheel',x=860,y=620,deltaX=0,deltaY=480) if name=='wheel' else
                          dict(type='mousePressed' if name=='down' else 'mouseReleased',x=70,y=118,
                               button='left',buttons=int(name=='down'),clickCount=1))
                steps.append(dict(method='Input.dispatchMouseEvent',params=params))
            else:
                steps.append(['wheel',860,620,480] if name=='wheel' else [name,70,118])
        elif name in ('back','forward'):
            steps.append({'traverse':name} if blink else ['traverse',name])
        else:
            steps.append({'snapshot':name} if blink else ['snapshot',name])
    args.output.mkdir(parents=True,exist_ok=True)
    driver=args.output/'actions.json'
    driver.write_text(json.dumps(steps))
    url=(args.app/'history.html').resolve().as_uri()
    cmd=(['node', Path(__file__).resolve().parents[2]/'tools/chromium_reference.mjs',args.binary,url,driver]
         if blink else [args.binary,url,'--actions',driver])
    env=dict(os.environ,ASTER_REFERENCE_VIEWPORT='1366x768',ASTER_REFERENCE_FRAMES=str(args.output.resolve()))
    p=subprocess.run(cmd,capture_output=True,text=True,env=env,timeout=45,check=True)
    (args.output/'host.log').write_text(p.stderr)
    result=json.loads(p.stdout)
    result['passed']=[[s['y'],s['target']] for s in result['results']]==EXPECTED
    (args.output/'result.json').write_text(json.dumps(result,indent=2)+'\n')
    print(json.dumps(result))
    return 0 if result['passed'] else 1


def run(args):
    local = args.task == 'fixture'
    args.output.mkdir(parents=True, exist_ok=True)
    scroll = 480 if local else args.wheel
    events, boundaries, duration = inputs(local, None if local else args.link, scroll)
    replay = args.output / 'input.ainp'
    replay.write_bytes(events)
    with tempfile.TemporaryDirectory() as work:
        trace = Path(work)/'frames.trace'
        cmd = [args.binary, '--app', args.app, '--budget-mib', 'unlimited',
               '--backend', args.backend, '--viewport', '1366x768', '--timed-replay', replay,
               '--frame-trace', trace, '--trace-navigation', '--trace-fragment', 'fieldwork' if local else 'examples',
               '--run-ms', str(duration)]
        if local:
            cmd.extend(['--entry', 'history.html'])
        else:
            cmd.extend(['--entry', MDN, '--deny-remote-local', '--ca', args.ca])
        p = subprocess.run(cmd, capture_output=True, text=True, timeout=90)
        (args.output/'host.log').write_text(p.stdout + p.stderr)
        summary = re.search(r'^status=(.*?) exceptions=(\d+).*? video=(\S+)', p.stdout, re.M)
        if not summary or summary[1] != 'ok':
            raise RuntimeError(p.stdout + p.stderr[-800:])
        frames = snapshots(trace, boundaries, args.output)
    # Avoid the pointer/focus outline, scrollbar and dynamic banner. Verify two
    # distinct regions so one shared white background cannot look like a return.
    regions = ({'contents': (0, 170, 350, 565), 'section': (0, 80, 700, 430)} if local or args.link[0]<350 else
               {'contents': (1105, 115, 1345, 610), 'section': (310, 80, 1030, 430)})
    differences = {}
    for left, right in [('contents','section'), ('contents','back'), ('section','forward'),
                        ('forward','repeat'), ('contents','back-again')]:
        differences[left+'/'+right] = {k:changed(frames[left], frames[right], b) for k,b in regions.items()}
    if local:
        differences['section/cancelled'] = {k:changed(frames['section'], frames['cancelled'], b) for k,b in regions.items()}
    distinct = all(value > 1000 for value in differences['contents/section'].values())
    restored = all(all(v == 0 for v in diff.values()) for key,diff in differences.items() if key != 'contents/section')
    positions = {}
    for count, x, y, fragment in re.findall(r'^viewport inputs=(\d+) x=(\S+) y=(\S+) fragment=(\w+)$', p.stderr, re.M):
        name = boundaries.get(int(count))
        if name:
            positions[name] = [float(x), float(y), fragment]
    section = positions.get('section', [None, 0, 'missing'])
    at_target = (section[0] == 0 and section[1] > scroll and section[2] == 'match' and
                 (not local or section[1] == 1250))
    position_ok = at_target and all(positions.get(name) ==
        ([0, scroll, 'empty'] if name in ('contents', 'back', 'back-again') else section)
        for name in boundaries.values())
    observations = [json.loads(s[6:]) for s in p.stderr.splitlines() if s.startswith('STATE ')]
    semantics = not local or ([[o['y'],o['target']] for o in observations] == EXPECTED and
                                all(o['sameDocument'] for o in observations) and
                                p.stderr.splitlines().count('HISTORY_DOCUMENT_READY') == 1 and int(summary[2]) == 0)
    result = dict(task=args.task,backend=args.backend,video=summary[3],exceptions=int(summary[2]),
                  code=p.returncode,regions=regions,different_pixels=differences,states=observations,
                  viewport=positions,passed=distinct and restored and semantics and position_ok)
    (args.output/'result.json').write_text(json.dumps(result, indent=2)+'\n')
    print(json.dumps(result, ensure_ascii=False))
    return 0 if result['passed'] else 1


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('task', choices=['fixture','mdn'])
    p.add_argument('binary', type=Path)
    p.add_argument('app', type=Path, help='font mount; fixture also contains history.html')
    p.add_argument('output', type=Path)
    p.add_argument('--backend', choices=['roman','cairo','thorvg'], default='cairo')
    p.add_argument('--ca', type=Path)
    p.add_argument('--link', type=int, nargs=2, default=(1160,374), help='visible MDN Examples link, after wheel')
    p.add_argument('--wheel', type=int, default=128, help='MDN scroll delta before selecting the section')
    p.add_argument('--reference', choices=['blink','webkit'],help='compare native host traversal of the controlled fixture')
    args = p.parse_args()
    if args.task == 'mdn' and not args.ca:
        p.error('MDN needs a CA bundle')
    if args.reference and args.task!='fixture':
        p.error('reference traversal uses the controlled fixture')
    raise SystemExit(reference(args) if args.reference else run(args))
