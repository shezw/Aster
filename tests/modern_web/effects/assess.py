# Aster | A S T E R | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Compare the same captured states, retaining reference disagreements and page errors."""
import argparse
from collections import Counter
import json
from pathlib import Path
import sys
from PIL import Image, ImageChops, ImageFilter, ImageOps

ENGINES=('mac-cairo','mac-thorvg','linux-cairo','linux-thorvg')
TEXT={2,5,6,7,8,9,10,11,12,23,24,25,26,27,28,29,30,38,39,40}
MIDDLE={'quarter','half','three-quarters'}
# Use a separate, tighter region for the effect whose disappearance is easily hidden.
BOXES={5:(12,12,146,158),6:(12,12,277,110),7:(12,12,292,62),8:(12,12,220,128),
       9:(12,12,268,52),10:(12,12,144,48),12:(12,12,222,136),13:(12,12,147,107),
       14:(12,12,106,112),23:(12,12,205,58),24:(13,12,242,64),25:(12,12,263,54),
       26:(12,12,230,108),27:(7,7,216,100),28:(12,12,242,130),29:(12,12,255,62),
       30:(12,12,220,87),31:(12,12,185,106),32:(12,12,157,92),33:(12,12,187,116),
       34:(12,12,218,73),35:(12,12,310,98),36:(12,12,211,56),37:(12,12,242,112),
       38:(12,12,250,126),39:(12,12,180,113),40:(12,12,231,98)}


def selection_pixels(initial,frame,color,lines):
    changed=ImageChops.difference(initial,frame).getbbox()
    bands=[]
    bright=total=0
    for left,top,right,bottom in lines:
        pixels=frame.load()
        xs=[x for x in range(frame.width) if pixels[x,top+1]==color]
        actual=[min(xs),max(xs)+1] if xs else None
        bands.append(dict(expected=[left,right],actual=actual))
        # Opaque interiors of formerly dark glyphs must take the author's white.
        for before,after in zip(initial.crop((left,top,right,bottom)).getdata(),
                                frame.crop((left,top,right,bottom)).getdata()):
            if max(before)<64:
                total+=1;bright+=min(after)>=190
    if lines:
        expected=(min(r[0] for r in lines),lines[0][1],max(r[2] for r in lines),lines[-1][3])
        bounds_ok=changed and all(abs(a-b)<=1 for a,b in zip(changed,expected))
        correct=bool(bounds_ok and total and bright/total>=.9 and all(
            b['actual'] and max(abs(x-y) for x,y in zip(b['expected'],b['actual']))<=1 for b in bands))
    else:
        correct=changed is None
    return dict(changed_bounds=changed,background_pixels=Counter(frame.getdata())[color],
                line_bands=bands,white_glyph_centers=[bright,total],passed=correct)


def max_channel(rgb):
    r,g,b=rgb.split()
    return ImageChops.lighter(r,ImageChops.lighter(g,b))


def count_over(image,limit):
    return sum(image.histogram()[limit+1:])


def image_score(a,b,box):
    a=a.crop(box).filter(ImageFilter.GaussianBlur(.8))
    b=b.crop(box).filter(ImageFilter.GaussianBlur(.8))
    diff=max_channel(ImageChops.difference(a,b))
    # Denominator covers foreground from both images. White margins cannot dilute a mismatch.
    ink=max_channel(ImageOps.invert(ImageChops.darker(a,b)))
    return round(count_over(diff,28)/max(1,count_over(ink,14)),4)


def semantic(n,obs):
    c=obs['controls'];log=[i[0] for i in obs['events']]
    if n in (4,12,18,22,38):return c['pane']>0
    if n==23:return obs['active']=='second'
    if n==24:return c['edit']=='拼音' and all(k in log for k in ('compositionstart','compositionupdate','compositionend'))
    if n==25:return obs['selection']=='Gate 4 باب رقم 12'
    if n==26:return c['choice'] and c['status']=='Name required'
    if n==27:return log.count('opened')==1 and log.count('closed')==1 and obs['active']=='open'
    if n==28:return c['pane']==62 and c['outer']==55
    if n==29:return 82<=int(c['slider'])<=96 and c['value']==c['slider'] and log.count('value')>=2
    if n==30:return ['pointercancel','touch'] in obs['events'] and c['status']=='pointercancel'
    if n==35:return obs['width']==390
    if n==36:return all(e in log for e in ('animationstart','animationiteration','animationend'))
    if n==39:return c['pick']=='Selected' and 'picked' in log
    if n==40:return c['result']=='Hit' and 'moving-hit' in log
    return True


