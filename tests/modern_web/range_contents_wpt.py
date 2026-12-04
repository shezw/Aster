# Aster | Run complete upstream Range contents pages | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
from concurrent.futures import ThreadPoolExecutor
from functools import partial
import hashlib
from http.server import ThreadingHTTPServer
import json
from pathlib import Path
import subprocess
from threading import Thread
from tempfile import TemporaryDirectory

from line_alignment_wpt import WptHandler


class RangeHandler(WptHandler):
    report_setup = b"""
setup({output:false});
add_completion_callback((tests,status)=>{
  const results={status:status.status,total:tests.length,passed:tests.filter(t=>t.status===0).length,
    failed:tests.filter(t=>t.status!==0).map(t=>[t.name,t.status,t.message])};
  console.log('RANGE-WPT '+JSON.stringify(results));
  globalThis.__wptResults=results;globalThis.__wptFinished=true;
});
"""


def main():
    cli=argparse.ArgumentParser(description='Run original WPT pages and retain harness failures')
    cli.add_argument('engine',choices=('aster','webkit','blink'))
    cli.add_argument('binary',type=Path)
    cli.add_argument('corpus',type=Path)
    cli.add_argument('output',type=Path)
    args=cli.parse_args()
    root=Path(__file__).resolve().parents[2]
    manifest=json.loads((root/'tests/range-contents-corpus.json').read_text())
    for spec in manifest['files']+manifest['resources']:
        raw=(args.corpus/spec['path']).read_bytes()
        assert hashlib.sha1(b'blob '+str(len(raw)).encode()+b'\0'+raw).hexdigest()==spec['git_blob_sha']
    with TemporaryDirectory() as app, ThreadingHTTPServer(('127.0.0.1',0),partial(RangeHandler,directory=str(args.corpus))) as server:
        (Path(app)/'index.html').write_text('<!doctype html>')
        th=Thread(target=server.serve_forever,daemon=True);th.start()
        def run(spec):
            url=f'http://127.0.0.1:{server.server_port}/'+spec['path']
            binary=str(args.binary.resolve())
            if args.engine=='aster':
                cmd=[binary,'--app',app,'--entry',url,'--run-ms','3500','--memory-limit','unlimited',
                     '--execution-limit-ms','20000','--stack-limit','4194304']
            elif args.engine=='blink':
                cmd=['node',str(root/'tools/chromium_reference.mjs'),binary,url]
            else:
                cmd=[binary,url]
            try:
                result=subprocess.run(cmd,capture_output=True,text=True,timeout=60)
                if args.engine=='aster':
                    records=[json.loads(line) for line in result.stdout.splitlines()]
                    errors=[r['message'] for r in records if r['kind']=='exception']
                    found=next((json.loads(r['message'][10:]) for r in records
                                if r.get('message','').startswith('RANGE-WPT ')),{})
                    found['host']=next((r['status'] for r in records if r['kind']=='result'),None)
                else:
                    errors=[];found=json.loads(result.stdout)['results'] if result.returncode==0 else {}
                return spec['path'],dict(exit=result.returncode,errors=errors,stderr=result.stderr[-600:],**found)
            except (subprocess.TimeoutExpired,ValueError) as e:
                return spec['path'],dict(error=str(e))
        try:
            with ThreadPoolExecutor(max_workers=2) as pool:
                rows=dict(pool.map(run,manifest['files']))
        finally:
            server.shutdown();th.join()
    args.output.write_text(json.dumps(rows,indent=2)+'\n')
    print({name:(r.get('passed'),r.get('total')) for name,r in rows.items()})
    return int(any(r.get('exit')!=0 or r.get('status')!=0 or not r.get('total') or r.get('failed') or r.get('errors')
                   for r in rows.values()))


if __name__=='__main__':
    raise SystemExit(main())
