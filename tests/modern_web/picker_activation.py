# Aster | Activation timing through native input and a real task | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
from number_edit import Inputs,fixture


def measure(args,work):
    html=Path(__file__).with_suffix('.html')
    if args.backend in ('blink','webkit'):
        from effects.run import ROOT,reference_inputs
        actions=[]
        for t in (400,700):
            actions.extend([(t,'down',48,25),(t+40,'up',48,25)])
        steps=work/'actions.json'
        steps.write_text(json.dumps(reference_inputs(args.backend,actions,[])))
        cmd=([args.binary,html.resolve().as_uri(),'--actions',steps,'--background'] if args.backend=='webkit'
             else ['node',ROOT/'tools/chromium_reference.mjs',args.binary,html.resolve().as_uri(),steps])
    else:
        app=work/'app';fixture(app,args.fonts);shutil.copyfile(html,app/'index.html')
        events=Inputs()
        for t in (400,700):
            events.time=t;events.click(48,25)
        replay=work/'actions.ainp';replay.write_bytes(events.stream)
        cmd=[args.binary,'--meditation','--app',app,'--backend',args.backend,'--viewport','400x200',
             '--timed-replay',replay,'--run-ms','6800']
    proc=subprocess.run(cmd,text=True,capture_output=True,timeout=25,
                        env=dict(os.environ,ASTER_REFERENCE_VIEWPORT='400x200'))
    log=proc.stdout+'\n'+proc.stderr
    assert proc.returncode==0,log
    if args.backend in ('blink','webkit'):
        if args.backend=='webkit':assert 'presentation=background visible=0' in log,log
        row=json.loads(proc.stdout)['results']
    else:
        assert 'exceptions=0 ' in log and 'video=meditation ' in log,log
        row,=[json.loads(line[11:]) for line in log.splitlines() if line.startswith('ACTIVATION ')]
    if args.out: args.out.write_text(json.dumps(row,indent=2)+'\n')
    if args.backend in ('roman','cairo','thorvg'):
        first=[False,False]; active=[True,True];spent=[False,True]
        expected=dict(initial=first,identity=True,brand=['TypeError']*3,synthetic=first,scriptClick=first,
                      disabled='InvalidStateError',afterDisabled=active,hidden='NotSupportedError',afterHidden=active,
                      cancelled=1,afterCancel=active,legend='ok',consumed=spent,reuse='NotAllowedError',
                      second=active,microtask=active,expired=spent,late='NotAllowedError')
        for k,v in expected.items():assert row[k]==v,(k,row)
    print(args.backend,json.dumps(row))


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('binary',type=Path);p.add_argument('fonts',type=Path)
    p.add_argument('backend',choices=['roman','cairo','thorvg','blink','webkit']);p.add_argument('--out',type=Path)
    args=p.parse_args();args.binary=args.binary.resolve();args.fonts=args.fonts.resolve()
    with TemporaryDirectory() as tmp:measure(args,Path(tmp))
