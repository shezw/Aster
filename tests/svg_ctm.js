/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(()=>{
    const check=(v,m)=>{if(!v)throw Error(m)};
    const equal=(m,values,label)=>{check(m instanceof SVGMatrix,'SVGMatrix '+label);
        check([m.a,m.b,m.c,m.d,m.e,m.f].every((x,i)=>Math.abs(x-values[i])<.0001),label);};
    document.body.innerHTML='<div id="host" style="width:60px;height:50px;overflow:auto;padding:4px;border:3px solid black"><svg id="svg" width="120" height="100" viewBox="0 0 60 50" style="transform:translate(11px,13px);transform-origin:0 0"><g id="group" transform="translate(3 7)"><rect id="shape" x="10" y="12" width="20" height="15" transform="scale(1.5 .75)" /></g></svg></div>';
    const svg=document.getElementById('svg'),shape=document.getElementById('shape'),group=document.getElementById('group'),host=document.getElementById('host');
    const snapshot=shape.getCTM(),screen=shape.getScreenCTM();
    equal(snapshot,[3,0,0,1.5,6,14],'CTM');equal(screen,[3,0,0,1.5,24,34],'screen includes content/CSS origin');
    equal(svg.getCTM(),[2,0,0,2,0,0],'root CTM excludes embedding transform');
    const point=svg.createSVGPoint();point.x=20;point.y=20;
    const projected=point.matrixTransform(screen),restored=projected.matrixTransform(screen.inverse());
    check(Math.abs(restored.x-point.x)<.001&&Math.abs(restored.y-point.y)<.001,'point roundtrip');
    screen.e=300;equal(shape.getScreenCTM(),[3,0,0,1.5,24,34],'mutable copy is independent');
    host.scrollLeft=10;host.scrollTop=12;
    equal(shape.getCTM(),[3,0,0,1.5,6,14],'scroll leaves CTM unchanged');
    equal(shape.getScreenCTM(),[3,0,0,1.5,14,22],'scroll changes screen CTM');
    group.setAttribute('transform','translate(4 8)');equal(shape.getCTM(),[3,0,0,1.5,8,16],'synchronous style mutation');
    equal(snapshot,[3,0,0,1.5,6,14],'old snapshot retained');
    const clone=shape.cloneNode(true);check(clone.getCTM()===null&&clone.getScreenCTM()===null,'detached clone has no viewport');
    shape.remove();check(shape.getCTM()===null&&shape.getScreenCTM()===null,'detached node has no viewport');
    group.append(shape);equal(shape.getCTM(),[3,0,0,1.5,8,16],'reattached geometry');
    const other=document.implementation.createHTMLDocument('other');other.adoptNode(shape);other.body.append(shape);
    check(shape.getCTM()===null&&shape.getScreenCTM()===null,'document without view');
    group.append(shape);equal(shape.getCTM(),[3,0,0,1.5,8,16],'adopted back');
    for(const name of ['getCTM','getScreenCTM']){let rejected=false;
        try{shape[name].call(document.body)}catch(e){rejected=e.name==='TypeError'}check(rejected,'SVG receiver '+name);}
    shape.setAttribute('transform','scale(0)');const singular=shape.getCTM();
    check(singular!==null&&singular.a===0&&singular.d===0,'singular matrix is a valid query result');
    let rejected=false;try{singular.inverse()}catch(e){rejected=e.name==='InvalidStateError'}check(rejected,'singular inverse rejected');
    console.log('PASS SVG CTM/screen matrices, scroll, snapshots, conversion, mutation, adoption and singular result');
})()
