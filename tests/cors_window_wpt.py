# Aster | Run pinned Window Fetch tests against their original WPT HTTP handlers | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
from concurrent.futures import ThreadPoolExecutor
from contextlib import ExitStack
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

from window_wpt import REPORTER
from wptserve.handlers import FunctionHandler
from wptserve.server import WebTestHttpd
from wptserve.stash import StashServer


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('cache',type=Path)
    parser.add_argument('engine',choices=('aster','blink','webkit'))
    parser.add_argument('binary',type=Path)
    parser.add_argument('output',type=Path)
    parser.add_argument('--fonts',type=Path,help='Aster font fixture directory; defaults to text-fixtures/app next to the executable')
    parser.add_argument('--jobs',type=int,default=3)
    args=parser.parse_args()
    root=Path(__file__).resolve().parents[1]
    manifest=json.loads((root/'tests/cors-preflight-corpus.json').read_text())
    with tempfile.TemporaryDirectory() as tmp, ExitStack() as stack:
        app=Path(tmp)
        (app/'index.html').write_text('<!doctype html>')
        if args.engine=='aster':
            fonts=args.fonts or args.binary.resolve().parent/'text-fixtures/app'
            shutil.copyfile(fonts/'NotoSans-Regular.ttf',app/'NotoSans-Regular.ttf')
        for item in manifest['files']+manifest['resources']:
            source=(args.cache/item['path']).read_bytes()
            if hashlib.sha1(b'blob '+str(len(source)).encode()+b'\0'+source).hexdigest()!=item['git_blob_sha']:
                raise ValueError('WPT blob mismatch for '+item['path'])
            dest=app/item['path'];dest.parent.mkdir(exist_ok=True,parents=True);dest.write_bytes(source)
            if item in manifest['files']:
                scripts=['/resources/testharness.js','/resources/testharnessreport.js',
                    *re.findall(r'^// META: script=(.+)$',source.decode(),re.M),dest.name]
                dest.with_suffix('.html').write_text('<!doctype html><meta charset=utf-8>'+
                    ''.join(f'<script src="{s}"></script>' for s in scripts))
        (app/'resources/testharnessreport.js').write_text(REPORTER.replace('8500','22000'))
        stack.enter_context(StashServer())
        servers=[WebTestHttpd(host='127.0.0.1',port=0,doc_root=tmp) for _ in range(2)]
        private=Path(stack.enter_context(tempfile.TemporaryDirectory()))
        cert=private/'ca.pem';key=private/'ca.key'
        # Trust the ephemeral loopback certificate only in the Aster test instance.
        subprocess.run(['openssl','req','-x509','-newkey','rsa:2048','-nodes','-sha256','-days','1',
            '-subj','/CN=localhost','-addext','subjectAltName=DNS:localhost,IP:127.0.0.1',
            '-keyout',key,'-out',cert],check=True,stdout=subprocess.DEVNULL,stderr=subprocess.PIPE)
        secure=WebTestHttpd(host='127.0.0.1',port=0,doc_root=tmp,use_ssl=True,
                            key_file=str(key),certificate=str(cert))
        # WPT's localhost configuration uses two ports, and 127.0.0.1 as
        # the cross-origin hostname. Expand the .sub.js host template once.
        template=(app/'common/get-host-info.sub.js').read_text()
        template=template.replace('{{host}}','localhost').replace('{{ports[http][0]}}',str(servers[0].port))
        template=template.replace('{{ports[http][1]}}',str(servers[1].port))
        template=re.sub(r'\{\{ports\[[^}]+\}\}',str(secure.port),template)
        template=re.sub(r'\{\{(?:hosts|domains)\[[^}]+\}\}','127.0.0.1',template)
        def host_info(request,response):
            return [(b'Content-Type',b'text/javascript')],template.encode()
        for server in [*servers,secure]:
            server.router.register('GET','/common/get-host-info.sub.js',FunctionHandler(host_info))
            server.start();stack.callback(server.stop)
        def run(item):
            path=Path(item['path']).with_suffix('.html')
            url=f'http://localhost:{servers[0].port}/'+path.as_posix()
            if args.engine=='aster':
                cmd=[args.binary,'--app',tmp,'--entry',url,'--run-ms','22500','--stack-limit','4194304','--ca',cert]
            elif args.engine=='blink':
                cmd=['node',root/'tools/chromium_reference.mjs',args.binary,url]
            else:
                cmd=[args.binary,url,'--window']
            row=dict(path=item['path'])
            try:
                proc=subprocess.run(cmd,capture_output=True,text=True,timeout=40)
                row['exit']=proc.returncode
                if args.engine=='aster':
                    records=[json.loads(s) for s in proc.stdout.splitlines()]
                    row['runtime_status']=next((r['status'] for r in records if r['kind']=='result'),None)
                    row['exceptions']=[r['message'] for r in records if r['kind']=='exception']
                    reports=[r['message'].split('=',1)[1] for r in records if r['kind']=='console' and r['message'].startswith('ASTER_WINDOW_WPT=')]
                    result=json.loads(reports[-1])
                else:
                    result=json.loads(proc.stdout)['results']
                row.update(result)
            except (ValueError,KeyError,IndexError,subprocess.TimeoutExpired) as error:
                row['status']='no-report';row['detail']=str(error)
            return row
        with ThreadPoolExecutor(max_workers=args.jobs) as pool:
            rows=list(pool.map(run,manifest['files']))
    args.output.parent.mkdir(parents=True,exist_ok=True)
    tests=[t for r in rows for t in r.get('tests',[])]
    passed=sum(t['status']==0 for t in tests)
    expected=sum(item.get('expected_tests',0) for item in manifest['files'])
    complete=all(r['status']==0 and len(r.get('tests',[]))==item.get('expected_tests') and r['exit']==0
                 for r,item in zip(rows,manifest['files']))
    args.output.write_text(json.dumps(dict(commit=manifest['commit'],engine=args.engine,files=rows),indent=2)+'\n')
    print(f'{args.engine}: {passed} passed, {len(tests)} returned, {expected} expected')
    return int(not complete or passed!=expected)


if __name__=='__main__':
    raise SystemExit(main())
