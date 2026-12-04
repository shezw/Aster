# Aster | Disclosure control input and paint | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
from govuk_task import packet


def click(x, y, ms):
    return packet(0, x, y, ms) + packet(2, x, y, ms + 25)


def key(value, ms):
    result = bytearray()
    for kind, time in ((5, ms), (6, ms + 25)):
        data = packet(kind, 0, 0, time)
        for start in (92, 124):
            data[start:start + len(value)] = value.encode()
        result.extend(data)
    return result


def main():
    p = argparse.ArgumentParser()
    p.add_argument('binary', type=Path)
    p.add_argument('fonts', type=Path)
    p.add_argument('backend')
    args = p.parse_args()
    with TemporaryDirectory() as tmp:
        app = Path(tmp)
        shutil.copyfile(Path(__file__).with_name('disclosure.html'), app/'index.html')
        for font in args.fonts.glob('Noto*'):
            (app/font.name).symlink_to(font.resolve())
        actions = [click(20, 10, 180), key(' ', 370), key('Tab', 520) + key('Enter', 570), click(5, 52, 750)]
        states = ['0 0', '1 0', '0 0', '0 1', '0 0']
        for i, state in enumerate(states):
            cmd = [args.binary, '--app', app, '--meditation', '--viewport', '160x120', '--backend',
                   args.backend, '--dump', app/'frame', '--run-ms', str(300 + 190*i)]
            if i:
                (app/'input').write_bytes(b''.join(actions[:i]))
                cmd.extend(['--timed-replay', app/'input'])
            run = subprocess.run(cmd, capture_output=True, text=True, timeout=12)
            log = run.stderr + run.stdout
            actual = [s.removeprefix('DISCLOSURE ') for s in log.splitlines() if s.startswith('DISCLOSURE ')]
            assert run.returncode == 0 and 'exceptions=0' in log and actual == states[:i+1], (i, log)
            frame = (app/'frame').read_bytes()
            assert len(frame) == 160*120*4
            at = (30*160+130)*4
            expected = '43a047' if state.startswith('1') else 'f9a825'
            assert frame[at:at+3][::-1].hex() == expected, (i, state)
        print(args.backend, len(states), 'input states and final pixels passed')


if __name__ == '__main__':
    main()
