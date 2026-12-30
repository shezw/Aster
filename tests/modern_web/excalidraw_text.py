# Aster | Public Excalidraw text input and committed ink | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Use host pointer and text input, then inspect the editor and presented frame."""
import argparse
import json
import math
from pathlib import Path
import re
import subprocess
import tempfile

from PIL import Image
from govuk_task import packet, text_packet


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('binary', 'app', 'ca', 'output'):
        parser.add_argument(name, type=Path)
    parser.add_argument('--backend', choices=('roman','cairo','thorvg'), default='cairo')
    parser.add_argument('--settle-ms', type=int, default=6500)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    start = args.settle_ms
    stream = bytearray(packet(1, 24, 100, 0))
    def click(x, y, ms):
        stream.extend(packet(0, x, y, ms))
        stream.extend(packet(2, x, y, ms + 80))
    click(626, 38, start)
    click(560, 385, start + 650)
    stream.extend(text_packet('Aster Web', start + 1600))
    click(500, 525, start + 2600)
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        replay = tmp/'text.ainp'
        replay.write_bytes(stream)
        command = [args.binary, '--meditation', '--storage-profile', tmp/'editor.sqlite', '--app', args.app, '--entry', 'https://excalidraw.com/',
                   '--ca', args.ca, '--deny-remote-local', '--backend', args.backend,
                   '--viewport', '1024x768', '--budget-mib', 'unlimited', '--timed-replay', replay,
                   '--trace-boxes', 'textarea[data-type=wysiwyg],[data-testid=toolbar-text]',
                   '--replay-checkpoints', tmp, '--run-ms', str(start + 4700)]
        proc = subprocess.run(command, capture_output=True, timeout=start/1000 + 65)
        log = (proc.stderr + proc.stdout).decode(errors='replace')
        (args.output/'session.log').write_text(log)
        observations = {}
        for stage, index in [('entry', 1), ('editing', 6), ('committed', 8)]:
            raw = tmp/f'{index}.argb'
            if not raw.is_file():
                continue
            pixels = raw.read_bytes()
            scale = math.sqrt(len(pixels)/(4*1024*768))
            size = (round(1024*scale), round(768*scale))
            if size[0]*size[1]*4 != len(pixels):
                raise ValueError(f'Unexpected framebuffer length {len(pixels)}')
            frame = Image.frombytes('RGBA', size, pixels, 'raw', 'BGRA').convert('RGB')
            area = tuple(round(scale*x) for x in (545, 360, 680, 412))
            crop = frame.crop(area)
            crop.save(args.output/(stage+'.png'))
            at = re.search(rf'^checkpoint-begin inputs={index}\n(.*?)^checkpoint-end inputs={index}$', log, re.M|re.S)
            observations[stage] = dict(physical=size, dark_pixels=sum(max(p)<150 for p in crop.getdata()),
                                       editor=bool(at and 'tag=textarea' in at[1]))
    ok = (len(observations)==3 and not observations['entry']['editor'] and observations['editing']['editor']
          and not observations['committed']['editor'] and observations['entry']['dark_pixels']==0
          and observations['committed']['dark_pixels']>100)
    exceptions = re.findall(r'^JS: ([^\n]+)', log, re.M)
    host_ok = proc.returncode == 0 and 'status=ok' in log and 'video=meditation ' in log
    report = dict(host=re.findall(r'video=(\w+)', log), backend=args.backend, exit=proc.returncode,
                  stages=observations, passed=bool(ok and host_ok and not exceptions),
                  exceptions=exceptions, unexpected_exceptions=exceptions)
    (args.output/'result.json').write_text(json.dumps(report, indent=2)+'\n')
    print(json.dumps(report))
    return int(not report['passed'])


if __name__=='__main__':
    raise SystemExit(main())
