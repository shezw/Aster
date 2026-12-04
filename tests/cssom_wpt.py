# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run complete synchronous WPT files from a pinned manifest; retain every failure."""
import argparse
from contextlib import ExitStack
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import threading
import hashlib
import html
import json
import posixpath
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

parser=argparse.ArgumentParser()
parser.add_argument('binary',type=Path)
parser.add_argument('corpus',type=Path)
parser.add_argument('output',type=Path)
parser.add_argument('--webkit',type=Path)
parser.add_argument('--http',action='store_true',help='Serve the same document over loopback HTTP to every engine.')
parser.add_argument('--compare-known-failures',type=Path,help='Check exact known failure names while retaining every per-test result.')
parser.add_argument('--synchronous-compositor',action='store_true',help='Aster-only test readiness barrier: flush layout, no separate compositor thread.')
parser.add_argument('--async-tests',action='store_true',help='Run complete promise_test files with real event-loop time.')
parser.add_argument('--chromium',type=Path)
parser.add_argument('--stack-limit',default='1048576')
parser.add_argument('--manifest',type=Path,default=Path(__file__).with_name('cssom-corpus.json'))
parser.add_argument('--fonts',type=Path,help='Copy font fixtures for the layout-enabled document host.')
args=parser.parse_args()
root=Path(__file__).resolve().parents[1]
manifest=json.loads(args.manifest.read_text())
report=dict(commit=manifest['commit'],files=[], synchronous_compositor=args.synchronous_compositor)
def witness(command):
    try:
        run=subprocess.run(command,capture_output=True,text=True,timeout=40)
    except subprocess.TimeoutExpired as error:
        return dict(results=[],error='reference process timeout',stderr=str(error.stderr or ''))
    if run.returncode:
        return dict(results=[],error='reference process failure',exit=run.returncode,stderr=run.stderr)
    return json.loads(run.stdout)
def save_report():
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n')
class QuietHandler(SimpleHTTPRequestHandler):
    def log_message(self,*args): pass
    def end_headers(self):
        # Each upstream file is served at the same URLs within this run.
        self.send_header('Cache-Control','no-store')
        super().end_headers()
    def do_GET(self):
        if manifest.get('echo_user_agent') and self.path=='/xhr/resources/inspect-headers.py?filter_name=User-Agent':
            body=('User-Agent: '+self.headers.get('User-Agent','')+'\n').encode('latin-1')
            self.send_response(200);self.send_header('Content-Type','text/plain')
            self.send_header('Content-Length',str(len(body)));self.end_headers();self.wfile.write(body)
            return
        super().do_GET()

