# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Drive actual local keyframes app with standard pointer input and a fixed clock."""
import json,subprocess,sys
from pathlib import Path
binary,fixtures,out=map(Path,sys.argv[1:]);out.mkdir(parents=True,exist_ok=True);runs={};images={}
for backend in ('cairo','thorvg'):
    for source in ('app','app.astp'):
        name=backend+'-'+source;target=out/(name+'.argb')
        run=subprocess.run([str(binary.resolve()),str(fixtures/source),backend,str(target)],capture_output=True,text=True,timeout=60)
        runs[name]=dict(returncode=run.returncode,stdout=run.stdout,stderr=run.stderr)
        (out/(name+'.log')).write_text(run.stdout+run.stderr)
        assert run.returncode==0,runs[name]
        images[name]=target.read_bytes()
    assert images[backend+'-app']==images[backend+'-app.astp']
a,b=images['cairo-app'],images['thorvg-app'];assert len(a)==len(b)==800*480*4
diff=[abs(x-y) for x,y in zip(a,b)];mean=sum(diff)/len(diff);tail=sum(x>32 for x in diff)/len(diff)
report=dict(runs=runs,directory_package_identical=True,mean_channel_error=mean,over_32_fraction=tail,tolerance=dict(mean_channel_error=.8,over_32_fraction=.005))
(out/'results.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))
assert mean<=.8 and tail<=.005,report
