# Aster | Coherent real-web-form integration test (focus, scroll+input, numeric validation, custom choice/range, submit)
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
from pathlib import Path
import struct
import subprocess
from tempfile import TemporaryDirectory

from govuk_task import packet, text_packet
from number_edit import Inputs, fixture


FORM_HTML = """<!doctype html><html data-aster-theme="celadon">
<meta charset="utf-8">
<style>
* { box-sizing: border-box; }
html, body { margin: 0; padding: 0; background: #f8fafc; font: 14px Test, sans-serif; color: #0f172a; }
form { position: relative; width: 440px; height: 760px; }
input[type=text], input[type=number] {
  position: absolute; left: 20px; width: 220px; height: 32px;
  padding: 4px 8px; border-radius: 0; font: 14px Test, sans-serif;
}
#name { top: 20px; }
#email { top: 64px; }
#disabled-field { top: 108px; }
#agree {
  position: absolute; left: 20px; top: 152px; width: 22px; height: 22px;
  appearance: none; background: #ffffff; border: 2px solid #475569; border-radius: 4px;
}
#agree:checked { background: #0f766e; border-color: #0f766e; }
#plan-a, #plan-b {
  position: absolute; top: 192px; width: 22px; height: 22px;
  appearance: none; background: #ffffff; border: 2px solid #475569; border-radius: 50%;
}
#plan-a { left: 20px; }
#plan-b { left: 72px; }
#plan-a:checked, #plan-b:checked { background: #1d4ed8; border-color: #1d4ed8; }
#spacer {
  position: absolute; left: 20px; top: 236px; width: 380px; height: 184px;
  background: #e2e8f0; border: 1px solid #cbd5e1;
}
#notes { top: 440px; }
#qty { top: 496px; width: 132px; }
#volume {
  position: absolute; left: 20px; top: 556px; width: 200px; height: 8px;
  appearance: none; background: #334155; border: 1px solid #94a3b8; border-radius: 4px;
}
#submit-btn {
  position: absolute; left: 20px; top: 604px; width: 110px; height: 34px;
  border-radius: 0; font: 14px Test, sans-serif;
}
</style>
<form id="f">
  <input id="name" name="name" type="text" required>
  <input id="email" name="email" type="text" required>
  <input id="disabled-field" type="text" value="locked" disabled>
  <input id="agree" name="agree" type="checkbox">
  <input id="plan-a" name="plan" type="radio" value="starter" checked>
  <input id="plan-b" name="plan" type="radio" value="pro">
  <div id="spacer"></div>
  <input id="notes" name="notes" type="text" required>
  <input id="qty" name="qty" type="number" min="2" max="20" step="2" value="99" required>
  <input id="volume" name="volume" type="range" min="0" max="100" step="10" value="20">
  <button id="submit-btn" type="submit">Submit</button>
</form>
<script>
const f = document.getElementById('f');
const nameEl = document.getElementById('name');
const emailEl = document.getElementById('email');
const agreeEl = document.getElementById('agree');
const planA = document.getElementById('plan-a');
const planB = document.getElementById('plan-b');
const notesEl = document.getElementById('notes');
const qtyEl = document.getElementById('qty');
const volEl = document.getElementById('volume');
const log = { focusOrder: [], invalidCount: 0, submitCount: 0, stages: {} };
for (const el of [nameEl, emailEl, agreeEl, planA, planB, notesEl, qtyEl, volEl]) {
  el.addEventListener('focus', () => log.focusOrder.push(el.id));
}
qtyEl.addEventListener('invalid', () => {
  log.invalidCount++;
  log.stages.invalid = {
    active: document.activeElement ? document.activeElement.id : null,
    userInvalid: qtyEl.matches(':user-invalid'),
    invalid: qtyEl.matches(':invalid'),
    valid: qtyEl.validity.valid,
    rangeOverflow: qtyEl.validity.rangeOverflow,
    msgLen: qtyEl.validationMessage.length,
    scrollY: Math.round(window.scrollY),
  };
});
f.addEventListener('submit', e => {
  e.preventDefault();
  log.submitCount++;
  log.stages.submitted = {
    name: nameEl.value,
    email: emailEl.value,
    agree: agreeEl.checked,
    planA: planA.checked,
    planB: planB.checked,
    notes: notesEl.value,
    qty: qtyEl.value,
    qtyValid: qtyEl.validity.valid,
    qtyUserValid: qtyEl.matches(':user-valid'),
    qtyUserInvalid: qtyEl.matches(':user-invalid'),
    volume: Number(volEl.value),
    scrollY: Math.round(window.scrollY),
  };
});
document.addEventListener('keyup', e => {
  if (e.key === 'F1') {
    log.stages.afterTopControls = {
      active: document.activeElement ? document.activeElement.id : null,
      scrollY: Math.round(window.scrollY),
      name: nameEl.value,
      email: emailEl.value,
      agree: agreeEl.checked,
      planA: planA.checked,
      planB: planB.checked,
    };
  } else if (e.key === 'F2') {
    log.stages.afterScrollInput = {
      active: document.activeElement ? document.activeElement.id : null,
      scrollY: Math.round(window.scrollY),
      notes: notesEl.value,
    };
  } else if (e.key === 'F3') {
    log.stages.afterInvalidSubmit = {
      active: document.activeElement ? document.activeElement.id : null,
      invalidCount: log.invalidCount,
      submitCount: log.submitCount,
      qtyUserInvalid: qtyEl.matches(':user-invalid'),
      scrollY: Math.round(window.scrollY),
    };
  } else if (e.key === 'F4') {
    log.stages.afterRange = {
      active: document.activeElement ? document.activeElement.id : null,
      volume: Number(volEl.value),
      scrollY: Math.round(window.scrollY),
    };
  } else if (e.key === 'F5') {
    console.log('WEB_FORM_RESULT ' + JSON.stringify(log));
  }
});
</script>
"""


