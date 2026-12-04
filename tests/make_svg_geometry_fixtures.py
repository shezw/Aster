#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""One authored geometry corpus for Aster C and real browser SVG witnesses."""
import html
import json
from pathlib import Path
import sys

source, output = map(Path, sys.argv[1:])
cases = json.loads(source.read_text())
output.mkdir(parents=True, exist_ok=True)
header = ['/* Aster | A S T E R | generated SVG geometry fixtures */',
          'typedef struct {const char *id,*tag,*data,*transform,*aspect;',
          'double numbers[6],viewbox[4];unsigned char color[3];',
          'bool stroke,evenodd,invalid,invalid_transform,has_viewbox;} SvgCase;',
          'static const SvgCase svg_cases[]={']
svgs = []
for case in cases:
    fields = [f'.{key}={json.dumps(case.get(key, ""))}'
              for key in ('id', 'tag', 'data', 'transform', 'aspect')]
    fields += [f'.{key}={{' + ','.join(map(str, case.get(key, [0]))) + '}'
               for key in ('numbers', 'viewbox', 'color')]
    fields += [f'.{key}={str(case.get(key, False)).lower()}'
               for key in ('stroke', 'evenodd', 'invalid', 'invalid_transform')]
    fields += ['.has_viewbox=' + str('viewbox' in case).lower()]
    header.append('{' + ','.join(fields) + '},')
    attrs = {}
    tag = case['tag']
    if tag == 'path':
        attrs['d'] = case['data']
    elif tag in ('polygon', 'polyline'):
        attrs['points'] = case['data']
    else:
        keys = {'rect': ('x', 'y', 'width', 'height', 'rx', 'ry'),
                'circle': ('cx', 'cy', 'r'), 'ellipse': ('cx', 'cy', 'rx', 'ry')}[tag]
        attrs.update(zip(keys, case['numbers']))
    color = 'rgb(' + ','.join(map(str, case['color'])) + ')'
    attrs.update(fill='none' if case.get('stroke') else color,
                 stroke=color if case.get('stroke') else 'none')
    attrs.update({'stroke-width': 4, 'stroke-linecap': 'round',
                  'stroke-linejoin': 'round', 'fill-rule': 'evenodd' if case.get('evenodd') else 'nonzero'})
    if case.get('transform'):
        attrs['transform'] = case['transform']
    rootattrs = {'xmlns': 'http://www.w3.org/2000/svg', 'width': 128, 'height': 112}
    if 'viewbox' in case:
        rootattrs.update(viewBox=' '.join(map(str, case['viewbox'])),
                         preserveAspectRatio=case['aspect'])
    def encode(attributes):
        return ' '.join(f'{key}="{html.escape(str(value), quote=True)}"' for key, value in attributes.items())
    svg = f'<svg {encode(rootattrs)}><{tag} id="shape" {encode(attrs)}/></svg>'
    (output / (case['id'] + '.svg')).write_text(svg)
    svgs.append(svg)
header.append('};\n')
(output / 'svg_cases.h').write_text('\n'.join(header))
script = '''
const cases=CASES,svgs=SVGS;
(async()=>{
 const output=document.createElement('canvas');output.width=512;output.height=896;
 const ctx=output.getContext('2d');ctx.fillStyle='white';ctx.fillRect(0,0,512,896);
 const results=[];
 for(let i=0;i<cases.length;i++){
   const c=cases[i],host=document.createElement('div');host.innerHTML=svgs[i];document.body.append(host);
   const element=host.querySelector('#shape'),b=element.getBBox(),m=element.getCTM();
   results.push({id:c.id,bounds:[b.x,b.y,b.width,b.height],matrix:[m.a,m.b,m.c,m.d,m.e,m.f]});
   const image=new Image(),url=URL.createObjectURL(new Blob([svgs[i]],{type:'image/svg+xml'}));
   await new Promise((resolve,reject)=>{image.onload=resolve;image.onerror=reject;image.src=url;});
   ctx.drawImage(image,(i%4)*128,Math.floor(i/4)*112);URL.revokeObjectURL(url);host.remove();
 }
 globalThis.__wptResults={cases:results,png:output.toDataURL('image/png')};globalThis.__wptFinished=true;
})().catch(e=>{globalThis.__wptResults={error:String(e)};globalThis.__wptFinished=true;});
'''.replace('CASES', json.dumps(cases)).replace('SVGS', json.dumps(svgs))
(output / 'reference.html').write_text('<!doctype html><!-- Aster SVG geometry witness -->\n<body><script>' + script + '</script>')
(output / 'ready').touch()
