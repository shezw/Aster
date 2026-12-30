# Aster | Run the upstream HTML srcset corpus in an actual document | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
from functools import partial
import hashlib
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
from threading import Thread

ROOT = Path(__file__).resolve().parents[2]
BLOBS = {'parse-a-srcset-attribute.html': 'ce1e4cebe5fac34441081915eddc9ab2514770ef',
         'common.js': 'd4d2c7534c7fadac56a59a09455180f57697a6d9'}
REPORT = """
const failures=[]; add_result_callback(t=>{if(t.status!==0)failures.push([t.name,t.message])});
add_completion_callback((tests,state)=>{
    globalThis.__wptResults={total:tests.length,harness:state.status,failures};
    console.log('SRCSET_WPT '+JSON.stringify(__wptResults));globalThis.__wptFinished=true;
});
"""

class Quiet(SimpleHTTPRequestHandler):
    def log_message(self, *_):
        pass


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--corpus',type=Path,required=True)
    parser.add_argument('--harness',type=Path,required=True)
    parser.add_argument('--binary',type=Path,required=True)
    parser.add_argument('--engine',choices=('roman','cairo','thorvg','webkit','chromium'),required=True)
    parser.add_argument('--app',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args()
    with TemporaryDirectory() as tmp:
        site=Path(tmp)
        for name,digest in BLOBS.items():
            data=(args.corpus/name).read_bytes()
            assert hashlib.sha1(b'blob '+str(len(data)).encode()+b'\0'+data).hexdigest()==digest, name
            (site/name).write_bytes(data)
        resources=site/'resources';resources.mkdir()
        shutil.copyfile(args.harness,resources/'testharness.js')
        (resources/'testharnessreport.js').write_text(REPORT)
        with ThreadingHTTPServer(('127.0.0.1',0),partial(Quiet,directory=tmp)) as http:
            thread=Thread(target=http.serve_forever);thread.start()
            try:
                url=f'http://127.0.0.1:{http.server_port}/parse-a-srcset-attribute.html'
                if args.engine in ('webkit','chromium'):
                    cmd=[args.binary,url]
                    if args.engine=='chromium':cmd=['node',ROOT/'tools/chromium_reference.mjs',*cmd]
                else:
                    cmd=[args.binary,'--app',args.app,'--entry',url,'--meditation','--backend',args.engine,
                         '--budget-mib','unlimited','--cache-dir','','--run-ms','1800']
                proc=subprocess.run(cmd,capture_output=True,text=True,timeout=45,check=True)
                if args.engine in ('webkit','chromium'):
                    result=json.loads(proc.stdout)['results']
                else:
                    line=next((s for s in (proc.stdout+proc.stderr).splitlines() if 'SRCSET_WPT {' in s),None)
                    if line is None:raise RuntimeError((proc.stdout+proc.stderr)[-2500:])
                    result=json.loads(line.split('SRCSET_WPT ',1)[1])
            finally:
                http.shutdown();thread.join()
        args.output.write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n')
        print(args.engine,result['total'],len(result['failures']),result['harness'])
        if result['total']!=236 or result['failures'] or result['harness']!=0:raise SystemExit(1)


if __name__=='__main__':
    main()
