# Aster | Product gallery pointer and pixel witness | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Replay two thumbnail clicks. Compare the painted product to the Chromium images."""
import argparse
import json
import re
import subprocess
from pathlib import Path
from tempfile import TemporaryDirectory

from PIL import Image, ImageChops, ImageStat

from govuk_task import packet


URL = 'https://www.ikea.cn/cn/zh/p/sandsberg-sang-de-bei-li-yi-zi-bai-se-20605428/'
RAIL = '#product_gallery .swiper.pagination .swiper-slide'
STEPS = [('first', '1'), ('second', '3'), ('restored', '5')]


def product_region(image, rect, unobstructed=False):
    x, y, w, h = rect
    # Chromium and Aster can independently show the site's timed design-service
    # card at the left. Keep the broad comparison as well as its unobscured part.
    left = .43 if unobstructed else .10
    box = tuple(round(v) for v in (x+left*w, y+.08*h, x+.90*w, y+.72*h))
    return image.convert('RGB').crop(box).resize((96, 80), Image.Resampling.BOX)


def difference(a, b):
    means = ImageStat.Stat(ImageChops.difference(a, b)).mean
    return round(sum(means)/len(means), 3)


def compare(output, reference, reference_states):
    log = (output/'run.log').read_text()
    clicks = re.findall(r'^replay-click input=(\d+) point=(\d+),(\d+)', log, re.M)
    assert [n for n, x, y in clicks] == ['2', '4'], clicks
    assert 'status=ok ' in log and 'video=meditation ' in log, log[-1000:]
    states = json.loads(reference_states.read_text())
    assert [s['step'] for s in states] == [s for s, n in STEPS]
    assert states[0]['src'] == states[2]['src'] != states[1]['src']
    boxes = re.findall(r'window-box tag=div x=(\S+) y=(\S+) w=(\S+) h=(\S+)', log)
    rows = []
    for i, (step, number) in enumerate(STEPS):
        rect = list(map(float, boxes[i]))
        with Image.open(output/(step+'.png')) as image:
            actual = product_region(image, rect, unobstructed=True)
            broad = product_region(image, rect)
        errors = []
        # Use the independent first view of each product image. A later
        # timed store promotion can cover part of Chromium's restored image.
        for j in (1 if i == 1 else 0, 0 if i == 1 else 1):
            with Image.open(reference/(states[j]['step']+'.png')) as image:
                errors.append(difference(actual, product_region(image, states[j]['rect'], unobstructed=True)))
        with Image.open(reference/(step+'.png')) as image:
            broad_error = difference(broad, product_region(image, states[i]['rect']))
        rows.append(dict(step=step, matching_rgb_mae=errors[0], other_rgb_mae=errors[1], broad_same_step_rgb_mae=broad_error))
    result = dict(clicks=clicks, frames=rows)
    print(json.dumps(result))
    assert all(r['matching_rgb_mae'] < 12 and r['other_rgb_mae'] > 30 for r in rows), rows
    return result


def replay(args):
    args.output.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=args.output) as temp:
        work = Path(temp)
        records = [(1, 0), (0, 20000), (2, 20100), (0, 24800), (2, 24900)]
        taps = work/'input'
        taps.write_bytes(b''.join(packet(kind, 2, 2, ms) for kind, ms in records))
        cmd = [args.binary, '--meditation', '--app', args.app, '--entry', URL, '--ca', args.ca,
               '--deny-remote-local', '--budget-mib', 'unlimited', '--viewport', '1366x768',
               '--backend', args.backend, '--cache-dir', args.cache_dir, '--timed-replay', taps,
               '--replay-click-targets', RAIL+':nth-child(2) .pagination-item', RAIL+':first-child .pagination-item',
               '--trace-boxes', '#product_gallery .main-carousel.swiper', '--replay-checkpoints', work, '--run-ms', '28200']
        with (args.output/'run.log').open('w') as log:
            proc = subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT, timeout=120)
        log_text = (args.output/'run.log').read_text()
        # The host also exits 1 for nonfatal website console diagnostics.
        if proc.returncode not in (0, 1) or 'status=ok ' not in log_text:
            raise RuntimeError(log_text[-1600:])
        for step, number in STEPS:
            raw = (work/(number+'.argb')).read_bytes()
            Image.frombytes('RGBA', (1366, 768), raw, 'raw', 'BGRA').save(args.output/(step+'.png'))
    compare(args.output, args.reference, args.states)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('binary', 'app', 'ca', 'cache_dir', 'reference', 'states', 'output'):
        parser.add_argument(key, type=Path)
    parser.add_argument('backend', choices=['roman','cairo','thorvg'])
    replay(parser.parse_args())
