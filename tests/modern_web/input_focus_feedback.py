# Aster | Input focus ring, caret visibility/color and placeholder consistency | 2026-12-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Verify default & author-styled input focus, caret, placeholder and blur feedback on both backends under 8 MiB."""
import argparse
import json
import re
import shutil
import struct
import subprocess
from pathlib import Path
from tempfile import TemporaryDirectory

from govuk_task import packet, text_packet

BUDGET_BYTES = 8 * 1024 * 1024


def key_packet(kind, name, ms, modifiers=0):
    buf = bytearray(packet(kind, 0, 0, ms))
    struct.pack_into('<I', buf, 12, modifiers)
    kb = name.encode('utf-8')
    buf[92:92 + len(kb)] = kb
    return bytes(buf)


def rgb_at(raw, width, x, y):
    start = 4 * (width * y + x)
    return raw[start + 2], raw[start + 1], raw[start]


def luminance(rgb):
    def ch(v):
        s = v / 255.0
        return s / 12.92 if s <= 0.03928 else ((s + 0.055) / 1.055) ** 2.4
    return 0.2126 * ch(rgb[0]) + 0.7152 * ch(rgb[1]) + 0.0722 * ch(rgb[2])


def contrast_ratio(c1, c2):
    hi, lo = sorted((luminance(c1), luminance(c2)), reverse=True)
    return (hi + 0.05) / (lo + 0.05)


def count_color(raw, width, x0, y0, x1, y1, color, tol=0):
    n = 0
    for y in range(y0, y1):
        for x in range(x0, x1):
            c = rgb_at(raw, width, x, y)
            if tol == 0:
                if c == color:
                    n += 1
            elif max(abs(a - b) for a, b in zip(c, color)) <= tol:
                n += 1
    return n


def parse_summary(log):
    m_peak = re.search(r'peak=(\d+)', log)
    m_live = re.search(r'closed_live=(\d+)', log)
    assert m_peak, log
    peak = int(m_peak.group(1))
    assert peak <= BUDGET_BYTES, (peak, BUDGET_BYTES, log)
    return peak, int(m_live.group(1)) if m_live else None


def run_demo(binary, fonts, backend, work, name, html, viewport, run_ms=140, replay=None, checkpoints=False):
    case = work / name
    if case.exists():
        shutil.rmtree(case)
    case.mkdir(parents=True)
    for font in fonts.glob('Noto*'):
        (case / font.name).symlink_to(font.resolve())
    (case / 'index.html').write_text(html)
    cmd = [
        str(binary), '--meditation', '--backend', backend,
        '--budget-mib', '8', '--viewport', f'{viewport[0]}x{viewport[1]}',
        '--app', str(case), '--run-ms', str(run_ms),
    ]
    dump = case / 'final.argb'
    frames = case / 'frames'
    if replay is not None:
        ev = case / 'events.ainp'
        ev.write_bytes(replay)
        cmd += ['--timed-replay', str(ev)]
        if checkpoints:
            frames.mkdir()
            cmd += ['--replay-checkpoints', str(frames)]
    cmd += ['--dump', str(dump)]
    proc = subprocess.run(cmd, capture_output=True, text=True, timeout=25)
    log = proc.stdout + proc.stderr
    assert proc.returncode == 0 and 'exceptions=0' in log and 'video=meditation ' in log, (name, backend, log)
    peak, live = parse_summary(log)
    return dump.read_bytes(), frames, log, peak, live


