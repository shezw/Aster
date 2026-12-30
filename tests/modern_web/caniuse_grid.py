# Aster | Can I use Chrome version cells in the submitted frame | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
from collections import Counter
import json
import math
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory
from PIL import Image
from blog_task import boxes

URL='https://caniuse.com/css-grid'

# The reference crop starts at CSS (65,595), DPR 2. The striped red is two
# distinct paints. Its individual antialiased edge colors are not flat fills.
REFERENCE=Path(__file__).resolve().parents[2]/'docs/reports/modern-web-public-pilot/caniuse/support-cells/webkit-cells.png'
VERSIONS=[
    ('29 - 56','Not supported',(72.5,631.5,74,30),[(196,66,48),(180,59,43),(255,255,255)]),
    ('57','Supported',(72.5,665.5,74,30),[(42,132,54),(255,255,255)]),
]

def coverage(frame,bounds,scale,palette,origin=(0,0)):
    x,y,w,h=bounds
    x-=origin[0];y-=origin[1]
    region=(math.ceil((x+1)*scale),math.ceil((y+1)*scale),math.floor((x+w-1)*scale),math.floor((y+h-1)*scale))
    colors=Counter(frame.crop(region).getdata());total=sum(colors.values())
    return [round(sum(n for rgb,n in colors.items() if max(abs(a-b) for a,b in zip(rgb,c))<=3)/total,4) for c in palette]

def main():
    parser=argparse.ArgumentParser()
    for name in ('binary','app','ca','output'):parser.add_argument(name,type=Path)
    parser.add_argument('--backend',choices=('roman','cairo','thorvg'),default='cairo')
    args=parser.parse_args();args.output.mkdir(parents=True,exist_ok=True)
    with TemporaryDirectory() as tmp:
        path=Path(tmp)/'feature.argb'
        run=subprocess.run([args.binary,'--app',args.app,'--entry',URL,'--ca',args.ca,'--deny-remote-local',
            '--backend',args.backend,'--budget-mib','unlimited','--viewport','1366x768','--run-ms','12500',
            '--trace-navigation','--trace-boxes','h3.title,h4.browser-heading,.stat-cell','--dump',path],
            capture_output=True,text=True,errors='replace',timeout=90)
        log=run.stdout+'\n'+run.stderr;(args.output/'session.log').write_text(log)
        data=path.read_bytes();scale=math.isqrt(len(data)//(1366*768*4));size=(1366*scale,768*scale)
        if len(data)!=4*size[0]*size[1]:raise ValueError('Incomplete submitted frame')
        frame=Image.frombytes('RGBA',size,data,'raw','BGRA').convert('RGB')
        frame.resize((1366,768),Image.Resampling.LANCZOS).save(args.output/'grid.png')
        rows=boxes(log);heads=[r for r in rows if r['tag']=='h4' and r['text'].strip()=='Chrome']
        cells=[];reference=Image.open(REFERENCE).convert('RGB')
        for prefix,status,geometry,palette in VERSIONS:
            if not heads:break
            x,y,w,h=heads[0]['rect'];center=x+w/2
            for row in rows:
                text=' '.join(row['text'].split())
                if row['tag']!='div' or not re.match(re.escape(prefix)+r'\s*:',text) or status not in text:continue
                left,top,width,height=row['rect']
                if not left<=center<left+width:continue
                actual=coverage(frame,row['rect'],scale,palette)
                expected=coverage(reference,geometry,2,palette,(65,595))
                cells.append(dict(version=prefix,text=text,rect=row['rect'],referenceRect=geometry,
                                  palette=palette,actualFractions=actual,referenceFractions=expected,
                                  geometryPass=all(abs(a-b)<=2 for a,b in zip(row['rect'],geometry)),
                                  colorsPass=all(abs(a-b)<=.12 for a,b in zip(actual,expected)),
                                  textInkPass=actual[-1]>.015))
                break
        urls=re.findall(r'^document-url (.+)$',log,re.M)
        title=next((r['text'].strip() for r in rows if r['tag']=='h3'),None)
        result=dict(url=URL,documentURL=urls[-1] if urls else None,title=title,dpr=scale,backend=args.backend,hostExit=run.returncode,
                    chrome=heads,visibleCellCount=sum(r['tag']=='div' for r in rows),cells=cells,
                    errors=re.findall(r'^JS: (.+)$',log,re.M))
        result['cleanHost']=run.returncode==0 and not result['errors']
        result['passed']=(result['documentURL']==URL and title=='CSS Grid Layout (level 1)' and
                          len(cells)==2 and heads[0]['hit'] and
                          all(c['geometryPass'] and c['colorsPass'] and c['textInkPass'] for c in cells))
        (args.output/'result.json').write_text(json.dumps(result,indent=2)+'\n')
        print(json.dumps(result));return int(not result['passed'])

if __name__=='__main__':raise SystemExit(main())
