/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(()=>{
    const ns='http://www.w3.org/2000/svg',results=[];
    const record=(name,expected,fn)=>{let value;try{value=fn()}catch(e){value={error:e.name}}results.push({name,expected,value});};
    const box=n=>{const b=n.getBBox();return [b.x,b.y,b.width,b.height]};
    const matrix=m=>m?[m.a,m.b,m.c,m.d,m.e,m.f]:null;
    const rect=(doc=document)=>{const n=doc.createElementNS(ns,'rect');for(const [k,v] of Object.entries({x:10,y:10,width:40,height:30,'stroke-width':4}))n.setAttribute(k,v);return n;};
    let r=rect();record('detached attributes',[10,10,40,30],()=>box(r));
    record('detached fill inside',true,()=>r.isPointInFill({x:20,y:20}));
    record('detached stroke inside',true,()=>r.isPointInStroke({x:9,y:20}));
    record('detached outside',false,()=>r.isPointInStroke({x:7,y:20}));
    record('detached client boxes',[0,null,null],()=>[r.getClientRects().length,matrix(r.getCTM()),matrix(r.getScreenCTM())]);
    const sheet=document.createElement('style');sheet.textContent='.sized{width:30px;--h:12px}.sized{height:var(--h)}';document.head.append(sheet);
    r.classList.add('sized');record('owner document rules',[10,10,30,12],()=>box(r));
    r.style.width='25px';record('detached inline winner',[10,10,25,12],()=>box(r));
    r.removeAttribute('class');r.removeAttribute('style');
    const root=document.createElementNS(ns,'svg');root.setAttribute('viewBox','0 0 100 50');root.setAttribute('width','200');root.setAttribute('height','100');
    root.innerHTML='<g id="g" style="font-size:10px;--size:2em" transform="translate(5 3)"><rect id="r" x="10%" y="10%" width="50%" height="var(--size)"/></g>';
    const child=root.querySelector('#r'),group=root.querySelector('#g');
    child.style.height='var(--size)';record('detached inheritance viewport',[10,5,50,20],()=>box(child));
    record('detached group local bounds',[10,5,50,20],()=>box(group));
    record('detached root transformed bounds',[15,8,50,20],()=>box(root));
    group.style.fontSize='12px';record('detached inherited mutation',[10,5,50,24],()=>box(child));
    document.body.append(root);record('connected same geometry',[10,5,50,24],()=>box(child));root.remove();
    record('removed same geometry',[10,5,50,24],()=>box(child));
    record('detached CSSOM remains empty','',()=>getComputedStyle(child).width);
    root.innerHTML='<defs><rect id="source" width="20" height="10"/><symbol id="symbol" viewBox="0 0 10 10"><rect width="10" height="10"/></symbol></defs><use id="u" href="#source" x="7" y="9"/><use id="v" href="#symbol" x="30" width="20" height="20"/>';
    record('detached definition not in document',[0,0,0,0],()=>box(root.querySelector('#u')));
    document.body.append(root.firstElementChild);
    record('detached use document reference',[7,9,20,10],()=>box(root.querySelector('#u')));
    record('detached symbol document reference',[30,0,20,20],()=>box(root.querySelector('#v')));
    record('detached reference mutation',[7,9,25,10],()=>{document.getElementById('source').setAttribute('width','25');return box(root.querySelector('#u'))});
    document.getElementById('source').remove();
    record('detached reference removed',[0,0,0,0],()=>box(root.querySelector('#u')));
    const other=document.implementation.createHTMLDocument('');const standalone=rect(other);other.body.append(standalone);
    record('viewless document bounds',[10,10,40,30],()=>box(standalone));
    record('viewless document fill',true,()=>standalone.isPointInFill({x:20,y:20}));
    record('viewless document matrix',null,()=>matrix(standalone.getCTM()));
    const otherStyle=other.createElement('style');otherStyle.textContent='.sized{width:60px}';other.head.append(otherStyle);
    r.classList.add('sized');other.adoptNode(r);record('adoption new style scope',[10,10,60,30],()=>box(r));
    const copy=rect();document.body.append(copy);
    record('point getter adoption uses new document',true,()=>copy.isPointInFill({get x(){other.adoptNode(copy);return 20},y:20}));
    const fragment=document.createDocumentFragment(),f=rect();fragment.append(f);record('fragment geometry',[10,10,40,30],()=>box(f));
    const snap=f.getBBox();f.setAttribute('width','20');record('detached snapshot',[40,20],()=>[snap.width,f.getBBox().width]);
    globalThis.__wptResults=results;globalThis.__wptFinished=true;
    console.log('ASTER_SVG_DETACHED='+JSON.stringify(results));
    for(const row of results)if(JSON.stringify(row.value)!==JSON.stringify(row.expected))throw Error(row.name+': '+JSON.stringify(row));
})()
