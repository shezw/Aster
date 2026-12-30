# Aster | Touch and keyboard round trip through programmatic pickers | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
from number_edit import Inputs, fixture
from value_fields import tap


def run(binary, fonts, backend, work, out):
    app=work/'app'
    fixture(app,fonts)
    shutil.copyfile(Path(__file__).with_suffix('.html'),app/'index.html')
    actions=Inputs()
    actions.time=200
    actions.click(296,87)
    actions.insert('2028-03-01')
    date_open=actions.count
    actions.key('Enter')
    tap(actions,296,140)
    color_open=actions.count
    tap(actions,302,114)
    tap(actions,326,300)
    actions.click(296,195)
    menu=actions.count
    actions.key('ArrowDown',40)
    highlighted=actions.count
    actions.key('Enter',13)
    actions.click(74,235)
    frames=work/'frames'
    frames.mkdir()
    replay=work/'input.ainp'
    replay.write_bytes(actions.stream)
    proc=subprocess.run([binary,'--meditation','--backend',backend,'--app',app,
                         '--viewport','400x350','--budget-mib','unlimited',
                         '--timed-replay',replay,'--run-ms',str(actions.time+300),
                         '--replay-checkpoints',frames],capture_output=True,text=True,timeout=25)
    log=proc.stdout+'\n'+proc.stderr
    assert proc.returncode==0 and 'video=meditation ' in log and 'exceptions=0 ' in log,log
    result,=[json.loads(s[8:]) for s in log.splitlines() if s.startswith('BOOKING ')]
    assert result['start']==dict(stable=True,initial=False,sticky=False,script='NotAllowedError'),result
    ids=['date','color','service']
    assert result['values']==['2028-03-01','#2f6973','priority'] and result['trusted'],result
    assert result['opened']==[[i,True,False,True,True,'NotAllowedError'] for i in ids],result
    assert result['changes']==[[i,t,True] for i in ids for t in ['input','change']],result
    def frame(index):
        raw=(frames/f'{index}.argb').read_bytes()
        assert len(raw)==400*350*4
        return raw
    def pixel(raw,x,y):
        i=4*(400*y+x)
        return raw[i:i+3][::-1]
    pictures={name:frame(i) for name,i in [('initial',0),('date',date_open),('palette',color_open),
              ('list',menu),('highlighted',highlighted),('saved',actions.count)]}
    assert pixel(pictures['palette'],302,114)==bytes.fromhex('2f6973')
    assert pixel(pictures['saved'],45,140)==bytes.fromhex('2f6973')
    def crop(raw,x,y,w,h):
        return b''.join(raw[(400*i+x)*4:(400*i+x+w)*4] for i in range(y,y+h))
    assert crop(pictures['list'],14,211,195,65)!=crop(pictures['highlighted'],14,211,195,65)
    assert crop(pictures['initial'],14,74,172,22)!=crop(pictures['saved'],14,74,172,22)
    if out:
        from PIL import Image
        out.mkdir(parents=True,exist_ok=True)
        (out/'result.json').write_text(json.dumps(result,indent=2)+'\n')
        for name,raw in pictures.items():
            Image.frombytes('RGB',(400,350),raw,'raw','BGRX').save(out/(name+'.png'))
    print(backend,'date, color and select: 3 opened by buttons, 6 trusted edits, 1 correct submission')


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('binary',type=Path);p.add_argument('fonts',type=Path)
    p.add_argument('backend',choices=['roman','cairo','thorvg']);p.add_argument('--export',type=Path)
    args=p.parse_args()
    with TemporaryDirectory() as tmp:
        run(args.binary.resolve(),args.fonts.resolve(),args.backend,Path(tmp),args.export)