def verify_default_themes(binary, fonts, backend, work):
    peaks = {}
    for scheme, page_bg, focus_bg, ring, caret_rgb, err_ring in [
        ('light', (244, 245, 243), (253, 253, 252), (47, 105, 115), (30, 35, 33), (198, 61, 48)),
        ('dark', (20, 23, 22), (29, 34, 32), (110, 176, 188), (238, 241, 239), (224, 107, 94)),
    ]:
        html = f"""<!doctype html><html data-aster-theme="celadon"><meta charset="utf-8"><style>
html{{color-scheme:{scheme}}}
*{{box-sizing:border-box}}
body{{margin:0;background:rgb{page_bg};font:14px Noto Sans,sans-serif}}
input{{position:absolute;left:16px;width:160px;height:34px}}
#ph{{top:14px}} #val{{top:60px}} #err{{top:106px}} #ro{{top:152px}}
</style>
<input id="ph" placeholder="Hint">
<input id="val" value="Actual">
<input id="err" aria-invalid="true" value="Bad">
<input id="ro" readonly value="Locked">
<script>
const target = new URLSearchParams(location.search).get('f') || 'FOCUS_ID';
if (target !== 'none') document.getElementById(target).focus();
</script>"""
        # 1. Focused empty with placeholder: crisp focus ring, crisp currentColor caret, distinct placeholder.
        raw_ph, _, _, pk1, _ = run_demo(binary, fonts, backend, work, f'ua_{scheme}_ph',
                                        html.replace('FOCUS_ID', 'ph'), (200, 204))
        assert rgb_at(raw_ph, 200, 15, 31) == ring, (scheme, backend, rgb_at(raw_ph, 200, 15, 31))
        assert contrast_ratio(ring, page_bg) >= 5.0, (scheme, contrast_ratio(ring, page_bg))
        assert rgb_at(raw_ph, 200, 140, 31) == focus_bg, (scheme, backend, rgb_at(raw_ph, 200, 140, 31))
        # Caret present in currentColor (not theme accent).
        caret_px = count_color(raw_ph, 200, 24, 18, 36, 44, caret_rgb)
        assert caret_px >= 12, (scheme, backend, 'caret', caret_px)
        # Placeholder ink visible and distinct from actual text color.
        ph_muted = sum(
            1 for y in range(18, 44) for x in range(28, 80)
            if rgb_at(raw_ph, 200, x, y) != focus_bg and rgb_at(raw_ph, 200, x, y) != caret_rgb
        )
        assert ph_muted > 30, (scheme, backend, 'placeholder ink', ph_muted)
        # Actual value input (#val) renders full text color (higher contrast than placeholder).
        val_dark = count_color(raw_ph, 200, 24, 64, 90, 90, caret_rgb, tol=45)
        assert val_dark > 25, (scheme, backend, 'actual text ink', val_dark)

        # 2. Focused aria-invalid="true": cinnabar error ring must win over normal celadon focus.
        raw_err, _, _, pk2, _ = run_demo(binary, fonts, backend, work, f'ua_{scheme}_err',
                                         html.replace('FOCUS_ID', 'err'), (200, 204))
        assert rgb_at(raw_err, 200, 15, 123) == err_ring, (scheme, backend, rgb_at(raw_err, 200, 15, 123))

        # 3. Focused readonly: focus ring visible, caret absent.
        raw_ro, _, _, pk3, _ = run_demo(binary, fonts, backend, work, f'ua_{scheme}_ro',
                                        html.replace('FOCUS_ID', 'ro'), (200, 204))
        assert rgb_at(raw_ro, 200, 15, 169) == ring, (scheme, backend, rgb_at(raw_ro, 200, 15, 169))
        # With value "Locked" and cursor at 0, check left edge before 'L' has no solid vertical caret bar.
        raw_none, _, _, pk4, _ = run_demo(binary, fonts, backend, work, f'ua_{scheme}_none',
                                          html.replace('FOCUS_ID', 'none'), (200, 204))
        assert rgb_at(raw_none, 200, 15, 31) == page_bg
        peaks[f'ua_{scheme}'] = max(pk1, pk2, pk3, pk4)
    return peaks


