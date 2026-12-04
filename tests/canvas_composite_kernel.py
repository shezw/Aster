#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Independent real-valued Porter-Duff/blend formula, single final rounding."""
import json,math,random,subprocess,sys
rng=random.Random(20261119)
def composite(s,d,mode,coverage=1,opaque=False):
    sa,da=s[3],d[3]
    # Factors ordered by the public names; blend functions use unassociated color.
    factors=[(1,1-sa),(da,0),(1-da,0),(da,1-sa),(1-da,1),(0,sa),(0,1-sa),(1-da,sa),(1,1),(1,0),(1-da,1-sa)]
    if mode<11:
        fs,fd=factors[mode];out=[min(1,a*fs+b*fd) for a,b in zip(s,d)]
    else:
        out=[]
        for a,b in zip(s[:3],d[:3]):
            cs=a/sa if sa else 0;cd=b/da if da else 0
            blend=cs*cd if mode==11 else 1-(1-cs)*(1-cd)
            out.append((1-sa)*b+(1-da)*a+sa*da*blend)
        out.append(sa+da-sa*da)
    out=[a*coverage+b*(1-coverage) for a,b in zip(out,d)]
    if opaque:out[3]=1
    return out
def unpack(v):return [(v>>i&255)/255 for i in (16,8,0,24)]
def color(opaque=False):
    a=255 if opaque else rng.randrange(256)
    return a<<24|rng.randrange(a+1)<<16|rng.randrange(a+1)<<8|rng.randrange(a+1)
if __name__=='__main__':
    vectors=[]
    for mode in range(13):
        for opaque in (False,True):
            for i in range(600):
                s,d=color(),color(opaque);clip=[0,1,64,127,128,254,255,rng.randrange(256)][i%8]
                vectors.append((mode,s,d,clip,opaque))
    text=''.join(f'{m} {s:x} {d:x} {c} {int(o)}\n' for m,s,d,c,o in vectors)
    run=subprocess.run([sys.argv[1],'--oracle'],input=text,text=True,capture_output=True,check=True)
    actual=[int(v,16) for v in run.stdout.split()];assert len(actual)==len(vectors)
    maximum=0
    for value,(m,s,d,c,o) in zip(actual,vectors):
        expected=composite(unpack(s),unpack(d),m,c/255,o)
        error=max(abs(round(a*255)-math.floor(b*255+.5)) for a,b in zip(unpack(value),expected))
        assert error<=1,(m,hex(s),hex(d),c,o,hex(value),expected,error)
        maximum=max(maximum,error)
    print(json.dumps(dict(vectors=len(vectors),max_premultiplied_error=maximum,tolerance=1)))
