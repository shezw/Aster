# Aster | Public TypeScript editor input and visible JavaScript output | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
import math
from pathlib import Path
import re
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory

from PIL import Image
from blog_task import boxes
from excalidraw_text import text_packet
from govuk_task import packet

WIDTH, HEIGHT = 1366, 768
URL = 'https://www.typescriptlang.org/play/'
SOURCE = 'const x: number = 2'
SELECTORS = '#monaco-editor-embed .view-lines, #monaco-editor-embed .view-line, pre, code'
COMPILED = re.compile(r'(?:"usestrict";)?(?:const|var|let)x=2;?')


def select_all_key(kind, ms):
    event = packet(kind, 0, 0, ms)
    struct.pack_into('<I', event, 12, 8 if sys.platform == 'darwin' else 2)
    event[92:93] = b'a'
    event[124:128] = b'KeyA'
    return event


def normal_frame(raw):
    if not raw.exists():
        return None
    data = raw.read_bytes()
    scale = math.isqrt(len(data) // (4 * WIDTH * HEIGHT))
    if not scale or len(data) != 4 * WIDTH * HEIGHT * scale * scale:
        return None
    image = Image.frombytes('RGBA', (WIDTH * scale, HEIGHT * scale), data, 'raw', 'BGRA')
    return image.convert('RGB').resize((WIDTH, HEIGHT), Image.Resampling.LANCZOS)


def leading_ink(frame, row):
    if frame is None:
        return 0
    x, y, w, h = row['rect']
    box = (max(0, math.ceil(x) + 2), max(0, math.ceil(y) + 1),
           min(WIDTH, int(x + min(320, w)) - 1), min(HEIGHT, int(y + min(74, h)) - 1))
    if box[2] <= box[0] or box[3] <= box[1]:
        return 0
    hist = frame.crop(box).convert('L').histogram()
    paper = max(range(256), key=hist.__getitem__)
    return sum(count for color, count in enumerate(hist) if abs(color - paper) >= 45)


def assess(log, frame):
    lines, outputs = [], []
    for row in boxes(log):
        x, y, w, h = row['rect']
        if w <= 0 or h <= 0 or x >= WIDTH or y >= HEIGHT or x+w <= 0 or y+h <= 0:
            continue
        if row['tag'] == 'div' and x < WIDTH/2:
            lines.append(row)
        if row['tag'] in ('pre', 'code') and x >= WIDTH/2:
            outputs.append(row)
    source = ''.join(SOURCE.split())
    source_ink = max((leading_ink(frame, r) for r in lines
                      if ''.join(r['text'].split()) == source), default=0)
    output_ink = max((leading_ink(frame, r) for r in outputs
                      if COMPILED.fullmatch(''.join(r['text'].split()))), default=0)
    ready = bool(outputs and any(r['text'].strip() and leading_ink(frame, r) >= 16 for r in lines))
    return dict(editor=ready, source=source_ink >= 16, output=output_ink >= 16,
                sourceInk=source_ink, outputInk=output_ink, passed=ready and min(source_ink, output_ink) >= 16)


def main():
    parser = argparse.ArgumentParser(description='Replace the source through host input and inspect the submitted frame')
    for name in ('binary', 'fonts', 'ca', 'output'):
        parser.add_argument(name, type=Path)
    parser.add_argument('--backend', choices=('roman','cairo','thorvg'), required=True)
    parser.add_argument('--point', type=int, nargs=2, default=(125, 215))
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    x, y = args.point
    with TemporaryDirectory() as temp:
        root = Path(temp)
        replay = root/'input'
        replay.write_bytes(b''.join([
            packet(1, 24, 20, 0), packet(1, x, y, 15000), packet(0, x, y, 15300), packet(2, x, y, 15380),
            select_all_key(5, 15700), select_all_key(6, 15780), text_packet(SOURCE, 16000),
            packet(1, x+1, y+1, 20500)]))
        raw = root/'final.argb'
        run = subprocess.run([args.binary, '--app', args.fonts, '--entry', URL, '--backend', args.backend,
                              '--ca', args.ca, '--deny-remote-local', '--budget-mib', 'unlimited',
                              '--viewport', f'{WIDTH}x{HEIGHT}', '--trace-navigation', '--trace-boxes', SELECTORS,
                              '--timed-replay', replay, '--run-ms', '21100', '--dump', raw],
                             capture_output=True, text=True, errors='replace', timeout=110)
        log = run.stderr + '\n' + run.stdout
        (args.output/'session.log').write_text(log)
        frame = normal_frame(raw)
        if frame is not None:
            frame.save(args.output/'edited.png')
        result = dict(backend=args.backend, hostExit=run.returncode, submitted=frame is not None, point=[x, y],
                      **assess(log, frame), errors=re.findall(r'^JS: (.+)$', log, re.M))
        (args.output/'result.json').write_text(json.dumps(result, ensure_ascii=False, indent=2) + '\n')
        print(json.dumps(result, ensure_ascii=False))
        return int(not result['passed'])


if __name__ == '__main__':
    raise SystemExit(main())
