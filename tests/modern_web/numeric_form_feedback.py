# Aster | Narrow number inputs, :user-invalid semantics, dark/light themes, and non-occluding validation feedback
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory

from govuk_task import packet, text_packet
from number_edit import Inputs, fixture


MATRIX_HTML = """<!doctype html><html data-aster-theme="celadon">
<meta charset="utf-8">
<style>
body{margin:0;background:#f4f5f3;font:14px sans-serif;color:#1e2321}
input{position:absolute;box-sizing:border-box}
#n48{left:12px;top:12px;width:48px}
#n64{left:12px;top:56px;width:64px}
#ro{left:12px;top:100px;width:76px}
#dis{left:100px;top:100px;width:76px}
#dark{left:12px;top:144px;width:110px;color-scheme:dark}
#author{left:134px;top:144px;width:110px;background:#1e293b;color:#f8fafc;border:1px solid #475569;padding:4px 8px}
#author:invalid{border-color:#9b2c8b}
#rtl{left:12px;top:188px;width:88px;direction:rtl}
#nospin{left:112px;top:188px;width:64px}
#nospin::-webkit-inner-spin-button{display:none}
#state{left:12px;top:232px;width:110px}
</style>
<form id="f">
  <input id="n48" type="number" value="42">
  <input id="n64" type="number" value="42" min="0" max="100">
  <input id="ro" type="number" value="999999" readonly>
  <input id="dis" type="number" value="999999" disabled>
  <input id="dark" type="number" value="88">
  <input id="author" type="number" value="88" min="0" max="50">
  <input id="rtl" type="number" value="42">
  <input id="nospin" type="number" value="42">
  <input id="state" type="number" min="1" max="10" value="99">
  <button id="dummy" type="button" style="position:absolute;left:210px;top:232px;width:70px;height:32px">Blur</button>
</form>
<script>
const n64 = document.getElementById('n64');
const st = document.getElementById('state');
const log = [];
function snap(tag) {
  log.push([tag, n64.value, st.value, st.validity.valid, st.validity.badInput,
            st.matches(':invalid'), st.matches(':user-invalid'), st.matches(':user-valid')]);
}
snap('initial');
document.addEventListener('keyup', e => {
  if (e.key === 'F1') snap('stepped');
  if (e.key === 'F2') snap('blurred-bad');
  if (e.key === 'F3') snap('focused-bad');
  if (e.key === 'F4') { document.getElementById('f').reset(); snap('reset'); }
});
window.addEventListener('load', () => setTimeout(() => console.log('MATRIX ' + JSON.stringify(log)), 1200));
</script>
"""


FEEDBACK_HTML = """<!doctype html><html data-aster-theme="celadon">
<meta charset="utf-8">
<style>
body{margin:0;background:white;font:14px sans-serif;color:#1e2321}
input,button{position:absolute;box-sizing:border-box}
#qty{left:20px;width:140px;height:34px}
#go{left:176px;width:92px;height:34px}
body.top #qty, body.top #go { top: 20px; }
body.bottom #qty, body.bottom #go { top: 224px; }
</style>
<body class="__POS__">
<form id="f">
  <input id="qty" type="number" min="1" max="10" value="42" required>
  <button id="go" type="submit">Submit</button>
</form>
<script>
const qty = document.getElementById('qty');
const events = [];
qty.addEventListener('invalid', () => events.push(['invalid', qty.matches(':user-invalid'), qty.validationMessage.length > 0]));
document.getElementById('f').addEventListener('submit', e => { e.preventDefault(); events.push(['submit', qty.value]); });
window.addEventListener('load', () => setTimeout(() => console.log('FEEDBACK ' + JSON.stringify({
  events,
  userInvalid: qty.matches(':user-invalid'),
  active: document.activeElement === qty,
})), 850));
</script>
"""


def run_meditation(binary, app, backend, viewport, inputs, work, duration, extra=()):
    replay = work / 'input.ainp'
    replay.write_bytes(inputs.stream)
    cmd = [
        binary, '--meditation', '--budget-mib', '8', '--app', app, '--backend', backend,
        '--viewport', viewport, '--run-ms', str(duration), '--timed-replay', replay, *extra,
    ]
    proc = subprocess.run(cmd, capture_output=True, text=True, timeout=30)
    log = proc.stdout + proc.stderr
    assert proc.returncode == 0 and 'exceptions=0' in log and 'video=meditation ' in log, log
    return log


def rgb_at(raw, width, x, y):
    i = (y * width + x) * 4
    return raw[i + 2], raw[i + 1], raw[i]