def geometry(o,r):
    a,b=o['boxes'],r['boxes']
    if len(a)!=len(b):return 9999
    return round(max((abs(x-y) for aa,bb in zip(a,b) for x,y in zip(aa,bb)),default=0),2)


def ellipsis(image):
    # The pinned Latin face ends this fixture with three separated baseline dots.
    area=image.crop((127,22,144,42)).convert('L').point(lambda v:255 if v<150 else 0)
    box=area.getbbox()
    if not box or box[3]-box[1]>5:return False
    columns=[bool(area.crop((x,0,x+1,area.height)).getbbox()) for x in range(area.width)]
    return sum(is_ink and (x==0 or not columns[x-1]) for x,is_ink in enumerate(columns))==3


def second_line_bounds(image):
    ink=image.crop((12,58,277,104)).convert('L').point(lambda v:255 if v<145 else 0)
    box=ink.getbbox()
    return list(box) if box else []


def close_edges(a,b):
    return len(a)==len(b) and all(abs(x-y)<=2 for x,y in zip(a,b))

def focus_ring(image):
    # Return the location as well as the presence of the authored focus color.
    color=Image.new('RGB',image.size,(22,108,152))
    mask=max_channel(ImageChops.difference(image,color)).point(lambda v:255 if v==0 else 0)
    return list(mask.getbbox() or ()) if mask.histogram()[255]>40 else []


def ime_glyphs(image):
    # The frozen input starts at x=48. Compare only the characters in the
    # editor, independently of its native chrome and the adjacent live output.
    crop=image.crop((52,19,108,45))
    points={(x,y) for x in range(crop.width) for y in range(crop.height)
            if max(rgb:=crop.getpixel((x,y)))<145 and max(rgb)-min(rgb)<55}
    rows={y for y in range(crop.height) if sum((x,y) in points for x in range(crop.width))>37}
    columns={x for x in range(crop.width) if sum((x,y) in points for y in range(crop.height))>=25}
    ink={(x,y) for x,y in points if x not in columns and y not in rows}
    if not ink:return set()
    left=min(x for x,y in ink);top=min(y for x,y in ink)
    return {(x-left,y-top) for x,y in ink}


def glyph_overlap(a,b):
    if not a or not b:return 0
    return max(2*len(a & {(x+dx,y+dy) for x,y in b})/(len(a)+len(b))
               for dx in range(-2,3) for dy in range(-2,3))


def composition_mark(preedit,committed):
    # Both frames show the same characters. Look for feedback across the word,
    # allowing either a platform underline or selection highlight. A caret alone is too narrow.
    box=(52,19,108,50)
    diff=max_channel(ImageChops.difference(preedit.crop(box),committed.crop(box)))
    return max(count_over(diff.crop((0,y,diff.width,y+1)),29) for y in range(diff.height))


def save_differences(root,folder,engine,key,stages):
    dest=folder/engine/key
    dest.mkdir(parents=True,exist_ok=True)
    for phase in stages:
        a,b,w=[Image.open(root/name/key/(phase+'.png')).convert('RGB') for name in (engine,'blink','webkit')]
        # Left to right: Aster, Blink, WebKit, then absolute RGB differences with each reference.
        strip=Image.new('RGB',(a.width*5,a.height),'white')
        for i,im in enumerate((a,b,w,ImageChops.difference(a,b),ImageChops.difference(a,w))):
            strip.paste(im,(i*a.width,0))
        strip.save(dest/(phase+'.png'))


