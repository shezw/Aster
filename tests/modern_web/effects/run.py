# Aster | A S T E R | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Capture each frozen visual case from a real engine; save region and state evidence."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from PIL import Image, ImageDraw

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE.parent))
from govuk_task import packet

ROI = (0, 0, 340, 170)
ANCHOR = (310, 210)
FONTS = ('NotoSans-Regular.ttf', 'NotoSansCJKsc-Regular.otf', 'NotoNaskhArabic-Regular.ttf')


def cases():
    items = {}
    for file in ['layout', 'painting', 'controls', 'motion']:
        parts = re.split(r'<!-- (\d\d) ([\w-]+) -->', (HERE/(file+'.html')).read_text())[1:]
        for number, slug, markup in zip(parts[::3], parts[1::3], parts[2::3]):
            assert int(number) not in items
            items[int(number)] = slug, markup
    assert sorted(items) == list(range(1, 41))
    return items


def scenario(n):
    """Times relative to the first replayed move. Samples include state before input."""
    actions = [(0, 'move', 355, 240)]
    shots = [(370, 'initial')]
    def click(t, x, y):
        actions.extend([(t, 'down', x, y), (t+65, 'up', x, y)])
    if n in (4, 12, 18, 22, 28, 38):
        actions.append((520, 'wheel', 80, 55, 400 if n==12 else 62))
        if n==28:
            shots.append((840,'inner'))
            actions.append((1040, 'wheel', 178, 97, 55))
    elif n in (11, 39):
        click(505, *ANCHOR)
        if n==39:
            shots.append((870,'loaded'))
            click(1000,74,82)
    elif n==23:
        actions.extend([(500,'key','Tab'),(920,'key','Tab')])
        shots.append((760,'first'))
    elif n==24:
        click(490,100,25)
        actions.extend([(740,'preedit','拼音'),(1180,'commit','拼音')])
        shots.append((1010,'composition'))
    elif n==25:
        actions.extend([(520,'down',19,30),(790,'drag',110,30),(980,'drag',179,30),(1140,'up',179,30)])
        shots.append((960,'selection'))
    elif n==26:
        click(510,27,26)
        shots.append((800,'checked'))
        click(920,150,27)
    elif n==27:
        click(510,50,29)
        shots.append((850,'open'))
        click(960,50,29)
    elif n==29:
        actions.extend([(510,'down',54,35),(750,'drag',119,35),(980,'drag',183,35),(1150,'up',183,35)])
        shots.append((920,'dragging'))
    elif n==30:
        actions.extend([(485,'move',56,37),(800,'down',56,37),(1120,'up',56,37),
                        (1300,'move',355,240),(1510,'touch',56,37),(1810,'cancel',56,37)])
        shots.extend([(675,'hover'),(990,'pressed'),(1720,'touch')])
    elif 31<=n<=37 or n==40:
        click(500,*ANCHOR)
        shots.extend([(820,'quarter'),(1070,'half'),(1320,'three-quarters'),(1650,'end')])
        if n==34: click(1030,*ANCHOR)
        if n==35: actions.append((970,'resize',390,480))
        if n==40: click(1030,112,30)
    if len(actions)>1:
        shots.append((max(max(a[0] for a in actions)+330, shots[-1][0]+200),'final'))
    return sorted(actions), sorted(shots)


def assets(app, args):
    for name, source in [(n,args.fonts/n) for n in FONTS]+[('bold.ttf',args.bold),('weight-regular.ttf',args.regular)]:
        try: os.link(source, app/name)
        except OSError: shutil.copyfile(source, app/name)
    im=Image.new('RGB',(150,55))
    draw=ImageDraw.Draw(im)
    for i,c in enumerate(['#c96543','#e4b551','#438a68','#3776a2','#825c8d']):
        draw.rectangle((i*30,0,i*30+29,54), fill=c)
    im.save(app/'bands.png')
    (app/'icon.svg').write_text('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 32 32"><circle cx="16" cy="16" r="13" fill="#326b92" fill-opacity=".7"/><path d="M9 16l5 5 9-12" fill="none" stroke="white" stroke-width="3"/></svg>')


