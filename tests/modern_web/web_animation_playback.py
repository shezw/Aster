# Aster | Script-driven motion, native sampling and event order | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Check the shared CSS and Web Animations timeline through the document host."""
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

PAGE = """<!doctype html><style>
body{margin:0}#box{position:absolute;left:40px;top:20px;width:80px;height:40px;
 transform-origin:0 0;transform:scale(2);opacity:.6;background:black}
@keyframes dim{from{opacity:.25}to{opacity:.75}}
#source{animation:dim 2s linear paused}
</style><div id="box"></div><div id="source"></div><script>
const box=document.getElementById('box'),source=document.getElementById('source');
const checks=[],order=[];
const check=(name,value)=>checks.push([name,!!value]);
const close=(a,b)=>Math.abs(a-b)<.001;
const css=source.getAnimations()[0];
check('CSS run identity',css instanceof CSSAnimation && css===document.getAnimations()[0]
    && css.animationName==='dim' && css.playState==='paused');
css.cancel();source.className='restyled';
check('CSS cancellation survives recascade',source.getAnimations().length===0 &&
    css.currentTime===null && getComputedStyle(source).opacity==='1');
const a=box.animate([{opacity:0,translate:'-100% 0'},{opacity:1,translate:'0% 0'}],
    {duration:1000,fill:'both',id:'slide'});
a.pause();a.currentTime=500;
const style=getComputedStyle(box),r=box.getBoundingClientRect();
check('midpoint opacity',close(Number(style.opacity),.5));
check('individual translate before scale',close(r.x,0) && close(r.width,160));
check('midpoint hit',document.elementFromPoint(2,30)===box);
check('native timeline enumeration',box.getAnimations()[0]===a && a.currentTime===500);
check('computed timing',close(a.effect.getComputedTiming().progress,.5));
a.effect.updateTiming({duration:2000});
check('retiming preserves hold time',a.currentTime===500 && close(a.effect.getComputedTiming().progress,.25));
const next=()=>new Promise(resolve=>requestAnimationFrame(resolve));
(async()=>{
    const completed=new Promise(resolve=>a.onfinish=ev=>{order.push('event');check('finish event',ev.isTrusted && ev.currentTime===2000);resolve();});
    a.finished.then(()=>order.push('promise'));
    a.finish();await completed;
    check('promise before finish event',order.join(',')==='promise,event');
    const cancelled=new Promise(resolve=>a.oncancel=ev=>{check('cancel event',ev.isTrusted && ev.currentTime===null);resolve();});
    a.cancel();await cancelled;
    check('underlying style restored',close(Number(getComputedStyle(box).opacity),.6) && close(box.getBoundingClientRect().x,40));
    for(let i=0;i<100;++i)box.animate({opacity:[0,1]},200).cancel();
    await next();await next();
    check('no residual animation',document.getAnimations().length===0 && a.playState==='idle');
    const kf=new KeyframeEffect(box,[{offset:'calc(0.5)',backgroundColor:'rgb(1,2,3)',border:'pink'}]).getKeyframes();
    check('calc offset and CSSOM serialization',kf.length===1 && kf[0].offset===0.5 && kf[0].backgroundColor==='rgb(1, 2, 3)' && kf[0].border==='pink');
    let trFired=false;
    box.addEventListener('transitionrun',()=>{trFired=true;});
    box.style.transition='opacity 10s';getComputedStyle(box).opacity;
    box.style.opacity='0.2';
    const cover=box.animate({opacity:[0,1]},10000);
    await cover.ready;await next();
    check('animate suppresses CSS transition',!trFired);
    cover.cancel();box.style.transition='';box.style.opacity='';
    let removed=false;
    const f1=box.animate({opacity:1},{duration:1,fill:'forwards'});
    const f2=box.animate({opacity:1},{duration:1,fill:'forwards'});
    f1.onremove=ev=>{removed=ev.isTrusted;};
    await f1.finished;await f2.finished;await next();
    check('auto-removal of replaced forwards animation',removed && f1.replaceState==='removed' && f2.replaceState==='active' && box.getAnimations().length===1 && box.getAnimations()[0]===f2);
    f1.persist();
    const afterPersist=box.getAnimations();
    check('persist restores composite order',f1.replaceState==='persisted' && afterPersist.length===2 && afterPersist[0]===f1 && afterPersist[1]===f2);
    f1.cancel();f2.cancel();
    const pb=box.animate({opacity:[1,0]},{duration:1,pseudoElement:'::before',fill:'both'});
    const pa=box.animate({opacity:[1,0]},{duration:1,pseudoElement:'::after',fill:'both'});
    await pb.finished;await pa.finished;await next();
    check('distinct pseudo-elements do not replace',pb.replaceState==='active' && pa.replaceState==='active');
    pb.cancel();pa.cancel();
    console.log('ASTER_WEB_MOTION='+JSON.stringify(checks));
})().catch(e=>console.error(String(e)));
</script>"""


def main():
    binary, fonts, *extra = sys.argv[1:]
    binary, fonts = Path(binary), Path(fonts)
    with tempfile.TemporaryDirectory() as temp:
        app = Path(temp)
        (app/'index.html').write_text(PAGE)
        shutil.copyfile(fonts/'NotoSans-Regular.ttf', app/'NotoSans-Regular.ttf')
        proc = subprocess.run([binary.resolve(), *extra, '--app', app, '--run-ms', '1500'],
                              capture_output=True, text=True, timeout=25)
    rows = [json.loads(line) for line in proc.stdout.splitlines() if line]
    results = [row['message'].partition('=')[2] for row in rows if row.get('kind')=='console'
               and row.get('message','').startswith('ASTER_WEB_MOTION=')]
    checks = json.loads(results[0]) if len(results)==1 else []
    if proc.returncode or len(checks)!=18 or not all(ok for _,ok in checks):
        raise SystemExit(proc.stderr + proc.stdout)
    print(f'{len(checks)} playback, geometry and lifecycle checks passed')


if __name__=='__main__':
    main()