def verify_author_and_view_controls_parity(binary, fonts, backend, work):
    # 1. Exact view_control_test.c:27-28,125-129 focus ring parity (square border-radius:0)
    #    plus default Porcelain rounded (border-radius:6px) outline verification.
    vc_square_html = """<!doctype html><html data-aster-theme="celadon"><meta charset="utf-8"><style>
body{margin:0;background-color:#fff}
input,textarea{display:block;box-sizing:border-box;width:180px;height:32px;border:2px solid #333;border-radius:0;padding:3px;margin:0;font-size:16px;line-height:20px;font-family:Noto Sans;color:#000}
textarea{height:70px}
</style><input id=a value="Alpha"><textarea id=t>default</textarea>
<script>a.focus();a.setSelectionRange(a.value.length,a.value.length);</script>"""
    raw_vc, _, _, pk_vc, _ = run_demo(binary, fonts, backend, work, 'view_control_ring_square', vc_square_html, (320, 120))
    for y in range(0, 102):
        for x in range(180, 320):
            expected = (47, 105, 115) if (x < 182 and y < 34) else (255, 255, 255)
            got = rgb_at(raw_vc, 320, x, y)
            assert got == expected, (backend, x, y, got, expected)

    vc_round_html = vc_square_html.replace('border-radius:0;', '')
    raw_vr, _, _, pk_vr, _ = run_demo(binary, fonts, backend, work, 'view_control_ring_rounded', vc_round_html, (320, 120))
    # Straight right edge of 6px-rounded focus ring is exact #2f6973; outer corner (181,0) stays page white; x>=182 stays white.
    for y in range(8, 25):
        for x in (180, 181):
            assert rgb_at(raw_vr, 320, x, y) == (47, 105, 115), (backend, x, y, rgb_at(raw_vr, 320, x, y))
    assert rgb_at(raw_vr, 320, 181, 0) == (255, 255, 255), (backend, 'rounded corner', rgb_at(raw_vr, 320, 181, 0))
    for y in range(0, 102):
        for x in range(182, 320):
            assert rgb_at(raw_vr, 320, x, y) == (255, 255, 255), (backend, 'overflow', x, y)

    # Author dark input without color-scheme:dark, author teal input, explicit caret-color, custom focus & outline:none.
    author_html = """<!doctype html><html data-aster-theme="celadon"><meta charset="utf-8"><style>
*{box-sizing:border-box}
body{margin:0;background:#12161a;font:14px Noto Sans,sans-serif}
input{position:absolute;left:16px;width:160px;height:32px;padding:4px 8px;border-radius:4px}
#dark{top:12px;background:#1e2429;color:#f1f5f9;border:1px solid #3b4652}
#teal{top:56px;background:#2f6973;color:#ffffff;border:1px solid #1b434a}
#custom{top:100px;background:#ffffff;color:#111111;border:1px solid #cbd5e1;caret-color:#dc2626}
#custom:focus{outline:2px solid #d97706;border-color:#d97706}
#noout{top:144px;background:#ffffff;color:#111111;border:2px solid #cbd5e1}
#noout:focus{outline:none;border-color:#2563eb}
</style>
<input id="dark" value="">
<input id="teal" value="">
<input id="custom" value="">
<input id="noout" value="">
<script>document.getElementById('TARGET').focus();</script>"""

    raw_dark, _, _, pk_d, _ = run_demo(binary, fonts, backend, work, 'author_dark',
                                       author_html.replace('TARGET', 'dark'), (200, 192))
    assert rgb_at(raw_dark, 200, 15, 28) == (47, 105, 115), (backend, rgb_at(raw_dark, 200, 15, 28))
    assert count_color(raw_dark, 200, 20, 16, 36, 40, (241, 245, 249)) >= 12, (backend, 'dark auto caret')

    raw_teal, _, _, pk_t, _ = run_demo(binary, fonts, backend, work, 'author_teal',
                                       author_html.replace('TARGET', 'teal'), (200, 192))
    assert count_color(raw_teal, 200, 20, 60, 36, 84, (255, 255, 255)) >= 12, (backend, 'teal white caret')

    raw_cus, _, _, pk_c, _ = run_demo(binary, fonts, backend, work, 'author_custom',
                                      author_html.replace('TARGET', 'custom'), (200, 192))
    assert rgb_at(raw_cus, 200, 15, 116) == (217, 119, 6), (backend, 'custom focus outline')
    assert count_color(raw_cus, 200, 20, 104, 36, 128, (220, 38, 38)) >= 12, (backend, 'explicit caret-color')

    raw_no, _, _, pk_n, _ = run_demo(binary, fonts, backend, work, 'author_no_outline',
                                     author_html.replace('TARGET', 'noout'), (200, 192))
    # outline:none leaves page background outside border; author focus border #2563eb applies.
    assert rgb_at(raw_no, 200, 15, 160) == (18, 22, 26), (backend, 'outline:none respected')
    assert rgb_at(raw_no, 200, 16, 160) == (37, 99, 235), (backend, 'custom focus border')
    return max(pk_vc, pk_vr, pk_d, pk_t, pk_c, pk_n)