def record(action):
    t, kind, *args=action
    if kind=='key':
        data=bytearray()
        for k,dt in [(5,0),(6,35)]:
            buf=packet(k,0,0,t+dt)
            key=args[0].encode('ascii')
            if len(key)>=32:raise ValueError('key is too long for input record')
            for offset in [92,124]: buf[offset:offset+len(key)]=key
            data.extend(buf)
        return data
    if kind in ('preedit','commit'):
        data=bytearray()
        kinds=[8,9] if kind=='preedit' else [10]
        for k in kinds:
            encoded=b'' if k==8 else args[0].encode()
            buf=packet(k,0,0,t)
            buf.extend(encoded)
            struct.pack_into('<I',buf,4,len(buf))
            struct.pack_into('<I',buf,88,len(encoded))
            data.extend(buf)
        return data
    k={'down':0,'move':1,'drag':1,'up':2,'cancel':3,'wheel':4,'touch':0,'resize':13}[kind]
    buf=packet(k,args[0],args[1],t)
    if kind=='wheel': struct.pack_into('<f',buf,56,args[2])
    if kind=='resize': struct.pack_into('<II',buf,64,*args)
    if kind=='drag': struct.pack_into('<I',buf,36,1)
    if kind in ('touch','cancel'):
        struct.pack_into('<Q',buf,24,2)
        struct.pack_into('<I',buf,32,1)
    return buf


def reference_inputs(engine, actions, shots):
    steps=[]
    for t,kind,*a in sorted(actions+[(t,'snapshot',name) for t,name in shots]):
        if engine=='webkit':
            if kind in ('touch','cancel'): continue  # No touch surface in desktop WKWebView.
            steps.extend([['at',t],[kind,*a]])
            continue
        steps.append({'at':t})
        if kind=='snapshot':
            steps.append({'snapshot':a[0]});continue
        if kind=='key':
            for event in ('rawKeyDown','keyUp'):
                key=a[0]
                params=dict(type=event,key=key,code=key,windowsVirtualKeyCode={'Tab':9,'Escape':27,'Enter':13}[key])
                if key=='Enter' and event=='rawKeyDown':params.update(type='keyDown',text='\r')
                steps.append(dict(method='Input.dispatchKeyEvent',params=params))
        elif kind=='preedit':
            steps.append(dict(method='Input.imeSetComposition',params=dict(text=a[0],selectionStart=2,selectionEnd=2)))
        elif kind=='commit':
            steps.append(dict(method='Input.insertText',params=dict(text=a[0])))
        elif kind=='resize':
            steps.append(dict(method='Emulation.setDeviceMetricsOverride',params=dict(width=a[0],height=a[1],deviceScaleFactor=1,mobile=False)))
        elif kind in ('touch','cancel'):
            steps.append(dict(method='Input.dispatchTouchEvent',params=dict(type='touchStart' if kind=='touch' else 'touchCancel',
                touchPoints=[dict(x=a[0],y=a[1],id=2)] if kind=='touch' else [])))
        else:
            typ={'move':'mouseMoved','drag':'mouseMoved','down':'mousePressed','up':'mouseReleased','wheel':'mouseWheel'}[kind]
            params=dict(type=typ,x=a[0],y=a[1])
            if kind=='wheel': params.update(deltaX=0,deltaY=a[2])
            if kind in ('up','down','drag'): params.update(button='left',buttons=int(kind!='up'),clickCount=1)
            steps.append(dict(method='Input.dispatchMouseEvent',params=params))
    return steps


def crop_frame(image, size, path):
    width,height=image.size
    if width % size[0] or height % size[1] or width//size[0] != height//size[1]:
        raise ValueError(f'unexpected capture size {image.size} for {size}')
    scale=width//size[0]
    image=image.convert('RGB')
    marker=image.getpixel((12*scale,182*scale))
    modal=path.parent.name.startswith('27-') and all(abs(a-b)<=2 for a,b in zip(marker,(113,76,150)))
    if marker != (135,82,175) and not modal:
        raise ValueError('screen does not contain the calibration block')
    region=image.crop(tuple(x*scale for x in ROI))
    if scale!=1: region=region.resize(ROI[2:],Image.Resampling.LANCZOS)
    region.save(path)


