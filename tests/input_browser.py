# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Actual Chromium input default-action witnesses, driven over CDP."""
import argparse,json,subprocess,tempfile
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('chromium');p.add_argument('output',type=Path);args=p.parse_args()
root=Path(__file__).resolve().parent
with tempfile.TemporaryDirectory(prefix='aster-native-browser-') as tmp:
    app=Path(tmp);actions=[]
    def evaluate(source):actions.append(dict(method='Runtime.evaluate',params=dict(expression=source,returnByValue=True)))
    def mouse(kind,x,buttons=0,button='none'):
        actions.append(dict(method='Input.dispatchMouseEvent',params=dict(type=kind,x=x,y=15,button='left' if kind=='mouseMoved' and buttons else button,buttons=buttons,clickCount=1 if button!='none' else 0)))
    def key(kind,key,code):actions.append(dict(method='Input.dispatchKeyEvent',params=dict(type=kind,key=key,code=code,text='\r' if key=='Enter' and kind=='keyDown' else '',windowsVirtualKeyCode={'Enter':13,'Tab':9,' ':32}[key])))
    setup="""
var a=document.getElementById('a'),b=document.getElementById('b'),rows=[];
var __inputTrace=[];
for(const type of ['pointerdown','pointermove','pointerup','pointercancel','gotpointercapture','lostpointercapture','mousedown','mouseup','click','focus','blur','pointerover','pointerout'])
 document.addEventListener(type,e=>rows.push({type:e.type,id:e.target.id,pid:e.pointerId,primary:e.isPrimary,pt:e.pointerType,detail:e.detail,cls:e.constructor.name,trusted:e.isTrusted,x:e.clientX,ox:e.offsetX}),true);
function has(type,id){return rows.some(r=>r.type===type&&r.id===id);}
function save(name){__inputTrace.push({name,rows});rows=[];}
globalThis.__inputReady=true;
"""
    (app/'test.js').write_text((root/'wpt_sync_harness.js').read_text()+setup)
    (app/'index.html').write_text('<!doctype html><style>body{margin:0}#bar{display:flex}button{box-sizing:border-box;width:80px;height:40px;border:0;margin:0;padding:0}#s{width:240px;height:80px;overflow:auto}#child{height:400px}</style><div id=bar><button id=a>A</button><button id=b>B</button><button disabled>C</button></div><div id=s><div id=child>Scroll</div></div><script src=test.js></script>')
    mouse('mouseMoved',20);mouse('mousePressed',20,1,'left');mouse('mouseReleased',20,0,'left')
    evaluate("test(()=>{assert_equals(document.activeElement,a);const r=rows.find(r=>r.type==='click');assert_equals(r.cls,'PointerEvent');assert_equals(r.pt,'mouse');assert_equals(r.x,20);assert_equals(r.ox,20);assert_equals(r.detail,1);assert_true(rows.every(r=>r.trusted));},'Mouse activation, trusted fields and focus');save('mouse');")
    key('keyDown','Tab','Tab');key('keyUp','Tab','Tab');key('keyDown','Enter','Enter');key('keyUp','Enter','Enter')
    evaluate("test(()=>{assert_equals(document.activeElement,b);const r=rows.find(r=>r.type==='click');assert_equals(r.pid,-1);assert_equals(r.pt,'');assert_equals(r.detail,0);},'Tab and Enter button activation');save('keyboard');")
    key('keyDown',' ','Space')
    evaluate("test(()=>{assert_true(b.matches(':active'));assert_false(has('click','b'));},'Space waits for release');")
    key('keyUp',' ','Space')
    evaluate("test(()=>{assert_false(b.matches(':active'));assert_true(has('click','b'));},'Space release activates');save('space');a.onpointerdown=e=>{a.setPointerCapture(e.pointerId);};")
    mouse('mousePressed',20,1,'left');mouse('mouseMoved',100,1);mouse('mouseReleased',100,0,'left')
    evaluate("test(()=>{assert_true(has('gotpointercapture','a'));assert_true(has('pointermove','a'));assert_true(has('lostpointercapture','a'));assert_true(has('click','a'));assert_true(has('pointerover','b'));assert_equals(document.elementFromPoint(100,15),b);},'Capture, click target and release boundary');save('capture');a.onpointerdown=null;b.onpointerdown=e=>e.preventDefault();")
    mouse('mousePressed',100,1,'left');mouse('mouseReleased',100,0,'left')
    evaluate("test(()=>{assert_false(has('mousedown','b'));assert_false(has('mouseup','b'));assert_true(has('click','b'));},'Cancelled pointerdown suppresses compatibility mouse events but permits click');save('cancelled');b.onpointerdown=null;")
    actions.append(dict(method='Emulation.setTouchEmulationEnabled',params=dict(enabled=True,maxTouchPoints=2)))
    def touch(kind,points):actions.append(dict(method='Input.dispatchTouchEvent',params=dict(type=kind,touchPoints=[dict(id=i,x=x,y=15) for i,x in points])))
    touch('touchStart',[(11,20)]);touch('touchStart',[(11,20),(12,100)])
    evaluate("var downs=rows.filter(r=>r.type==='pointerdown'&&r.pt==='touch');test(()=>{assert_equals(downs.length,2);assert_true(downs[0].primary);assert_false(downs[1].primary);assert_not_equals(downs[0].pid,downs[1].pid);assert_true(a.hasPointerCapture(downs[0].pid));assert_true(b.hasPointerCapture(downs[1].pid));},'Two touches have distinct ids and implicit capture');")
    touch('touchMove',[(11,24),(12,104)])
    touch('touchCancel',[])
    evaluate("test(()=>{assert_true(has('gotpointercapture','a'));assert_true(has('gotpointercapture','b'));assert_true(has('pointercancel','a'));assert_true(has('pointercancel','b'));assert_true(has('lostpointercapture','a'));assert_true(has('lostpointercapture','b'));},'Multitouch capture and cancel release');save('touch');__wptFinished=true;")
    (app/'driver.json').write_text(json.dumps(actions))
    run=subprocess.run(['node',str(root.parent/'tools/chromium_reference.mjs'),args.chromium,(app/'index.html').as_uri(),str(app/'driver.json')],capture_output=True,text=True,check=True,timeout=40)
    report=json.loads(run.stdout);args.output.parent.mkdir(parents=True,exist_ok=True);args.output.write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n')
    failures=[r for r in report['results'] if not r['passed']];print(json.dumps(dict(tests=len(report['results']),failures=failures)))
    raise SystemExit(bool(failures))