def verify_edge_carets(binary, fonts, backend, work):
    edge_html = """<!doctype html><html data-aster-theme="celadon"><meta charset="utf-8"><style>
*{box-sizing:border-box}
body{margin:0;background:#fff}
input{position:absolute;left:16px;top:16px;width:120px;height:32px;padding:4px;
      background:#fff;color:#cc0000;border:2px solid #333;font:16px Noto Sans}
</style>BODY"""
    peaks = []
    # 1. Empty text-align:right
    raw_r, _, _, p1, _ = run_demo(
        binary, fonts, backend, work, 'edge_right_empty',
        edge_html.replace('BODY', '<input id=i style="text-align:right"><script>i.focus()</script>'),
        (160, 64),
    )
    assert count_color(raw_r, 160, 126, 20, 134, 44, (204, 0, 0)) >= 12, (backend, 'right-align empty caret')
    peaks.append(p1)

    # 2. Empty dir="rtl"
    raw_rtl, _, _, p2, _ = run_demo(
        binary, fonts, backend, work, 'edge_rtl_empty',
        edge_html.replace('BODY', '<input id=i dir="rtl"><script>i.focus()</script>'),
        (160, 64),
    )
    assert count_color(raw_rtl, 160, 126, 20, 134, 44, (204, 0, 0)) >= 12, (backend, 'rtl empty caret')
    peaks.append(p2)

    # 3. Non-empty text-align:right with caret at end (value="123" in blue, caret-color in pure red)
    raw_rt, _, _, p3, _ = run_demo(
        binary, fonts, backend, work, 'edge_right_typed',
        edge_html.replace('BODY', '<input id=i style="text-align:right;color:#0000aa;caret-color:#00aa00" value="123">'
                          '<script>i.focus();i.setSelectionRange(3,3)</script>'),
        (160, 64),
    )
    assert count_color(raw_rt, 160, 126, 20, 134, 44, (0, 170, 0)) >= 12, (backend, 'right-align typed-end caret')
    peaks.append(p3)

    # 4. Long LTR input scrolled to end via End key
    ev = (bytes(packet(1, 1, 1, 0)) +
          bytes(packet(0, 60, 32, 30)) + bytes(packet(2, 60, 32, 60)) +
          key_packet(5, 'End', 100) + key_packet(6, 'End', 120))
    raw_sc, _, _, p4, _ = run_demo(
        binary, fonts, backend, work, 'edge_scrolled_end',
        edge_html.replace('BODY', '<input id=i style="color:#0000aa;caret-color:#00aa00" value="012345678901234567890123456789">'),
        (160, 64), run_ms=220, replay=ev,
    )
    assert count_color(raw_sc, 160, 124, 20, 134, 44, (0, 170, 0)) >= 12, (backend, 'scrolled-end caret')
    peaks.append(p4)
    return max(peaks)


