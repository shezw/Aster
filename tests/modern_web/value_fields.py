# Aster | Form editing through native input and submitted pixels | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
from tempfile import TemporaryDirectory

from number_edit import Inputs, fixture
from govuk_task import packet


def tap(actions, x, y):
    for kind in (0, 2):
        record=packet(kind,x,y,actions.time)
        struct.pack_into('<QI',record,24,2,1)  # contact ID and ASTER_POINTER_TOUCH
        actions.stream.extend(record)
        actions.time+=35
        actions.count+=1


def run(binary, backend, fonts, out, export_png):
    width, height = 400, 350
    actions = Inputs()
    actions.time = 230
    actions.click(60, 290)          # unchanged form, shared with both references
    actions.click(178, 64)
    initial = 0
    actions.key('Enter')
    actions.insert('2027-02-29')
    picker = actions.count
    actions.key('Enter')            # invalid draft, editor stays open
    actions.insert('2028-02-29')
    actions.key('Enter')
    date_changed = actions.count
    actions.click(295, 100)         # open Month using the visible indicator
    actions.insert('2030-12')
    actions.key('Escape')
    for y, value in [(100,'2029-01'), (138,'2026-W53'), (175,'23:59:30.125'),
                     (210,'2028-02-29 12:45:00')]:
        actions.click(170,y)
        actions.insert(value)       # start editing from a focused field
        actions.key('Enter')
    actions.click(180,249)
    actions.insert('#FA8072')
    actions.key('Enter')
    color_changed = actions.count
    actions.click(60,290)
    first_save = actions.count
    # Complete a second edit solely on the DEW-compatible on-screen keypad.
    tap(actions,180,174)
    for x,y in [(332,158),(68,158),(68,158),(265,191),(135,158),(68,191)]:
        tap(actions,x,y)            # Clear, 1, 1, colon, 2, 4
    tap(actions,326,300)            # OK
    tap(actions,180,249)
    palette = actions.count
    tap(actions,302,114)            # blue in the visible swatch row
    tap(actions,326,300)
    tap(actions,60,290)
    with TemporaryDirectory() as tmp:
        root=Path(tmp)
        app=root/'app'
        fixture(app,fonts)
        shutil.copyfile(Path(__file__).with_suffix('.html'),app/'index.html')
        events=root/'input.ainp'
        events.write_bytes(actions.stream)
        frames=root/'frames'
        frames.mkdir()
        proc=subprocess.run([binary,'--meditation','--app',app,'--backend',backend,
                             '--viewport',f'{width}x{height}','--budget-mib','unlimited',
                             '--run-ms',str(actions.time+300),'--timed-replay',events,
                             '--replay-checkpoints',frames],text=True,capture_output=True,timeout=25)
        log=proc.stdout+'\n'+proc.stderr
        out.mkdir(parents=True,exist_ok=True)
        (out/'host.log').write_text(log)
        assert proc.returncode==0 and 'video=meditation ' in log and 'exceptions=0 ' in log,log[-3000:]
        rows=[json.loads(s[6:]) for s in log.splitlines() if s.startswith('VISIT ')]
        assert len(rows)==3,log[-3000:]
        base,row,second=rows
        assert base['values']==['2028-02-28','2028-02','2028-W09','10:30','2028-02-28T10:30','#126fa2']
        boxes=[[127,50+37*i,183,29] for i in range(6)]
        assert all(x['boxes']==boxes and x['trusted'] and x['valid'] for x in rows)
        assert base['changes']==[] and base['selections']==[None]*6
        values=['2028-02-29','2029-01','2026-W53','23:59:30.125','2028-02-29T12:45','#fa8072']
        names=['date','month','week','time','local','color']
        assert row['values']==values and row['valid'],row
        assert row['selections']==[None]*6,row
        assert row['changes']==[[event,name,value,True] for name,value in zip(names,values)
                                for event in ('input','change')],row
        touch_values=list(values)
        touch_values[3],touch_values[5]='11:24','#287ac8'
        assert second['values']==touch_values and second['valid'],second
        assert second['changes']==row['changes']+[[e,k,v,True] for k,v in [('time','11:24'),('color','#287ac8')] for e in ('input','change')],second
        screenshots={}
        for number,label in [(initial,'initial'),(picker,'picker'),(date_changed,'edited-date'),
                             (color_changed,'edited-color'),(first_save,'saved'),(palette,'color-picker'),(actions.count,'touch-saved')]:
            raw=(frames/f'{number}.argb').read_bytes()
            assert len(raw)==width*height*4
            if export_png:
                from PIL import Image
                Image.frombytes('RGB',(width,height),raw,'raw','BGRX').save(out/(label+'.png'))
            screenshots[label]=raw
        sample=4*(249*width+165)
        assert screenshots['initial'][sample:sample+3]==bytes([162,111,18])
        assert screenshots['edited-color'][sample:sample+3]==bytes([114,128,250])
        swatch=4*(114*width+302)
        assert screenshots['color-picker'][swatch:swatch+3]==bytes([200,122,40])
        assert screenshots['touch-saved'][sample:sample+3]==bytes([200,122,40])
        def text_pixels(frame):
            return b''.join(frame[4*(width*y+130):4*(width*y+250)] for y in range(55,75))
        assert text_pixels(screenshots['initial'])!=text_pixels(screenshots['edited-date'])
        assert screenshots['initial']!=screenshots['picker']
        (out/'result.json').write_text(json.dumps(rows,indent=2)+'\n')
        print(backend,'three submissions, 16 trusted events, touch keypad and paint passed')


def reference(binary,engine,out):
    from effects.run import ROOT, reference_inputs
    out=out.resolve()
    out.mkdir(parents=True,exist_ok=True)
    html=Path(__file__).with_suffix('.html').resolve()
    actions=[(500,'down',60,290),(540,'up',60,290)]
    steps=out/'actions.json'
    steps.write_text(json.dumps(reference_inputs(engine,actions,[(250,'initial'),(800,'saved')])))
    cmd=([binary,html.as_uri(),'--actions',steps,'--background'] if engine=='webkit'
         else ['node',ROOT/'tools/chromium_reference.mjs',binary,html.as_uri(),steps])
    p=subprocess.run(cmd,capture_output=True,text=True,timeout=40,
                     env=dict(os.environ,ASTER_REFERENCE_FRAMES=str(out),ASTER_REFERENCE_VIEWPORT='400x350'))
    (out/'host.log').write_text(p.stdout+'\n'+p.stderr)
    assert p.returncode==0,p.stderr[-1200:]
    if engine=='webkit':assert 'presentation=background visible=0' in p.stderr
    row=json.loads(p.stdout)['results']
    assert row['valid'] and row['trusted'] and len(row['values'])==6,row
    (out/'result.json').write_text(json.dumps(row,indent=2)+'\n')
    print(engine,row['values'],row['boxes'])


if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('binary',type=Path)
    parser.add_argument('fonts',type=Path)
    parser.add_argument('backend',choices=['cairo','thorvg','blink','webkit'])
    parser.add_argument('out',type=Path)
    parser.add_argument('--png',action='store_true',help='also export checkpoint PNGs (Pillow)')
    args=parser.parse_args()
    if args.backend in ('blink','webkit'):
        reference(args.binary.resolve(),args.backend,args.out)
    else:
        run(args.binary.resolve(),args.backend,args.fonts.resolve(),args.out,args.png)