def hex_at(raw, width, x, y):
    r, g, b = rgb_at(raw, width, x, y)
    return f'{r:02x}{g:02x}{b:02x}'


def test_matrix(binary, fonts, backend, work):
    app = work / 'matrix_app'
    fixture(app, fonts)
    (app / 'index.html').write_text(MATRIX_HTML)
    frames = work / 'matrix_frames'
    frames.mkdir(exist_ok=True)

    keys = Inputs()
    # Initial frame
    keys.key('Shift', 16)
    f_initial = keys.count
    # Click up button on narrow #n64 (left=12, top=56, width=64 -> stepper at x=53..75, top half y=57..72)
    keys.click(64, 64)
    # Keyboard ArrowDown back to 42, then ArrowUp to 43
    keys.key('ArrowDown', 40)
    keys.key('ArrowUp', 38)
    keys.key('F1', 112)
    # Focus #state (value="99", out of max=10), select all, enter "-" (badInput), then click Blur button
    keys.click(40, 248)
    keys.key('Backspace', 8)
    keys.key('Backspace', 8)
    keys.insert('-')
    keys.click(240, 248)
    keys.key('F2', 113)
    f_blurred_bad = keys.count
    # Re-focus #state while still :user-invalid to verify :user-invalid:focus wins over :focus
    keys.click(40, 248)
    keys.key('F3', 114)
    f_focused_bad = keys.count
    # Reset form -> clears :user-invalid
    keys.key('F4', 115)
    f_reset = keys.count

    log = run_meditation(binary, app, backend, '300x280', keys, work, 1400,
                         ('--replay-checkpoints', frames))
    rows = json.loads(next(line[7:] for line in log.splitlines() if line.startswith('MATRIX ')))
    expected = [
        ['initial', '42', '99', False, False, True, False, False],
        ['stepped', '43', '99', False, False, True, False, False],
        ['blurred-bad', '43', '', False, True, True, True, False],
        ['focused-bad', '43', '', False, True, True, True, False],
        ['reset', '42', '99', False, False, True, False, False],
    ]
    assert rows == expected, (backend, rows)

    raw0 = (frames / f'{f_initial}.argb').read_bytes()
    assert len(raw0) == 300 * 280 * 4

    def dark_ink(raw, x0, x1, y0, y1):
        return sum(max(rgb_at(raw, 300, x, y)) < 140 for y in range(y0, y1) for x in range(x0, x1))

    # 1. Narrow 48px border-box (#n48 at x=12..60, y=12..47) must display readable "42" ink before stepper (x=43..59).
    ink48 = dark_ink(raw0, 22, 41, 18, 40)
    assert ink48 >= 35, (backend, 'n48 clipped/invisible', ink48)
    # 2. Narrow 64px border-box (#n64 at x=12..76, y=56..91) must display complete "42" ink before stepper (x=53..75).
    ink64 = dark_ink(raw0, 22, 48, 62, 84)
    assert ink64 >= 45, (backend, 'n64 clipped', ink64)
    # 3. Readonly and disabled (#ro x=12..88, #dis x=100..176, y=100..135) must not waste 26px stepper width:
    #    digits of "999999" must extend past x=58 (which was dead clipped space before fix).
    ro_tail = dark_ink(raw0, 58, 76, 106, 128)
    assert ro_tail >= 15, (backend, 'readonly tail clipped', ro_tail)
    # 4. Tenmoku dark theme (#dark at x=12..122, y=144..179): dark stepper surface #1d2220 & divider #2f3633.
    assert hex_at(raw0, 300, 102, 150) == '1d2220', (backend, 'dark stepper bg', hex_at(raw0, 300, 102, 150))
    assert hex_at(raw0, 300, 95, 155) == '2f3633', (backend, 'dark stepper divider', hex_at(raw0, 300, 95, 155))
    # 5. Author-styled invalid input (#author at x=134..244, y=144..179) preserves author :invalid border #9b2c8b.
    assert hex_at(raw0, 300, 180, 144) == '9b2c8b', (backend, 'author invalid border', hex_at(raw0, 300, 180, 144))
    # 6. Before interaction, #state (value=99 > max=10) has Porcelain neutral border #d7dcd8 (not red).
    assert hex_at(raw0, 300, 60, 232) == 'd7dcd8', (backend, 'initial state border', hex_at(raw0, 300, 60, 232))

    # 7. After blurred invalid edit and re-focus, #state shows Porcelain :user-invalid vermilion #c63d30.
    raw_blur = (frames / f'{f_blurred_bad}.argb').read_bytes()
    raw_foc = (frames / f'{f_focused_bad}.argb').read_bytes()
    raw_rst = (frames / f'{f_reset}.argb').read_bytes()
    assert hex_at(raw_blur, 300, 60, 232) == 'c63d30', (backend, 'blurred :user-invalid border', hex_at(raw_blur, 300, 60, 232))
    assert hex_at(raw_foc, 300, 60, 232) == 'c63d30', (backend, 'focused :user-invalid:focus border', hex_at(raw_foc, 300, 60, 232))
    assert hex_at(raw_rst, 300, 60, 232) in ('d7dcd8', '2f6973'), (backend, 'reset border', hex_at(raw_rst, 300, 60, 232))