def wheel_packet(x, y, dy, ms):
    buf = packet(4, x, y, ms)  # ASTER_WHEEL = 4
    struct.pack_into('<ff', buf, 52, 0.0, float(dy))
    return buf


def pixel_rgba(raw, width, x, y):
    off = (y * width + x) * 4
    b, g, r, a = raw[off:off + 4]
    return (r, g, b, a)


def count_color_near(raw, width, height, x0, y0, x1, y1, rgb, tol=4):
    n = 0
    for y in range(max(0, y0), min(height, y1)):
        for x in range(max(0, x0), min(width, x1)):
            r, g, b, _ = pixel_rgba(raw, width, x, y)
            if abs(r - rgb[0]) <= tol and abs(g - rgb[1]) <= tol and abs(b - rgb[2]) <= tol:
                n += 1
    return n


def build_inputs():
    inp = Inputs()
    # 1. Click #name (y=20..52), capture focus ring & caret, type "Lorne"
    inp.click(60, 36)
    inp.insert('Lorne')
    # 2. Tab -> #email (y=64..96), type "test@aster.dev"
    inp.key('Tab', 9)
    inp.insert('test@aster.dev')
    # 3. Tab -> skips #disabled-field -> lands on custom checkbox #agree (y=152..174); Space toggles checked
    inp.key('Tab', 9)
    inp.key(' ', 32)
    # 4. Click custom radio #plan-b (left=72..94, top=192..214)
    inp.click(83, 203)
    top_cp = inp.count
    inp.key('F1', 112)

    # 5. Native wheel scroll to bottom (page 760 - viewport 360 = clamped scrollY 400)
    inp.add(wheel_packet(220, 180, 450.0, inp.time), 'Input.dispatchMouseEvent', type='mouseWheel', x=220, y=180, deltaY=450)
    inp.time += 80
    # 6. Click #notes at post-scroll coords (top=440 - 400 = 40 -> y=56) and type
    inp.click(80, 56)
    inp.insert('Ship-v11')
    inp.key('F2', 113)

    # 7. Click #submit-btn at post-scroll coords (top=604 - 400 = 204 -> y=221) while #qty=99 (>max 20)
    inp.click(75, 221)
    inp.time += 80
    invalid_cp = inp.count
    inp.key('F3', 114)

    # 8. Invalid submit auto-centers #qty (top=496, center=512 -> scrollY=332).
    #    Interact with custom-drawn #volume range (left=20..220, top=556-332=224..232 -> y=228): click 75% then ArrowRight
    inp.click(170, 228)
    inp.key('ArrowRight', 39)
    range_cp = inp.count
    inp.key('F4', 115)

    # 9. Correct #qty (left=20..152, top=496-332=164..196 -> y=180): click text area, clear "99", type "12", ArrowUp -> "14"
    inp.click(70, 180)
    inp.key('End', 35)
    inp.key('Backspace', 8)
    inp.key('Backspace', 8)
    inp.key('Backspace', 8)
    inp.insert('12')
    inp.key('ArrowUp', 38)
    # 10. Re-submit valid form (#submit-btn top=604-332=272..306 -> y=289)
    inp.click(75, 289)
    inp.time += 80
    inp.key('F5', 116)
    return inp, top_cp, invalid_cp, range_cp


