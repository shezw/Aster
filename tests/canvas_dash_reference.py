#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Independent interval/circle coverage and sampled cubic arc-length oracle."""
import bisect,json,math,sys
from pathlib import Path
actual_dir,reference_dir,output=map(Path,sys.argv[1:]);output.mkdir(parents=True,exist_ok=True)
def unpack(v):return [x for x,n in zip(v[::2],v[1::2]) for _ in range(n)]
def runs(lengths,offset=0,length=48):
    if len(lengths)%2:lengths*=2
    if not sum(lengths):return [(0,length)]
    position=-(offset%sum(lengths));result=[];i=0
    while position<length:
        end=position+lengths[i]
        if i%2==0 and end>=0:result.append((max(position,0),min(end,length)))
        position=end;i=(i+1)%len(lengths)
    return result
def line_predicate(intervals,cap):
    def inside(x,y):
        for a,b in intervals:
            a+=8;b+=8
            if a==b and cap=='butt':continue
            outside=max(a-x,x-b,0);cross=abs(y-32)
            if cap=='butt' and outside==0 and cross<=3:return True
            if cap=='square' and outside<=3 and cross<=3:return True
            if cap=='round' and outside*outside+cross*cross<=9:return True
        return False
    return inside
def coverage(predicate,x,y):
    return round(sum(predicate(x+(a+.5)/8,y+(b+.5)/8) for a in range(8) for b in range(8))*255/64)
# Uniform parameter samples, cumulative chord integration, and arc interpolation
# are independent of the runtime's recursive, query-oriented flattening walker.
curve=[(8*(1-t)**3+36*(1-t)**2*t+156*(1-t)*t*t+56*t**3,
        52*(1-t)**3-48*(1-t)**2*t+240*(1-t)*t*t+12*t**3) for t in (i/4096 for i in range(4097))]
arc=[0]
for a,b in zip(curve,curve[1:]):arc.append(arc[-1]+math.dist(a,b))
def at(distance):
    k=min(bisect.bisect_right(arc,distance),len(arc)-1);t=(distance-arc[k-1])/(arc[k]-arc[k-1])
    return tuple(a+(b-a)*t for a,b in zip(curve[k-1],curve[k]))
curve_runs=[]
for a,b in runs([9,5],2,arc[-1]):
    curve_runs.append([at(a)]+curve[bisect.bisect_right(arc,a):bisect.bisect_left(arc,b)]+[at(b)])
def curve_distance(x,y):
    result=[]
    for points in curve_runs:
        best=(math.inf,0,0)
        for i,(a,b) in enumerate(zip(points,points[1:])):
            dx,dy=b[0]-a[0],b[1]-a[1];length=math.hypot(dx,dy)
            if not length:continue
            projection=((x-a[0])*dx+(y-a[1])*dy)/length
            along=max(0,min(length,projection));distance=math.hypot(x-a[0]-dx*along/length,y-a[1]-dy*along/length)
            if distance<best[0]:
                outside=max(-projection,0) if i==0 else 0
                if i==len(points)-2:outside=max(outside,projection-length,0)
                cross=abs((x-a[0])*dy-(y-a[1])*dx)/length
                best=(distance,outside,cross)
        result.append(best)
    return result
curve_samples=[curve_distance(x+.5,y+.5) for y in range(0,64,4) for x in range(0,64,4)]
def curve_hit(sample,cap):
    return any((d<=3 if cap=='round' else outside<=3 and cross<=3 if cap=='square' and outside else d<=3 and outside==0) for d,outside,cross in sample)
rows=[];oracles=[]
for backend in ('roman','cairo','thorvg'):
    data=json.loads((actual_dir/f'canvas-dash-{backend}.json').read_text());assert data['errors']==[],data['errors']
    cases={c['name']:{'alpha':unpack(c['alpha']),'hits':unpack(c['hits'])} for c in data['cases']}
    assert len(cases)==37 and data['observations']==[{'name':'arities','set':1,'get':0}]
    predicates={}
    for cap in ('butt','round','square'):
        for offset in (0,3,-3):predicates[f'line {cap} {offset}']=line_predicate(runs([8,8],offset),cap)
        predicates['dots '+cap]=line_predicate(runs([0,8]),cap)
    predicates['odd']=line_predicate(runs([4,3,2]),'butt')
    predicates['all zero']=line_predicate([(0,48)],'butt')
    for name,predicate in predicates.items():
        case=cases[name];expected=[int(predicate(x+.5,y+.5)) for y in range(0,64,4) for x in range(0,64,4)]
        assert case['hits']==expected,(backend,name,'independent hit')
        error=max(abs(v-coverage(predicate,i%64,i//64)) for i,v in enumerate(case['alpha']))
        assert error<=24,(backend,name,'independent coverage',error)
        oracles.append(dict(backend=backend,scene=name,max_alpha_error=error,tolerance=24,queries=256))
    for a,b in [('closed ','closed 200,10'),('closed 35,10','strokeRect'),('closed 35,10','Path2D'),
                ('segmented false','segmented true'),('fractional phase false','fractional phase true'),
                ('line butt 0','gradient'),('line butt 0','pattern')]:
        assert cases[a]==cases[b],(backend,'equivalent geometry',a,b)
    assert not any(cases['closed 0,8']['alpha'])
    assert cases['zero gaps']['alpha'][29*64+34]==0
    for cap in ('butt','round','square'):
        expected=[int(curve_hit(sample,cap)) for sample in curve_samples]
        assert cases['curve '+cap]['hits']==expected,(backend,cap,'independent cubic arc hit',[(i,x,y) for i,(x,y) in enumerate(zip(cases['curve '+cap]['hits'],expected)) if x!=y])
        oracles.append(dict(backend=backend,scene='curve '+cap,queries=256,arc_samples=4097,arc_length=arc[-1]))
    for engine in ('webkit','blink'):
        browser=json.loads((reference_dir/f'{engine}.json').read_text())['results'];assert not browser['errors']
        for case in browser['cases']:
            name=case['name'];native=cases[name];pixels=unpack(case['alpha']);hits=unpack(case['hits'])
            differences=[abs(a-b) for a,b in zip(native['alpha'],pixels)];hit_errors=sum(a!=b for a,b in zip(native['hits'],hits))
            special=engine=='webkit' and name in ('dots round','dots square','zero gaps','closed 200,10','closed 35,10','strokeRect','Path2D')
            if name.startswith('curve '):
                # Bound observed renderer-specific arc/AA pixel differences;
                # each geometric query above has an independent oracle.
                assert max(differences)<=128 and sum(d>40 for d in differences)<=28 and hit_errors<=2,(backend,engine,name)
            elif special:
                assert sum(d>40 for d in differences)<=9 and hit_errors<=6,(backend,engine,name)
            else:assert max(differences)<=50 and hit_errors==0,(backend,engine,name,max(differences),hit_errors)
            rows.append(dict(backend=backend,engine=engine,scene=name,max_alpha_error=max(differences),pixels_over_40=sum(d>40 for d in differences),query_differences=hit_errors,
                             note='WebKit zero-cut/seam/zero-on query difference' if special else 'curve arc/AA approximation' if name.startswith('curve ') else None))
(output/'oracles.json').write_text(json.dumps(oracles,indent=2)+'\n');(output/'comparison.json').write_text(json.dumps(rows,indent=2)+'\n')
print(json.dumps(dict(independent_oracles=len(oracles),browser_comparisons=len(rows),query_differences=sum(r['query_differences'] for r in rows))))
