#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Capture SVG geometric queries and actual browser hit targets, no screenshots."""
import argparse
import json
from pathlib import Path
import subprocess
from svg_matrix_oracle import expected as affine_expected

root = Path(__file__).resolve().parents[1]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--chrome', required=True)
p.add_argument('--webkit', type=Path, required=True)
p.add_argument('--output', type=Path, required=True)
p.add_argument('--native', type=Path)
p.add_argument('--assets', type=Path)
p.add_argument('--references', type=Path)
args = p.parse_args()
cases = json.loads((root/'tests/svg_interaction_cases.json').read_text())
args.output.mkdir(parents=True, exist_ok=True)
script = '''
const rect=r=>[r.x,r.y,r.width,r.height],matrix=m=>m?[m.a,m.b,m.c,m.d,m.e,m.f]:null;
const optional=f=>{try{return f()}catch(e){return {error:e.name}}};
const results=[];
for(const c of cases){document.body.innerHTML=c.html;if(c.setup)Function(c.setup)();
 const nodes=Array.from(document.querySelectorAll('[data-probe]')).map(n=>({
   id:n.id,constructor:n.constructor.name,rect:rect(n.getBoundingClientRect()),
   rects:Array.from(n.getClientRects(),rect),bbox:optional(()=>rect(n.getBBox())),
   ctm:optional(()=>matrix(n.getCTM())),screen:optional(()=>matrix(n.getScreenCTM())),
   pointerEvents:getComputedStyle(n).pointerEvents}));
 const hits=c.points.map(([x,y])=>({x,y,first:document.elementFromPoint(x,y)?.id||null,
   all:document.elementsFromPoint(x,y).map(n=>n.id||n.tagName)}));
 results.push({name:c.name,nodes,hits});
}
globalThis.__wptResults=results;globalThis.__wptFinished=true;
'''
html = args.output/'reference.html'
html.write_text('<!doctype html><style>html,body{margin:0}svg{display:block}</style><body><script>const cases='+json.dumps(cases)+';'+script+'</script>')
captured = {}
for engine, command in {
    'blink': ['node', str(root/'tools/chromium_reference.mjs'), args.chrome, html.resolve().as_uri()],
    'webkit': [str(args.webkit.resolve()), html.resolve().as_uri()],
}.items():
    if args.references:
        original=(args.references/'reference.html').read_text().split('const cases=',1)[1]
        assert json.JSONDecoder().raw_decode(original)[0] == cases
        data=json.loads((args.references/(engine+'.json')).read_text())
        (args.output/(engine+'.json')).write_text(json.dumps(data,indent=2))
        captured[engine]=data['results']
        continue
    run = subprocess.run(command, capture_output=True, text=True, timeout=60)
    (args.output/(engine+'-stderr.log')).write_text(run.stderr)
    assert run.returncode == 0, run.stderr
    data = json.loads(run.stdout)
    assert len(data['results']) == len(cases), data
    (args.output/(engine+'.json')).write_text(json.dumps(data, indent=2))
    captured[engine] = data['results']
differences = [dict(name=a['name'],blink=a,webkit=b) for a,b in zip(captured['blink'],captured['webkit']) if a!=b]
(args.output/'differences.json').write_text(json.dumps(differences,indent=2))
report={'cases':len(cases),'engine_differences':len(differences),
        'names':[c['name'] for c in differences], 'native_implementation_verified':False}
