# Aster | Input and select picker WPT with real user activation | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
from focus_input_wpt import verified
from number_edit import Inputs, fixture

TESTS = Path(__file__).resolve().parents[1]
REPORTER = """
setup({output:false});
add_result_callback(t=>console.log('PICKER_TEST '+JSON.stringify([t.name,t.status,t.message])));
add_completion_callback((tests,h)=>console.log('PICKER_DONE '+h.status));
"""
DRIVER = """
Object.assign(test_driver_internal,{
    in_automation:true,
    click(element) {
        return new Promise(resolve=>element.addEventListener('click',function clicked(e){
            if(e.isTrusted){element.removeEventListener('click',clicked);resolve();}
        }));
    }
});
"""


def child_context_available(args):
    with TemporaryDirectory() as tmp:
        app = Path(tmp) / 'app'
        fixture(app, args.fonts)
        (app / 'index.html').write_text("""<!doctype html><iframe srcdoc="<p>child</p>"></iframe>
<script>setTimeout(()=>{
    const f=document.querySelector('iframe');
    console.log('PICKER_CHILD '+JSON.stringify([!!f.contentWindow,!!f.contentDocument]));
},200);</script>""")
        proc = subprocess.run([args.binary, '--meditation', '--app', app, '--backend', args.backend,
                               '--run-ms', '500'], capture_output=True, text=True, timeout=15)
    log = proc.stdout + '\n' + proc.stderr
    if proc.returncode or 'video=meditation ' not in log or 'exceptions=0 ' not in log:
        raise RuntimeError(log)
    states = [json.loads(line[13:]) for line in log.splitlines() if line.startswith('PICKER_CHILD ')]
    if len(states) != 1:
        raise RuntimeError(log)
    return any(states[0])


def run(args, manifest, entry, child_available):
    path = Path(entry['path'])
    source = verified(args.corpus, entry)
    if entry.get('requires'):
        if child_available:
            raise RuntimeError('Child context detected: enable the WPT cross-origin fixture before accepting this suite')
        return entry['path'], dict(expected=entry['expected_tests'], pending=entry['requires'])
    with TemporaryDirectory() as tmp:
        root = Path(tmp)
        app = root/'app'
        fixture(app, args.fonts)
        for spec in manifest['resources']:
            name = Path(spec['path'])
            output = app / (name if name.parts[0]=='resources' else name.name)
            output.parent.mkdir(parents=True, exist_ok=True)
            output.write_bytes(verified(args.corpus, spec))
        (app/'index.html').write_bytes(source)
        (app/'resources/testharnessreport.js').write_text(REPORTER)
        (app/'resources/testdriver-vendor.js').write_text(DRIVER)
        clicks = entry['blessings']
        events = Inputs()
        events.time = 450
        for _ in range(clicks):
            events.click(5,5)
            events.time += 45
        cmd=[args.binary,'--meditation','--app',app,'--backend',args.backend,'--viewport','700x500',
             '--budget-mib','unlimited','--run-ms',str(events.time+450)]
        if clicks:
            replay = root/'gestures.ainp'
            replay.write_bytes(events.stream)
            cmd.extend(['--timed-replay',replay,'--replay-click-targets',
                        *[f'#wpt-test-driver-bless-{j+1}' for j in range(clicks)]])
        proc = subprocess.run(cmd,capture_output=True,text=True,timeout=28)
    log = proc.stdout+'\n'+proc.stderr
    key=path.parent.name+'-'+path.stem
    (args.out/(key+'.log')).write_text(log)
    rows=[json.loads(s[12:]) for s in log.splitlines() if s.startswith('PICKER_TEST ')]
    host=proc.returncode==0 and 'exceptions=0 ' in log and 'video=meditation ' in log
    ok=host and 'PICKER_DONE 0' in log and len(rows)==entry['expected_tests'] and all(r[1]==0 for r in rows)
    return entry['path'],dict(expected=entry['expected_tests'],tests=rows,passed=ok)


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('binary',type=Path)
    p.add_argument('fonts',type=Path)
    p.add_argument('backend',choices=['roman','cairo','thorvg'])
    p.add_argument('corpus',type=Path)
    p.add_argument('out',type=Path)
    args=p.parse_args()
    args.out.mkdir(parents=True,exist_ok=True)
    manifest=json.loads((TESTS/'show-picker-corpus.json').read_text())
    child_available=child_context_available(args)
    with ThreadPoolExecutor(max_workers=3) as pool:
        report=dict(pool.map(lambda e:run(args,manifest,e,child_available),manifest['files']))
    (args.out/'wpt.json').write_text(json.dumps(report,indent=2)+'\n')
    for key,row in report.items():
        print(key, sum(r[1]==0 for r in row.get('tests',[])), '/', row['expected'],row.get('pending',''))
    raise SystemExit(any(not r['passed'] for r in report.values() if 'pending' not in r))
