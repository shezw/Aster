# Aster | Replayed repository control, DOM interfaces and submitted glyphs | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
import math
from pathlib import Path
import shutil
import subprocess
import tempfile

from govuk_task import packet


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('binary', type=Path)
    parser.add_argument('fonts', type=Path)
    parser.add_argument('--backend', required=True, choices=['roman','cairo','thorvg'])
    parser.add_argument('--output', type=Path)
    parser.add_argument('--window', action='store_true')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        app = work/'app'
        app.mkdir()
        shutil.copyfile(Path(__file__).with_suffix('.html'), app/'index.html')
        for font in args.fonts.glob('Noto*'):
            if font.is_file():
                (app/font.name).symlink_to(font.resolve())
        events = work/'input.ainp'
        events.write_bytes(packet(1, 2, 2, 0) + packet(0, 50, 58, 400) +
                           packet(2, 50, 58, 460) + packet(1, 4, 4, 750))
        cmd = [str(args.binary.resolve()), '--app', str(app), '--backend', args.backend, '--viewport', '320x112',
               '--budget-mib', '8', '--run-ms', '1000', '--timed-replay', str(events),
               '--replay-checkpoints', str(work), '--dump', str(work/'final.argb')]
        if not args.window:
            cmd.append('--headless')
        run = subprocess.run(cmd, capture_output=True, text=True, timeout=20)
        log = run.stdout + run.stderr
        sets = [json.loads(line[15:]) for line in log.splitlines() if line.startswith('REPOINTERFACES ')]
        actions = [json.loads(line[11:]) for line in log.splitlines() if line.startswith('ISSUEFRAME ')]
        samples = []
        # The text is white on a blue heading. Scan the ink itself so a change
        # to computed coordinates cannot pass while the submitted pixels stay put.
        for name, background in [('1', (34, 54, 78)), ('final', (33, 104, 70))]:
            raw = (work/(name+'.argb')).read_bytes()
            scale = math.isqrt(len(raw)//(320*112*4))
            width = 320*scale
            assert len(raw) == width*112*scale*4
            ink = []
            for y in range(7*scale, 33*scale):
                for x in range(width):
                    pos = 4*(y*width+x)
                    if min(raw[pos:pos+3]) >= 225:
                        ink.append(x)
            def rgb(x,y):
                k=4*(y*width+x)
                return tuple(raw[k:k+3][::-1])
            pixels = [rgb(x,y) for y in range(90*scale,104*scale) for x in range(224*scale,306*scale)]
            samples.append(dict(frame=name, scale=scale, ink_left=min(ink)/scale if ink else None,
                                ink_right=max(ink)/scale if ink else None,
                                expected_background=sum(c==background for c in pixels), pixels=len(pixels)))
            if args.output:
                from PIL import Image
                args.output.mkdir(exist_ok=True, parents=True)
                Image.frombytes('RGBA', (width,112*scale), raw, 'raw', 'BGRA').convert('RGB').save(args.output/(name+'.png'))
        result = dict(checks=sets, actions=actions, frames=samples)
        if args.output:
            (args.output/'window.log').write_text(log)
            (args.output/'result.json').write_text(json.dumps(result, indent=2)+'\n')
        assert run.returncode == 0 and 'status=ok exceptions=0' in run.stdout, log
        assert len(sets)==1 and len(sets[0])==36 and all(value is True for value in sets[0].values()), sets
        assert len(actions)==1 and actions[0][:2]==['h2',36] and actions[0][2]>180, actions
        assert all(s['expected_background']==s['pixels'] for s in samples), samples
        assert samples[0]['ink_left'] is not None and samples[1]['ink_left'] is not None, samples
        assert samples[0]['ink_left']<14 and samples[1]['ink_left']>180, samples
        print(f'{len(sets[0])} interface checks; ink x {samples[0]["ink_left"]} -> {samples[1]["ink_left"]}')


if __name__ == '__main__':
    main()
