# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Transform lab replay, equivalent mounts, and dual-backend raster comparison."""
import json
from pathlib import Path
import struct
import subprocess
import sys
binary,fixtures,out=map(Path,sys.argv[1:]);out.mkdir(parents=True,exist_ok=True)
events=[]
for x,y in [(190,290),(70,130),(210,130),(360,130),(190,290)]:
    for kind,buttons in ((0,1),(2,0)):
        event=bytearray(156);event[:4]=b'AIN1';struct.pack_into('<IIIQQIIi',event,4,156,kind,0,0,91,0,buttons,0)
        struct.pack_into('<fffff',event,44,x,y,0,0,.5 if buttons else 0);events.append(event)
record=out/'actions.ainp';record.write_bytes(b''.join(events));runs={};images={}
for backend in ('cairo','thorvg'):
    for source in ('app','app.astp'):
        name=backend+'-'+source;target=out/(name+'.argb')
        run=subprocess.run([str(binary.resolve()),'--app',str(fixtures/source),'--backend',backend,'--headless','--frames','1','--replay',str(record),'--dump',str(target)],capture_output=True,text=True,timeout=40)
        runs[name]=dict(returncode=run.returncode,stdout=run.stdout,stderr=run.stderr);(out/(name+'.log')).write_text(run.stdout+run.stderr)
        assert run.returncode==0,runs[name]
        states=[json.loads(s.split('=',1)[1]) for s in run.stderr.splitlines() if s.startswith('ASTER_TRANSFORM_STATE=')]
        assert len(states)==6,states
        assert states[-1]==dict(rotated=True,zoomed=True,scrolled=True,last='a',level='50',scroll=[40,20],hit='a'),states
        runs[name]['states']=states;images[name]=target.read_bytes()
    assert images[backend+'-app']==images[backend+'-app.astp']
a,b=images['cairo-app'],images['thorvg-app'];assert len(a)==len(b)==800*480*4
diff=[abs(x-y) for x,y in zip(a,b)];maximum=max(diff);mean=sum(diff)/len(diff);tail=sum(x>32 for x in diff)/len(diff)
# Rotated glyph coverage differs between rasterizers; constrain whole-image
# average and the large-error tail, keeping exact-color interior tests separate.
report=dict(runs=runs,events=len(events),directory_package_identical=True,max_channel_error=maximum,mean_channel_error=mean,over_32_fraction=tail,tolerance=dict(mean_channel_error=.8,over_32_fraction=.005))
(out/'results.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(dict(events=len(events),runs=len(runs),max_channel_error=maximum,mean_channel_error=mean,over_32_fraction=tail)))
assert mean<=.8 and tail<=.005,report