def aster_captures(trace, shots, output, retain_motion, expected_input):
    first=None
    prev=None
    idx=0
    times=[]
    motion=[]
    inputs=[]
    with trace.open('rb') as stream:
        while line:=stream.readline():
            fields=line.split()
            t=int(fields[1])/1e6
            if fields[0]==b'I':
                if first is None:first=t
                inputs.append(int(fields[2]))
                continue
            if fields[0]!=b'F':raise ValueError('invalid frame trace')
            size=tuple(map(int,fields[2:]))
            data=stream.read(size[0]*size[1]*4)
            if len(data)!=size[0]*size[1]*4:raise ValueError('incomplete frame')
            if first is not None:
                while idx<len(shots) and first+shots[idx][0]<t:
                    if prev is None: raise ValueError('missing first frame')
                    crop_frame(prev,prev.size,output/(shots[idx][1]+'.png'));idx+=1
                times.append(round(t-first,2))
            prev=Image.frombytes('RGBA',size,data,'raw','BGRA')
            if retain_motion:motion.append((t,prev.crop(ROI).convert('RGB')))
        if first is None or prev is None or inputs!=expected_input:raise ValueError('incomplete timed input or frame')
        while idx<len(shots):
            crop_frame(prev,prev.size,output/(shots[idx][1]+'.png'));idx+=1
    if motion:
        last=first+shots[-1][0]+350
        delays=[max(1,round(end-begin)) for begin,end in zip([t for t,_ in motion],[t for t,_ in motion[1:]]+[last])]
        images=[im for _,im in motion]
        images[0].save(output/'motion.webp',save_all=True,append_images=images[1:],lossless=True,duration=delays,loop=0)
        telemetry=[{'ms':round(t-first,2),'rgb_sha256':hashlib.sha256(im.tobytes()).hexdigest()} for t,im in motion]
        (output/'motion.json').write_text(json.dumps(telemetry,indent=2)+'\n')
    return times


