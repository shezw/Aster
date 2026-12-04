# Aster | Cross-document node equality and native tree traversal regressions | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

with TemporaryDirectory() as tmp:
    path=Path(tmp)
    (path/'index.html').write_text("""<!doctype html><body><script>
const check=(v,msg)=>{if(!v)throw Error(msg)};
const doc=()=>document.implementation.createDocument(null,'');
const a=doc(),b=doc();
a.createElementNS('urn:padding','p');
const x=a.createElementNS('urn:test','a:node'),y=b.createElementNS('urn:test','a:node');
x.setAttributeNS('urn:attr','b:code','a\\0b');y.setAttributeNS('urn:attr','c:code','a\\0b');
check(x.isEqualNode(y) && y.isEqualNode(x),'cross-document IDs and unordered attribute prefixes');
y.setAttributeNS('urn:attr','c:code','a\\0c');check(!x.isEqualNode(y),'NUL suffix');
const x2=a.createElementNS('urn:test','a:node'),y2=b.createElementNS('urn:other','a:node');
check(!x2.isEqualNode(y2),'different namespace URIs');
const attr=x.getAttributeNodeNS('urn:attr','code'),other=y.getAttributeNodeNS('urn:attr','code');
other.value=attr.value;check(attr.isEqualNode(other) && !attr.isSameNode(other),'Attr value and identity');
const make=()=>document.createElement('div'),one=make(),two=make();
one.innerHTML='<b>lead</b><i>end</i>';two.innerHTML='<b>lead<i>end</i></b>';
check(!one.isEqualNode(two),'tree shape');
const host=make(),shadow=host.attachShadow({mode:'open'});shadow.append(make());
check(host.isEqualNode(make()),'shadow children separate');
const t=document.createElement('template'),u=document.createElement('template');
t.content.append(make());check(t.isEqualNode(u),'template contents separate');
const root1=make(),root2=make();let p=root1,q=root2;
for(let i=0;i<1200;i++){let n=make(),m=make();p.append(n);q.append(m);p=n;q=m;}
check(root1.isEqualNode(root2),'deep identical');q.id='last';check(!root2.isEqualNode(root1),'deep different');
for(const method of ['isEqualNode','isSameNode']){
    check(!p[method](null) && !p[method](undefined),'nullable');
    for(const fn of [()=>p[method](),()=>p[method]({}),()=>Node.prototype[method].call({},p)]){
        let type=false;try{fn()}catch(e){type=e instanceof TypeError}check(type,'argument or receiver');
    }
}
console.log('NODE_EQUALITY_PASS');
</script>""")
    proc=subprocess.run([sys.argv[1],'--app',path,'--run-ms','0'],capture_output=True,text=True,timeout=25)
    rows=[json.loads(line) for line in proc.stdout.splitlines()]
    assert proc.returncode==0 and any(r.get('message')=='NODE_EQUALITY_PASS' for r in rows), [
        r for r in rows if r.get('kind') in ('exception','result')]
