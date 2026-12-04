# Aster | Native number editing, submitted values and presented glyphs
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
from pathlib import Path
import shutil
import struct
import subprocess
from tempfile import TemporaryDirectory

from govuk_task import packet, text_packet


class Inputs:
    """Build native AIN records. Optional CDP actions exercise the same page."""
    def __init__(self):
        self.time = 80
        self.stream = bytearray()
        self.reference = []
        self.count = 0

    def add(self, native, method, **params):
        self.stream.extend(native)
        self.count += 1
        self.reference.extend([{'at': self.time}, {'method': method, 'params': params}])
        self.time += 24

    def click(self, x, y):
        for kind, event in ((0, 'mousePressed'), (2, 'mouseReleased')):
            self.add(packet(kind, x, y, self.time), 'Input.dispatchMouseEvent',
                     type=event, x=x, y=y, button='left', clickCount=1)

    def insert(self, text):
        self.add(text_packet(text, self.time), 'Input.insertText', text=text)

    def key(self, name, virtual_key=0, text=''):
        for kind, event in ((5, 'keyDown'), (6, 'keyUp')):
            record = packet(kind, 0, 0, self.time)
            encoded = name.encode()
            for start in (92, 124):
                record[start:start+len(encoded)] = encoded
            self.add(record, 'Input.dispatchKeyEvent', type=event, key=name, code=name,
                     windowsVirtualKeyCode=virtual_key)
            if kind == 5 and text:
                self.insert(text)


def fixture(app, fonts):
    app.mkdir(parents=True, exist_ok=True)
    for font in fonts.glob('Noto*'):
        target = app / font.name
        if not target.exists():
            target.symlink_to(font.resolve())


def run(binary, app, backend, inputs, work, *args, duration=None):
    replay = work / 'input.ainp'
    replay.write_bytes(inputs.stream)
    cmd = [binary, '--meditation', '--app', app, '--backend', backend, '--viewport', '240x228',
           '--run-ms', str(duration or inputs.time+300), *args]
    if inputs.stream:
        cmd.extend(['--timed-replay', replay])
    proc = subprocess.run(cmd, capture_output=True, text=True, timeout=30)
    log = proc.stdout + proc.stderr
    assert proc.returncode == 0 and 'exceptions=0' in log and 'video=meditation ' in log, log
    return log


def verify(binary, fonts, backend, work):
    app = work / 'app'
    fixture(app, fonts)
    shutil.copyfile(Path(__file__).with_suffix('.html'), app / 'index.html')
    frames = work / 'frames'
    frames.mkdir(exist_ok=True)
    keys = Inputs()
    keys.click(36, 22)
    keys.insert('-')
    sign = keys.count
    keys.key('Shift', 16)
    keys.insert('1')
    keys.insert('.')
    decimal = keys.count
    keys.key('Shift', 16)
    for char in '5e2':
        keys.insert(char)
    keys.key('ArrowUp', 38)
    stepped = keys.count
    keys.click(45, 65)
    keys.click(140, 65)
    keys.time += 100
    keys.click(30, 25)
    keys.insert('-')
    keys.click(45, 65)
    (work / 'actions.json').write_text(json.dumps(keys.reference))
    log = run(binary, app, backend, keys, work, '--replay-checkpoints', frames, duration=1900)
    actual = json.loads(next(line[7:] for line in log.splitlines() if line.startswith('NUMBER ')))
    def row(event, value='', number=None, bad=False):
        return [event, value, number, bad, False, value == '' and not bad, not bad, None]
    expected = [row('initial'), row('input', bad=True), row('input', '-1', -1), row('input', '-1', -1),
                row('input', '-1.5', -1.5), row('input', bad=True), row('input', '-1.5e2', -150),
                *[row(event, '-149.5', -149.5) for event in ('input','change','key:ArrowUp','submit:-149.5')],
                row('reset'), row('input', bad=True), row('invalid', bad=True)]
    assert actual == expected, actual
    (work / 'events.json').write_text(json.dumps(actual))
    for index, ref_top, invalid in ((sign, 96, True), (decimal, 140, False), (stepped, 184, False)):
        raw = (frames / f'{index}.argb').read_bytes()
        assert len(raw) == 240 * 228 * 4
        def rgb(x, y):
            offset = 4 * (240 * y + x)
            return raw[offset:offset+3][::-1]
        assert rgb(70, 9).hex() == ('af2832' if invalid else '176248')
        # Determine the glyph bounds from the independent static text control.
        # The editable caret can occupy the first column after the last glyph.
        glyphs = {(x,y) for x in range(15,180) for y in range(4,32)
                  if rgb(x,ref_top+y)[0]+35 < rgb(x,ref_top+y)[2]}
        assert len(glyphs) >= 4
        last = max(x for x,y in glyphs)
        # Revealing the focused caret can scroll its content vertically by a
        # CSS pixel. Require each glyph and its antialiasing to match exactly.
        assert any(all(rgb(x,8+y+dy) == rgb(x,ref_top+y) for x in range(15,last+1)
                       for y in range(4,32)) for dy in (0,-1,1)), (backend,index,ref_top,last)
        # Additional ink past the reference must fit the caret alone.
        extra = {x for x in range(last+1,180) for y in range(4,32)
                 if rgb(x,8+y)[0]+35 < rgb(x,8+y)[2]}
        assert len(extra) <= 2, (backend,index,extra)
    defaults = work / 'defaults'
    fixture(defaults, fonts)
    shutil.copyfile(Path(__file__).with_name('number_edit_defaults.html'), defaults / 'index.html')
    keys = Inputs()
    keys.insert('123')                  # Replace the entire selected value.
    keys.insert('4')
    keys.key('ArrowLeft', 37)
    for kind, text in ((8,''), (9,'x5'), (10,'6')):
        event = text_packet(text, keys.time)
        struct.pack_into('<I', event, 8, kind)
        keys.stream.extend(event)
        keys.time += 55
    keys.insert('9')                    # beforeinput is cancelled.
    keys.key('ArrowDown', 40)           # keydown is cancelled.
    keys.key('ArrowUp', 38)
    keys.key('F2', 113)
    keys.insert('7')
    keys.key('ArrowUp', 38)
    log = run(binary, defaults, backend, keys, work, duration=1650)
    states = json.loads(next(s[9:] for s in log.splitlines() if s.startswith('DEFAULTS ')))
    assert states == [['123','1234','12354','12364','12365'],'12365',None,'InvalidStateError',True], states
    print(f'{backend}: 14 event/value snapshots and 3 rendered text comparisons passed')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('binary', type=Path)
    parser.add_argument('fonts', type=Path)
    parser.add_argument('backend')
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    with TemporaryDirectory() as tmp:
        verify(args.binary.resolve(), args.fonts.resolve(), args.backend, args.output or Path(tmp))
