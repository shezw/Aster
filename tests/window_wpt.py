# Aster | Official Window WPT harness and rendering tests | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Serve pinned, unmodified test pages and testharness.js to a Window implementation."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from functools import partial
import hashlib
from html import escape
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import threading
import time

ROOT=Path(__file__).resolve().parents[1]
REPORTER="""
setup({output:false});
if (window === window.top) {
    const results = [], registered = new Set();
    let watchdog;
    add_test_state_callback(t => registered.add(t.name));
    add_result_callback(t => results.push({name:t.name, status:t.status, message:t.message}));
    function finish(status, message) {
        if (window.__wptFinished) return;
        clearTimeout(watchdog);
        const pending = [...registered].filter(n => !results.some(t => t.name === n));
        const report = {status,message,pending,tests:results};
        window.__wptResults = report;
        window.__wptFinished = true;
        console.log('ASTER_WINDOW_WPT='+JSON.stringify(report));
    }
    add_completion_callback((tests, harness) => finish(harness.status, harness.message));
    watchdog=setTimeout(() => finish('incomplete','Harness did not finish within the observation interval'), 8500);
}
"""

class Handler(SimpleHTTPRequestHandler):
    def end_headers(self):
        if self.path=='/import-maps/acquiring/modulepreload-link-header.html':
            source=Path(self.directory)/(self.path.lstrip('/')+'.headers')
            if source.is_file():
                name,value=source.read_text().strip().split(':',1)
                self.send_header(name,value.strip())
        super().end_headers()

    def do_GET(self):
        # wptserve's pipe=sub is used by the pinned module fixture. Limit this
        # handler to its known JS resource and the identifier values it uses.
        from urllib.parse import parse_qs, urlsplit
        parts = urlsplit(self.path)
        query = parse_qs(parts.query)
        if parts.path == '/html/semantics/embedded-content/media-elements/loading-the-media-resource/resources/delayed-broken-video.py':
            # Same delay, MIME and body as the pinned wptserve resource.
            time.sleep(.1)
            self.send_response(200)
            self.send_header('Content-Type','text/plain')
            self.send_header('Content-Length','4')
            self.end_headers()
            try:self.wfile.write(b'FAIL')
            except (ConnectionResetError,BrokenPipeError):pass
            return
        if parts.path == '/domparsing/resources/slow.sub.js' and query.get('pipe')==['trickle(d0.3)']:
            identifier=query.get('id',[''])[0]
            tag=query.get('tag',[''])[0]
            if not identifier.isascii() or not identifier.isdigit() or (tag and not (tag.isascii() and tag.isalnum())):
                self.send_error(400)
                return
            resource=Path(self.directory)/parts.path.lstrip('/')
            body=resource.read_bytes().replace(b'{{GET[id]}}',identifier.encode()).replace(b'{{GET[tag]}}',tag.encode())
            self.send_response(200)
            self.send_header('Content-Type','text/javascript')
            self.send_header('Content-Length',str(len(body)))
            self.end_headers()
            time.sleep(.3)
            try:self.wfile.write(body)
            except (BrokenPipeError,ConnectionResetError):pass
            return
        if parts.path == '/import-maps/resources/empty.js' and query.get('pipe')==['trickle(d1)']:
            time.sleep(1)
        if parts.path == '/import-maps/resources/log.js' and query.get('pipe') == ['sub']:
            name = query.get('name', [''])[0]
            if not name.isascii() or not name.isalnum():
                self.send_error(400)
                return
            resource = Path(self.directory) / parts.path.lstrip('/')
            data = resource.read_bytes().replace(b'{{GET[name]}}', name.encode('ascii'))
            self.send_response(200)
            self.send_header('Content-Type', 'text/javascript')
            self.send_header('Content-Length', str(len(data)))
            self.end_headers()
            self.wfile.write(data)
            return
        super().do_GET()
    def log_message(self,*args): pass