if args.native:
    assert args.assets
    native_script='''
const rect=r=>[r.x,r.y,r.width,r.height],matrix=m=>m?[m.a,m.b,m.c,m.d,m.e,m.f]:null, results=[];
for(const c of cases){document.body.innerHTML=c.html;if(c.setup)Function(c.setup)();
 results.push({name:c.name,nodes:Array.from(document.querySelectorAll('[data-probe]')).map(n=>({
  id:n.id,rect:rect(n.getBoundingClientRect()),rects:Array.from(n.getClientRects(),rect),bbox:rect(n.getBBox()),ctm:matrix(n.getCTM()),screen:matrix(n.getScreenCTM())}))});
}
console.log('ASTER_SCENE_RESULTS='+JSON.stringify(results));
'''
    source=args.output/'native.js';source.write_text('const cases='+json.dumps(cases)+';'+native_script)
    failures=[];comparisons=[]
    for backend in ('roman','cairo','thorvg'):
        run=subprocess.run([str(args.native.resolve()),str(args.assets.resolve()),backend,str(source.resolve())],capture_output=True,text=True,timeout=60)
        (args.output/(backend+'-stderr.log')).write_text(run.stderr)
        (args.output/(backend+'-stdout.log')).write_text(run.stdout)
        assert run.returncode==0,run.stderr+run.stdout
        native=json.loads(next(line.split('=',1)[1] for line in run.stdout.splitlines() if line.startswith('ASTER_SCENE_RESULTS=')))
        (args.output/(backend+'.json')).write_text(json.dumps(native,indent=2))
        assert len(native)==len(cases)
        for engine,witness in captured.items():
            for actual,expected in zip(native,witness):
                assert actual['name']==expected['name'] and len(actual['nodes'])==len(expected['nodes'])
                for a,e in zip(actual['nodes'],expected['nodes']):
                    assert a['id']==e['id']
                    for field in ('rect','rects','bbox','ctm','screen'):
                        av,ev=a[field],e[field];known=None
                        # Definitions have no CSS layout boxes in Aster/Blink;
                        # WebKit reports client rects for unrendered definitions.
                        if field in ('rect','rects') and engine=='webkit' and actual['name'] in ('use','use-symbol') and e['id'] in ('definition','original'):
                            blink=next(n for c in captured['blink'] if c['name']==actual['name'] for n in c['nodes'] if n['id']==e['id'])
                            ev=blink[field];known='unrendered definition has no layout box (CSSOM View)'
                        # CSSOM View excludes nodes without layout boxes.
                        if field in ('rect','rects') and engine=='webkit' and actual['name'] in ('definition-bounds','hidden-ancestor-bounds','hidden-nested-bounds','hidden-transformed','definition-fillbox') and e['id']!='svg':
                            ev=[] if field=='rects' else [0,0,0,0]
                            known='unrendered subtree has no CSS layout box'
                        # SVG2 8.10: compute queried object geometry as if it
                        # rendered. These explicit expectations are calculated
                        # from fixture coordinates, independent of either UA.
                        boxes={('use-symbol','definition'):[10,10,40,30],
                            ('display-none','shape'):[10,10,40,30],
                            ('definition-bounds','defs'):[11,16,30,20],
                            ('hidden-ancestor-bounds','group'):[6,10,30,20],
                            ('hidden-symbol-bounds','group'):[2,3,5,6],
                            ('hidden-symbol-bounds','shape'):[2,3,5,6],
                            ('hidden-root-matrix','svg'):[0,0,20,20],('hidden-root-matrix','shape'):[0,0,10,10]}
                        if field=='bbox' and (actual['name'],e['id']) in boxes:
                            ev=boxes[actual['name'],e['id']]
                            if ev!=e[field]:known='nonrendered object geometry is computed as if rendered (SVG2 8.10)'
                        # SVG2 8.10 preserves the positive dimension of a
                        # zero-sized basic shape; Blink follows that rule.
                        if field in ('rect','rects','bbox') and engine=='webkit' and actual['name'] in ('zero-rect','zero-ellipse') and e['id']=='shape':
                            assert e['rect']==[0,0,0,0]
                            ev=[30,10,0,20] if actual['name']=='zero-rect' else [30,15,0,20]
                            if field=='rects':ev=[ev]
                            known='zero dimension preserves position/positive dimension (SVG2 8.10)'
                        has_affine,affine=affine_expected(actual['name'],e['id'],field)
                        if has_affine:
                            ev=affine
                            known='independent authored-frame affine calculation; original browser output retained'
                        if actual['name']=='hidden-root-matrix' and field=='ctm':
                            ev=[2,0,0,2,0,0] if e['id']=='svg' else [4,0,0,4,0,0]
                            known='resolved viewBox plus child transform, independent of display'
                        if actual['name']=='hidden-root-matrix' and field=='screen':
                            ev=None;known='Aster returns null without a resolved CSS embedding box; browser difference documented'
                        def near(a,b):
                            if a is None or b is None:return a is b
                            return len(a)==len(b) and all(near(x,y) if isinstance(x,list) else abs(x-y)<.0001 for x,y in zip(a,b))
                        row=dict(backend=backend,engine=engine,case=actual['name'],node=a['id'],field=field,actual=av,expected=ev,
                                 original_browser_value=e[field],reviewed_difference=known,passed=near(av,ev))
                        comparisons.append(row)
                        if not row['passed']:failures.append(row)
    report.update(native_geometric_queries_verified=not failures,comparisons=len(comparisons),failures=failures,
                  pending='Full Alpha memory, default UI and final integration gates remain open')
    (args.output/'client-comparison.json').write_text(json.dumps(comparisons,indent=2))
(args.output/'summary.json').write_text(json.dumps(report,indent=2))
print(json.dumps(report))
if args.native:assert not failures,'Client rect mismatch; see summary.json'
