# Aster | Offline font readiness for directories and packages | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import zipfile

ROOT=Path(__file__).resolve().parents[1]
binary=Path(sys.argv[1]).resolve()
fonts=Path(sys.argv[2])
format_name=sys.argv[3] if len(sys.argv)>3 else 'ttf'
sources=["url(missing.ttf)"]
files={"Icons.ttf":"AsterIcons.ttf"}
if format_name.startswith('woff2'):
    files["Icons.woff2"]="AsterIcons-ttf.woff2"
    sources.append("url(Icons.woff2) format('woff2')")
    if format_name=='woff2':
        del files["Icons.ttf"]
    else:
        # Also try signature detection, then the uncompressed fallback.
        sources.append("url(Icons.woff2)")
if 'Icons.ttf' in files:
    sources.append("url(Icons.ttf)")
page="""<!doctype html>
<style>@font-face{font-family:Icons;src:FONT_SOURCES}
span{display:inline-block;font:48px/64px sans-serif}</style>
<span id=label>home</span>
<script>
(async()=>{
    FORMAT_CHECK
    let set=document.fonts, initial=set.ready, events=[];
    window.addEventListener('load',()=>events.push('load'));
    await initial;events.push('ready');
    let original=label.getBoundingClientRect().width;
    label.style.fontFamily='Icons,sans-serif';
    let active=set.ready, result=await active;
    let finalWidth=label.getBoundingClientRect().width;
    let detached=document.implementation.createHTMLDocument('').fonts;
    const validates=Object.getOwnPropertyDescriptor(Document.prototype,'fonts').get;
    let bad=false;try{validates.call({});}catch(e){bad=e instanceof TypeError;}
    console.log('FONT_LOCAL='+JSON.stringify([events.join(','),set===result,initial!==active,
        original!==finalWidth,finalWidth,active===set.ready,detached!==set,detached.ready===detached.ready,bad]));
})()
</script>"""
check=""
if format_name.startswith('woff2'):
    expected='true' if format_name=='woff2' else 'false'
    check=f"""if(CSS.supports('font-format(WOFF2)')!=={expected} ||
                 CSS.supports("font-format('woff2')"))throw Error('font format');"""
page=page.replace('FONT_SOURCES',','.join(sources)).replace('FORMAT_CHECK',check)
with tempfile.TemporaryDirectory(prefix='aster-ready-local-') as temporary:
    work=Path(temporary);app=work/'app';app.mkdir()
    (app/'index.html').write_text(page)
    shutil.copyfile(fonts/'NotoSans-Regular.ttf',app/'NotoSans-Regular.ttf')
    for filename,asset in files.items():
        shutil.copyfile(ROOT/'tests/assets/icon-fonts'/asset,app/filename)
    bundle=work/'app.astp'
    subprocess.run([sys.executable,str(ROOT/'tools/pack.py'),str(app),str(bundle)],check=True)
    with zipfile.ZipFile(bundle) as archive:
        assert all(archive.getinfo(name).compress_type==zipfile.ZIP_STORED for name in files)
    for source in (app,bundle):
        run=subprocess.run([str(binary),'--app',str(source),'--run-ms','100','--stack-limit','4194304'],
                           capture_output=True,text=True,timeout=12)
        records=[json.loads(line) for line in run.stdout.splitlines()]
        values=[json.loads(r['message'].split('=',1)[1]) for r in records if r['kind']=='console' and r['message'].startswith('FONT_LOCAL=')]
        memory=records[-1] if records else {}
        passed=(run.returncode==0 and values==[['load,ready',True,True,True,48,True,True,True,True]]
                and memory.get('closed_live')==memory.get('instance_live') and memory.get('exceptions')==0)
        print(json.dumps(dict(source=source.name,values=values,memory=memory,passed=passed)))
        if not passed:raise SystemExit(1)
