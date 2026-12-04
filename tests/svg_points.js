/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(()=>{
    const results=[],type={error:'TypeError'};
    const record=(name,expected,fn)=>{let value;try{value=fn()}catch(e){value={error:e.name}}results.push({name,expected,value});};
    document.body.innerHTML='<svg width="200" height="100" viewBox="0 0 200 100"><g id="host"></g><defs id="definitions"></defs></svg>';
    const svg=document.querySelector('svg'),host=document.getElementById('host'),defs=document.getElementById('definitions');
    const shape=(markup,parent=host)=>{parent.innerHTML=markup;return parent.firstElementChild;};
    let r=shape('<rect x="10" y="10" width="40" height="30" stroke="blue" stroke-width="4" />');
    const pair=(name,node,point,expected)=>record(name,expected,()=>[node.isPointInFill(point),node.isPointInStroke(point)]);
    pair('rect interior',r,{x:20,y:20},[true,false]);
    pair('rect edge',r,{x:10,y:25},[true,true]);
    pair('rect outside stroke',r,{x:8.25,y:25},[false,true]);
    pair('rect beyond stroke',r,{x:7.75,y:25},[false,false]);
    pair('rect corner miter',r,{x:8.25,y:8.25},[false,true]);
    for(const [name,style] of [['no paint','fill:none;stroke:none'],['transparent','fill:transparent;stroke:transparent'],
        ['opacity','opacity:0;fill-opacity:0;stroke-opacity:0'],['hidden','visibility:hidden'],
        ['no pointer','pointer-events:none'],['transform','transform:translate(100px,30px) scale(2)'],
        ['singular','transform:scale(0)'],['display','display:none']]){
        r.setAttribute('style',style);pair('visual independence '+name,r,{x:10,y:25},[true,true]);
    }
    r.removeAttribute('style');
    const clip=document.createElementNS(svg.namespaceURI,'clipPath');clip.id='clip';clip.innerHTML='<rect width="1" height="1"/>';defs.append(clip);
    r.setAttribute('clip-path','url(#clip)');pair('clip does not change point geometry',r,{x:10,y:25},[true,true]);
    r.removeAttribute('clip-path');
    r.setAttribute('width','10');pair('mutation smaller',r,{x:25,y:25},[false,false]);
    r.style.width='40px';pair('CSS geometry wins',r,{x:25,y:25},[true,false]);
    for(const [name,markup,point,expected] of [
        ['rounded cutout','<rect width="50" height="50" rx="10"/>',{x:1,y:1},[false,false]],
        ['rounded interior','<rect width="50" height="50" rx="10"/>',{x:10,y:10},[true,false]],
        ['circle center','<circle cx="25" cy="25" r="10" stroke-width="4"/>',{x:25,y:25},[true,false]],
        ['circle cardinal','<circle cx="25" cy="25" r="10" stroke-width="4"/>',{x:35,y:25},[true,true]],
        ['circle outer','<circle cx="25" cy="25" r="10" stroke-width="4"/>',{x:36,y:25},[false,true]],
        ['ellipse','<ellipse cx="25" cy="25" rx="15" ry="5" stroke-width="2"/>',{x:25,y:31},[false,true]],
        ['line interior stroke','<line x1="10" y1="10" x2="30" y2="10" stroke-width="4"/>',{x:20,y:11},[false,true]],
        ['line butt beyond','<line x1="10" y1="10" x2="30" y2="10" stroke-width="4"/>',{x:9,y:10},[false,false]],
        ['line round beyond','<line x1="10" y1="10" x2="30" y2="10" stroke-width="4" stroke-linecap="round"/>',{x:9,y:10},[false,true]],
        ['line square corner','<line x1="10" y1="10" x2="30" y2="10" stroke-width="4" stroke-linecap="square"/>',{x:8.25,y:8.25},[false,true]],
        ['zero line round','<line x1="10" y1="10" x2="10" y2="10" stroke-width="4" stroke-linecap="round"/>',{x:11,y:10},[false,true]],
        ['zero rect','<rect x="10" y="10" width="0" height="30" stroke-width="4"/>',{x:10,y:20},[false,true]],
        ['zero rect stroke inside','<rect x="10" y="10" width="0" height="30" stroke-width="4"/>',{x:11.75,y:20},[false,true]],
        ['zero rect stroke outside','<rect x="10" y="10" width="0" height="30" stroke-width="4"/>',{x:12.25,y:20},[false,false]],
        ['zero rect height','<rect x="10" y="10" width="30" height="0" stroke-width="4"/>',{x:20,y:10},[false,true]],
        ['zero rect height inside','<rect x="10" y="10" width="30" height="0" stroke-width="4"/>',{x:20,y:11.75},[false,true]],
        ['zero rect height outside','<rect x="10" y="10" width="30" height="0" stroke-width="4"/>',{x:20,y:12.25},[false,false]],
        ['zero rect rounded','<rect x="10" y="10" width="0" height="30" rx="10" ry="10" stroke-width="4"/>',{x:10,y:20},[false,true]],
        ['zero rect no stroke width','<rect x="10" y="10" width="0" height="30" stroke-width="0"/>',{x:10,y:20},[false,false]],
        ['zero rect both butt','<rect x="10" y="10" width="0" height="0" stroke-width="4"/>',{x:10,y:10},[false,false]],
        ['zero rect both round','<rect x="10" y="10" width="0" height="0" stroke-width="4" stroke-linecap="round"/>',{x:11,y:10},[false,true]],
        ['zero rect both square','<rect x="10" y="10" width="0" height="0" stroke-width="4" stroke-linecap="square"/>',{x:11.75,y:11.75},[false,true]],
        ['zero rect round equivalent path','<path d="M10 10 H10 V10 H10 V10 Z" stroke-width="4" stroke-linecap="round"/>',{x:11,y:10},[false,true]],
        ['zero rect square equivalent path','<path d="M10 10 H10 V10 H10 V10 Z" stroke-width="4" stroke-linecap="square"/>',{x:11.75,y:11.75},[false,true]],
        ['zero rect CSS','<rect x="10" y="10" width="30" height="30" style="width:0" stroke-width="4"/>',{x:10,y:20},[false,true]],
        ['zero rect hidden','<rect x="10" y="10" width="0" height="30" style="display:none" stroke-width="4"/>',{x:10,y:20},[false,true]],
        ['zero circle','<circle cx="10" cy="10" r="0" stroke-width="4"/>',{x:10,y:10},[false,false]],
        ['polygon','<polygon points="10,10 50,10 30,50" stroke-width="2"/>',{x:30,y:25},[true,false]],
        ['polyline implicit fill','<polyline points="10,10 50,10 30,50" stroke-width="2"/>',{x:20,y:30},[true,false]],
        ['polyline open stroke','<polyline points="10,10 50,10 30,50" stroke-width="2"/>',{x:19.5,y:30},[false,false]],
        ['polygon closed stroke','<polygon points="10,10 50,10 30,50" stroke-width="2"/>',{x:19.5,y:30},[false,true]],
        ['curve fill','<path d="M10 10 C10 50 50 50 50 10 Z" stroke-width="2"/>',{x:30,y:30},[true,false]],
        ['curve stroke','<path d="M10 10 C10 50 50 50 50 10 Z" stroke-width="2"/>',{x:30,y:40},[true,true]],
        ['curve outside','<path d="M10 10 C10 50 50 50 50 10 Z" stroke-width="2"/>',{x:30,y:42},[false,false]],
        ['arc center','<path d="M10 30 A20 20 0 1 1 50 30 A20 20 0 1 1 10 30 Z"/>',{x:30,y:30},[true,false]],
        ['valid path prefix','<path d="M10 10 L50 10 L50 50 Z garbage"/>',{x:40,y:20},[true,false]],
        ['empty path','<path d="" stroke-width="6"/>',{x:0,y:0},[false,false]],
        ['move only','<path d="M10 10" stroke-width="6" stroke-linecap="round"/>',{x:10,y:10},[false,false]],
        ['zero closed path','<path d="M10 10 Z" stroke-width="6" stroke-linecap="round"/>',{x:11,y:10},[false,true]],
        ['zero stroke width','<rect width="30" height="30" stroke-width="0"/>',{x:0,y:10},[true,false]],
        ['percent width','<rect width="50%" height="50%" stroke-width="4"/>',{x:90,y:20},[true,false]],
        ['percent stroke','<line x1="10" y1="20" x2="100" y2="20" stroke-width="10%"/>',{x:40,y:27},[false,true]],
        ['nonzero winding','<path d="M0 0 H50 V50 H0 Z M10 10 H40 V40 H10 Z"/>',{x:25,y:25},[true,false]],
        ['evenodd winding','<path fill-rule="evenodd" d="M0 0 H50 V50 H0 Z M10 10 H40 V40 H10 Z"/>',{x:25,y:25},[false,false]],
        ['bevel corner','<rect width="30" height="30" stroke-width="4" stroke-linejoin="bevel"/>',{x:-1.75,y:-1.75},[false,false]],
        ['round corner','<rect width="30" height="30" stroke-width="4" stroke-linejoin="round"/>',{x:-1.75,y:-1.75},[false,false]],
        ['miter zero','<rect width="30" height="30" stroke-width="4" stroke-miterlimit="0"/>',{x:-1.75,y:-1.75},[false,false]],
    ]){const node=shape(markup);pair(name,node,point,expected);
        node.setAttribute('stroke','black');pair(name+' painted',node,point,expected);}
    r=shape('<rect x="10" y="10" width="40" height="30" stroke="blue" stroke-width="4"/>',defs);
    pair('definition geometry',r,{x:10,y:20},[true,true]);
    host.innerHTML='<svg width="0" height="0" viewBox="0 0 100 100"><rect id="zero" width="50%" height="50%" stroke-width="4"/></svg>';
    pair('zero viewport geometry',document.getElementById('zero'),{x:25,y:25},[true,false]);
    r=shape('<rect width="40" height="30" stroke="blue" stroke-width="4"/>');
    for(const name of ['isPointInFill','isPointInStroke']){
        record(name+' method length',0,()=>r[name].length);
        for(const [label,value,expected] of [['undefined',undefined,true],['null',null,true],['array',[],true],['function',()=>0,true],
            ['number',1,type],['string','point',type],['boolean',true,type],['bigint',1n,type],['symbol',Symbol(),type],
            ['NaN',{x:NaN},false],['infinite',{y:Infinity},false],['bigint field',{x:1n},type],['symbol field',{y:Symbol()},type],
            ['unused bigint',{w:1n},type],['unused nonfinite',{z:Infinity,w:NaN},true],['numeric strings',{x:'0',y:'0'},true]])
            record(name+' '+label,expected,()=>r[name](value));
        record(name+' default',true,()=>r[name]());
        record(name+' receiver precedence',['TypeError'],()=>{const trace=[];
            try{r[name].call(document.body,new Proxy({},{get(){trace.push('read');throw Error('getter')}}))}catch(e){trace.push(e.name)}return trace;});
        for(const [label,receiver] of [['root',svg],['group',host],['object',{}],['proxy',new Proxy(r,{})]])
            record(name+' wrong '+label,type,()=>r[name].call(receiver,{x:0,y:0}));
        record(name+' dictionary order',['w','x','y','z'],()=>{const trace=[];r[name](new Proxy({},{get(o,k){trace.push(k)}}));return trace});
        record(name+' conversion order',['w','w number','x','x number','y','y number','z','z number'],()=>{
            const trace=[];r[name](new Proxy({},{get(o,k){trace.push(k);return {valueOf(){trace.push(k+' number');return 0}}}}));return trace;});
        record(name+' stop on error',['w','x','Error'],()=>{const trace=[];try{r[name](new Proxy({},{get(o,k){trace.push(k);if(k==='x')throw Error('stop')}}))}catch(e){trace.push(e.name)}return trace});
        record(name+' still read z',['w','x','y','z','Error'],()=>{const trace=[];try{r[name](new Proxy({},{get(o,k){trace.push(k);if(k==='z')throw Error('stop');return NaN}}))}catch(e){trace.push(e.name)}return trace});
        record(name+' detached boundary',true,()=>r.cloneNode()[name]({x:0,y:0}));
        record(name+' detached nonfinite',false,()=>r.cloneNode()[name]({x:NaN,y:0}));
        record(name+' getter mutation',false,()=>{r.setAttribute('width','40');const value=r[name]({get x(){r.setAttribute('width','5');return 20},y:10});r.setAttribute('width','40');return value});
        record(name+' getter adoption',true,()=>{const copy=r.cloneNode();host.append(copy);return copy[name]({get x(){document.implementation.createHTMLDocument('').adoptNode(copy);return 0}})});
    }
    globalThis.__wptResults=results;globalThis.__wptFinished=true;
    console.log('ASTER_SVG_POINTS='+JSON.stringify(results));
})()
