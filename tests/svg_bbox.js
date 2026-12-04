/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(()=>{
    const check=(v,m)=>{if(!v)throw Error(m)};
    const equal=(n,v)=>{const b=n.getBBox();check(b instanceof SVGRect,'SVGRect result');
        check([b.x,b.y,b.width,b.height].every((x,i)=>Math.abs(x-v[i])<.0001),'bbox '+n.id);return b;};
    document.body.innerHTML='<svg width="120" height="100" viewBox="0 0 60 50"><g id="group" transform="translate(5 3)"><rect id="shape" x="10" y="10" width="20" height="15" /></g><defs id="definitions"><rect id="source" x="1" y="2" width="5" height="6" /></defs><use id="instance" href="#source" x="30" y="10" /></svg>';
    const shape=document.getElementById('shape'),group=document.getElementById('group'),instance=document.getElementById('instance');
    check(shape instanceof SVGGeometryElement && group instanceof SVGGraphicsElement,'SVG interface inheritance');
    equal(shape,[10,10,20,15]);equal(group,[10,10,20,15]);equal(instance,[31,12,5,6]);
    equal(document.getElementById('definitions'),[1,2,5,6]);
    const snapshot=shape.getBBox();shape.setAttribute('width','35');equal(shape,[10,10,35,15]);check(snapshot.width===20,'snapshot unchanged');
    snapshot.x=300;snapshot.width=-7;equal(shape,[10,10,35,15]);
    const trace=[];shape.getBBox(new Proxy({},{get(t,k){trace.push(k);throw Error('unexpected option read')}}));
    check(trace.length===0,'zero-argument API ignores extra arguments; SVG2 options not advertised');
    let receiver=false;try{shape.getBBox.call(document.body)}catch(e){receiver=e.name==='TypeError'}check(receiver,'receiver validation');
    group.style.display='none';equal(group,[10,10,35,15]);equal(shape,[10,10,35,15]);
    check(shape.getClientRects().length===0,'geometry does not create a layout box');
    group.style.display='';shape.style.display='none';equal(shape,[10,10,35,15]);equal(group,[0,0,0,0]);
    shape.style.display='';shape.remove();equal(shape,[10,10,35,15]);group.append(shape);equal(shape,[10,10,35,15]);
    instance.setAttribute('href','#absent');equal(instance,[0,0,0,0]);
    const client=instance.getBoundingClientRect();check(client.x===60&&client.y===20&&client.width===0,'empty use client origin');
    document.getElementById('source').remove();equal(document.getElementById('definitions'),[0,0,0,0]);
    console.log('PASS SVG bbox snapshots, receivers, definition geometry, hidden/detached mutation and unresolved use');
})()
