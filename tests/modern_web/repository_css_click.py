# Aster | Frozen repository CSS, pointer input to changed pixels | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Replay the 19-sheet GitHub fixture used in the progress-invalidation report."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory

from govuk_task import marker, packet

STYLE_AND_ACTION = '''<style>*,*::before,*::after{animation:none!important;transition:none!important}nav a[href="/react/react/issues"]{background-color:#184289!important}nav a[href="/react/react/issues"]:active{background-color:#ea9514!important}</style><script>
document.addEventListener('click', e => {const a=e.target.closest('a');if(a && a.getAttribute('href')==='/react/react/issues'){e.preventDefault(); console.log('issue click '+getComputedStyle(a).color);}});
</script></body></html>'''


def timings(trace):
    events = {0: [], 2: []}
    colors = {0: 'd68f20', 2: '214785'}
    pending = None
    with trace.open('rb') as frames:
        while line := frames.readline():
            fields = line.split()
            if fields[0] == b'I':
                pending = (int(fields[2]), int(fields[1]))
            else:
                assert fields[0] == b'F' and fields[2:] == [b'1', b'1'], line
                pixel = frames.read(4)
                assert len(pixel) == 4
                if pending and colors.get(pending[0]) == pixel[:3][::-1].hex():
                    kind, start = pending
                    events[kind].append(round((int(fields[1]) - start) / 1e6, 3))
                    pending = None
    assert len(events[0]) == len(events[2]) == 5, events
    return {'down_ms': events[0], 'up_ms': events[2]}


def run(binary, snapshot, out):
    out.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory() as directory:
        app = Path(directory)
        page = (snapshot/'index.html').read_text()
        start = page.rindex('<script')
        assert 'replay-meter' in page[start:], 'Expected the frozen progress-invalidation GitHub fixture'
        (app/'index.html').write_text(page[:start] + STYLE_AND_ACTION)
        for asset in snapshot.iterdir():
            if asset.suffix in ('.ttf', '.otf', '.css'):
                shutil.copyfile(asset, app/asset.name)
        events = bytearray(packet(1,50,60,0))
        for i in range(5):
            t = 800 + i*2100
            events.extend(packet(1,159,144,t) + packet(0,159,144,t+70) + packet(2,159,144,t+145) + marker(t+300))
        (out/'input.ainp').write_bytes(events)
        trace = out/'frames.trace'
        final = out/'final.argb'
        run = subprocess.run([binary,'--meditation','--app',app,'--backend','cairo','--budget-mib','unlimited',
            '--viewport','1366x768','--timed-replay',out/'input.ainp','--run-ms','15000','--dump',final,
            '--frame-trace',trace,'--frame-trace-region','105,144,1,1','--trace-navigation'],
            capture_output=True, text=True, timeout=90)
        log = run.stdout + run.stderr
        (out/'session.log').write_text(log)
        assert run.returncode == 0 and log.count('issue click rgb(31, 35, 40)') == 5, log
        result = timings(trace)
        result.update(frame_sha256=hashlib.sha256(final.read_bytes()).hexdigest(),
                      heap_peak=int(re.search(r'heap_peak=(\d+)', log)[1]))
        (out/'results.json').write_text(json.dumps(result, indent=2)+'\n')
        return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('binary','snapshot','output'):
        parser.add_argument(name,type=Path)
    args = parser.parse_args()
    print(json.dumps(run(args.binary.resolve(), args.snapshot, args.output)))
