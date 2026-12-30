#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Pattern pixel oracles and browser differences, with separate geometry checks."""
import argparse,json,math
from pathlib import Path
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--results',type=Path,required=True);p.add_argument('--references',type=Path,required=True)
p.add_argument('--image-references',type=Path,required=True);p.add_argument('--output',type=Path,required=True)
a=p.parse_args();rows=[];oracles=[];colors=((255,0,0,255),(0,255,0,255),(0,0,255,255),(255,255,0,255))
def pixels(case,w=96,h=80):
    b=bytes.fromhex(case['rgba']);assert len(b)==w*h*4
    return [tuple((b[i+j]*b[i+3]+127)//255 for j in range(3))+(b[i+3],) for i in range(0,len(b),4)]
def delta(x,y):return max(abs(c-d) for c,d in zip(x,y))
def uv(m,x,y):
    aa,b,c,d,e,f=m;det=aa*d-b*c
    return ((d*(x-e)-c*(y-f))/det,(-b*(x-e)+aa*(y-f))/det)
def coverage(m,x,y,mode):
    if mode==3:return 1.
    corners=[uv(m,x+dx,y+dy) for dx,dy in ((0,0),(0,1),(1,0),(1,1))]
    axes=[i for i in range(2) if not mode&(1<<i)]
    if any(max(q[i] for q in corners)<=0 or min(q[i] for q in corners)>=8 for i in axes):return 0.
    if all(0<=q[i]<=8 for q in corners for i in axes):return 1.
    # Independent stripe integration: intersect an x interval at each y,
    # unlike production's polygon clipping/shoelace area calculation.
    total=0.;steps=256
    for j in range(steps):
        yy=y+(j+.5)/steps;l,r=float(x),float(x+1);u0=uv(m,0,yy);u1=uv(m,1,yy)
        for i in axes:
            slope=u1[i]-u0[i]
            if abs(slope)<1e-14:
                if not 0<=u0[i]<=8:r=l
            else:
                q0,q1=-u0[i]/slope,(8-u0[i])/slope;l=max(l,min(q0,q1));r=min(r,max(q0,q1))
        total+=max(0,r-l)
    return min(1,total/steps)
def texel(x,y):return colors[(int(y)%8//4)*2+int(x)%8//4]
def sample(m,x,y,mode=3,smooth=False):
    u,v=uv(m,x+.5,y+.5);amount=coverage(m,x,y,mode)
    if not smooth:color=texel(math.floor(u),math.floor(v))
    else:
        ix,iy=math.floor(u-.5),math.floor(v-.5);fx,fy=u-.5-ix,v-.5-iy
        q=[texel(ix,iy),texel(ix+1,iy),texel(ix,iy+1),texel(ix+1,iy+1)]
        color=tuple(math.floor((q[0][j]*(1-fx)*(1-fy)+q[1][j]*fx*(1-fy)+q[2][j]*(1-fx)*fy+q[3][j]*fx*fy)+.5) for j in range(4))
    return tuple(math.floor(v*amount+.5) for v in color)
fields={
 'pattern and drawing transforms':((4,0,0,2,16,12),3,False),
 'nearest affine reflection':((-2,.2,.3,2,40,12),3,False),
 'bilinear wrap':((3,0,0,3,.25,.5),3,True),
 'no repeat fractional edges':((3,0,0,3,12.25,12.5),0,True),
 'no repeat affine edges':((3,.6,-.5,3,28,16),0,False),
 'repeat x rotated':((1.3,.4,-.4,1.3,20,24),1,False),
}
field_oracles={name:[sample(m,x,y,mode,smooth) if name!='pattern and drawing transforms' or (8<=x<88 and 8<=y<72) else (0,0,0,0) for y in range(80) for x in range(96)] for name,(m,mode,smooth) in fields.items()}
geometry={'curve mask across tiles':(80,400),'stroke across tiles':(80,400),'transformed stroke':(80,300),'curve clip and global alpha':(40,200)}
for backend in ('roman','cairo','thorvg'):
    actual=json.loads((a.results/('canvas-patterns-'+backend+'.json')).read_text());assert not actual['errors'] and len(actual['cases'])==24
    assert actual['observations']==[{'name':'unusable image before repetition validation','value':'null'}]
    for c in actual['cases']:
        name=c['name'];v=pixels(c)
        if name in geometry and name!='curve clip and global alpha':
            m=(2,0,0,1,8,8) if name=='transformed stroke' else (1,0,0,1,0,0)
            for i,q in enumerate(v):
                color=sample(m,i%96,i//96)
                assert delta(q,tuple(round(c*q[3]/255) for c in color))<=1,(backend,name,i,'pattern color/matrix')
        if name not in fields:continue
        m,mode,smooth=fields[name];want=field_oracles[name];ties=0;maximum=0
        for i,(got,w) in enumerate(zip(v,want)):
            error=delta(got,w);maximum=max(maximum,error)
            if error<=2:continue
            u,t=uv(m,i%96+.5,i//96+.5)
            # Exactly-on-texel boundaries can round to either neighbor under
            # mathematically equivalent double matrix evaluation orders.
            candidates=[]
            if not smooth and (abs(u/4-round(u/4))<1e-12 or abs(t/4-round(t/4))<1e-12):
                alpha=w[3]
                for du,dv in ((-1e-10,-1e-10),(-1e-10,1e-10),(1e-10,-1e-10),(1e-10,1e-10)):
                    candidates.append(tuple(round(q*alpha/255) for q in texel(math.floor(u+du),math.floor(t+dv))))
            assert candidates and min(delta(got,q) for q in candidates)<=2,(backend,name,i%96,i//96,got,w,error)
            ties+=1
        oracles.append(dict(backend=backend,name=name,max_error=maximum,reviewed_exact_texel_ties=ties))
    for engine in ('webkit','blink'):
        reference=json.loads((a.references/(engine+'.json')).read_text())['results']
        assert len(reference['cases'])==24 and actual['conversions']==reference['conversions']
        assert reference['errors']==(['pattern transform snapshot per draw pixel 1,41: 255,0,0,255','conversion before zero check: SyntaxError'] if engine=='webkit' else [])
        assert reference['observations']==[{'name':'unusable image before repetition validation','value':'SyntaxError'}]
        for c,r in zip(actual['cases'],reference['cases']):
            name=c['name'];assert name==r['name'];v,w=pixels(c),pixels(r);ds=[delta(x,y) for x,y in zip(v,w)];review=None
            if engine=='webkit' and name=='pattern transform snapshot per draw':
                assert all(q==texel(x,y) for y in range(80) for x in range(96) for q in [w[y*96+x]])
                assert all(q==texel(x if y<40 else x-4,y) for y in range(80) for x in range(96) for q in [v[y*96+x]])
                review='WebKit retains old pattern matrix after first drawing; Blink/Aster use the updated matrix.'
            elif name in fields:
                # The independent oracle above checks every Aster pixel. In
                # browser comparison permit sampling differences only near a
                # source color boundary or a finite image boundary.
                m,mode,smooth=fields[name];interior=0
                for i,d in enumerate(ds):
                    if d<=3:continue
                    x,y=i%96,i//96;u,t=uv(m,x+.5,y+.5)
                    color_edge=min(u%4,4-u%4,t%4,4-t%4)<=1.01
                    finite_edge=any(min(abs(q),abs(q-8))<=1.01 for axis,q in enumerate((u,t)) if not mode&(1<<axis))
                    if not color_edge and not finite_edge:interior+=1
                assert not interior,(backend,engine,name,'unexplained interior',interior)
                review='Independent nearest/bilinear and finite-area oracle passes; browser differences are confined to source color/finite-domain boundaries.' if max(ds)>3 else None
            elif name in geometry:
                limit,count=geometry[name];assert max(ds)<=limit and sum(d>3 for d in ds)<=count,(backend,engine,name,max(ds),sum(d>3 for d in ds))
                for i,d in enumerate(ds):
                    if d<=3:continue
                    x,y=i%96,i//96
                    if name=='curve clip and global alpha':assert abs(math.hypot(x+.5-48,y+.5-40)-32)<1.5
                    else:
                        neighbors=[j*96+k for j in range(max(0,y-1),min(80,y+2)) for k in range(max(0,x-1),min(96,x+2))]
                        boundary=any(v[n][3]!=v[i][3] or w[n][3]!=w[i][3] for n in neighbors)
                        if not boundary:
                            assert engine=='webkit' and name=='transformed stroke' and abs(v[i][3]-w[i][3])<=1
                            u,t=uv((2,0,0,1,8,8),x+.5,y+.5);assert min(u%4,4-u%4,t%4,4-t%4)<=1.01
                review='Geometry coverage differences stay at path boundaries. WebKit also filters transformed stroke texels; Aster nearest colors are checked independently.'
            else:assert max(ds)<=3,(backend,engine,name,max(ds))
            rows.append(dict(backend=backend,engine=engine,name=name,max_error=max(ds),pixels_over_3=sum(d>3 for d in ds),reviewed_difference=review))
    img=json.loads((a.results/('canvas-pattern-images-'+backend+'-app.json')).read_text())
    assert not img['errors'] and len(img['cases'])==16 and all('rgba' in c for c in img['cases'])
    assert img==json.loads((a.results/('canvas-pattern-images-'+backend+'-app.astp.json')).read_text())
    for engine in ('webkit','blink'):
        ref=json.loads((a.image_references/(engine+'.json')).read_text())['results'];assert not ref['errors'] and len(ref['cases'])==16
        for c,r in zip(img['cases'],ref['cases']):
            name=c['name'];assert name==r['name'];v=pixels(c,64,48);review=None
            if r.get('error'):
                assert engine=='webkit' and name in ('SVG intrinsic tile','SVG transformed tile','SVG fractional tile','SVG pattern before replacement','pattern retains original SVG') and r['error']=='SecurityError'
                review='Observed WKWebView denies pixel readback after pattern from this same-origin SVG; not a pixel-equivalence result.';ds=[]
            else:
                w=pixels(r,64,48);ds=[delta(x,y) for x,y in zip(v,w)]
            if name=='SVG ratio concrete size':
                want=[(255,0,0,255) if x<32 else (0,0,255,255) for y in range(48) for x in range(64)]
                assert v==want
                if engine=='webkit':assert w==[(0,0,0,255)]*(64*48);review='WebKit produces solid black for this viewBox-only pattern; Aster/Blink use destination concrete size.'
                else:assert w==want
            elif name=='SVG fractional tile':
                assert v==[(255,0,0,255) if (x+.5)%5.5<2.75 else (0,0,255,255) for y in range(48) for x in range(64)]
                if engine=='blink':
                    assert w==[(255,0,0,255) if x%6<3 else (0,0,255,255) for y in range(48) for x in range(64)]
                    review='Aster preserves 5.5 CSS-pixel repetition; Blink rounds the tile period to 6 pixels.'
            elif not review:assert max(ds)<=3,(backend,engine,name,max(ds))
            rows.append(dict(backend=backend,engine=engine,name=name,max_error=max(ds) if ds else None,pixels_over_3=sum(d>3 for d in ds),reviewed_difference=review))
for folder,source in ((a.references,'canvas_patterns.js'),(a.image_references,'canvas_pattern_images.js')):
    assert (folder/'reference.html').read_text()=='<!doctype html><body><script>'+(Path(__file__).parent/source).read_text()+'</script>'
a.output.mkdir(parents=True,exist_ok=True)
(a.output/'comparison.json').write_text(json.dumps(rows,indent=2)+'\n');(a.output/'oracles.json').write_text(json.dumps(oracles,indent=2)+'\n')
print('PASS',len(rows),'browser case comparisons;',len(oracles),'full-image independent sampling oracles;',sum(r['max_error'] is None for r in rows),'explicit WebKit readback exclusions')