def test_feedback_placement(binary, fonts, backend, work):
    for pos in ('top', 'bottom'):
        sub = work / f'fb_{pos}'
        app = sub / 'app'
        fixture(app, fonts)
        (app / 'index.html').write_text(FEEDBACK_HTML.replace('__POS__', pos))
        frames = sub / 'frames'
        frames.mkdir(parents=True, exist_ok=True)

        keys = Inputs()
        btn_y = 37 if pos == 'top' else 241
        # Click Submit -> triggers native validation notice
        keys.click(220, btn_y)
        f_shown = keys.count
        # Click the validation toast's X close button to verify interactive dismissal.
        # Viewport 320x290, pad=16, pw=288, x=16..304, ph=54 -> close center at x=278, y=panel_y+27.
        close_y = (290 - 16 - 54 + 27) if pos == 'top' else (16 + 27)
        keys.click(278, close_y)
        f_closed = keys.count

        log = run_meditation(binary, app, backend, '320x290', keys, sub, 1000,
                             ('--replay-checkpoints', frames))
        data = json.loads(next(line[9:] for line in log.splitlines() if line.startswith('FEEDBACK ')))
        assert data == {'events': [['invalid', True, True]], 'userInvalid': True, 'active': True}, (backend, pos, data)

        raw_shown = (frames / f'{f_shown}.argb').read_bytes()
        raw_closed = (frames / f'{f_closed}.argb').read_bytes()
        assert len(raw_shown) == 320 * 290 * 4

        # Invalid control must remain uncovered and framed in :user-invalid:focus vermilion #c63d30.
        ctrl_top = 20 if pos == 'top' else 224
        assert hex_at(raw_shown, 320, 80, ctrl_top) == 'c63d30', (backend, pos, 'ctrl border', hex_at(raw_shown, 320, 80, ctrl_top))
        assert hex_at(raw_shown, 320, 80, ctrl_top + 16) == 'fdfdfc', (backend, pos, 'ctrl occluded', hex_at(raw_shown, 320, 80, ctrl_top + 16))

        # Validation toast must sit on the opposite edge (bottom for top input, top for bottom input).
        toast_top = (290 - 16 - 54) if pos == 'top' else 16
        assert hex_at(raw_shown, 320, 160, toast_top) == 'd98a2b', (backend, pos, 'toast border', hex_at(raw_shown, 320, 160, toast_top))
        assert hex_at(raw_shown, 320, 120, toast_top + 10) == 'fdfdfc', (backend, pos, 'toast bg', hex_at(raw_shown, 320, 120, toast_top + 10))
        ink = sum(max(rgb_at(raw_shown, 320, x, y)) < 155
                  for y in range(toast_top + 10, toast_top + 44) for x in range(56, 250))
        assert ink > 120, (backend, pos, 'toast ink', ink)

        # Clicking the close X must dismiss the toast back to white page background.
        assert hex_at(raw_closed, 320, 160, toast_top) == 'ffffff', (backend, pos, 'toast not closed', hex_at(raw_closed, 320, 160, toast_top))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('binary', type=Path)
    parser.add_argument('fonts', type=Path)
    parser.add_argument('backend', choices=['roman','cairo','thorvg'])
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    with TemporaryDirectory() as tmp:
        work = args.output or Path(tmp)
        work.mkdir(parents=True, exist_ok=True)
        test_matrix(args.binary.resolve(), args.fonts.resolve(), args.backend, work)
        test_feedback_placement(args.binary.resolve(), args.fonts.resolve(), args.backend, work)
    print(f'{args.backend}: narrow/readonly/dark/author number inputs, :user-invalid:focus, top/bottom non-occluding validation toast & close passed (8 MiB)')


if __name__ == '__main__':
    main()