def compare(root,rows,key,engine,injected=False):
    n=int(key[:2]);candidate=rows[engine].get(key,{});refs=[rows[t].get(key,{}) for t in ('blink','webkit')]
    all_rows=[candidate,*refs]
    if any('frames' not in r for r in all_rows):
        return {'state':'incomplete','issues':[r.get('error','missing capture') for r in all_rows if 'frames' not in r]}
    if refs[0]['markup_sha256']!=refs[1]['markup_sha256'] or (candidate['markup_sha256']==refs[0]['markup_sha256'])==injected:
        raise ValueError('mismatched inputs '+key)
    obs=candidate['observed'];r0,r1=(r['observed'] for r in refs)
    checks={'operation':bool(semantic(n,obs)),'script':not candidate.get('page_errors')}
    reference_split = semantic(n,r0)!=semantic(n,r1) or geometry(r0,r1)>1
    if min(geometry(obs,r0),geometry(obs,r1))>1:
        checks['geometry']=False
    scores={};details={};bbox=BOXES.get(n,(0,0,332,168))
    for frame in candidate['frames']:
        images=[Image.open(root/t/key/(frame+'.png')).convert('RGB') for t in (engine,'blink','webkit')]
        a,b,w=images
        if n==10: checks['ellipsis-dots']=ellipsis(a)
        if n==6:
            actual,blink,wk=map(second_line_bounds,images)
            checks['bidi-line-extent']=close_edges(actual,blink) or close_edges(actual,wk)
            reference_split |= not close_edges(blink,wk)
        if n==23:
            rings=[focus_ring(im) for im in images]
            details[frame]={'ring_bounds':rings}
            checks['focus-ring/'+frame]=(not rings[0] if frame=='initial' else
                bool(rings[0]) and any(close_edges(rings[0],r) for r in rings[1:] if r))
            reference_split |= not close_edges(rings[1],rings[2])
        if n==24:
            ink=[ime_glyphs(im) for im in images]
            overlaps=[round(glyph_overlap(ink[i],ink[j]),3) for i,j in [(0,1),(0,2),(1,2)]]
            details[frame]={'glyph_overlap':overlaps,'ink_pixels':[len(s) for s in ink]}
            checks['editor-glyphs/'+frame]=(not ink[0] if frame=='initial' else max(overlaps[:2])>=.75)
        scores[frame]=[image_score(a,b,bbox),image_score(a,w,bbox),image_score(b,w,bbox)]
        ab,aw,bw=scores[frame]
        tol=.15 if n in TEXT else .035
        if n>=31 and frame in MIDDLE:tol=.23
        if bw>tol:reference_split=True
        if min(ab,aw)>tol:checks['pixels/'+frame]=False
    # A working mid-animation must differ from both settled endpoints.
    if n==25:
        # A window snapshot may omit the selection overlay even when the DOM
        # exposes the correct range. Require visible evidence independently.
        renderers=(engine,'blink','webkit')
        for stage in ('initial','final'):
            metrics=[]
            for renderer in renderers:
                prefix=root/renderer/key
                with Image.open(prefix/'initial.png') as before,Image.open(prefix/(stage+'.png')) as after:
                    metrics.append(selection_pixels(before.convert('RGB'),after.convert('RGB'),(90,134,182),
                                   [(12,12,179,52)] if stage=='final' else []))
            details[stage]={'selection_pixels':metrics}
            checks['selected-glyphs/'+stage]=metrics[0]['passed']
            reference_split |= metrics[1]['passed']!=metrics[2]['passed']
    if n==24:
        marks=[]
        for renderer in (engine,'blink','webkit'):
            images=[Image.open(root/renderer/key/(stage+'.png')).convert('RGB') for stage in ('composition','final')]
            marks.append(composition_mark(*images))
        details['composition']['mark_columns']=marks
        checks['visible-preedit-feedback']=marks[0]>=30
        reference_split |= (marks[1]>=30)!=(marks[2]>=30)
    if n in (31,32,33,37):
        def middle_seen(renderer):
            images=[Image.open(root/renderer/key/(name+'.png')).convert('RGB') for name in ('initial','half','end')]
            return all(image_score(images[1],e,bbox)>.035 for e in (images[0],images[2]))
        checks['intermediate-frame']=middle_seen(engine)
        reference_split |= middle_seen('blink')!=middle_seen('webkit')
    issues=[k for k,v in checks.items() if not v]
    verdict='different' if issues else 'reference-split' if reference_split else 'aligned'
    return dict(state=verdict,issues=issues,reference_split=reference_split,geometry_css_px=[geometry(obs,r0),geometry(obs,r1)],
                fractions=scores,**({'details':details} if details else {}))


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('root',type=Path);p.add_argument('output',type=Path)
    p.add_argument('--engines',nargs='+',default=ENGINES)
    p.add_argument('--differences',type=Path,help='write three-way comparisons and both RGB differences')
    args=p.parse_args()
    rows={k:json.loads((args.root/k/'capture.json').read_text()) for k in [*args.engines,'blink','webkit']}
    fonts=[json.loads((args.root/k/'fonts.json').read_text()) for k in rows]
    if any(f!=fonts[0] for f in fonts):raise ValueError('different font inputs')
    report={}
    for key,row in rows['blink'].items():
        report[key]={'slug':row['slug'],**{k:compare(args.root,rows,key,k) for k in args.engines}}
        if args.differences:
            for engine in args.engines:
                if report[key][engine]['state'] in ('different','reference-split'):
                    save_differences(args.root,args.differences,engine,key,row['frames'])
    args.output.write_text(json.dumps(report,indent=2)+'\n')
    for k in args.engines:
        print(k,dict(Counter(v[k]['state'] for v in report.values())))
    return 0


if __name__=='__main__':sys.exit(main())
