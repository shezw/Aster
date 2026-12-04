# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Normal-flow box sizing with actual WebKit/Blink geometry witnesses."""
import argparse
import html
import json
from pathlib import Path
import re
import subprocess
import tempfile

parser=argparse.ArgumentParser()
parser.add_argument('binary',type=Path)
parser.add_argument('output',type=Path)
parser.add_argument('--webkit',type=Path)
parser.add_argument('--chromium',type=Path)
args=parser.parse_args()
cases=[]

def case(css,width,height,x=0,cbw=300,cbh=200,content=40,inline=False,rtl=False,definite=False):
    cases.append(dict(css=css,cbw=cbw,cbh=cbh,content=content,inline=inline,rtl=rtl,
                      expected=dict(width=width,height=height,x=x,definite=definite)))

case('',300,40)
case('width:100px',100,80,content=80)
case('width:50%',150,80,content=80)
case('width:calc(50% - 20px)',130,80,content=80)
case('margin:25px;padding:10px;border:5px solid',250,70,x=25)
case('width:100px;padding:10px;border:5px solid;margin:0 auto',130,110,x=85,content=80)
case('width:100px;box-sizing:border-box;padding:10px;border:5px solid;margin:0 auto',100,110,x=100,content=80)
case('padding:20%',300,160)
case('margin:5%;padding:10%',270,100,x=15)
case('min-width:350px',350,40)
case('max-width:200px;margin:0 auto',200,40,x=50)
case('min-width:240px;max-width:100px;width:50px',240,40)
case('width:250px;margin:0 50px',250,40,x=50)
case('width:250px;margin:0 50px',250,40,x=0,rtl=True)
case('width:100px;margin:0 10px;direction:rtl',100,80,x=10,content=80)
case('width:100px;margin:0 10px;direction:ltr',100,80,x=190,content=80,rtl=True)
case('display:inline-block',100,80,cbw=60,inline=True,content=80)
case('display:inline-block',180,40,cbw=250,inline=True)
case('display:inline-block;width:100px;margin:0 auto',100,80,inline=True,content=80)
case('width:min-content',100,80,content=80)
case('width:max-content',180,40)
case('width:min-content;box-sizing:border-box;padding:10px;border:5px solid',130,110,content=80)
case('width:fit-content',180,40)
case('width:fit-content',100,80,cbw=60,content=80)
case('height:50%',300,100,definite=True)
case('height:50%',300,40,cbh=None)
case('min-height:50%',300,100)
case('min-height:50%',300,40,cbh=None)
case('max-height:25%',300,40,cbh=None)
case('height:10px;min-height:80px;max-height:30px',300,80,definite=True)
case('height:0;box-sizing:border-box;padding:10px;border:2px solid',300,24,definite=True)

actual=[]
failures=[]
for i,c in enumerate(cases):
    run=subprocess.run([str(args.binary.resolve()),c['css'],str(c['cbw']),str(c['cbh']) if c['cbh'] is not None else 'nan',
                        str(int(c['inline'])),str(int(c['rtl'])),str(c['content'])],capture_output=True,text=True,check=True,timeout=20)
    row=json.loads(run.stdout); actual.append(row)
    if any(abs(row[k]-v)>.001 for k,v in c['expected'].items()):
        failures.append(dict(index=i,case=c,actual=row))
report=dict(tests=len(cases),passed=len(cases)-len(failures),failures=failures,cases=cases,actual=actual,browsers={})
with tempfile.TemporaryDirectory(prefix='aster-box-reference-') as tmp:
    page=Path(tmp)/'index.html'
    page.write_text('<!doctype html><meta charset=utf-8><body><script>const cases='+json.dumps(cases)+''';
window.__wptResults=cases.map((c,i)=>{
 const parent=document.createElement('div'),child=document.createElement('div');
 parent.style.cssText='width:'+c.cbw+'px;padding:0;margin:0;border:0;direction:'+(c.rtl?'rtl':'ltr');
 if(c.cbh!==null) parent.style.height=c.cbh+'px';
 child.style.cssText='display:block;font-size:0;line-height:0;'+c.css;
 child.innerHTML='<span style="display:inline-block;width:80px;height:40px;vertical-align:top"></span><wbr><span style="display:inline-block;width:100px;height:40px;vertical-align:top"></span>';
 parent.appendChild(child);document.body.appendChild(parent);
 const p=parent.getBoundingClientRect(),r=child.getBoundingClientRect();
 const actual={width:r.width,height:r.height,x:r.x-p.x};parent.remove();
 const passed=['width','height','x'].every(k=>Math.abs(actual[k]-c.expected[k])<.02);
 return {name:String(i),passed,actual};
});
window.__wptFinished=true;
const out=document.createElement('pre');out.id='__aster_wpt_output';out.textContent=JSON.stringify(__wptResults);document.body.appendChild(out);
</script>''',encoding='utf-8')
    if args.webkit:
        run=subprocess.run([str(args.webkit.resolve()),page.as_uri()],capture_output=True,text=True,check=True,timeout=40)
        report['browsers']['webkit']=json.loads(run.stdout)
    if args.chromium:
        run=subprocess.run([str(args.chromium),'--headless=new','--disable-gpu','--no-first-run','--disable-background-networking',
            '--user-data-dir='+str(Path(tmp)/'chrome'),'--dump-dom',page.as_uri()],capture_output=True,text=True,check=True,timeout=40)
        match=re.search(r'<pre id="__aster_wpt_output">(.*?)</pre>',run.stdout,re.S); assert match,run.stdout
        report['browsers']['blink']=dict(results=json.loads(html.unescape(match.group(1))))
for name,result in report['browsers'].items():
    assert len(result['results'])==len(cases)
    result['differences']=[dict(index=i,case=cases[i],aster=actual[i],browser=row['actual'])
                           for i,row in enumerate(result['results']) if not row['passed']]
args.output.parent.mkdir(parents=True,exist_ok=True)
args.output.write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n')
print(json.dumps(dict(tests=len(cases),failures=failures,browsers={k:v['differences'] for k,v in report['browsers'].items()})))
raise SystemExit(bool(failures or any(v['differences'] for v in report['browsers'].values())))
