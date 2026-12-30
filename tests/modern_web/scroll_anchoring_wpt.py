# Aster | CSS scroll anchoring WPT in Meditation | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run css/css-scroll-anchoring at 049a18c650baf0c98541fa043188514f7452c08b."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from functools import partial
from hashlib import sha256
from http.server import ThreadingHTTPServer
import json
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory
import threading
from urllib.parse import urljoin

from screen_markup_wpt import ScreenMarkupHandler


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('binary', 'app', 'corpus', 'output'):
        parser.add_argument(name, type=Path)
    parser.add_argument('--backend', choices=['roman','cairo','thorvg'], default='cairo')
    parser.add_argument('--jobs', type=int, default=2)
    parser.add_argument('--suite',choices=('anchoring','into-view','visual-viewport'),default='anchoring')
    args = parser.parse_args()
    into_view=args.suite=='into-view'
    directories={'anchoring':'css/css-scroll-anchoring','into-view':'css/cssom-view','visual-viewport':'visual-viewport'}
    suite=args.corpus/directories[args.suite]
    pages = {}
    files=suite.glob('*.html') if into_view else suite.rglob('*.html')
    for page in sorted(files):
        if into_view and 'scrollintoview' not in page.stem.lower() and 'scroll-promise' not in page.stem:
            continue
        if args.suite=='visual-viewport' and (page.stem.endswith('-manual') or page.stem.startswith('helper-')):
            continue
        source = page.read_text()
        if '/resources/testharness.js' in source:
            pages[page] = ('assertions', None)
        else:
            match = re.search(r"""<link\s+rel=["\']match["\']\s+href=["\']([^"\']+)""", source, re.I)
            if match:
                pages[page] = ('pixels', match[1])
            elif 'crash' in page.stem and 'support' not in page.parts:
                pages[page] = ('crash', None)
    if len(pages) < {'anchoring':75,'into-view':35,'visual-viewport':20}[args.suite]:
        raise ValueError('Incomplete '+args.suite+' corpus')
    with ThreadingHTTPServer(('127.0.0.1', 0), partial(ScreenMarkupHandler, directory=str(args.corpus))) as server:
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        def run(page):
            kind, reference = pages[page]
            url = f'http://127.0.0.1:{server.server_port}/{page.relative_to(args.corpus)}'
            def view(entry, dump=None):
                cmd = [args.binary,'--app',args.app,'--entry',entry,'--meditation','--cache-dir','',
                       '--backend',args.backend,'--viewport','800x600','--budget-mib','unlimited','--run-ms',('1600' if args.suite=='anchoring' else '4500')]
                if dump is not None:
                    cmd += ['--dump',dump]
                result = subprocess.run(cmd,capture_output=True,text=True,timeout=24)
                return result.returncode, result.stdout + result.stderr
            try:
                if kind == 'pixels':
                    with TemporaryDirectory() as tmp:
                        frames = []
                        for entry in (url, urljoin(url,reference)):
                            path = Path(tmp)/'screen.argb'
                            code, log = view(entry,path)
                            if code or 'status=ok exceptions=0' not in log:
                                return {'kind':kind,'passed':False,'error':log[-450:]}
                            frames.append(path.read_bytes())
                        frame, ref = frames
                        mismatches = sum(frame[i:i+4]!=ref[i:i+4] for i in range(0,len(ref),4))
                        valid=len(frame)==len(ref)==800*600*4
                        row={'kind':kind,'different_pixels':mismatches,'sha256':[sha256(x).hexdigest() for x in frames]}
                        if reference.endswith('ref-filled-green-100px-square.xht'):
                            green=bytes.fromhex('008000ff')
                            row['reference_green_pixels']=sum(ref[i:i+4]==green for i in range(0,len(ref),4))
                            valid=valid and row['reference_green_pixels']==10000
                        return {**row,'passed':valid and mismatches==0}
                code, log = view(url)
                clean = code==0 and 'status=ok exceptions=0' in log
                if kind == 'crash':
                    return {'kind':kind,'passed':clean}
                match = re.search(r'^ALIGN_WPT (.+)$',log,re.M)
                if not match:
                    return {'kind':kind,'passed':False,'error':log[-450:]}
                data = json.loads(match[1])
                return {'kind':kind,**data,'passed':clean and data['status']==0 and bool(data['tests']) and all(t[1]==0 for t in data['tests'])}
            except (OSError,ValueError,subprocess.TimeoutExpired) as error:
                return {'kind':kind,'passed':False,'error':str(error)}
        try:
            with ThreadPoolExecutor(max_workers=args.jobs) as pool:
                result = {str(p.relative_to(suite)):r for p,r in zip(pages, pool.map(run,pages))}
        finally:
            server.shutdown()
            thread.join()
    args.output.write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n')
    print(f"{sum(v['passed'] for v in result.values())}/{len(result)} pages")
    return int(not all(v['passed'] for v in result.values()))


if __name__ == '__main__':
    raise SystemExit(main())