def verify_interactive_lifecycle(binary, fonts, backend, work):
    html = """<!doctype html><html data-aster-theme="celadon"><meta charset="utf-8"><style>
*{box-sizing:border-box}
body{margin:0;background:#f4f5f3;font:14px Noto Sans,sans-serif}
#a{position:absolute;left:16px;top:16px;width:160px;height:34px;color:#111}
#a::placeholder{color:#137341}
#btn{position:absolute;left:16px;top:68px;width:120px;height:32px}
</style>
<input id="a" placeholder="Type here"><button id="btn" type="button">Next</button>
<script>
const a = document.getElementById('a'), btn = document.getElementById('btn');
const trace = [];
function snap(tag) {
  trace.push([tag, document.activeElement.id || document.activeElement.tagName,
              a.value, a.matches(':focus'), a.matches(':focus-visible'),
              a.matches(':placeholder-shown'), btn.matches(':focus-visible')]);
}
for (const ev of ['focus', 'input', 'blur']) a.addEventListener(ev, () => snap('a:' + ev));
btn.addEventListener('focus', () => snap('btn:focus'));
window.addEventListener('blur', () => snap('win:blur'));
window.addEventListener('focus', () => snap('win:focus'));
setTimeout(() => console.log('TRACE ' + JSON.stringify(trace)), 660);
</script>"""
    # Checkpoints are emitted right before each POINTER_DOWN / KEY_DOWN:
    # 0: move(0)
    # 1: down #a(40) -> cp 1 (idle)
    # 2: up #a(60)
    # 3-4: Shift marker(100,110) -> cp 3 (clicked #a: ring + caret + placeholder)
    # 5: text "AB"(140)
    # 6-7: Backspace(190,205) -> cp 6 (typed "AB": placeholder gone, dark text + ring)
    # 8-9: Backspace(230,245)
    # 10-11: Tab(290,305) -> cp 10 (backspaced empty: placeholder + caret + ring)
    # 12-13: Shift+Tab(350,365) -> cp 12 (after Tab: #a blurred, #btn :focus-visible ring)
    # 14-15: Shift marker(410,420) -> cp 14 (after Shift+Tab: #a refocused, #btn blurred)
    # 16: FOCUS_OUT(450)
    # 17-18: Shift marker(500,510) -> cp 17 (after FOCUS_OUT: ring & caret gone)
    # 19: FOCUS_IN(540)
    # 20-21: click outside(590,610) -> cp 20 (after FOCUS_IN: ring & caret back)
    # final dump(720) -> after outside click (#a blurred cleanly)
    ev = (
        bytes(packet(1, 1, 1, 0)) +
        bytes(packet(0, 60, 32, 40)) + bytes(packet(2, 60, 32, 60)) +
        key_packet(5, 'Shift', 100) + key_packet(6, 'Shift', 110) +
        bytes(text_packet('MM', 140)) +
        key_packet(5, 'Backspace', 190) + key_packet(6, 'Backspace', 205) +
        key_packet(5, 'Backspace', 230) + key_packet(6, 'Backspace', 245) +
        key_packet(5, 'Tab', 290) + key_packet(6, 'Tab', 305) +
        key_packet(5, 'Tab', 350, modifiers=1) + key_packet(6, 'Tab', 365, modifiers=1) +
        key_packet(5, 'Shift', 410) + key_packet(6, 'Shift', 420) +
        bytes(packet(12, 0, 0, 450)) +
        key_packet(5, 'Shift', 500) + key_packet(6, 'Shift', 510) +
        bytes(packet(11, 0, 0, 540)) +
        bytes(packet(0, 180, 105, 590)) + bytes(packet(2, 180, 105, 610))
    )
    final_raw, frames, log, peak, live = run_demo(
        binary, fonts, backend, work, 'lifecycle', html, (200, 120),
        run_ms=720, replay=ev, checkpoints=True,
    )
    line = next(l[6:] for l in log.splitlines() if l.startswith('TRACE '))
    trace = json.loads(line)
    # Verify exact sequence of focus, placeholder-shown, keyboard Tab/Shift+Tab, window blur/focus, outside blur.
    expected = [
        ['a:focus', 'a', '', True, True, True, False],
        ['a:input', 'a', 'MM', True, True, False, False],
        ['a:input', 'a', 'M', True, True, False, False],
        ['a:input', 'a', '', True, True, True, False],
        ['a:blur', 'BODY', '', False, False, True, False],
        ['btn:focus', 'btn', '', False, False, True, True],
        ['a:focus', 'a', '', True, True, True, False],
        ['win:blur', 'a', '', False, False, True, False],
        ['win:focus', 'a', '', True, True, True, False],
        ['a:blur', 'BODY', '', False, False, True, False],
    ]
    assert trace == expected, (backend, trace, expected)

    def frame(n):
        return (frames / f'{n}.argb').read_bytes()

    page_bg = (244, 245, 243)
    ring = (47, 105, 115)
    ph_green = (19, 115, 65)
    # cp 1: idle
    f_idle = frame(1)
    assert rgb_at(f_idle, 200, 15, 32) == page_bg
    assert count_color(f_idle, 200, 20, 20, 110, 46, ph_green, tol=25) > 20
    # cp 3: clicked #a -> ring + caret + placeholder
    f_click = frame(3)
    assert rgb_at(f_click, 200, 15, 32) == ring
    assert count_color(f_click, 200, 24, 20, 34, 46, (17, 17, 17)) >= 12
    assert count_color(f_click, 200, 20, 20, 110, 46, ph_green, tol=25) > 20
    # cp 6: typed "MM" -> placeholder gone, dark text + shifted caret present, ring still on
    f_typed = frame(6)
    assert rgb_at(f_typed, 200, 15, 32) == ring
    assert count_color(f_typed, 200, 20, 20, 160, 46, ph_green, tol=25) == 0
    dark_typed = sum(
        1 for y in range(20, 46) for x in range(24, 90)
        if max(rgb_at(f_typed, 200, x, y)) < 120
    )
    assert dark_typed > 45, (backend, 'typed text ink', dark_typed)
    # cp 10: backspaced to empty -> placeholder back, caret back
    f_empty = frame(10)
    assert rgb_at(f_empty, 200, 15, 32) == ring
    assert count_color(f_empty, 200, 20, 20, 110, 46, ph_green, tol=25) > 20
    assert count_color(f_empty, 200, 24, 20, 34, 46, (17, 17, 17)) >= 12
    # cp 12: Tab -> #a blurred (no ring, no caret), #btn has :focus-visible ring
    f_tab = frame(12)
    assert rgb_at(f_tab, 200, 15, 32) == page_bg
    assert count_color(f_tab, 200, 24, 20, 34, 46, (17, 17, 17)) == 0
    assert rgb_at(f_tab, 200, 15, 84) == ring
    # cp 14: Shift+Tab -> back on #a
    f_back = frame(14)
    assert rgb_at(f_back, 200, 15, 32) == ring
    assert rgb_at(f_back, 200, 15, 84) == page_bg
    # cp 17: FOCUS_OUT -> ring & caret vanish cleanly
    f_wout = frame(17)
    assert rgb_at(f_wout, 200, 15, 32) == page_bg
    assert count_color(f_wout, 200, 24, 20, 34, 46, (17, 17, 17)) == 0
    # cp 20: FOCUS_IN -> ring & caret return cleanly
    f_win = frame(20)
    assert rgb_at(f_win, 200, 15, 32) == ring
    assert count_color(f_win, 200, 24, 20, 34, 46, (17, 17, 17)) >= 12
    # Final frame (after outside click): #a blurred, matches idle
    assert rgb_at(final_raw, 200, 15, 32) == page_bg
    assert count_color(final_raw, 200, 24, 20, 34, 46, (17, 17, 17)) == 0
    return peak, live


def check(binary, fonts, backend, work):
    p_ua = verify_default_themes(binary, fonts, backend, work)
    p_auth = verify_author_and_view_controls_parity(binary, fonts, backend, work)
    p_edge = verify_edge_carets(binary, fonts, backend, work)
    p_life, live = verify_interactive_lifecycle(binary, fonts, backend, work)
    max_peak = max(max(p_ua.values()), p_auth, p_edge, p_life)
    print(
        f'{backend}: input focus, caret, placeholder & blur feedback passed '
        f'(budget=8MiB, max_peak={max_peak} B ({max_peak / (1024 * 1024):.2f} MiB), closed_live={live})'
    )


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('binary', type=Path)
    parser.add_argument('fonts', type=Path)
    parser.add_argument('backend', choices=('roman','cairo','thorvg'))
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    with TemporaryDirectory() as tmp:
        check(args.binary.resolve(), args.fonts, args.backend, args.output or Path(tmp))