def verify(binary, fonts, backend, work, evidence_dir=None):
    W, H = 440, 360
    app = work / 'app'
    fixture(app, fonts)
    (app / 'index.html').write_text(FORM_HTML, encoding='utf-8')
    inp, top_cp, invalid_cp, range_cp = build_inputs()
    replay = work / 'form.ainp'
    replay.write_bytes(inp.stream)
    cp_dir = work / 'checkpoints'
    cp_dir.mkdir(exist_ok=True)
    final_raw = work / 'final.argb'

    cmd = [
        str(binary), '--meditation', '--budget-mib', '8', '--app', str(app),
        '--backend', backend, '--viewport', f'{W}x{H}',
        '--run-ms', str(inp.time + 400),
        '--timed-replay', str(replay),
        '--replay-checkpoints', str(cp_dir),
        '--dump', str(final_raw),
    ]
    proc = subprocess.run(cmd, capture_output=True, text=True, timeout=45)
    log = proc.stdout + proc.stderr
    assert proc.returncode == 0 and 'status=ok ' in log and 'exceptions=0' in log and 'video=meditation ' in log, log

    result = None
    for line in log.splitlines():
        if 'WEB_FORM_RESULT ' in line:
            result = json.loads(line.split('WEB_FORM_RESULT ', 1)[1])
            break
    assert result is not None, f'Missing WEB_FORM_RESULT in log:\n{log}'

    # Always save evidence first when requested so before-vs-after failures are also inspectable
    raw_top = (cp_dir / f'{top_cp}.argb').read_bytes()
    raw_inv = (cp_dir / f'{invalid_cp}.argb').read_bytes()
    raw_rng = (cp_dir / f'{range_cp}.argb').read_bytes()
    if evidence_dir:
        evidence_dir.mkdir(parents=True, exist_ok=True)
        (evidence_dir / f'web-forms-{backend}.json').write_text(json.dumps({
            'backend': backend,
            'result': result,
            'host_summary': [l for l in log.splitlines() if 'status=ok ' in l][-1],
        }, indent=2) + '\n', encoding='utf-8')
        try:
            from PIL import Image
            for tag, raw in (('top', raw_top), ('invalid', raw_inv), ('range', raw_rng), ('final', final_raw.read_bytes())):
                Image.frombytes('RGBA', (W, H), raw, 'raw', 'BGRA').convert('RGB').save(evidence_dir / f'web-forms-{backend}-{tag}.png')
        except Exception:
            pass

    # Verify step 1-4: keyboard/click focus, disabled skip, custom checkbox & radio state
    top = result['stages']['afterTopControls']
    assert top['name'] == 'Lorne', top
    assert top['email'] == 'test@aster.dev', top
    assert top['agree'] is True, top
    assert top['planA'] is False and top['planB'] is True, top
    assert 'disabled-field' not in result['focusOrder'], result['focusOrder']
    assert result['focusOrder'][:4] == ['name', 'email', 'agree', 'plan-b'], result['focusOrder']

    # Verify step 5-6: native scroll + click-to-focus & input after scroll
    sc = result['stages']['afterScrollInput']
    assert sc['scrollY'] == 400, sc
    assert sc['active'] == 'notes', sc
    assert sc['notes'] == 'Ship-v11', sc

    # Verify step 7: numeric constraint validation blocks submit, sets :user-invalid & focuses #qty
    inv = result['stages']['afterInvalidSubmit']
    assert inv['invalidCount'] == 1, inv
    assert inv['submitCount'] == 0, inv
    assert inv['active'] == 'qty', inv
    assert inv['qtyUserInvalid'] is True, inv
    assert result['stages']['invalid']['rangeOverflow'] is True, result['stages']['invalid']
    assert result['stages']['invalid']['msgLen'] > 0, result['stages']['invalid']

    # Verify step 8: custom range slider pointer + keyboard step
    rng = result['stages']['afterRange']
    assert rng['active'] == 'volume', rng
    assert 70 <= rng['volume'] <= 90, rng

    # Verify step 9-10: numeric correction + step + successful submission
    assert result['submitCount'] == 1, result
    sub = result['stages']['submitted']
    assert sub['name'] == 'Lorne' and sub['email'] == 'test@aster.dev', sub
    assert sub['agree'] is True and sub['planB'] is True and sub['planA'] is False, sub
    assert sub['notes'] == 'Ship-v11', sub
    assert sub['qty'] == '14' and sub['qtyValid'] is True and sub['qtyUserValid'] is True and sub['qtyUserInvalid'] is False, sub
    assert 70 <= sub['volume'] <= 90, sub

    # Verify pixels at checkpoints (both Cairo and ThorVG, strict tol=4!)
    # 1. Custom checkbox #agree (appearance:none) interior is 100% author #0f766e (196/196 px, no native tick)
    cb_px = count_color_near(raw_top, W, H, 24, 156, 38, 170, (15, 118, 110), tol=4)
    assert cb_px == 196, f'{backend}: custom checkbox #0f766e interior={cb_px}/196 (native checkmark leaked?)'
    # 2. Custom radio #plan-b (appearance:none) interior is 100% author #1d4ed8 (196/196 px, no native dot)
    rd_px = count_color_near(raw_top, W, H, 76, 196, 90, 210, (29, 78, 216), tol=4)
    assert rd_px == 196, f'{backend}: custom radio #1d4ed8 interior={rd_px}/196 (native dot leaked?)'
    # 3. Focused invalid #qty (scrollY=332 -> y=164..196) has opaque vermilion #c63d30 outline/border
    inv_px = count_color_near(raw_inv, W, H, 17, 161, 155, 199, (198, 61, 48), tol=4)
    assert inv_px >= 600, f'{backend}: vermilion :user-invalid:focus #c63d30={inv_px}'
    # 4. Custom-drawn range #volume (scrollY=332 -> y=224..232) shows exact author dark track #334155 + Porcelain focus #2f6973
    rng_track_px = count_color_near(raw_rng, W, H, 22, 224, 160, 232, (51, 65, 85), tol=4)
    rng_focus_px = count_color_near(raw_rng, W, H, 22, 224, 160, 232, (47, 105, 115), tol=4)
    assert rng_track_px >= 600, f'{backend}: custom range author track #334155={rng_track_px}'
    assert rng_focus_px >= 200, f'{backend}: range high-contrast focus #2f6973={rng_focus_px}'

    print(
        f'PASS: web_forms_integration ({backend}, 8 MiB): qty={sub["qty"]} volume={sub["volume"]} '
        f'submit={result["submitCount"]} px(cb={cb_px},rd={rd_px},inv={inv_px},rng={rng_track_px},foc={rng_focus_px})'
    )


def main():
    p = argparse.ArgumentParser()
    p.add_argument('binary')
    p.add_argument('fonts', type=Path)
    p.add_argument('backend', choices=('roman','cairo','thorvg'))
    p.add_argument('--evidence-dir', type=Path, default=None)
    args = p.parse_args()
    with TemporaryDirectory() as td:
        verify(args.binary, args.fonts, args.backend, Path(td), args.evidence_dir)


if __name__ == '__main__':
    main()
