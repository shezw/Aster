#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Package the SVG icon demo with local fonts and application assertions."""
from pathlib import Path
import shutil
import subprocess
import sys

output,fonts=map(Path,sys.argv[1:]);root=Path(__file__).resolve().parents[1]
app=output/'app';shutil.copytree(root/'examples/svg-icons',app,dirs_exist_ok=True)
for name in ('NotoSans-Regular.ttf','NotoNaskhArabic-Regular.ttf','NotoSansCJKsc-Regular.otf'):
    shutil.copyfile(fonts/name,app/name)
check='''<script>
window.addEventListener('load',()=>{
 const check=(v,m)=>{if(!v)throw Error(m)};
 const icons=document.querySelectorAll('.icons svg');
 check(icons.length===5,'five inline SVG roots sharing four symbols');
 check(document.querySelectorAll('symbol').length===4&&document.querySelectorAll('use').length===5,'shared symbol definitions');
 for(const icon of icons)check(Math.abs(icon.getBoundingClientRect().width-80)<.01,'SVG icon width');
 document.getElementById('theme').click();
 check(getComputedStyle(icons[0]).stroke==='rgb(155, 55, 92)','button changes inherited SVG theme');
 document.getElementById('clock').click();
 check(document.getElementById('hand').getAttribute('d')==='M7 12H12L15 7','button changes SVG path');
 document.getElementById('theme').click();document.getElementById('clock').click();
 document.getElementById('gradient').click();
 check(document.getElementById('tone').getAttribute('gradientTransform')==='rotate(90 .5 .5)','button changes gradient transform');
 check(getComputedStyle(document.getElementById('accent')).stopColor==='rgb(233, 155, 66)','button changes gradient stop');
 document.getElementById('gradient').click();
 document.getElementById('clipping').click();
 check(document.getElementById('clip-window').getAttribute('width')==='70','button changes clip silhouette');
 document.getElementById('clipping').click();
 console.log('SVG_ICONS_PASS');
});
</script>'''
with (app/'index.html').open('a') as stream:stream.write(check)
subprocess.run([sys.executable,str(root/'tools/pack.py'),str(app),str(output/'app.astp')],check=True)
