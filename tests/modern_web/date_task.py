# Aster | Date interval task using the submitted desktop window | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Choose January 1 and 11, submit through the visible button and check the result."""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory

from blog_task import boxes, checkpoint, marker, snapshot
from govuk_task import packet

URL = 'https://www.calculator.net/date-calculator.html'
SELECTORS = ('#today_Month_ID,#today_Day_ID,#ageat_Month_ID,#ageat_Day_ID,'
             'form[name=calcf] input[type=submit],p.bigtext>b,div.bigtext,table.cinfoT td')


def key(name, ms):
    pair = bytearray()
    for kind, offset in ((5, 0), (6, 35)):
        e = packet(kind, 0, 0, ms + offset)
        for start in (92, 124):
            e[start:start + len(name)] = name.encode()
        pair.extend(e)
    return pair


def table_result(final, image):
    from PIL import Image
    cells = [b for b in final if b['tag'] == 'td']
    labels = [b['text'].strip() for b in cells]
    stats = [labels.index(name) for name in ('Weekend Days*', 'Holidays', 'Business Days')]
    rows = [[cells[i]['rect'], cells[i+1]['rect']] for i in stats]
    statistics = (len({r[0][0] for r in rows}) == len({r[1][0] for r in rows}) == 1
                  and all(l[1] == v[1] and l[0] + l[2] <= v[0] + 0.1 for l, v in rows)
                  and all(a[0][1] + a[0][3] <= b[0][1] + 0.1 for a, b in zip(rows, rows[1:])))
    month = next(i for i, label in enumerate(labels) if re.fullmatch(r'January \d{4}', label))
    title = cells[month]['rect']
    week = [b['rect'] for b in cells[month+1:month+8]]
    weekdays = (labels[month+1:month+8] == list('SMTWTFS') and len({b[1] for b in week}) == 1
                and all(a[0]+a[2] <= b[0]+0.1 for a, b in zip(week, week[1:]))
                and abs(week[0][0]-title[0]) < 1 and abs(week[-1][0]+week[-1][2]-title[0]-title[2]) < 1)
    highlights = {}
    with Image.open(image) as pixels:
        for day in ('1', '11'):
            x, y, w, h = cells[labels.index(day, month+8)]['rect']
            area = pixels.crop((int(x+2), int(y+2), int(x+w-2), int(y+h-2))).convert('RGB')
            highlights[day] = sum(n for n, (r,g,b) in area.getcolors(area.width*area.height) if r > 220 and g > 220 and b < 80)
    return dict(statistics=statistics, weekdays=weekdays, rows=rows, weekday_boxes=week,
                title=title, yellow_pixels=highlights, passed=statistics and weekdays and all(n >= 10 for n in highlights.values()))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ('binary', 'app', 'ca', 'output'):
        p.add_argument(name, type=Path)
    p.add_argument('--backend', default='cairo', choices=('roman','cairo','thorvg'))
    args = p.parse_args()
    out = args.output
    out.mkdir(exist_ok=True, parents=True)
    cmd = [args.binary.resolve(), '--app', args.app.resolve(), '--ca', args.ca.resolve(), '--entry', URL,
           '--budget-mib', 'unlimited', '--deny-remote-local', '--backend', args.backend, '--viewport', '1366x768',
           '--trace-navigation', '--trace-boxes', SELECTORS]
    result = {'passed': False, 'url': URL, 'backend': args.backend}
    with TemporaryDirectory() as temp:
        work = Path(temp)
        events = work/'input'
        os.mkfifo(events)
        with events.open('r+b', buffering=0) as fifo, (out/'task.log').open('w') as log:
            proc = subprocess.Popen(cmd + ['--replay-checkpoints', work, '--timed-replay', events,
                                          '--run-ms', '18000'], stdout=log, stderr=subprocess.STDOUT)
            try:
                first = marker(1300)
                fifo.write(packet(1, 30, 30, 0) + first[:156])
                initial = checkpoint(proc, out/'task.log', 1)
                selects = [b for b in initial if b['tag'] == 'select' and b['hit']]
                submit = next(b for b in initial if b['tag'] == 'input' and b['hit'])
                if len(selects) != 4 or any('Jan Feb' not in b['text'] for b in selects[::2]):
                    raise ValueError('Four date selects must be visible in document order')
                result['entry'] = snapshot(work/'1.argb', selects[0], out/'entry.png', 1366)
                stream = bytearray(first[156:])
                ms = 1550
                for box, advances in zip(selects, (0, 0, 0, 10)):
                    x, y = box['point']
                    stream += packet(0, x, y, ms) + packet(2, x, y, ms + 65)
                    stream += key('Home', ms + 140)
                    ms += 240
                    for _ in range(advances):
                        stream += key('ArrowDown', ms)
                        ms += 90
                    stream += key('Enter', ms)
                    ms += 240
                # The checkpoint before the submit pointer-down is the actual chosen state.
                selected = 2 + len(stream)//156
                x, y = submit['point']
                stream += packet(0, x, y, ms) + packet(2, x, y, ms + 65)
                # Keep within FIFO capacity without a second writer or synthetic DOM inputs.
                fifo.write(stream)
                fifo.close()
                proc.wait(timeout=95)
                snapshot(work/f'{selected}.argb', selects[-1], out/'selected.png', 1366)
                final_count = selected + 2
                log_text = (out/'task.log').read_text(errors='replace')
                final = boxes(log_text.split(f'checkpoint-begin inputs={final_count}\n')[-1])
                heading = next(b for b in final if b['tag'] == 'b' and re.fullmatch(
                    r'Difference between Jan 1, (\d{4}) and Jan 11, \1:', b['text'].strip()))
                answer = next(b for b in final if b['tag'] == 'div' and '10 calendar days' in b['text'])
                result['result_heading'] = heading['text']
                result['answer'] = snapshot(work/f'{final_count}.argb', answer, out/'answer.png', 1366)
                result['tables'] = table_result(final, out/'answer.png')
                result['host_exit'] = proc.returncode
                result['script_errors'] = re.findall(r'^JS: (.+)$', log_text, re.M)
                orderly = re.search(r'^status=ok exceptions=0 .*closed_blocks=1 ', log_text, re.M)
                result['passed'] = bool(orderly and proc.returncode == 0
                                        and result['tables']['passed'] and result['answer']['ink'] > 15 and 0 <= answer['rect'][1] < 768)
            except (OSError, ValueError, StopIteration, RuntimeError, subprocess.TimeoutExpired) as exc:
                result['diagnostic'] = str(exc) or 'Expected control, dates or day count missing'
            finally:
                if proc.poll() is None:
                    proc.kill()
                    proc.wait()
    log_text = (out/'task.log').read_text(errors='replace')
    status = re.search(r'^status=(.*?) exceptions=(\d+)', log_text, re.M)
    result['host_status'] = status[1] if status else None
    result['exceptions'] = int(status[2]) if status else None
    (out/'result.json').write_text(json.dumps(result, indent=2) + '\n')
    print(json.dumps(result))
    return int(not result['passed'])


if __name__ == '__main__':
    raise SystemExit(main())
