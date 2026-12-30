# Aster | Constructed stylesheet WPT scripts and pixel references | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run the pinned constructable/adopted stylesheet testharness and reftest pages."""
import argparse
from functools import partial
from http.server import ThreadingHTTPServer
import json
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory
from threading import Thread

from PIL import Image, ImageChops
from screen_markup_wpt import ScreenMarkupHandler


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('binary','fonts','corpus'):p.add_argument(key,type=Path)
    p.add_argument('--backend',choices=('roman','cairo','thorvg'),default='cairo')
    args=p.parse_args()
    manifest=json.loads((Path(__file__).resolve().parents[1]/'constructed-sheets-corpus.json').read_text())
    rows={}
    with TemporaryDirectory() as tmp, ThreadingHTTPServer(('127.0.0.1',0),partial(ScreenMarkupHandler,directory=str(args.corpus))) as server:
        thread=Thread(target=server.serve_forever,daemon=True);thread.start()
        def render(path,frame=None):
            cmd=[args.binary,'--app',args.fonts,'--entry',f'http://127.0.0.1:{server.server_port}/'+path,'--headless',
                 '--viewport','360x260','--budget-mib','unlimited','--backend',args.backend,'--run-ms','1400']
            if frame is not None:cmd+=['--dump',frame]
            result=subprocess.run(cmd,capture_output=True,text=True,errors='replace',timeout=45)
            log=result.stdout+result.stderr
            return result.returncode==0 and 'status=ok exceptions=0' in log,log
        try:
            for case in manifest['files']:
                path=case['path']
                if 'expected_tests' in case:
                    clean,log=render(path)
                    end=re.search(r'^ALIGN_WPT (.+)$',log,re.M)
                    suite=json.loads(end[1]) if end else {}
                    tests=suite.get('tests',[]);failures=[t for t in tests if t[1]]
                    passed=clean and suite.get('status')==0 and not failures and len(tests)==case['expected_tests']
                    rows[path]=dict(expected=case['expected_tests'],ran=len(tests),passes=len(tests)-len(failures),
                        failures=failures,harness=suite.get('status'),errors=re.findall(r'^JS: (.*)$',log,re.M),passed=passed)
                else:
                    a=Path(tmp)/'actual.argb';b=Path(tmp)/'expected.argb'
                    ok,log=render(path,a);ref_ok,_=render(case['reference'],b)
                    actual,ref=[Image.frombytes('RGBA',(360,260),f.read_bytes(),'raw','BGRA').convert('RGB') for f in (a,b)]
                    difference=ImageChops.difference(actual,ref)
                    unequal=sum(count for count,color in difference.getcolors(360*260) if color!=(0,0,0))
                    ink=sum(count for count,color in ref.getcolors(360*260) if color!=(255,255,255))
                    rows[path]=dict(reference=case['reference'],differentPixels=unequal,referenceInk=ink,
                        errors=re.findall(r'^JS: (.*)$',log,re.M),passed=ok and ref_ok and ink>0 and unequal==0)
        finally:
            server.shutdown();thread.join()
    print(json.dumps(rows,indent=2))
    return int(any(not row['passed'] for row in rows.values()))


if __name__=='__main__':
    raise SystemExit(main())
