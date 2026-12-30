# Aster | web.dev public reading task | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Verify two real clicks from the web.dev blog to Chrome 155 Release Notes."""
import argparse
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

from govuk_task import packet


ARTICLE = 'New to the web platform in October'
DESTINATION = 'https://chromestatus.com/release-notes/155'
CARD = '.devsite-card-content a[href*="/blog/web-platform-10-2026"]'
LINK = f'.devsite-article-body a[href="{DESTINATION}"]'


def has_box(log, tag, text):
    return any(line.startswith(f'window-box tag={tag} ') and
               text in line.partition(' text=')[2] for line in log.splitlines())


def run(args):
    args.output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp)
        replay = work/'events.ainp'
        data = packet(1, 0, 0, 0)
        for start in (23000, 56000):
            data += packet(0, 0, 0, start) + packet(2, 0, 0, start+100)
        replay.write_bytes(data)
        # A target is resolved to a visible hit point by the host on pointer down.
        # Its checkpoint contains layout and pixels from before the click.
        log_path = args.output/'run.log'
        with log_path.open('w') as log:
            cmd = [args.binary, '--meditation', '--app', args.app, '--entry', 'https://web.dev/blog',
                   '--backend', args.backend, '--viewport', '1366x768', '--budget-mib', 'unlimited',
                   '--ca', args.ca, '--cache-dir', args.cache_dir or work/'cache',
                   '--deny-remote-local', '--trace-navigation', '--timed-replay', replay,
                   '--trace-boxes', f'h1,.devsite-article-body p,{CARD},{LINK}',
                   '--replay-checkpoints', work, '--replay-click-targets', CARD, LINK,
                   '--run-ms', '82000', '--dump', work/'final.argb']
            if args.connect_proxy:
                cmd.extend(['--connect-proxy',args.connect_proxy])
            try:
                exit_code = subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT, timeout=130).returncode
            except subprocess.TimeoutExpired:
                exit_code = 'timeout'
        trace = log_path.read_text(errors='replace')
        checkpoints = re.findall(r'^checkpoint-begin inputs=\d+\n(.*?)^checkpoint-end inputs=\d+$', trace, re.M|re.S)
        before_article, before_link = (checkpoints+['',''])[:2]
        final = trace.rsplit('checkpoint-end inputs=',1)[-1]
        stages = {
            'list': has_box(before_article, 'a', ARTICLE),
            'article': has_box(before_link, 'h1', ARTICLE) and has_box(before_link, 'p', 'Discover some'),
            'body_link': has_box(before_link, 'a', 'Chrome 155') and trace.count('replay-click input=') == 2,
            'destination': ('document-url '+DESTINATION in final and has_box(final,'h1','Chrome 155 Release Notes')),
        }
        result = {'backend': args.backend, 'exit': exit_code, 'stages': stages,
                  'complete': exit_code == 0 and all(stages.values())}
        for source, target in [('1.argb','list.argb'), ('3.argb','article.argb'), ('final.argb','final.argb')]:
            if (work/source).is_file():
                shutil.copyfile(work/source,args.output/target)
        (args.output/'result.json').write_text(json.dumps(result,indent=2)+'\n')
        print(json.dumps(result))
        return 0 if result['complete'] else 1


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('binary','app','ca','output'):
        parser.add_argument(name,type=Path)
    parser.add_argument('--backend',choices=('roman','cairo','thorvg'),default='cairo')
    parser.add_argument('--cache-dir',type=Path)
    parser.add_argument('--connect-proxy',help='HTTP CONNECT endpoint for this run')
    raise SystemExit(run(parser.parse_args()))
