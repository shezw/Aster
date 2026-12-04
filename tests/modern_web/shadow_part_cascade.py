# Aster | Public parts across nested closed and open components | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Exercise part cascade, CSSOM and live invalidation in a single document."""
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

PAGE = r"""<!doctype html><style>
#outer::part(alias second){display:none}
#outer::part(alias){color:green}
#outer::part(alias){background-color:red!important}
</style><div id="outer"></div><script>
const host=document.getElementById('outer'),root=host.attachShadow({mode:'open'});
root.innerHTML='<style>x-item::part(label){color:purple} x-item::part(label){background-color:blue!important}</style><x-item exportparts="label:alias, other:second"></x-item>';
const item=root.querySelector('x-item'),inner=item.attachShadow({mode:'closed'});
inner.innerHTML='<style>header{display:block;height:68px}</style><header part="label other">Menu</header><div>Roadmap</div>';
const header=inner.querySelector('header'),link=inner.querySelector('div'),css=()=>getComputedStyle(header);
const checks=[];
function check(label,ok){checks.push([label,Boolean(ok)]);}
const linkTop=link.getBoundingClientRect().top;
check('multiple names suppress real layout box',header.getBoundingClientRect().height===0);
check('outer normal rule wins',css().color==='rgb(0, 128, 0)');
header.style.color='red';
check('outer normal overrides inner inline',css().color==='rgb(0, 128, 0)');
check('nearer important crosses forwarding',css().backgroundColor==='rgb(0, 0, 255)');
header.style.setProperty('color','blue','important');
check('innermost important wins',css().color==='rgb(0, 0, 255)');
header.style.removeProperty('color');
item.setAttribute('exportparts','label:alias, illegal::syntax');
check('removing an alias restores 68 pixels',header.getBoundingClientRect().height===68 && link.getBoundingClientRect().top===linkTop+68);
item.setAttribute('exportparts','label:alias, other:second');
check('restoring a forwarded name hides the box',link.getBoundingClientRect().top===linkTop);
header.part.remove('label');
check('DOMTokenList edit drops both outer declarations',css().display==='block' && css().color!=='rgb(0, 128, 0)');
header.part.add('label');
check('DOMTokenList edit restores both declarations',css().display==='none' && css().color==='rgb(0, 128, 0)');
check('query does not expose a closed root',item.shadowRoot===null && document.querySelector('#outer::part(alias)')===null);
check('structural suffix rejected',!CSS.supports('selector(::part(label):not(:first-child))'));
check('state suffix supported',CSS.supports('selector(::part(label):not(:hover))'));
const style=document.createElement('style');style.textContent='x-item::part( -label    second ) { color: red }';document.head.append(style);
const rule=style.sheet.cssRules[0];
check('CSSOM uses the same serialized selector in cssText',rule.selectorText==='x-item::part(-label second)' && rule.cssText.startsWith(rule.selectorText+' {'));
console.log('ASTER_PART_CHECKS='+JSON.stringify(checks));
</script>"""


def main():
    binary, fonts = map(Path, sys.argv[1:])
    with tempfile.TemporaryDirectory() as temp:
        app=Path(temp)
        (app/'index.html').write_text(PAGE)
        shutil.copyfile(fonts/'NotoSans-Regular.ttf',app/'NotoSans-Regular.ttf')
        run=subprocess.run([binary.resolve(),'--app',app],capture_output=True,text=True,timeout=15)
    records=[json.loads(s) for s in run.stdout.splitlines() if s]
    prefix='ASTER_PART_CHECKS='
    results=[json.loads(r['message'][len(prefix):]) for r in records
             if r.get('kind')=='console' and r.get('message','').startswith(prefix)]
    if run.returncode or len(results)!=1 or len(results[0])!=13 or not all(ok for _,ok in results[0]):
        raise SystemExit(run.stdout+run.stderr)
    print('13 shadow-part cascade, CSSOM and geometry checks passed')


if __name__=='__main__':
    main()
