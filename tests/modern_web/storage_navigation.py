# Aster | Web Storage across reload, origins and top-level documents | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Serve two real origins, change documents, open a new top-level context, return."""
from contextlib import ExitStack
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess
import sys
import threading

from govuk_task import packet


class Pages(BaseHTTPRequestHandler):
    def do_GET(self):
        pages = self.server.pages
        if self.path not in pages:
            self.send_error(404)
            return
        body = pages[self.path].encode()
        self.send_response(200)
        self.send_header('Content-Type', 'text/html; charset=utf-8')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        pass


def page(body, script):
    return ('<!doctype html><meta charset=utf-8><style>*{margin:0}a,button{display:block;'
            'width:150px;height:45px}</style>'+body+'<script>'
            'function check(value,label){if(!value)throw Error(label);console.log("storage "+label)}'
            +script+'</script>')


def origin(stack):
    server = stack.enter_context(ThreadingHTTPServer(('127.0.0.1', 0), Pages))
    worker = threading.Thread(target=server.serve_forever, daemon=True)
    worker.start()
    stack.callback(worker.join)
    stack.callback(server.shutdown)
    return server, f'http://127.0.0.1:{server.server_port}'


def main():
    binary, app, backend = sys.argv[1:4]
    with ExitStack() as stack:
        first, primary = origin(stack)
        second, partner = origin(stack)
        first.pages = {
            '/start': page('', """
                if(!sessionStorage.visits){
                    check(localStorage.mode===undefined,'clean');
                    localStorage.mode='composition';sessionStorage.visits='1';
                    setTimeout(()=>location.reload(),0);
                }else{
                    check(sessionStorage.visits==='1' && localStorage.mode==='composition','reload');
                    setTimeout(()=>location.href='PARTNER/other',0);
                }
            """.replace('PARTNER', partner)),
            '/end': page('<a href="/child" target="_blank" rel="noopener">Open child</a>', """
                check(sessionStorage.visits==='1' && localStorage.mode==='composition','origin return');
                const a=document.querySelector('a');
                a.addEventListener('click',event=>{
                    if(localStorage.mode==='child'){
                        event.preventDefault();
                        check(sessionStorage.visits==='1','child session isolated');
                        console.log('storage parent sees child write');
                    }
                });
            """),
            '/child': page('<button>Close</button>', """
                check(localStorage.mode==='composition' && sessionStorage.visits===undefined,'new context');
                localStorage.mode='child';sessionStorage.visits='9';
                document.querySelector('button').addEventListener('click',()=>window.close());
            """)
        }
        second.pages = {'/other': page('', """
            check(localStorage.mode===undefined && sessionStorage.visits===undefined,'other port empty');
            localStorage.mode='other';sessionStorage.visits='2';
            setTimeout(()=>location.href='PRIMARY/end',0);
        """.replace('PRIMARY', primary))}
        temp = Path(stack.enter_context(TemporaryDirectory()))
        stream = bytearray(packet(1, 20, 20, 0))
        for ms in [800, 1300, 1800]:
            stream.extend(packet(0, 20, 20, ms))
            stream.extend(packet(2, 20, 20, ms+55))
        replay = temp/'input.ainp'
        replay.write_bytes(stream)
        profile=['--storage-profile',str(temp/'storage.sqlite3')] if '--durable' in sys.argv[4:] else []
        run = subprocess.run([binary,'--headless','--app',app,'--backend',backend,'--budget-mib','unlimited',*profile,
                              '--entry',primary+'/start','--timed-replay',str(replay),'--run-ms','2300'],
                             capture_output=True,text=True,timeout=25)
        logs = run.stdout + run.stderr
        for step in ['clean','reload','other port empty','origin return','new context','child session isolated',
                     'parent sees child write']:
            if 'storage '+step+'\n' not in logs: raise RuntimeError(step+'\n'+logs)
        if run.returncode or 'status=ok exceptions=0' not in logs or 'closed_blocks=1' not in logs: raise RuntimeError(logs)
        print('PASS reload, distinct origins, new top-level session, shared local area and cleanup', backend)


if __name__ == '__main__':
    main()
