# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Compare internal animation samplers with actual browser WAAPI samples.

WAAPI is used only as a reference clock. Aster's public animation integration is
still pending; this runner deliberately calls its internal C primitives instead.
"""
import argparse
import json
import math
from pathlib import Path
import random
import subprocess
import tempfile

parser = argparse.ArgumentParser()
parser.add_argument('binary', type=Path)
parser.add_argument('output', type=Path)
parser.add_argument('--webkit', type=Path)
parser.add_argument('--chromium', type=Path)
args = parser.parse_args()
root = Path(__file__).resolve().parent.parent
cases = []
curves = ['linear', 'ease', 'ease-in', 'ease-out', 'ease-in-out', 'step-start', 'step-end',
          'steps(4, start)', 'steps(4, jump-end)', 'steps(4, jump-none)', 'steps(4, jump-both)',
          'cubic-bezier(.5,2,.5,-1)', 'cubic-bezier(1,0,0,1)', 'cubic-bezier(0,0,0,1)',
          'cubic-bezier(1,0,1,1)', 'steps(calc(2.5))', 'steps(calc(-10),jump-none)',
          'cubic-bezier(calc(-1),0,calc(2),1)', 'steps(4', 'cubic-bezier(0,0,1,1']
for curve in curves:
    for progress in [0, .001, .125, .25, .499, .5, .75, .999, 1]:
        cases.append(dict(kind='easing', value=curve, progress=progress, before=False))
    cases.append(dict(kind='easing', value=curve, progress=0, before=True))
for curve in ['', 'none', 'ease linear', 'steps(0)', 'steps(2.0)', 'steps(1,jump-none)',
              'steps(2, middle)', 'steps(2,)', 'steps(2 3)', 'steps(1px)', 'steps(20%)',
              'cubic-bezier(0,0,1)', 'cubic-bezier(-.1,0,1,1)', 'cubic-bezier(0%,0,1,1)']:
    cases.append(dict(kind='easing', value=curve, progress=.5, before=False))
pairs = [
    ('none', 'none'), ('rotate(0deg)', 'rotate(360deg)'), ('none', 'rotate(720deg)'),
    ('rotate(-450deg)', 'rotate(450deg)'), ('rotate(350deg)', 'rotate(10deg)'),
    ('translateX(20px)', 'translateY(40px)'), ('scaleX(2)', 'scaleY(4)'),
    ('scale(2)', 'scale(4,6)'), ('translate(10px)', 'translate(30px) rotate(180deg)'),
    ('translate(10%,20%)', 'translate(50%,60%)'),
    ('translate(min(50%,30px),calc(10% + 1em))', 'translate(50%,60%)'),
    ('skewX(0deg)', 'skewX(90deg)'), ('skewY(0deg)', 'skewY(45deg)'),
    ('skew(10deg,20deg)', 'skew(40deg)'), ('skewX(20deg)', 'skewY(40deg)'),
    ('matrix(1,0,0,1,0,0)', 'matrix(0,1,-1,0,40,60)'),
    ('matrix(-1,0,0,1,5,10)', 'matrix(1,0,0,-1,20,30)'),
    ('matrix(-2,1,3,4,50,80)', 'matrix(1,2,1,-4,20,-30)'),
    ('rotate(0deg) scale(1)', 'rotate(360deg) translate(40px)'),
    ('rotate(30deg) scale(2) translate(20px)', 'rotate(390deg) translate(10px) scale(4)'),
    ('scale(1)', 'scale(-1)'), ('none', 'matrix(0,0,0,1,0,0)'),
    ('matrix(0,0,0,1,0,0)', 'translate(40px)'),
    ('translate(20px) matrix(0,0,0,1,0,0)', 'translate(40px) rotate(90deg)'),
    ('translate(20px) matrix(0,0,0,1,0,0)', 'translate(40px) matrix(0,1,-1,0,0,0)'),
    ('matrix(1,2,2,4,0,0)', 'matrix(1,0,0,1,40,60)'),
]
rng = random.Random(1927)
for _ in range(20):
    pair = []
    for _ in range(2):
        while True:
            a, b, c, d, e, f = [rng.randint(-20, 20) for _ in range(6)]
            if a*d != b*c:
                break
        pair.append(f'matrix({a},{b},{c},{d},{e},{f})')
    pairs.append(pair)
for start, end in pairs:
    for progress in [0, .125, .25, .499, .5, .75, 1]:
        cases.append(dict(kind='transform', start=start, end=end, progress=progress, width=200, height=50))
# The same retained endpoint expressions must respond to a new reference box.
cases.append(dict(kind='transform', start=pairs[10][0], end=pairs[10][1], progress=.5, width=40, height=100))
report = {'scope': 'internal C primitives; public CSS animation integration pending', 'cases': cases, 'aster': []}
for case in cases:
    if case['kind'] == 'easing':
        command = [str(args.binary.resolve()), 'easing', case['value'], str(case['progress']), str(int(case['before']))]
    else:
        command = [str(args.binary.resolve()), 'transform', case['start'], case['end'], str(case['progress']), str(case['width']), str(case['height'])]
    result = subprocess.run(command, capture_output=True, text=True, check=True, timeout=20)
    report['aster'].append(json.loads(result.stdout))
script = "const cases="+json.dumps(cases)+";\n"+r'''
globalThis.__wptResults=cases.map((c,i)=>{
    const el=document.createElement('div');document.body.appendChild(el);
    el.style.cssText=`width:${c.width||200}px;height:${c.height||50}px;font-size:16px;`;
    let value=null,animation;
    try {
        if(c.kind==='easing'){
            if(CSS.supports('animation-timing-function',c.value)){
                animation=el.animate({opacity:[0,1]},{duration:1000,fill:'both',delay:c.before?100:0,easing:c.value});
                animation.pause();animation.currentTime=c.before?0:c.progress*1000;
                value=animation.effect.getComputedTiming().progress;
            }
        }else{
            animation=el.animate({transform:[c.start,c.end]},{duration:1000,fill:'both'});
            animation.pause();animation.currentTime=c.progress*1000;
            const m=new DOMMatrix(getComputedStyle(el).transform);
            value=[m.a,m.b,m.c,m.d,m.e,m.f];
        }
        return {name:String(i),passed:true,value};
    }catch(error){return {name:String(i),passed:false,error:String(error)};}
    finally{animation?.cancel();el.remove();}
});
globalThis.__wptFinished=true;
'''
with tempfile.TemporaryDirectory(prefix='aster-animation-') as temporary:
    page = Path(temporary)/'index.html'
    page.write_text('<!doctype html><meta charset=utf-8><body><script>'+script+'</script>')
    if args.webkit:
        run = subprocess.run([str(args.webkit), page.as_uri()], capture_output=True, text=True, check=True, timeout=40)
        report['webkit'] = json.loads(run.stdout)
    if args.chromium:
        run = subprocess.run(['node', str(root/'tools/chromium_reference.mjs'), str(args.chromium), page.as_uri()], capture_output=True, text=True, check=True, timeout=40)
        report['blink'] = json.loads(run.stdout)
reviewed = json.loads((root/'tests/animation-primitives-browser-differences.json').read_text())
failures = []
for browser in ('webkit', 'blink'):
    if browser not in report:
        continue
    records = report[browser]['results']
    assert len(records) == len(cases)
    for i, record in enumerate(records):
        expected, actual = record.get('value'), report['aster'][i]
        # Matrix CSSOM serialization normally has six significant digits.
        tolerance = 5.1e-6 if cases[i]['kind']=='transform' else 2e-6
        def close(a, b):
            if a is None or b is None:
                return a is b
            if isinstance(a, list) and isinstance(b, list):
                return len(a)==len(b) and all(close(x,y) for x,y in zip(a,b))
            return math.isfinite(a) and math.isfinite(b) and abs(a-b) <= tolerance*max(1,abs(b))
        if not record['passed'] or not close(actual, expected):
            case = cases[i]
            reason = None
            peer = report.get('webkit', {}).get('results', [])
            peer_matches = len(peer)==len(cases) and peer[i]['passed'] and close(actual, peer[i].get('value'))
            if browser=='blink' and peer_matches:
                group = reviewed['matrix_decomposition']
                if case['kind']=='transform' and [case['start'],case['end']] in group['pairs']:
                    reason = 'matrix_decomposition'
                if case['kind']=='easing' and expected is None and case['value'] in reviewed['math_ranges']['values']:
                    reason = 'math_ranges'
            group = reviewed['flat_derivative']
            if browser==group['browser'] and case['kind']=='easing' and all(case[k]==group[k] for k in ('value','progress','before')):
                if close(actual,group['aster']) and close(expected,group['reference']):
                    reason = 'flat_derivative'
            failures.append(dict(browser=browser, index=i, case=case, actual=actual, reference=record, reviewed_reason=reason))
report['failures'] = failures
args.output.parent.mkdir(parents=True, exist_ok=True)
args.output.write_text(json.dumps(report, indent=2)+'\n')
unreviewed = [f for f in failures if not f['reviewed_reason']]
print(json.dumps(dict(samples=len(cases), browsers=[b for b in ('webkit','blink') if b in report], raw_differences=len(failures), unreviewed=len(unreviewed))))
for failure in unreviewed[:12]:
    print(json.dumps(failure))
raise SystemExit(bool(unreviewed))
