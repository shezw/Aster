/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(()=>{
    const svg=document.createElementNS('http://www.w3.org/2000/svg','svg');
    const m=svg.createSVGMatrix(),p=svg.createSVGPoint(),r=svg.createSVGRect(),results=[];
    const mat=v=>[v.a,v.b,v.c,v.d,v.e,v.f],rect=v=>[v.x,v.y,v.width,v.height];
    const record=(name,fn)=>{let value;try{value=fn()}catch(e){value={error:e.name}}results.push({name,value});};
    record('factory defaults',()=>[mat(m),[p.x,p.y],rect(r)]);
    record('interfaces',()=>[svg instanceof SVGGraphicsElement,svg instanceof SVGSVGElement,
        m instanceof SVGMatrix,p instanceof SVGPoint,r instanceof SVGRect,String(m),String(p),String(r)]);
    for(const ctor of [SVGMatrix,SVGRect,SVGPoint])record('constructor '+ctor.name,()=>new ctor());
    for(const key of ['createSVGMatrix','createSVGPoint','createSVGRect'])record('root receiver '+key,()=>svg[key].call(document.body));
    record('attributes',()=>{[m.a,m.b,m.c,m.d,m.e,m.f]=[2,3,4,8,11,13];return mat(m)});
    record('multiply',()=>mat(m.multiply(svg.createSVGMatrix().translate(7,9).scaleNonUniform(3,5))));
    record('inverse',()=>mat(m.inverse()));
    record('inverse composition',()=>mat(m.multiply(m.inverse())));
    record('translate',()=>mat(m.translate(3.123456789,9.87654321)));
    record('scale',()=>mat(m.scale(-2)));
    record('scale nonuniform',()=>mat(m.scaleNonUniform(2,3)));
    record('rotate',()=>mat(m.rotate(32)));
    record('rotate vector',()=>mat(m.rotateFromVector(3,-4)));
    record('flip x',()=>mat(m.flipX()));record('flip y',()=>mat(m.flipY()));
    record('skew x',()=>mat(m.skewX(28)));record('skew y',()=>mat(m.skewY(-39)));
    record('original unchanged',()=>mat(m));
    record('point transform',()=>{p.x=3.123456789;p.y=-4.987654321;const q=p.matrixTransform(m);return [p.x,p.y,q.x,q.y,q!==p]});
    record('float vs double',()=>{r.x=1.1234567890123;m.a=1.1234567890123;return [r.x,m.a]});
    record('negative rect size',()=>{r.width=-4;r.height=-8;return rect(r)});
    record('inverse singular',()=>svg.createSVGMatrix().scale(0).inverse());
    record('zero x vector',()=>mat(m.rotateFromVector(0,3)));
    record('zero y vector',()=>mat(m.rotateFromVector(3,0)));
    for(const key of ['translate','scale','scaleNonUniform','rotate','rotateFromVector','skewX','skewY','multiply']){
        record('missing '+key,()=>m[key]());record('bad receiver '+key,()=>m[key].call({},1,2));
    }
    record('matrix dictionary rejected',()=>m.multiply({a:1,b:0,c:0,d:1,e:0,f:0}));
    record('matrix proxy rejected',()=>m.multiply(new Proxy(m,{})));
    record('point missing',()=>p.matrixTransform());
    record('point receiver',()=>p.matrixTransform.call({},m));
    record('getter receiver',()=>Object.getOwnPropertyDescriptor(SVGMatrix.prototype,'a').get.call({}));
    record('setter receiver',()=>Object.getOwnPropertyDescriptor(SVGPoint.prototype,'x').set.call({},1));
    for(const [name,value] of [['NaN',NaN],['infinity',Infinity],['overflow',1e100],['bigint',1n]]){
        record('point setter '+name,()=>{p.x=value;return p.x});
        record('matrix setter '+name,()=>{m.a=value;return m.a});
        record('method '+name,()=>mat(m.scale(value)));
    }
    record('conversion order',()=>{const trace=[];m.translate({valueOf(){trace.push('x');return 1}},{valueOf(){trace.push('y');return 2}});return trace});
    const primitive=results.find(row=>row.name==='factory defaults').value;
    if(JSON.stringify(primitive)!=='[[1,0,0,1,0,0],[0,0],[0,0,0,0]]')throw Error('Invalid SVG factory defaults');
    globalThis.__wptResults=results;globalThis.__wptFinished=true;
    console.log('ASTER_SVG_VALUES='+JSON.stringify(results));
})()