with tempfile.TemporaryDirectory(prefix='aster-cssom-wpt-') as temporary, ExitStack() as cleanup:
    app=Path(temporary)
    page_url=(app/'index.html').as_uri()
    if args.http:
        server=ThreadingHTTPServer(('127.0.0.1',0),partial(QuietHandler,directory=temporary))
        thread=threading.Thread(target=server.serve_forever,daemon=True)
        thread.start()
        cleanup.callback(server.server_close)
        cleanup.callback(thread.join)
        cleanup.callback(server.shutdown)
        page_url='http://127.0.0.1:'+str(server.server_port)+'/index.html'
    if args.fonts:
        for font in args.fonts.glob('*.ttf'):shutil.copyfile(font,app/font.name)
    for spec in manifest.get('resources', []):
        data=(args.corpus/Path(spec['path']).name).read_bytes()
        assert hashlib.sha1(b'blob '+str(len(data)).encode()+b'\0'+data).hexdigest()==spec['git_blob_sha'],spec
        (app/Path(spec['path']).name).write_bytes(data)
    harness=(root/'tests/wpt_sync_harness.js').read_text()
    for helper in manifest.get('harness',[]): harness+='\n'+(root/'tests'/helper).read_text()
    if args.async_tests: harness+='\n'+(root/'tests/wpt_promise_harness.js').read_text()
    (app/'harness.js').write_text(harness)
    (app/'empty.js').write_text('')
    reporter="""
window.__wptFinished=true;
console.log('__WPT__'+JSON.stringify(__wptResults));
if(typeof navigator!=='undefined') {
 const out=document.createElement('pre');out.id='__aster_wpt_output';out.textContent=JSON.stringify(__wptResults);
 (document.body||document.documentElement).appendChild(out);
}
"""
    if args.async_tests: reporter='__wptPromiseTail.then(()=>{'+reporter+'});'
    (app/'report.js').write_text(reporter)
    (app/'aster-compositor-ready.js').write_text("waitForCompositorReady=()=>{document.body.getBoundingClientRect();return Promise.resolve();};")
    for spec in manifest['files']:
        data=(args.corpus/Path(spec['path']).name).read_bytes()
        assert hashlib.sha1(b'blob '+str(len(data)).encode()+b'\0'+data).hexdigest()==spec['git_blob_sha'],spec
        source=data.decode().replace('/resources/testharness.js','harness.js').replace('/resources/testharnessreport.js','empty.js')
        if spec['path'].endswith('.window.js') or (spec['path'].endswith('.any.js') and spec.get('global')=='window'):
            (app/'window-test.js').write_bytes(data)
            scripts=''
            if spec.get('meta_scripts'):
                declared=re.findall(r'^// META: script=(\S+)\s*$',data.decode(),re.M)
                assert declared==spec['meta_scripts'],spec
                resources={r['path'] for r in manifest.get('resources',[])}
                for script in declared:
                    path=posixpath.normpath(posixpath.join(posixpath.dirname(spec['path']),script)).lstrip('/')
                    assert path in resources,path
                    scripts+=f'<script src="{html.escape(Path(path).name,quote=True)}"></script>'
            source='<!doctype html><meta charset="utf-8"><body><script src="harness.js"></script>'+scripts+'<script src="window-test.js"></script>'
        for resource in manifest.get('resources',[]):
            local=Path(resource['path']).name
            source=source.replace('/'+resource['path'],local)
            relative=posixpath.relpath(resource['path'],posixpath.dirname(spec['path']))
            for quote in ('"',"'"):
                source=source.replace(quote+relative+quote,quote+local+quote)
        if spec.get('report_after_load'):
            (app/'after-load.js').write_text("addEventListener('load',()=>setTimeout(()=>{"+reporter+"},0),{once:true});")
        report_file='after-load.js' if spec.get('report_after_load') else 'report.js'
        canonical=source+f'<script src="{report_file}"></script>'
        if args.synchronous_compositor:
            marker='<script src="scroll_support.js"></script>'
            assert marker in canonical, spec['path']
            source=canonical.replace(marker,marker+'<script src="aster-compositor-ready.js"></script>')
        else: source=canonical
        (app/'index.html').write_text(source)
        run_ms='10000' if args.async_tests else ('350' if args.http else '0')
        run=subprocess.run([str(args.binary.resolve()),'--app',str(app),*(['--entry',page_url] if args.http else []),'--run-ms',run_ms,'--stack-limit',args.stack_limit],capture_output=True,text=True,timeout=40)
        records=[json.loads(line) for line in run.stdout.split('\n') if line]
        messages=[r['message'][7:] for r in records if r['kind']=='console' and r['message'].startswith('__WPT__')]
        result=dict(file=spec['path'],aster=dict(results=json.loads(messages[0]) if messages else [],
                    exceptions=[r for r in records if r['kind']=='exception'],exit=run.returncode,stderr=run.stderr,
                    status=next((r['status'] for r in records if r['kind']=='result'),None)))
        # Browser witnesses retain the original compositor-readiness helper.
        (app/'index.html').write_text(canonical)
        if args.webkit:
            result['webkit']=witness([str(args.webkit.resolve()),page_url])
        if args.chromium and args.async_tests:
            result['blink']=witness(['node',str(root/'tools/chromium_reference.mjs'),str(args.chromium),page_url])
        elif args.chromium:
            run=subprocess.run([str(args.chromium),'--headless=new','--disable-gpu','--no-first-run','--disable-background-networking',
                '--user-data-dir='+str(app/'chrome'),'--dump-dom',page_url],capture_output=True,text=True,check=True,timeout=40)
            match=re.search(r'<pre id="__aster_wpt_output">(.*?)</pre>',run.stdout,re.S);assert match,run.stdout
            result['blink']=dict(results=json.loads(html.unescape(match.group(1))))
        for engine in ('aster','webkit','blink'):
            if engine not in result: continue
            rows=result[engine]['results'];result[engine]['tests']=len(rows)
            result[engine]['failures']=[r for r in rows if not r['passed']]
            result[engine]['passed']=len(rows)-len(result[engine]['failures'])
            if 'expected_tests' in spec: result[engine]['not_run']=max(0,spec['expected_tests']-len(rows))
        report['files'].append(result)
        save_report()
        print(json.dumps({k:({f:v[f] for f in ('tests','passed','not_run') if f in v} if isinstance(v,dict) else v) for k,v in result.items()}))
save_report()
known=json.loads(args.compare_known_failures.read_text()) if args.compare_known_failures else {}
failed=False
for file in report['files']:
    actual=file['aster']
    expected=sorted(known.pop(file['file'],[]))
    observed=sorted(r['name'] for r in actual['failures'])
    if expected != observed or actual['exit'] or not actual['tests'] or actual['exceptions'] or actual.get('not_run'):
        failed=True
raise SystemExit(failed or bool(known))
