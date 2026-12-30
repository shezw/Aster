# Aster | CSSOM Screen and adjacent markup parsing WPT | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run the original WPT documents against a local origin, including known gaps."""
import argparse
import functools
from http.server import ThreadingHTTPServer
import json
from pathlib import Path
import re
import subprocess
import threading

from line_alignment_wpt import WptHandler


class ScreenMarkupHandler(WptHandler):
    # Keep testharness's optional HTML result table out of pages testing DOM mutation.
    report_setup = b'\nsetup({output:false});\n'


# None denotes an upstream crash test without testharness assertions.
PAGES = {
    'css/cssom-view/cssom-view-window-screen-interface.html': 6,
    'css/cssom-view/Screen-pixelDepth-Screen-colorDepth001.html': 2,
    'css/cssom-view/screen-detached-frame.html': 1,
    'domparsing/insert_adjacent_html.html': 31,
    'domparsing/insert-adjacent.html': 4,
    'domparsing/insert-adjacent-parent-errors.html': 7,
    'domparsing/insert_adjacent_html-xhtml.xhtml': 30,
    'domparsing/insert_adjacent_html-001-crash.html': None,
}


def main(pages=PAGES, description=__doc__, handler_class=ScreenMarkupHandler, durations=None, expected_errors=None, host="127.0.0.1"):
    parser=argparse.ArgumentParser(description=description)
    for name in ('binary','app','corpus'):
        parser.add_argument(name,type=Path)
    parser.add_argument('--backend',choices=('roman','cairo','thorvg'),default='cairo')
    args=parser.parse_args()
    handler=functools.partial(handler_class,directory=str(args.corpus))
    results={}
    with ThreadingHTTPServer(('127.0.0.1',0),handler) as server:
        thread=threading.Thread(target=server.serve_forever,daemon=True)
        thread.start()
        try:
            for page,count in pages.items():
                cmd=[args.binary,'--app',args.app,'--entry',f'http://{host}:{server.server_port}/{page}',
                     '--meditation','--viewport','800x480','--backend',args.backend,'--budget-mib','unlimited','--run-ms',str((durations or {}).get(page,850))]
                run=subprocess.run(cmd,capture_output=True,text=True,errors='replace',timeout=30)
                log=run.stdout+run.stderr
                match=re.search(r'^ALIGN_WPT (.+)$',log,re.M)
                suite=json.loads(match[1]) if match else {}
                cases=suite.get('tests',[]) if match else [json.loads(row) for row in re.findall(r'^WPT_PARTIAL (.+)$',log,re.M)]
                clean=run.returncode==0 and 'status=ok exceptions=0' in log
                expected_messages=(expected_errors or {}).get(page)
                expected_error_exit=bool(expected_messages and run.returncode==1 and
                    f'status=ok exceptions={len(expected_messages)} ' in log and
                    re.findall(r'^JS: (.*)$',log,re.M)==expected_messages)
                failures=[case for case in cases if case[1]]
                passed=(expected_error_exit if expected_messages else clean) and (count is None or (suite.get('status')==0 and len(cases)==count and not failures))
                results[page]=dict(passed=passed,expected=count,ran=len(cases),failures=failures)
                if expected_error_exit:results[page]["expectedResourceErrors"]=len(expected_messages)
                if not clean:results[page].update(hostExit=run.returncode,hostClean=False)
                if not clean or (not match and count is not None):results[page]['diagnostic']=log[-800:]
        finally:
            server.shutdown()
            thread.join()
    print(json.dumps(results,ensure_ascii=False,indent=2))
    return int(any(not row['passed'] for row in results.values()))


if __name__=='__main__':
    raise SystemExit(main())