def run(args, app, root, case, markup, size, sequence=None):
    actions,shots=scenario(case) if sequence is None else sequence
    engine=args.engine
    host_mode=getattr(args, 'host', None)
    if host_mode is None:
        host_mode='headless' if getattr(args, 'headless', False) else 'meditation'
    stem=f'{case:02d}-{size[0]}'
    out=args.out/stem
    out.mkdir(parents=True,exist_ok=True)
    page=app/'index.html'
    end=shots[-1][0]+350
    html=(HERE/'page.html').read_text().replace('@@CASE@@',markup)
    html=html.replace('[200,850,1650,2150]',f'[{end-120}]')
    if args.inject:
        if case==3: html+='<style>#cards{position:relative;left:9px}</style>'
        elif case==12: html+='<style>footer{visibility:hidden}</style>'
        elif case==31: html+='<style>#page,#bar{transition:none}</style>'
        elif case==27: html=html.replace('.showModal()', '.show()')+'<style>dialog{pointer-events:none}</style>'
        else: raise ValueError('no injected fault defined for this case')
    page.write_text(html)
    env=dict(os.environ,ASTER_REFERENCE_VIEWPORT=f'{size[0]}x{size[1]}',ASTER_REFERENCE_FRAMES=str(out.resolve()))
    if engine in ('cairo','thorvg'):
        rec=root/'input.ainp'; stream=b''.join(record(a) for a in actions);rec.write_bytes(stream)
        expected_input=[];offset=0
        while offset<len(stream):
            length,kind=struct.unpack_from('<II',stream,offset+4)
            expected_input.append(kind);offset+=length
        trace=root/'frames.bin'
        cmd=[args.binary,'--app',app,'--backend',engine,'--viewport',env['ASTER_REFERENCE_VIEWPORT'],
             '--budget-mib','unlimited','--timed-replay',rec,'--frame-trace',trace,'--run-ms',str(end+80)]
        if host_mode != 'window':
            cmd.append('--' + host_mode)
    else:
        driver=root/'actions.json'; driver.write_text(json.dumps(reference_inputs(engine,actions,shots)))
        cmd=(['node',ROOT/'tools/chromium_reference.mjs',args.binary,page.as_uri(),driver] if engine=='blink'
             else [args.binary,page.as_uri(),'--actions',driver])
        if engine=='webkit':
            cmd.append('--show-window' if host_mode=='window' else '--background')
    p=subprocess.run(cmd,capture_output=True,text=True,errors='replace',env=env,timeout=36)
    (out/'host.log').write_text(p.stdout+'\n'+p.stderr)
    if engine=='webkit' and host_mode!='window' and 'WEBKIT_HOST presentation=background visible=0' not in p.stderr:
        raise ValueError('expected a background WebKit reference')
    host=re.search(r'^status=ok exceptions=(\d+)',p.stdout,re.M) if engine in ('cairo','thorvg') else None
    if p.returncode and not (p.returncode==1 and host and int(host[1])):
        raise RuntimeError(f'host returned {p.returncode}: '+(p.stderr or p.stdout)[-500:])
    if engine in ('cairo','thorvg'):
        if host_mode == 'meditation' and 'video=meditation ' not in p.stdout:
            raise ValueError('expected a Meditation framebuffer submission')
        samples=[json.loads(line[13:]) for line in p.stderr.splitlines() if line.startswith('EFFECT_STATE ')]
        if not samples:raise ValueError('missing page observation')
        times=aster_captures(trace,shots,out,args.motion,expected_input)
        observed=samples[-1]
    else:
        observed=json.loads(p.stdout)['results']
        times=None
        for t,name in shots:
            dims=(390,480) if case==35 and t>970 else size
            with Image.open(out/(name+'.png')) as image: crop_frame(image,dims,out/(name+'.png'))
    return dict(scene=case,viewport=size,frames=[s[1] for s in shots],observed=observed,
                submitted_ms=times,page_errors=[line[4:] for line in p.stderr.splitlines() if line.startswith('JS: ')],markup_sha256=hashlib.sha256(html.encode()).hexdigest())


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('engine',choices=('cairo','thorvg','blink','webkit'))
    p.add_argument('binary',type=Path)
    p.add_argument('out',type=Path)
    p.add_argument('--fonts',type=Path,required=True)
    p.add_argument('--regular',type=Path,required=True)
    p.add_argument('--bold',type=Path,required=True)
    p.add_argument('--cases',nargs='+',type=int)
    host=p.add_mutually_exclusive_group()
    host.add_argument('--host', choices=('meditation','window','headless'), default='meditation',
                      help='Aster presentation host (default: meditation)')
    host.add_argument('--headless', dest='host', action='store_const', const='headless',
                      help=argparse.SUPPRESS)
    p.add_argument('--motion',action='store_true',help='retain the Aster region at every window submission with its time')
    p.add_argument('--inject',action='store_true',help='run visual negative controls 3,12,27,31')
    p.add_argument('--widths',nargs='+',type=int,default=[800])
    args=p.parse_args()
    data=cases(); args.binary=args.binary.resolve()
    args.out.mkdir(parents=True,exist_ok=True)
    index=args.out/'capture.json'
    results=json.loads(index.read_text()) if index.exists() and args.cases else {}
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp); app=root/'app'; app.mkdir(); assets(app,args)
        (args.out/'fonts.json').write_text(json.dumps({f.name:hashlib.sha256(f.read_bytes()).hexdigest()
            for f in sorted(app.iterdir()) if f.suffix in ('.ttf','.otf')},indent=2)+'\n')
        for n in args.cases or ([3,12,27,31] if args.inject else data):
            slug,markup=data[n]
            for width in args.widths:
                key=f'{n:02d}-{width}'
                try:
                    row=run(args,app,root,n,markup,(width,{390:844,800:480,1366:768}[width]))
                except (OSError,ValueError,RuntimeError,subprocess.SubprocessError) as e:
                    row={'error':str(e)}
                results[key]=dict(slug=slug,**row)
                print(key,slug,row.get('error','captured'),flush=True)
        (args.out/'capture.json').write_text(json.dumps(results,ensure_ascii=False,indent=2)+'\n')
    return int(any('error' in row for row in results.values()))


if __name__=='__main__':sys.exit(main())
