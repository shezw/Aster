# Aster | A S T E R | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Replay the public Excalidraw task in Meditation and inspect presented pixels."""
import argparse
import json
import math
import re
import struct
import subprocess
import tempfile
from pathlib import Path
from PIL import Image, ImageChops
from govuk_task import packet

# Reference button and canvas coordinates in CSS pixels at each viewport.
SCENES = {1366: (563,850), 1024: (398,560)}
SELECTOR = 'canvas,.App-toolbar--compact,[data-testid=toolbar-rectangle],[data-testid=button-undo],button[title*=Undo i]'


def pixel_changes(first, second):
    return sum(color != (0, 0, 0) for color in ImageChops.difference(first, second).getdata())


def rectangle_edges(image):
    # Drag corners in roi coordinates are (35,30) and (220,135).
    sides = [(48,25,207,36),(48,129,207,141),(30,43,41,122),(214,43,226,122)]
    return [sum(max(pixel)<130 for pixel in image.crop(side).getdata()) for side in sides]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('binary','app','ca','output'):
        parser.add_argument(name,type=Path)
    parser.add_argument('--backend',choices=('roman','cairo','thorvg'),default='cairo')
    display = parser.add_mutually_exclusive_group()
    display.add_argument('--window', action='store_true', help='use the desktop window for explicit window testing')
    display.add_argument('--meditation', dest='window', action='store_false', help='use the offscreen buffer (default)')
    parser.set_defaults(window=False)
    parser.add_argument('--keyboard',action='store_true',help='select the rectangle with the R shortcut')
    parser.add_argument('--entry',default='https://excalidraw.com/')
    parser.add_argument('--cache-dir',type=Path)
    parser.add_argument('--settle-ms',type=int,default=6500)
    parser.add_argument('--width',type=int,choices=sorted(SCENES),default=1366)
    args = parser.parse_args()
    size=(args.width,768)
    center,canvas_left=SCENES[args.width]
    tool_center=(center,38)
    tool=(center-18,20,center+18,56)
    roi=(canvas_left,420,canvas_left+270,595)
    pixel_sizes={}
    args.output.mkdir(parents=True,exist_ok=True)
    start = args.settle_ms
    # First record anchors the clock. The host captures a frame before each down.
    stream = bytearray(packet(1,25,100,0))
    if args.keyboard:
        for kind,dt in ((5,0),(6,100)):
            record=packet(kind,0,0,start+dt)
            record[92:93]=b'r'
            record[124:128]=b'KeyR'
            stream.extend(record)
        tool_events=[]
    else:
        tool_events=[(0,*tool_center,0,1),(2,*tool_center,100,0)]
    for kind,x,y,dt,buttons in [*tool_events,(1,canvas_left,400,550,0),
            (0,canvas_left+35,450,1300,1),(1,canvas_left+90,485,1480,1),(1,canvas_left+220,555,1680,1),(2,canvas_left+220,555,1820,0),
            (0,130,734,3300,1),(2,130,734,3400,0)]:
        record = packet(kind,x,y,start+dt)
        struct.pack_into('<I',record,36,buttons)
        stream.extend(record)
    replay = args.output/'input.ainp'
    replay.write_bytes(stream)
    with tempfile.TemporaryDirectory() as tmp:
        command=[args.binary,'--app',args.app,'--entry',args.entry,'--ca',args.ca,
                 '--backend',args.backend,'--viewport',f'{args.width}x768','--budget-mib','unlimited',
                 '--deny-remote-local','--timed-replay',replay,'--replay-checkpoints',tmp,
                 '--run-ms',str(start+5200),'--trace-boxes',SELECTOR]
        if not args.window:command.append('--meditation')
        if args.cache_dir:command.extend(['--cache-dir',args.cache_dir])
        proc = subprocess.run(command,capture_output=True,timeout=start/1000+65)
        log = (proc.stderr+proc.stdout).decode(errors='replace')
        (args.output/'session.log').write_text(log)
        frames = {}
        for i,name in ((1,'entry'),(4,'selected'),(8,'drawn'),(10,'undone')):
            raw = Path(tmp)/f'{i}.argb'
            if raw.exists():
                pixels=raw.read_bytes()
                # SDL may expose a Retina backing store for this logical window.
                scale=math.sqrt(len(pixels)/(4*size[0]*size[1]))
                physical=tuple(round(v*scale) for v in size)
                if physical[0]*physical[1]*4!=len(pixels):
                    raise ValueError(f'Unexpected capture length {len(pixels)} at {size}')
                pixel_sizes[name]=physical
                frame=Image.frombytes('RGBA',physical,pixels,'raw','BGRA').convert('RGB')
                if physical!=size: frame=frame.resize(size,Image.Resampling.BOX)
                frame.save(args.output/(name+'.png'))
                frames[name]=frame
    hosts = re.findall(r'^status=.*? video=(\w+)', log, re.M)
    if args.window:
        host_ok = bool(hosts) and all(h not in ('headless','meditation','unavailable','dummy','offscreen') for h in hosts)
    else:
        host_ok = hosts == ['meditation']
    report={'viewport':size,'tool_input':'keyboard' if args.keyboard else 'pointer','entry':args.entry,'frame_pixel_sizes':pixel_sizes,'backend':args.backend,'host':hosts,'host_ok':host_ok,'exit':proc.returncode,
            'exceptions':re.findall(r'^JS: ([^\n]+)',log,re.M),'captured':list(frames)}
    if len(frames)==4:
        entry,selected,drawn,undone=(frames[k] for k in ('entry','selected','drawn','undone'))
        initial=selected.crop(roi)
        drawn_region=drawn.crop(roi)
        selected_trace=re.search(r'^checkpoint-begin inputs=4\n(.*?)^checkpoint-end inputs=4$',log,re.M|re.S)
        entry_trace=re.search(r'^checkpoint-begin inputs=1\n(.*?)^checkpoint-end inputs=1$',log,re.M|re.S)
        report['entry_canvas']=bool(entry_trace and 'tag=canvas' in entry_trace[1])
        compact=re.search(r'^window-box tag=div x=([-\d.]+) y=([-\d.]+) w=([-\d.]+) h=([-\d.]+)',entry_trace[1],re.M) if entry_trace else None
        report['compact_toolbar_box']=[float(v) for v in compact.groups()] if compact else None
        mode_matches=(compact is not None and abs(float(compact[3])-514)<=1) if args.width==1024 else compact is None
        rect=re.search(r'window-box tag=button x=([-\d.]+) y=([-\d.]+) w=([-\d.]+) h=([-\d.]+) center-hit=(\d+) point=([-\d]+),([-\d]+) text=R\b',
                       entry_trace[1]) if entry_trace else None
        report['rectangle_box']=[float(v) for v in rect.groups()[:4]] if rect else None
        report['rectangle_hit']=bool(rect and rect[5]=='1' and
                                     all(abs(int(rect[i])-expected)<=1 for i,expected in zip((6,7),tool_center)) and
                                     all(abs(actual-expected)<=1 for actual,expected in zip(report['rectangle_box'],
                                         (tool[0],tool[1],tool[2]-tool[0],tool[3]-tool[1]))))
        report['toolbar_changed_pixels']=pixel_changes(entry.crop(tool),selected.crop(tool))
        # Highlight covers the button interior, well away from the black glyph.
        sample=(tool[0]+5,tool[1]+5)
        report['toolbar_color_before']=entry.getpixel(sample)
        report['toolbar_color_selected']=selected.getpixel(sample)
        report['selected']=bool(selected_trace and report['toolbar_changed_pixels']>140 and
                                report['toolbar_color_selected']!=report['toolbar_color_before'])
        report['drawn_pixels']=pixel_changes(initial,drawn_region)
        report['edge_ink_pixels']=rectangle_edges(drawn_region)
        report['undo_diff_pixels']=pixel_changes(initial,undone.crop(roi))
        report['runtime_ok']='status=ok ' in log and proc.returncode in (0,1)
        report['passed']=report['runtime_ok'] and mode_matches and report['entry_canvas'] and report['rectangle_hit'] and report['selected'] and min(report['edge_ink_pixels'])>=25 and report['undo_diff_pixels']==0
    else: report['passed']=False
    report['shortcut_exception']=bool(args.keyboard and any("invalid 'instanceof' right operand" in error for error in report['exceptions']))
    report['passed']=report['passed'] and host_ok and not report['shortcut_exception']
    report['strict_page_pass']=report['passed'] and not report['exceptions']
    (args.output/'task.json').write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report))
    return int(not report['passed'])


if __name__=='__main__':
    raise SystemExit(main())
