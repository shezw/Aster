# Aster | A S T E R | Search, read an article, return to results | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Use real input and screen pixels at each navigation boundary in Meditation."""
import argparse
from http.server import ThreadingHTTPServer
from pathlib import Path
import re
import struct
import subprocess
from tempfile import TemporaryDirectory
from threading import Thread

from search_task import EXPECTED, TERM, Site, actions, aster_record


def timed(events):
    stream = bytearray()
    for ms, step in events:
        event = bytearray(aster_record([step]))
        struct.pack_into('<Q', event, 16, ms * 1_000_000)
        stream.extend(event)
    return stream


def check_heading(frame, background):
    width, height = 800, 480
    assert len(frame) == width * height * 4
    pixels = memoryview(frame).cast('I')
    color = pixels[32 * width + 500]
    assert color == background, (hex(color), hex(background))
    def is_dark(pixel):
        return all(((pixel >> shift) & 255) < 64 for shift in (16, 8, 0))
    ink = sum(is_dark(pixels[y * width + x]) for y in range(8, 58) for x in range(16, 300))
    assert ink > 50, ink


def journey(args, site, mode, out):
    site.results.clear()
    steps = list(zip((0, 80, 180, 350, 400), actions(mode)))
    steps.extend([(1100, ('down', 0, 0)), (1180, ('up', 0, 0)),
                  (1800, ('keydown', 'BrowserBack')), (1880, ('keyup', 'BrowserBack'))])
    replay = out / 'events.ainp'
    replay.write_bytes(timed(steps))
    targets = ['#term', '#go', '#article'] if mode == 'click' else ['#term', '#article']
    cmd = [args.binary, '--meditation', '--app', args.app, '--entry', f'http://127.0.0.1:{site.server_port}/search',
           '--backend', args.backend, '--viewport', '800x480', '--cache-dir', '', '--budget-mib', 'unlimited',
           '--trace-navigation', '--trace-boxes', 'h1', '--replay-checkpoints', out,
           '--timed-replay', replay, '--replay-click-targets', *targets, '--run-ms', '2450', '--dump', out/'return.argb']
    run = subprocess.run(cmd, capture_output=True, text=True, timeout=24)
    log = run.stderr + run.stdout
    assert run.returncode == 0 and 'exceptions=0' in log, log
    assert site.results and all(query == EXPECTED for query in site.results), site.results
    paths = re.findall(r'^document-url (\S+)', log, re.M)
    assert paths and '/results?' in paths[-1] and any('/article?' in path for path in paths), log
    results, article, returned = [(out/name).read_bytes() for name in ('5.argb', '7.argb', 'return.argb')]
    check_heading(results, 0xffcef0de)
    check_heading(article, 0xfff8deaa)
    assert f'text=Article / {TERM}' in log and f'text={TERM}' in log, log
    assert returned == results, 'Result screen changed after navigating back'
    print(f'{args.backend} {mode}: encoded query, readable result and article, pixel-identical return')


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('binary', type=Path)
    p.add_argument('app', type=Path)
    p.add_argument('backend', choices=['roman','cairo','thorvg'])
    p.add_argument('--frames', type=Path)
    args = p.parse_args()
    with TemporaryDirectory() as tmp, ThreadingHTTPServer(('127.0.0.1', 0), Site) as site:
        site.results = []
        server = Thread(target=site.serve_forever, daemon=True)
        server.start()
        try:
            for mode in ('click', 'enter'):
                out = (args.frames or Path(tmp)) / mode
                out.mkdir(parents=True, exist_ok=True)
                journey(args, site, mode, out)
        finally:
            site.shutdown()
            server.join()


if __name__ == '__main__':
    main()
