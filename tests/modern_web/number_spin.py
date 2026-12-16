# Aster | Presented spin-button geometry, pointer capture and trusted form events
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
from pathlib import Path
import shutil
import struct
from tempfile import TemporaryDirectory

from govuk_task import packet
from number_edit import Inputs, fixture, run


def check(binary, fonts, backend, work):
    app = work / 'app'
    fixture(app, fonts)
    shutil.copyfile(Path(__file__).with_suffix('.html'), app/'index.html')
    frames = work/'frames'
    frames.mkdir(exist_ok=True)
    keys = Inputs()
    checkpoints = {}
    def point(kind, x, y, held=False):
        record = packet(kind, x, y, keys.time)
        struct.pack_into('<Ii', record, 36, int(held or kind==0), -1 if kind==1 else 0)
        event = ['mousePressed','mouseMoved','mouseReleased'][kind]
        keys.add(record,'Input.dispatchMouseEvent',type=event,x=x,y=y,button='none' if kind==1 else 'left',
                 buttons=int(held or kind==0),clickCount=0 if kind==1 else 1)
    def click(x,y):
        point(1,x,y);point(0,x,y);point(2,x,y)
    def mark(n):
        keys.key('F'+str(n),111+n)
    def snap(name):
        checkpoints[name] = keys.count
        keys.reference.append({'snapshot':name})
        keys.key('Shift',16)

    point(1,225,48);snap('idle')
    point(1,191,18);point(1,192,19);snap('hover')
    point(0,192,19);snap('pressed');point(2,192,19);mark(1)
    point(0,192,19)
    keys.time+=740
    point(1,80,19,True)
    keys.time+=140
    point(1,192,34,True)
    keys.time+=250
    point(2,192,34);mark(2)
    click(192,19);mark(3)
    click(192,19);keys.key('ArrowUp',38);mark(4)
    click(192,19);mark(5)
    snap('css-hidden');click(192,19);mark(6)
    click(192,67);keys.key('ArrowUp',38)
    click(192,111);click(192,155)
    point(1,35,192);point(1,36,193);snap('rtl');point(0,36,193);point(2,36,193);click(36,212)
    mark(7)
    click(192,19);keys.time+=650;mark(8)
    mark(9)
    click(40,68);keys.key('End',35);mark(10);snap('scrolled')
    click(192,63);mark(11)
    (work/'actions.json').write_text(json.dumps(keys.reference))
    log = run(binary, app, backend, keys, work, '--replay-checkpoints', frames)
    stages = json.loads(next(s[11:] for s in log.splitlines() if s.startswith('SPINRESULT ')))
    overflow = json.loads(next(s.split(' ',1)[1] for s in log.splitlines() if s.startswith('SPINOVERFLOW ')))
    left, scroll_width, client_width, value = overflow
    assert left > 100 and scroll_width > client_width and value == '0.2', overflow
    (work/'overflow.json').write_text(json.dumps(overflow))
    (work/'events.json').write_text(json.dumps(stages,indent=2))
    def events(stage):
        return stages[stage]['events']
    def typed(stage, name):
        return [r for r in events(stage) if r[1]==name]
    single = [r[1] for r in events('single')]
    assert single == ['pointerdown','mousedown','focus','beforeinput','input','gotpointercapture','pointerup',
                      'mouseup','change','lostpointercapture','click'],single
    before = typed('single','beforeinput')[0]
    assert before[2:6]==['10','insertText','10.5',True] and typed('single','input')[0][2]=='10.5'
    held = typed('held','input')
    numbers = [float(r[2]) for r in held]
    assert len(held)>=7 and numbers[0]==10.5 and max(numbers)>11.5 and numbers[-1]<max(numbers),numbers
    assert all(abs(b-a)==.5 for a,b in zip(numbers,numbers[1:]))
    assert len(typed('held','change'))==1 and typed('held','change')[0][2]==held[-1][2]
    # The default action arms the timer before dispatching the initial input.
    # Time spent in that first input handler is already part of the hold delay.
    press_time = typed('held','mousedown')[0][6]
    initial_delay = held[1][6] - press_time
    assert 490 <= initial_delay < 850, (press_time, held)
    assert all(b[6] - a[6] >= 45 for a,b in zip(held[1:],held[2:])),held
    for stage in ['limit','cancelled','mousedown','hidden']:
        assert not typed(stage,'input') and not typed(stage,'change'), (stage,events(stage))
    assert not typed('limit','beforeinput') and len(typed('cancelled','beforeinput'))==2
    assert not typed('mousedown','beforeinput') and not typed('hidden','beforeinput')
    assert [(r[0],r[2]) for r in typed('controls','input')]==[('flat','11'),('flat','12'),('rtl','9'),('rtl','8')]
    assert len(typed('removed','input'))==1 and len(stages['removed']['values'])==4
    assert all(r[5] for s in stages.values() for r in s['events'])

    (work/'checkpoints.json').write_text(json.dumps(checkpoints))
    idle_bg, hover_bg, pressed_bg, outline = (253,253,252), (233,236,234), (47,105,115), (215,220,216)
    for name,idx in checkpoints.items():
        raw = (frames/f'{idx}.argb').read_bytes()
        assert len(raw)==240*228*4
        def pixel(x,y):
            i=4*(y*240+x)
            return tuple(raw[i:i+3][::-1])
        # Porcelain stepper sits flush inside the 196x32 padding box (width 26).
        x,y = ((22,186) if name=='rtl' else (180,54) if name=='scrolled' else (180,10))
        width=26;height=32
        if name == 'css-hidden':
            # Avoid the 6px rounded corners; the entire stepper interior must be bare focused #fdfdfc.
            patch=[pixel(i,j) for j in range(y+4,y+height-4) for i in range(x,x+width-4)]
            assert all(rgb==idle_bg for rgb in patch),(backend,name,set(patch))
            continue
        rtl = (name == 'rtl')
        top = pressed_bg if name=='pressed' else hover_bg if name in ('hover','rtl') else idle_bg
        assert pixel(x+3,y+3)==top and pixel(x+3,y+height-4)==idle_bg,(backend,name,pixel(x+3,y+3),pixel(x+3,y+height-4))
        vdiv_x = x+width-1 if rtl else x
        hdiv_y = y+height//2
        assert pixel(vdiv_x,y+8)==outline and pixel(x+8,hdiv_y)==outline,(backend,name,pixel(vdiv_x,y+8),pixel(x+8,hdiv_y))
        for down in (False,True):
            r0,r1 = (hdiv_y+1,y+height-2) if down else (y+2,hdiv_y)
            bg = idle_bg if down else top
            spans=[]
            for j in range(r0,r1):
                xs=[i for i in range(x+2,x+width-2) if pixel(i,j)!=bg]
                if xs:
                    spans.append(max(xs)-min(xs)+1)
            assert len(spans)>=3 and max(spans)>=7 and (spans[0]>spans[-1] if down else spans[-1]>spans[0]),(backend,name,down,spans)
        if name == 'idle':
            # Confirm display:none (#css) and readonly (#locked) draw no stepper at all.
            for hidden_y in (98, 142):
                hidden_patch=[pixel(i,j) for j in range(hidden_y+4,hidden_y+height-4) for i in range(180,202)]
                assert all(rgb==hover_bg for rgb in hidden_patch),(backend,hidden_y,set(hidden_patch))
    print(f'{backend}: spin button, hold ({len(held)} input, one change), cancellation, RTL, styles, detach and six frames passed')


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('binary',type=Path)
    p.add_argument('fonts',type=Path)
    p.add_argument('backend')
    p.add_argument('--output',type=Path)
    args=p.parse_args()
    with TemporaryDirectory() as tmp:
        check(args.binary.resolve(),args.fonts.resolve(),args.backend,args.output or Path(tmp))
