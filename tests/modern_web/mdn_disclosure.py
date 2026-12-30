# Aster | Public MDN disclosure input and framebuffer validation | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
from pathlib import Path
import re
import subprocess
from PIL import Image, ImageChops
from govuk_task import packet

URL = 'https://developer.mozilla.org/en-US/docs/Web/CSS/Reference/Properties/display'
PANEL = '.baseline-indicator'
SUMMARY = PANEL + ' > summary'


def main():
    p = argparse.ArgumentParser()
    for name in ('binary', 'fonts', 'ca', 'output'):
        p.add_argument(name, type=Path)
    p.add_argument('--backend', default='cairo', choices=('roman','cairo','thorvg'))
    p.add_argument('--panel-masks', action='store_true', help='inspect the disclosure arrow in each real frame')
    args = p.parse_args()
    out = args.output
    out.mkdir(parents=True, exist_ok=True)
    replay = out/'clicks'
    replay.write_bytes(packet(1, 0, 0, 0) + packet(0, 0, 0, 5800) + packet(2, 0, 0, 5850) +
                       packet(0, 0, 0, 8900) + packet(2, 0, 0, 8950))
    cmd = [args.binary, '--app', args.fonts, '--entry', URL, '--meditation', '--backend', args.backend,
           '--viewport', '1366x768', '--budget-mib', 'unlimited', '--ca', args.ca,
           '--timed-replay', replay, '--replay-click-targets', SUMMARY, SUMMARY,
           '--trace-navigation', '--trace-boxes', PANEL + ',' + PANEL + '[open] > summary' + (',' + PANEL + ' .icon-chevron' if args.panel_masks else ''),
           '--replay-checkpoints', out, '--run-ms', '11000']
    proc = subprocess.run(cmd, capture_output=True, text=True, timeout=95)
    log = proc.stdout + proc.stderr
    (out/'run.log').write_text(log)
    assert proc.returncode == 0 and 'status=ok exceptions=0' in log, log[-1800:]
    states = []
    frames = []
    for step, name in ((1, 'closed'), (3, 'open'), (5, 'closed-again')):
        group = re.search(rf'checkpoint-begin inputs={step}\n(.*?)checkpoint-end inputs={step}\n', log, re.S)
        assert group, step
        box = re.search(r'window-box tag=details x=([\d.]+) y=([\d.]+) w=([\d.]+) h=([\d.]+)', group[1])
        assert box and ('window-box tag=summary ' in group[1]) == (step == 3), group[1][:800]
        x, y, w, h = map(float, box.groups())
        states.append(dict(state=name, x=x, y=y, width=w, height=h))
        raw = (out/f'{step}.argb').read_bytes()
        frame = Image.frombytes('RGBA', (1366, 768), raw, 'raw', 'BGRA').convert('RGB')
        if args.panel_masks:
            arrow = re.search(r'window-box tag=span x=([\d.]+) y=([\d.]+) w=([\d.]+) h=([\d.]+)', group[1])
            assert arrow, group[1]
            ax, ay, aw, ah = (round(float(v)) for v in arrow.groups())
            assert (aw,ah) == (20,20)
            crop = frame.crop((ax,ay,ax+aw,ay+ah))
            bg = crop.getpixel((0,0))
            ink = [(col,row) for row in range(ah) for col in range(aw)
                   if max(abs(a-b) for a,b in zip(crop.getpixel((col,row)),bg))>=65]
            assert 14<=len(ink)<=50
            def average_row(points):
                return sum(row for _,row in points)/len(points)
            arms = average_row([(col,row) for col,row in ink if col<7 or col>12])
            middle = average_row([(col,row) for col,row in ink if 8<=col<=11])
            assert (arms-middle if step==3 else middle-arms)>2, (name,ink)
            states[-1].update(arrow_ink=len(ink), arrow='up' if step==3 else 'down')
        frame.save(out/(name + '.png'))
        frames.append(frame)
    assert states[0]['height'] == states[2]['height'] and states[1]['height'] > states[0]['height'] + 50
    # The area below the closed summary contains page text in one state and
    # expanded explanatory content in the other. Exclude the hovered summary.
    x = round(states[0]['x'])
    y = round(states[0]['y'] + states[0]['height']) + 4
    region = (x+8, y, x+round(states[0]['width'])-8, y+90)
    crops = [f.crop(region) for f in frames]
    assert ImageChops.difference(crops[0], crops[1]).getbbox()
    assert not ImageChops.difference(crops[0], crops[2]).getbbox()
    (out/'states.json').write_text(json.dumps(states, indent=2)+'\n')
    print(states)


if __name__ == '__main__':
    main()
