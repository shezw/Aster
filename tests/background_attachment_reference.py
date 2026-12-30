#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Private page background witness against ordinary browser document PDFs.
No display capture. Background attributes feed Aster's provisional computed
values; browsers use the equivalent authored declarations. This does not enable
public CSS support. Pixel differences are reported, never silently discarded.
"""
import argparse,html,json,os,shutil,subprocess
from pathlib import Path
from PIL import Image

ROOT=Path(__file__).resolve().parents[1]
def element(name,layout,bg,children='',scroll=None,tag='div'):
    styles=layout+';'+''.join(f'{k}:{v};' for k,v in bg.items())
    attrs=''.join(f' data-{k}="{html.escape(v,quote=True)}"' for k,v in bg.items() if k!='background-color')
    if scroll is not None:attrs+=f' data-scroll="{scroll[0]},{scroll[1]}"'
    return f'<{tag} id="{name}" style="{html.escape(styles,quote=True)}"{attrs}>{children}</{tag}>'

SCENES={}
box='position:absolute;left:20px;top:20px;width:100px;height:100px;box-sizing:border-box;overflow:hidden;border:1px solid black;padding:20px'
child='<div style="width:400px;height:400px"></div>'
for offset in (0,40,260,342):
    SCENES[f'local-color-{offset}']=element('target',box,{'background-color':'blue','background-attachment':'local','background-clip':'content-box'},child,(offset,offset))
for origin in ('border-box','padding-box','content-box'):
    SCENES[f'local-origin-{origin}']=element('target',box,{'background-image':'linear-gradient(to right,red,blue)','background-attachment':'local','background-origin':origin},child,(40,40))
SCENES['local-rounded']=element('target',box+';border-radius:35px',{'background-image':'linear-gradient(red,blue)','background-attachment':'local','background-clip':'content-box'},child,(40,40))
SCENES['local-rounded-small']=element('target',box+';border-radius:10px',{'background-image':'linear-gradient(red,blue)','background-attachment':'local','background-clip':'content-box'},child,(40,40))
SCENES['local-rounded-color']=element('target',box+';border-radius:35px',{'background-color':'blue','background-attachment':'local','background-clip':'content-box'},child,(40,40))
SCENES['local-rounded-zero']=element('target',box+';border-radius:35px',{'background-image':'linear-gradient(red,blue)','background-attachment':'local','background-clip':'content-box'},child,(0,0))
SCENES['local-rtl']=element('target',box+';direction:rtl',{'background-image':'linear-gradient(to left,red,blue)','background-attachment':'local'},child,(-40,40))
children='<i></i>'*4
for direction,own in (('ltr','ltr'),('rtl','rtl'),('rtl','ltr')):
    for kind,bg in [('gradient',{'background-image':'linear-gradient(to right,red,blue)'}),('image',{'background-image':'url(wide.png)','background-size':'20px 100%','background-repeat':'no-repeat'})]:
        name=f'inline-{direction}-{own}-{kind}'
        SCENES[name]=f'<div style="position:absolute;left:20px;top:20px;width:90px;line-height:30px;direction:{direction}">'+element('ink',f'direction:{own}',bg,children,tag='span')+'</div>'
SCENES['inline-radius']='<div style="position:absolute;left:20px;top:20px;width:90px;line-height:30px">'+element('ink','border-radius:80px / 10px',{'background-image':'linear-gradient(red,red)'},children,tag='span')+'</div>'
SCENES['inline-content']='<div style="position:absolute;left:20px;top:20px;width:90px;line-height:30px">'+element('ink','padding:0 6px',{'background-image':'linear-gradient(to right,red,blue)','background-clip':'content-box'},children,tag='span')+'</div>'

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('native',type=Path);p.add_argument('fixtures',type=Path);p.add_argument('output',type=Path)
p.add_argument('--webkit',type=Path);p.add_argument('--chromium',type=Path);p.add_argument('--references',type=Path);p.add_argument('--case',action='append')
p.add_argument('--suite',choices=('attachment','svg','svg-repeat'),default='attachment')
a=p.parse_args();out=a.output.resolve();out.mkdir(parents=True,exist_ok=True)
if a.suite=='svg':
    from background_vector_scenes import scenes
    SCENES=scenes(element)
elif a.suite=='svg-repeat':
    from background_vector_scenes import repeated_scenes
    SCENES=repeated_scenes(element)
def run(log,command,env=None):
    r=subprocess.run([str(x) for x in command],capture_output=True,text=True,timeout=60,env=env)
    log.write_text(r.stdout+r.stderr)
    assert r.returncode==0,(command,r.stdout,r.stderr)
    return r
rows=[]
for name,body in SCENES.items():
    if a.case and name not in a.case:continue
    directory=out/name;app=directory/'app';app.mkdir(parents=True,exist_ok=True)
    for filename in ('NotoSans-Regular.ttf','wide.png'):shutil.copyfile(a.fixtures/filename,app/filename)
    if a.suite.startswith('svg'):
        for asset in a.fixtures.glob('background-*.svg'):shutil.copyfile(asset,app/asset.name)
    page=app/'index.html';page.write_text('''<!doctype html><meta charset=utf-8><script>globalThis.__asterExportReady=false</script><style>
@font-face{font-family:Test;src:url(NotoSans-Regular.ttf)}html,body{margin:0;background-color:white}body{font-family:Test;font-size:16px}i{display:inline-block;width:40px;height:20px}
</style>'''+body+'''<script>(async()=>{
if(document.readyState!=='complete')await new Promise(r=>addEventListener('load',r,{once:true}));
await document.fonts.ready;
for(const e of document.querySelectorAll('[data-scroll]')){const [x,y]=e.dataset.scroll.split(',').map(Number);e.scrollTo(x,y)}
// A windowless WKWebView can suspend requestAnimationFrame. Force layout and
// let the document exporter paint the settled, font-ready scrolling state.
document.body.getBoundingClientRect();await new Promise(r=>setTimeout(r,40));
globalThis.__wptResults=Array.from(document.querySelectorAll('[id]'),e=>({id:e.id,rects:Array.from(e.getClientRects(),r=>({x:r.x,y:r.y,width:r.width,height:r.height})),scroll:[e.scrollLeft,e.scrollTop,e.scrollWidth,e.scrollHeight]}));
globalThis.__asterExportReady=globalThis.__wptFinished=true;})();</script>''')
    for backend in ('roman','cairo','thorvg'):
        raw=directory/(backend+'.argb');run(directory/(backend+'.log'),[a.native.resolve(),app,backend,raw])
        Image.frombytes('RGBA',(240,180),raw.read_bytes(),'raw','BGRA').save(directory/(backend+'.png'))
    if a.webkit:run(directory/'webkit.log',[a.webkit.resolve(),page,directory/'webkit'])
    if a.chromium:
        env=dict(os.environ,ASTER_REFERENCE_VIEWPORT='800x480',ASTER_REFERENCE_PDF=str(directory/'blink.pdf'))
        run(directory/'blink.log',['node',ROOT/'tools/chromium_reference.mjs',a.chromium.resolve(),page.as_uri()],env)
        assert a.webkit,'--webkit raster helper is required for PDF rasterization'
        run(directory/'blink-pdf.log',[a.webkit.resolve(),'--pdf',directory/'blink.pdf',directory/'blink'])
    references=a.references.resolve()/name if a.references else directory
    for backend in ('roman','cairo','thorvg'):
        native=Image.open(directory/(backend+'.png')).convert('RGB');pixels=list(native.getdata())
        for engine in ('webkit','blink'):
            path=references/(engine+'.png')
            if not path.exists():continue
            expected=Image.open(path).convert('RGB').crop((0,0,240,180));delta=[];bad=0;maximum=0;total=0
            for actual,reference in zip(pixels,expected.getdata()):
                d=max(abs(x-y) for x,y in zip(actual,reference));bad+=d>2;maximum=max(maximum,d);total+=d;delta.append((d,d,d))
            diff=Image.new('RGB',(240,180));diff.putdata(delta);diff.save(directory/(backend+'-'+engine+'-diff.png'))
            rows.append(dict(scene=name,backend=backend,reference=engine,max_delta=maximum,pixels_over_2=bad,mean_max_channel_delta=total/(240*180)))
    (out/'comparison.json').write_text(json.dumps(rows,indent=2)+'\n')
    print(name,'exported',flush=True)
print(json.dumps(rows,indent=2))
