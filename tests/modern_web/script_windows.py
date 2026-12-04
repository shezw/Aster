# Aster | Scripted navigation, source preservation and rendered pixels | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Replay a hydrated card and check the actual child page before returning."""
from math import isqrt
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory

from govuk_task import packet

STYLE = '<style>*{margin:0;padding:0}button,a{display:block;width:140px;height:40px}</style>'
SOURCE = """<title>Search</title><base href="./"><a href="item.html">Product</a>
<button>Verify return</button><button>Isolated</button><button>Blank</button>
<button>Cancel pending</button><script>
const check=(v,s)=>{if(!v)throw Error(s)};
const a=document.querySelector('a'), area=document.createElement('area');
check(a instanceof HTMLAnchorElement && area instanceof HTMLAreaElement,'interface');
check(String(a)===a.href && a.href==='file:///item.html' && a.pathname==='/item.html','resolved href');
check(a.getAttribute('href')==='item.html' && a.relList===a.relList && a.relList.supports('opener'),'attributes');
area.href='https://user:pw@a.example:83/p?q#f';area.port='443';area.hash='x y';
check(area.origin==='https://a.example' && area.hash==='#x%20y' && area.password==='pw','parts');
const base=document.querySelector('base');
const section=document.createElement('section'), replacement=document.createElement('base');
replacement.href='/catalog/';section.appendChild(replacement);document.head.insertBefore(section,base);
check(a.pathname==='/catalog/item.html','first base in inserted subtree');section.remove();
check(a.pathname==='/item.html','first base restored on detaching subtree');
let child, canceled;
check(open('item.html')===null && open('','_self')===window,'no transient activation');
try{open('http://[');throw Error('invalid accepted')}catch(e){check(e.name==='SyntaxError','invalid URL')}
a.onclick=e=>{
    e.preventDefault();
    sessionStorage.setItem('search','before');
    child=window.open(a,'Product');
    sessionStorage.setItem('search','after');
    check(child && !child.closed && child.window===child && child.opener===window,'pending identity');
    check(open('','Product')===child && open('item.html','_blank')===null,'reuse or block');
    document.title='Saved search';
};
const buttons=document.querySelectorAll('button');
buttons[0].onclick=()=>{check(child.closed && sessionStorage.getItem('search')==='after','closed handle and session');document.title='Restored search'};
buttons[1].onclick=()=>{check(open('alone.html','Product','NoOpener = Yes')===null,'isolated result')};
buttons[2].onclick=()=>{check(open('','_blank'),'blank handle')};
buttons[3].onclick=()=>{canceled=open('missing.html','_blank');canceled.close();
    check(canceled.closed,'pending close');document.title='Canceled before load'};
</script>"""
ITEM = """<title>Product 42</title><style>body{background:#246cac}</style><button>Return</button>
<script>if(!opener || opener.closed || opener.window!==opener || open('','Product')!==window)
throw Error('child relationships'); if(sessionStorage.getItem('search')!=='before')throw Error('session snapshot');
sessionStorage.setItem('search','child');if(!opener.opener && self===top)console.log('ITEM 42');
document.querySelector('button').onclick=()=>{opener=null;if(opener!==null)throw Error('disown');close()}</script>"""
ALONE = """<title>Isolated</title><button>Close</button><script>if(opener!==null)throw Error('isolation');
document.querySelector('button').onclick=()=>close()</script>"""


def main():
    binary, fonts, backend = sys.argv[1:4]
    window = sys.argv[4:] == ['--window']
    with TemporaryDirectory() as folder:
        root = Path(folder)
        for f in Path(fonts).iterdir():
            if f.suffix in ('.ttf', '.otf'):
                shutil.copy(f, root)
        for name, body in [('index', SOURCE), ('item', ITEM), ('alone', ALONE)]:
            (root / (name + '.html')).write_text('<!doctype html>' + STYLE + body)
        for label, clicks, title in [
            ('open', [20], 'Product 42'), ('return', [20, 20, 60], 'Restored search'),
            ('isolated', [100], 'Isolated'), ('blank', [140], ''),
            ('cancel', [180], 'Canceled before load')
        ]:
            replay = bytearray()
            for i, y in enumerate(clicks, 1):
                replay += packet(0, 55, y, 250*i) + packet(2, 55, y, 250*i+35)
            events, frame = root / 'events.ainp', root / 'frame.argb'
            events.write_bytes(replay)
            proc = subprocess.run([binary, '--app', folder, '--backend', backend,
                *([] if window else ['--headless']),
                '--budget-mib', '8', '--viewport', '240x220', '--trace-navigation',
                '--timed-replay', events, '--run-ms', str(len(clicks)*250+200), '--dump', frame],
                capture_output=True, text=True, timeout=18)
            log = proc.stdout+proc.stderr
            titles = [line.split(' title=', 1)[1] for line in log.splitlines()
                      if line.startswith('document nodes=') and ' title=' in line]
            if (proc.returncode or not titles or titles[-1] != title or 'closed_blocks=1' not in log or
                    'exceptions=0' not in log or ('context closed;' not in log and label == 'return')):
                raise SystemExit(label+'\n'+log)
            if label == 'open':
                rgba = frame.read_bytes()
                scale = isqrt(len(rgba)//(240*220*4))
                if not scale or len(rgba) != 240*220*4*scale**2:
                    raise SystemExit('Unexpected product framebuffer size')
                offset = (120*scale*240*scale+180*scale)*4
                if ('context=auxiliary' not in log or 'ITEM 42' not in log or
                        rgba[offset:offset+4] != bytes.fromhex('ac6c24ff')):
                    raise SystemExit('Product page or pixel missing\n'+log)
            if label == 'cancel' and 'target=file:///missing.html' in log:
                raise SystemExit(log)
        print(backend, 'script window open/return/isolation/blank/cancel and product pixel passed')


if __name__ == '__main__':
    main()
