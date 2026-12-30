# Aster | Text overflow rendering | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Compare live overflowed lines with explicit reference strings in the same window."""
import argparse
import json
from pathlib import Path
from tempfile import TemporaryDirectory
from PIL import Image, ImageChops
from effects import run

MARKUP = """
<style>
.col{position:absolute;left:0;top:0;width:145px}.ref{left:156px}
.row{height:24px;width:106px;line-height:24px;white-space:nowrap;overflow:hidden;color:#172635}
.actual .row{text-overflow:ellipsis}
.hit{color:#257b62}.atomic{display:inline-block;width:90px;height:12px;background:#d55c32}
.rtl{direction:rtl}.multi{white-space:pre;height:48px}
</style>
<div class="col actual"></div><div class="col ref"></div>
<script>
const long='HHHHHHHHHHHHHHHHHHHH', mark='…', composed='e\\u0301';
const samples=[
 ['plain',long,'HHHH'],
 ['styled','<span class="hit">'+long+'</span>','<span class="hit">HHHH</span>'],
 ['atomic','HHHH<i class="atomic"></i>HHH','HHHH'],
 ['rtl','א'.repeat(20),'א'.repeat(4)],
 ['multi',composed.repeat(20)+'\\nHi',composed.repeat(4)],
 ['narrow','HHHHHHHH','H']
];
const sets=[];
for(const [id,source,prefix] of samples){
 const a=document.createElement('div'),r=a.cloneNode(false);
 a.className=r.className='row '+id;
 document.querySelector('.actual').appendChild(a);document.querySelector('.ref').appendChild(r);
 a.innerHTML=source;
 sets.push({id,source,prefix,a,r});
}
function setup(wide,scale){
 for(const s of sets){
   const {id,a,r,source,prefix}=s;
   r.innerHTML=id==='narrow'?'H':prefix+mark+(id==='multi'?'\\nHi':'');
   const probe=document.createElement('span');probe.style.whiteSpace='pre';
   probe.innerHTML=prefix+(id==='narrow'?'':mark);document.body.appendChild(probe);
   const w=id==='narrow'?4:Math.ceil(probe.getBoundingClientRect().width)+3;
   probe.remove();a.style.width=r.style.width=(wide?142:w)+'px';
   if(wide){
     a.textContent=r.textContent='Hi';
   }else a.innerHTML=source;
 }
 for(const col of document.querySelectorAll('.col')){
   col.style.transformOrigin='0 0';col.style.transform='scale('+scale+')';
 }
}
setup(false,1);
let phase=0;
advance=()=>{
 ++phase;setup(phase===1,phase===2?0.875:1);
 if(phase===3 || phase===4)for(const {id,a,r,source} of sets){
   r.innerHTML=source;
   if(phase===3){
     a.scrollLeft=r.scrollLeft=id==='rtl'?-10000:10000;
     if(id==='plain')note('scrolled',a.scrollLeft>0 && a.scrollLeft===r.scrollLeft);
   }else{
     a.style.textOverflow='clip';a.scrollLeft=r.scrollLeft=0;
   }
 }
 if(phase===5)for(const {a,r} of sets){a.style.textOverflow='ellipsis';a.scrollLeft=r.scrollLeft=0;}
};
document.querySelector('.actual .styled').addEventListener('click',e=>{
 note('target',[e.target.className,e.currentTarget.textContent,e.currentTarget.scrollWidth>e.currentTarget.clientWidth])
});
</script>
"""
ROWS = [('plain', 0, 24), ('styled', 24, 48), ('atomic', 48, 72),
        ('rtl', 72, 96), ('multi', 96, 144), ('narrow', 144, 168)]

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('engine', choices=('roman','cairo','thorvg','blink','webkit'))
    parser.add_argument('binary', type=Path)
    parser.add_argument('out', type=Path)
    for key in ('fonts','regular','bold'):
        parser.add_argument('--'+key, type=Path, required=True)
    parser.add_argument('--headless', action='store_true')
    args=parser.parse_args()
    args.motion=args.inject=False
    args.binary=args.binary.resolve()
    actions=[(0,'move',355,240),(490,'down',64,45),(540,'up',64,45),
             (890,'down',310,210),(935,'up',310,210),
             (1410,'down',310,210),(1455,'up',310,210),
             (1960,'down',310,210),(2005,'up',310,210),
             (2490,'down',310,210),(2535,'up',310,210),
             (3020,'down',310,210),(3065,'up',310,210)]
    shots=[(340,'initial'),(1190,'short'),(1730,'scaled'),(2300,'scrolled'),(2790,'clip'),(3310,'restored')]
    with TemporaryDirectory() as td:
        root=Path(td);app=root/'app';app.mkdir()
        run.assets(app,args)
        result=run.run(args,app,root,10,MARKUP,(800,480),(actions,shots))
    differences={}
    for _,name in shots:
        image=Image.open(args.out/'10-800'/(name+'.png')).convert('RGB')
        scale=0.875 if name=='scaled' else 1
        differences[name]={}
        for id,y,end in ROWS:
            top=12+round(y*scale);bottom=min(170,12+round(end*scale))
            width=round(142*scale)
            a=image.crop((12,top,12+width,bottom));b=image.crop((168,top,168+width,bottom))
            pixels=sum(max(p)>35 for p in ImageChops.difference(a,b).getdata())
            differences[name][id]=pixels
    events=result['observed']['events']
    hits=[entry for entry in events if entry[0]=='target']
    passed=(max(max(group.values()) for group in differences.values())<=8 and
            hits==[['target',['hit','H'*20,True]]] and ['scrolled',True] in events and not result['page_errors'])
    data=dict(passed=passed,differing_pixels=differences,**result)
    (args.out/'results.json').write_text(json.dumps(data,ensure_ascii=False,indent=2)+'\n')
    print('PASS' if passed else 'FAIL',args.engine,differences,hits)
    return 0 if passed else 1

if __name__=='__main__':
    raise SystemExit(main())
