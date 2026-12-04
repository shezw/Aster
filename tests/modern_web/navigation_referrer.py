# Aster | Committed document referrer and navigation request headers | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
from contextlib import ExitStack
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import subprocess
import threading
from urllib.parse import urlsplit


# The server supplies the request header to the destination's first inline script.
# Compare each value to an independent expectation; two missing values must not pass.
EXPECTED = {
    'direct': '', 'same': 'path', 'base': 'path', 'cross': 'origin',
    'origin': 'origin', 'strict-origin': 'origin', 'origin-when-cross-origin': 'origin',
    'no-referrer-when-downgrade': 'path', 'same-origin': '', 'unsafe-url': 'path',
    'strict-origin-when-cross-origin': 'origin', 'rel': '', 'window': '', 'form': '',
    'response-header': '', 'element-over-header': 'path', 'response-at-destination': 'path',
    'meta': '', 'meta-change': 'path', 'meta-removed': '', 'meta-detached': 'origin',
    'meta-default': 'origin', 'invalid': 'origin', 'redirect': 'path',
    'redirect-policy': '', 'redirect-back': 'origin', 'location': 'path', 'reload': 'current', 'back': 'path',
}
SAME = {'same', 'base', 'response-at-destination', 'redirect', 'redirect-policy', 'location', 'reload', 'back'}


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        url = urlsplit(self.path)
        case = url.query.removesuffix("=")
        source, other = self.server.origins
        if case not in EXPECTED:
            self.send_error(404)
            return
        headers = []
        if url.path == '/hop':
            self.send_response(302)
            self.send_header('Location', source + '/read?' + case)
            if case == 'redirect-policy':
                self.send_header('Referrer-Policy', 'no-referrer')
            elif case == 'redirect-back':
                self.send_header('Referrer-Policy', 'unsafe-url')
            self.end_headers()
            return
        if url.path == '/from':
            target = source if case in SAME else other
            dest = target + ('/hop?' if case.startswith('redirect') else '/read?') + case
            attr, pre, action = '', '', 'document.querySelector("a").click()'
            if case in ('origin', 'strict-origin', 'origin-when-cross-origin', 'same-origin',
                        'unsafe-url', 'no-referrer-when-downgrade', 'strict-origin-when-cross-origin'):
                attr = f'referrerpolicy="{case}"'
            elif case == 'rel':
                attr = 'referrerpolicy="unsafe-url" rel="external NoReFeRrEr"'
            elif case == 'location':
                action = f'location.assign({json.dumps(dest)})'
            elif case == 'window':
                action = f'window.open({json.dumps(dest)},"_self","noreferrer")'
            elif case == 'form':
                # GET form submission replaces the action URL's query.
                pre = f'<form rel="noreferrer" action="{target}/read"><input name="form" value=""></form>'
                action = 'document.querySelector("form").submit()'
            elif case == 'base':
                pre = f'<base href="{other}/not-the-referrer">'
            elif case in ('meta', 'meta-change', 'meta-removed'):
                pre = '<meta name="referrer" content="no-referrer">'
                if case == 'meta-change':
                    action = 'document.querySelector("meta").setAttribute("content","always");' + action
                if case == 'meta-removed':
                    action = 'document.querySelector("meta").remove();' + action
            elif case == 'meta-default':
                pre = '<meta name="referrer" content="always"><meta name="referrer" content="default">'
            elif case == 'meta-detached':
                action = 'document.createElement("div").innerHTML=\'<meta name="referrer" content="never">\';' + action
            elif case == 'invalid':
                attr = 'referrerpolicy="unknown"'
            elif case in ('response-header', 'element-over-header'):
                headers = [('Referrer-Policy', 'origin'), ('Referrer-Policy', 'never, no-referrer, unknown')]
                if case == 'element-over-header':
                    attr = 'referrerpolicy="unsafe-url"'
            body = f'{pre}<a {attr} href="{dest}">Open document</a><script>{action}</script>'
        elif url.path == '/third':
            body = "<script>addEventListener('load',()=>setTimeout(()=>history.back(),0))</script>"
        else:
            if case == 'response-at-destination':
                headers = [('Referrer-Policy', 'no-referrer')]
            wire = json.dumps(self.headers.get('Referer', ''))
            # A restored document can be revived from the browser's page cache.
            # Read the result again on pageshow whether it was reloaded or revived.
            navigate = {'reload': 'location.reload()', 'back': 'location.assign("/third?back")'}.get(case)
            begin = (f'if(!sessionStorage.getItem("visited")){{sessionStorage.setItem("visited","1");addEventListener("load",()=>setTimeout(()=>{navigate},0))}}'
                     if navigate else '')
            body = f"""<p>Navigation complete</p><script>
const getter=Object.getOwnPropertyDescriptor(Document.prototype,'referrer');
const result={{value:document.referrer, wire:{wire}, factory:document.implementation.createHTMLDocument('').referrer,
    readOnly:typeof getter.get==='function' && getter.set===undefined && getter.enumerable && getter.configurable}};
function publish(){{console.log('REFNAV '+JSON.stringify(result));
globalThis.__wptResults=result;globalThis.__wptFinished=true;}}
{begin}
{("else publish(); addEventListener('pageshow', e=>{if(e.persisted)publish()})" if navigate else "publish()")}
</script>"""
        raw = ('<!doctype html>' + body).encode()
        self.send_response(200)
        self.send_header('Content-Type', 'text/html; charset=utf-8')
        self.send_header('Content-Length', str(len(raw)))
        for key, value in headers:
            self.send_header(key, value)
        self.end_headers()
        self.wfile.write(raw)

    def log_message(self, *args):
        pass


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('binary', type=Path)
    parser.add_argument('--app', type=Path)
    parser.add_argument('--reference', nargs='+', help='reference engine command; URL is appended')
    parser.add_argument('--case', choices=EXPECTED, action='append')
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    binary = args.binary.resolve()
    results = {}
    with ExitStack() as stack:
        servers = [stack.enter_context(ThreadingHTTPServer(('127.0.0.1', 0), Handler)) for _ in range(2)]
        origins = [f'http://127.0.0.1:{s.server_port}' for s in servers]
        for server in servers:
            server.origins = origins
            threading.Thread(target=server.serve_forever, daemon=True).start()
            stack.callback(server.shutdown)
        for case in args.case or EXPECTED:
            kind = EXPECTED[case]
            start = origins[0] + ('/read?' if case == 'direct' else '/from?') + case
            url = start + '#private-fragment'
            if args.reference:
                run = subprocess.run([*args.reference, url], capture_output=True, text=True, timeout=45)
                if run.returncode:
                    results[case] = {'runner_error': run.stderr[:1100]}
                    continue
                observed = json.loads(run.stdout)['results']
            else:
                run = subprocess.run([str(binary), '--app', str(args.app or binary.parent/'range-fixtures'/'app'), '--entry', url,
                                      '--headless', '--run-ms', '220', '--viewport', '200x100'],
                                     capture_output=True, text=True, timeout=15)
                records = [s[7:] for s in (run.stdout + run.stderr).splitlines() if s.startswith('REFNAV ')]
                if run.returncode or len(records) != 1 or 'exceptions=0' not in run.stdout:
                    results[case] = {'runner_error': (run.stdout + run.stderr)[-1200:]}
                    continue
                observed = json.loads(records[0])
            expected = {'path': start, 'current': origins[0] + '/read?' + case, 'origin': origins[0] + '/', '': ''}[kind]
            results[case] = {'observed': observed, 'pass': observed == {
                'value': expected, 'wire': expected, 'factory': '', 'readOnly': True}}
    if args.output:
        args.output.write_text(json.dumps(results, indent=2) + '\n')
    failures = {k: v for k, v in results.items() if not v.get('pass')}
    if failures:
        raise SystemExit(json.dumps(failures, indent=2))
    print(f'{len(results)} navigation cases passed')


if __name__ == '__main__':
    main()
