#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Independent floating-point Gaussian convolution; no production box radii."""
import argparse,json,math,subprocess
from pathlib import Path
def gaussian(values,w,h,channels,sigma):
    if not sigma:return list(values)
    radius=math.ceil(5*sigma);weights=[math.exp(-.5*(i/sigma)**2) for i in range(-radius,radius+1)];total=sum(weights)
    weights=[x/total for x in weights]
    def axis(src,vertical):
        dst=[0.]*len(src);major,minor=(w,h) if vertical else (h,w);stride=w*channels if vertical else channels
        for row in range(major):
            for channel in range(channels):
                base=row*(channels if vertical else w*channels)+channel
                for at in range(minor):
                    dst[base+at*stride]=sum(src[base+j*stride]*weights[j-at+radius] for j in range(max(0,at-radius),min(minor,at+radius+1)))
        return dst
    return axis(axis(values,False),True)
def main():
    parser=argparse.ArgumentParser();parser.add_argument('runner',type=Path);parser.add_argument('output',type=Path);args=parser.parse_args();args.output.mkdir(parents=True,exist_ok=True)
    rows=[];w=h=97
    for sigma in (0,.01,.25,.5,1,2,3,3.01,4,6,8,12):
        for name,channels in (('rectangle',1),('thin',1),('premultiplied',4)):
            source=bytearray(w*h*channels)
            for y in range(h):
                for x in range(w):
                    ink=(39<=x<58 and 36<=y<61) if name!='thin' else (x==48 and 35<=y<62)
                    if ink:source[(y*w+x)*channels:(y*w+x+1)*channels]=bytes([255] if channels==1 else [70,120,150,180])
            tag=f'{name}-{sigma}';inp=args.output/(tag+'.in');out=args.output/(tag+'.out');inp.write_bytes(source)
            process=subprocess.run([str(args.runner.resolve()),'--oracle',str(sigma),str(w),str(h),str(channels),str(inp),str(out)],capture_output=True,text=True)
            assert process.returncode==0,process.stderr
            want=gaussian(source,w,h,channels,sigma);actual=out.read_bytes();assert len(actual)==len(want)
            error=max(abs(a-b) for a,b in zip(actual,want));limit=1.1 if sigma<=3 else 255*.05
            rows.append(dict(scene=name,sigma=sigma,max_error=error,limit=limit,plan=process.stdout.strip()))
            print(tag,'max_error',round(error,4),flush=True);assert error<=limit,rows[-1]
    (args.output/'results.json').write_text(json.dumps(rows,indent=2)+'\n')
    print(f'PASS {len(rows)} independent Gaussian comparisons')
if __name__=='__main__':main()
