# Aster | Wikipedia article navigation in Meditation | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Follow the visible contents and main-article links, saving the three presented states."""
import argparse
import json
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory
from urllib.parse import urlsplit

from blog_task import boxes, marker
from govuk_task import packet
from repository_task import save_frame


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    for name in ('binary', 'app', 'ca', 'output'):
        cli.add_argument(name, type=Path)
    cli.add_argument('--entry', default='https://en.wikipedia.org/wiki/World_Wide_Web')
    cli.add_argument('--backend', choices=('roman','cairo','thorvg'), default='cairo')
    cli.add_argument('--cache-dir')
    args = cli.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    toc = '#toc-History>a'
    main_link = '.hatnote a[title="History of the World Wide Web"]'
    traced = f'h1,#History,{toc},{main_link},#mw-content-text section>p:nth-of-type(-n+4)'
    with TemporaryDirectory() as tmp:
        work = Path(tmp)
        replay = work/'events'
        replay.write_bytes(packet(1, 25, 25, 0) + packet(0, 0, 0, 4300) + packet(2, 0, 0, 4420) +
                           packet(0, 0, 0, 9900) + packet(2, 0, 0, 10020) + marker(18300))
        command = [args.binary, '--meditation', '--app', args.app, '--ca', args.ca, '--entry', args.entry,
                   '--viewport', '1366x768', '--backend', args.backend, '--budget-mib', 'unlimited',
                   '--trace-navigation', '--trace-fragment', 'History', '--trace-boxes', traced,
                   '--timed-replay', replay, '--replay-click-targets', toc, main_link,
                   '--replay-checkpoints', work, '--run-ms', '19500']
        if args.cache_dir is not None:
            command.extend(('--cache-dir', args.cache_dir))
        proc = subprocess.run(command, capture_output=True, text=True, errors='replace', timeout=150)
        trace = proc.stderr + proc.stdout
        (args.output/'task.log').write_text(trace)
        states = {}
        for count, name in ((1, 'entry'), (3, 'section'), (5, 'article')):
            start = f'checkpoint-begin inputs={count}\n'
            end = f'checkpoint-end inputs={count}\n'
            segment = trace.partition(start)[2]
            if end not in segment:
                continue
            segment = segment.partition(end)[0]
            save_frame(work, count, args.output/(name+'.png'))
            visible = [b for b in boxes(segment) if b['point'][0] >= 0]
            def has(tag, text):
                return any(b['tag'] == tag and text in ' '.join(b['text'].split()) for b in visible)
            if name == 'entry':
                passed = has('h1', 'World Wide Web') and has('p', 'The World Wide Web') and has('a', 'History')
            elif name == 'section':
                passed = ('fragment=match' in segment and has('h2', 'History') and
                          has('a', 'History of the World Wide Web') and has('p', 'The Web was invented'))
            else:
                passed = has('h1', 'History of the World Wide Web') and has('p', 'global information medium')
            states[name] = {'passed': passed, 'visible': visible}
    documents = re.findall(r'^document-url (.+)$', trace, re.M)
    status = re.search(r'^status=(.*?) exceptions=(\d+) backend=', trace, re.M)
    path = urlsplit(documents[-1]).path if documents else None
    interaction = (trace.count('replay-click input=') == 2 and path == '/wiki/History_of_the_World_Wide_Web'
                   and len(states) == 3 and all(s['passed'] for s in states.values()))
    exceptions = int(status[2]) if status else None
    passed = bool(interaction and status and status[1] == 'ok' and exceptions == 0 and proc.returncode == 0)
    outcome = {'passed': passed, 'interaction': interaction, 'exceptions': exceptions, 'states': states}
    (args.output/'states.json').write_text(json.dumps(outcome, indent=2)+'\n')
    print(args.backend, 'interaction', interaction, 'script exceptions', exceptions, 'passed' if passed else 'incomplete')
    return int(not passed)


if __name__ == '__main__':
    raise SystemExit(main())
