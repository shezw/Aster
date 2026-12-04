# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Compare the complete local dashboard's state and geometry across engines."""
import argparse, json, os, shutil, subprocess, tempfile
from pathlib import Path

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('binary', type=Path)
p.add_argument('fixtures', type=Path)
p.add_argument('output', type=Path)
p.add_argument('--webkit', type=Path)
p.add_argument('--chromium', type=Path)
a = p.parse_args()
tools = Path(__file__).resolve().parents[1] / 'tools'
a.output.parent.mkdir(parents=True, exist_ok=True)
probe = '''
(() => {
function capture() {
 const results=[];
 function state(name){results.push({name,passed:true,state:AsterDemo.snapshot()});}
 try {
  state('initial');const geometry={};
  for(const id of ['step','theme','sample-list','station-name','alerts','boost','level','locale','notes','save','reset']) {
   const r=document.getElementById(id).getBoundingClientRect();geometry[id]=[r.x,r.y,r.width,r.height];
  }
  results.push({name:'geometry',passed:true,geometry});
  document.getElementById('step').click();state('update');
  document.getElementById('theme').click();state('theme');
  document.getElementById('alerts').click();document.getElementById('boost').click();document.getElementById('save').click();state('form');
  for(let i=0;i<10;i++)AsterDemo.update();state('data');
  const list=document.getElementById('sample-list');list.scrollTop=1500;
  results.push({name:'scroll',passed:list.scrollTop>1000,scroll:list.scrollTop});
 } catch(error) {results.push({name:'exception',passed:false,error:String(error)});}
 globalThis.__wptResults=results;globalThis.__wptFinished=true;console.log('ASTER_APP_BROWSER='+JSON.stringify(results));
}
window.addEventListener('load',()=>{if(document.fonts)document.fonts.ready.then(capture);else capture();});
})();
'''
report = {'configuration': {'budget_mib': 16, 'backend': 'cairo', 'geometry_tolerance_px': .05}}
with tempfile.TemporaryDirectory(prefix='aster-alpha-reference-') as temporary:
    root = Path(temporary)
    shutil.copytree(a.fixtures, root, dirs_exist_ok=True)
    # Native host registers these exact faces; browsers need equivalent @font-face.
    with (root / 'app.css').open('a') as f:
        for family, file in [('Test', 'NotoSans-Regular.ttf'), ('Arabic', 'NotoNaskhArabic-Regular.ttf'), ('CJK', 'NotoSansCJKsc-Regular.otf')]:
            f.write('\n@font-face{font-family:' + family + ';src:url(' + file + ')}')
    with (root / 'app.js').open('a') as f:
        f.write(probe)
    commands = {'aster': [str(a.binary.resolve()), '--app', str(root), '--backend', 'cairo', '--budget-mib', '16', '--headless', '--frames', '2']}
    if a.webkit:
        commands['webkit'] = [str(a.webkit.resolve()), (root / 'index.html').as_uri()]
    if a.chromium:
        commands['blink'] = ['node', str(tools / 'chromium_reference.mjs'), str(a.chromium.resolve()), (root / 'index.html').as_uri()]
    for key, command in commands.items():
        run = subprocess.run(command, text=True, capture_output=True, timeout=45,
                             env={**os.environ, 'ASTER_REFERENCE_VIEWPORT': '800x480'})
        a.output.with_suffix('.' + key + '.log').write_text(run.stdout + run.stderr)
        if key == 'aster':
            records = [json.loads(line.split('=', 1)[1]) for line in run.stderr.splitlines() if line.startswith('ASTER_APP_BROWSER=')]
            report[key] = {'results': records[0] if records else [], 'returncode': run.returncode}
        else:
            report[key] = json.loads(run.stdout) if run.returncode == 0 else {'results': [], 'returncode': run.returncode, 'error': run.stderr}

failures = []
expected_names = ['initial', 'geometry', 'update', 'theme', 'form', 'data', 'scroll']
for key in commands:
    r = report[key]
    if r.get('returncode', 0) or [x['name'] for x in r['results']] != expected_names or any(not x['passed'] for x in r['results']):
        failures.append(key + ': incomplete/failed probe')
if not failures:
    base = report['aster']['results']
    initial = base[0]['state']
    if initial['nodes'] < 500 or initial['rows'] != 50 or initial['images'] != [[True, 256, 256]] * 4:
        failures.append('Aster: baseline resources')
    if base[2]['state']['revision'] != 1 or base[3]['state']['theme'] != 'dark' or base[4]['state']['alerts'] or base[4]['state']['mode'] != 'boost' or base[4]['state']['saves'] != 1 or base[5]['state']['revision'] != 11:
        failures.append('Aster: application state')
    for key in commands:
        for x, y in zip(base, report[key]['results']):
            if x['name'] == 'geometry':
                delta = max(abs(a - b) for n in x['geometry'] for a, b in zip(x['geometry'][n], y['geometry'][n]))
                report[key]['max_geometry_delta_px'] = delta
                if delta > .05:
                    failures.append(key + ': geometry differs by ' + str(delta))
            elif x != y:
                failures.append(key + ': state differs at ' + x['name'])
report['failures'] = failures
a.output.write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n')
print(json.dumps({'engines': list(commands), 'failures': failures}))
raise SystemExit(bool(failures))