def window_script(item):
    path=item['path']
    return path.endswith('.window.js') or (path.endswith('.any.js') and item.get('global')=='window')


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('manifest','cache','binary','output'):
        parser.add_argument(name,type=Path)
    parser.add_argument('--engine',choices=['aster','blink','webkit'],default='aster')
    parser.add_argument('--fonts',type=Path)
    parser.add_argument('--jobs',type=int,default=2)
    parser.add_argument('--compare-known-failures',type=Path)
    args=parser.parse_args()
    manifest=json.loads(args.manifest.read_text())
    with tempfile.TemporaryDirectory(prefix='aster-window-wpt-') as tmp:
        app=Path(tmp)
        for item in [*manifest['files'],*manifest['resources']]:
            data=(args.cache/Path(item['path']).name).read_bytes()
            if hashlib.sha1(b'blob '+str(len(data)).encode()+b'\0'+data).hexdigest()!=item['git_blob_sha']:
                raise ValueError('WPT blob mismatch for '+item['path'])
            target=app/item['path'];target.parent.mkdir(parents=True,exist_ok=True);target.write_bytes(data)
            if item in manifest['files'] and window_script(item):
                dependencies=''
                if item.get('meta_scripts'):
                    pinned={r['path'] for r in manifest['resources']}
                    for line in data.decode().splitlines():
                        if not line.startswith('// META: script='):continue
                        script=line.split('=',1)[1].strip()
                        resource=script[1:] if script.startswith('/') else str(Path(item['path']).parent/script)
                        if resource not in pinned:raise ValueError('Unpinned WPT script: '+resource)
                        dependencies+=f'<script src="/{escape(resource,quote=True)}"></script>'
                target.with_suffix('.html').write_text(
                    '<!doctype html><meta charset="utf-8"><script src="/resources/testharness.js"></script>'
                    '<script src="/resources/testharnessreport.js"></script>'
                    f'{dependencies}<body><script src="{target.name}"></script>')
        (app/'resources/testharnessreport.js').write_text(REPORTER)
        (app/'index.html').write_text('<!doctype html>')
        if args.fonts: shutil.copyfile(args.fonts/'NotoSans-Regular.ttf',app/'NotoSans-Regular.ttf')
        with ThreadingHTTPServer(('127.0.0.1',0),partial(Handler,directory=tmp)) as server:
            thread=threading.Thread(target=server.serve_forever,daemon=True);thread.start()
            def run(case):
                item,variant=case
                entry=Path(item['path'])
                if window_script(item):entry=entry.with_suffix('.html')
                url=f'http://127.0.0.1:{server.server_port}/'+entry.as_posix()+variant
                binary=str(args.binary.resolve())
                if args.engine=='aster':
                    cmd=[binary,'--app',tmp,'--entry',url,'--run-ms','9000','--stack-limit','4194304']
                    if 'execution_limit_ms' in item:
                        cmd+=['--execution-limit-ms',str(item['execution_limit_ms'])]
                elif args.engine=='webkit': cmd=[binary,url,'--window','--background']
                else: cmd=['node',str(ROOT/'tools/chromium_reference.mjs'),binary,url]
                result={'file':item['path']+variant,'expected_tests':item['expected_tests']}
                try:
                    proc=subprocess.run(cmd,capture_output=True,text=True,timeout=35)
                    result['exit']=proc.returncode
                    if args.engine=='webkit' and proc.returncode==0 and 'presentation=background visible=0' not in proc.stderr:
                        raise ValueError('expected an offscreen WebKit reference')
                    if args.engine=='aster':
                        records=[json.loads(line) for line in proc.stdout.split('\n') if line]
                        result['runtime_status']=next((r['status'] for r in records if r['kind']=='result'),None)
                        result['exceptions']=[r['message'] for r in records if r['kind']=='exception']
                        allowed=item.get('expected_exception_messages',[])
                        result['unexpected_exceptions']=[m for m in result['exceptions'] if m not in allowed]
                        result['host_ok']=(result['runtime_status']=='ok' and not result['unexpected_exceptions']
                                           and proc.returncode==(1 if result['exceptions'] else 0))
                        messages=[r['message'] for r in records if r['kind']=='console' and r['message'].startswith('ASTER_WINDOW_WPT=')]
                        report=json.loads(messages[-1].split('=',1)[1]) if messages else None
                    else:
                        result['host_ok']=proc.returncode==0
                        report=json.loads(proc.stdout)['results'] if proc.stdout.strip() else None
                    if report: result.update(report)
                    else: result.update(status='no-report',detail=proc.stderr[-600:])
                except (ValueError,KeyError,subprocess.TimeoutExpired) as err:
                    result.update(status='runner-error',detail=str(err)[:400])
                return result
            try:
                with ThreadPoolExecutor(args.jobs) as pool: files=list(pool.map(run,((item,variant) for item in manifest['files'] for variant in item.get('variants',['']))))
            finally: server.shutdown();thread.join()
    report={'commit':manifest['commit'],'engine':args.engine,'files':files}
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n')
    cases=[case for f in files for case in f.get('tests',[])]
    good=sum(case['status']==0 for case in cases)
    complete=sum(f.get('status')==0 and len(f.get('tests',[]))==f['expected_tests'] and not f.get('pending') for f in files)
    expected=sum(f['expected_tests'] for f in files)
    print(f'{good}/{expected} cases passed, {len(cases)} returned a result, {complete}/{len(files)} complete files')
    known=json.loads(args.compare_known_failures.read_text()) if args.compare_known_failures else {}
    observed={f['file']:sorted(t['name'] for t in f.get('tests',[]) if t['status']!=0)
              for f in files if any(t['status']!=0 for t in f.get('tests',[]))}
    if known!=observed:
        print('Unexpected failure set:',json.dumps(observed,ensure_ascii=False))
    return int(known!=observed or complete!=len(files) or not all(f.get('host_ok') for f in files))

if __name__=='__main__': raise SystemExit(main())
