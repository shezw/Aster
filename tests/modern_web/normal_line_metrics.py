# Aster | Compare normal row geometry with identical font inputs | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Compare a platform font stack with byte-identical author fonts at 16 CSS pixels."""
import argparse
from functools import partial
import hashlib
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
from threading import Thread


PAGE = """<!doctype html><meta charset=utf-8><style>
@font-face{font-family:SharedNoto;src:url(shared.ttf)}
@font-face{font-family:SharedAhem;src:url(ahem.ttf)}
body{margin:0}a{display:block;font-size:16px;padding:8px 0;text-decoration:none}
</style><body><script>
const rows=[];
for(const family of ['system-ui, sans-serif','sans-serif','SharedNoto','SharedAhem']){
 for(const line of ['normal','18px']){
  const a=document.createElement('a');a.style.fontFamily=family;a.style.lineHeight=line;
  const text=document.createElement('span');text.textContent='Roadmap';a.append(text);
  document.body.append(a);rows.push({family,line,a,text});
 }
}
function sample(){
 const values=rows.map(({family,line,a,text})=>({family,line,box:a.getBoundingClientRect().height,
       textWidth:text.getBoundingClientRect().width}));
 globalThis.__wptResults=values;globalThis.__wptFinished=true;
 console.log('ASTER_LINE_METRICS='+JSON.stringify(values));
}
window.addEventListener('load',()=>setTimeout(sample,650));
</script>"""


class Handler(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('engine',choices=['aster','blink','webkit'])
    for arg in ['binary','noto','ahem','output']:
        p.add_argument(arg,type=Path)
    args=p.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        directory=Path(tmp)
        (directory/'index.html').write_text(PAGE)
        for font,file in [(args.noto,'shared.ttf'),(args.noto,'NotoSans-Regular.ttf'),(args.ahem,'ahem.ttf')]:
            shutil.copyfile(font,directory/file)
        if args.engine=='aster':
            for fallback in ['NotoNaskhArabic-Regular.ttf','NotoSansCJKsc-Regular.otf']:
                shutil.copyfile(args.noto.parent/fallback,directory/fallback)
        with ThreadingHTTPServer(('127.0.0.1',0),partial(Handler,directory=tmp)) as server:
            thread=Thread(target=server.serve_forever,daemon=True)
            thread.start();url=f'http://127.0.0.1:{server.server_port}/index.html'
            binary=args.binary.resolve()
            if args.engine=='aster':
                cmd=[binary,'--meditation','--app',directory,'--budget-mib','unlimited','--run-ms','1500','--backend','cairo']
            elif args.engine=='blink':
                cmd=['node',Path(__file__).resolve().parents[2]/'tools/chromium_reference.mjs',binary,url]
            else:
                cmd=[binary,url,'--window','--background']
            try:
                run=subprocess.run(cmd,capture_output=True,text=True,timeout=25)
            finally:
                server.shutdown();thread.join()
        if args.engine=='aster':
            log=run.stdout+run.stderr
            match=re.search(r'^ASTER_LINE_METRICS=(.+)$',log,re.M)
            if not match or 'status=ok exceptions=0' not in log:raise RuntimeError(log)
            rows=json.loads(match[1])
        else:
            if run.returncode:raise RuntimeError(run.stderr)
            report=json.loads(run.stdout)
            rows=report.get('results',report) if isinstance(report,dict) else report
        if run.returncode or len(rows)!=8 or not all(isinstance(r['box'],(float,int)) for r in rows):
            raise ValueError(rows)
        if not all(abs(r['textWidth']-7*16)<0.1 for r in rows if r['family']=='SharedAhem'):
            raise ValueError('Ahem witness did not shape all seven glyphs at exactly one em: '+str(rows))
        result={'engine':args.engine,'fonts_sha256':{k:hashlib.sha256(f.read_bytes()).hexdigest()
                for k,f in [('Noto Sans',args.noto),('Ahem',args.ahem)]},'results':rows}
        args.output.write_text(json.dumps(result,indent=2)+'\n')
        print(json.dumps(rows))


if __name__=='__main__':
    main()
