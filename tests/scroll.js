/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
function fixture(overflow='hidden',direction='ltr',extra='') {
    document.documentElement.style.cssText='margin:0;padding:0;border:0';
    document.body.style.cssText='margin:0;padding:0;border:0;font-size:0;line-height:0';
    document.body.innerHTML=`<div id=scroller style="width:100px;height:50px;padding:10px;border:2px solid;overflow:${overflow};direction:${direction};${extra}"><div id=child style="width:300px;height:200px"></div></div>`;
    return [document.getElementById('scroller'),document.getElementById('child')];
}
const metrics=n=>[n.scrollLeft,n.scrollTop,n.scrollWidth,n.scrollHeight];
for(const overflow of ['visible','clip','hidden','auto','scroll'])for(const direction of ['ltr','rtl'])test(()=>{
    const [s,c]=fixture(overflow,direction);const enabled=!['visible','clip'].includes(overflow);
    assert_array_equals(metrics(s),[0,0,enabled?320:310,enabled?220:210]);
    const old=c.getBoundingClientRect(),offset=[c.offsetLeft,c.offsetTop],outer=s.getBoundingClientRect();
    s.scrollLeft=direction==='rtl'?-999:999;s.scrollTop=999;
    const x=enabled?(s.scrollWidth-s.clientWidth)*(direction==='rtl'?-1:1):0,y=enabled?s.scrollHeight-s.clientHeight:0;
    assert_equals(s.scrollLeft,x);assert_equals(s.scrollTop,y);
    assert_array_equals([c.getBoundingClientRect().x,c.getBoundingClientRect().y],[old.x-x,old.y-y]);
    assert_array_equals([c.offsetLeft,c.offsetTop],offset);
    assert_array_equals([s.getBoundingClientRect().x,s.getBoundingClientRect().y],[outer.x,outer.y]);
    s.scrollLeft=direction==='rtl'?999:-999;s.scrollTop=-999;assert_array_equals(metrics(s).slice(0,2),[0,0]);
},`Overflow extents, clipping mode and direction: ${overflow} ${direction}`);
test(()=>{
    const [s,c]=fixture();s.scrollTop=41;s.scrollLeft=29;
    c.style.backgroundColor='red';assert_equals(s.scrollTop,41);assert_equals(s.scrollLeft,29);
    c.style.height='75px';assert_equals(s.scrollTop,25);
    c.style.width='105px';assert_equals(s.scrollLeft,5);
    c.style.width='1px';c.style.height='1px';assert_array_equals(metrics(s),[0,0,120,70]);
},'Scroll persists through rebuilding and clamps when content shrinks');
test(()=>{
    const [s]=fixture();s.scrollTop=20;s.style.display='none';assert_array_equals(metrics(s),[0,0,0,0]);
    s.style.display='block';assert_equals(s.scrollTop,20);
    s.scrollTop=30;s.remove();assert_array_equals(metrics(s),[0,0,0,0]);document.body.append(s);assert_equals(s.scrollTop,0);
},'Hidden scrollers preserve offsets while removal resets them');
test(()=>{
    const [s]=fixture();for(const value of [NaN,Infinity,-Infinity]){s.scrollTop=20;s.scrollTop=value;assert_equals(s.scrollTop,0);}
    s.scrollTop='21';assert_equals(s.scrollTop,21);s.scrollTop=null;assert_equals(s.scrollTop,0);
    assert_throws_js(TypeError,()=>s.scrollTop=Symbol());assert_throws_js(TypeError,()=>s.scrollTop=1n);
    s.scrollTop={valueOf(){s.style.height='100px';return 200;}};assert_equals(s.scrollTop,100);
},'Scroll setter numeric conversion, non-finite normalization and mutation');
test(()=>{
    const [s]=fixture();s.innerHTML='<div id=inner style="width:150px;height:80px;border:1px solid;overflow:hidden"><div id=content style="width:300px;height:200px"></div></div>';
    const inner=document.getElementById('inner'),c=document.getElementById('content');
    const initial=c.getBoundingClientRect(),offset=[c.offsetLeft,c.offsetTop];
    s.scrollLeft=15;s.scrollTop=20;inner.scrollLeft=40;inner.scrollTop=60;
    assert_array_equals([c.getBoundingClientRect().x,c.getBoundingClientRect().y],[initial.x-55,initial.y-80]);
    assert_array_equals([c.getClientRects()[0].x,c.getClientRects()[0].y],[initial.x-55,initial.y-80]);
    assert_array_equals([c.offsetLeft,c.offsetTop],offset);
    assert_array_equals([s.scrollWidth,s.scrollHeight],[172,102]);
},'Nested scrolling accumulates translation and prevents descendant overflow escape');
test(()=>{
    const [s]=fixture('hidden','ltr','display:flex;flex-direction:column-reverse');
    s.firstChild.style.flexShrink='0';s.scrollTop=-999;
    assert_equals(s.scrollTop,-(s.scrollHeight-s.clientHeight));assert_true(s.scrollTop<0);
    s.scrollTop=999;assert_equals(s.scrollTop,0);
},'Column reverse permits negative vertical scrolling');
for(const direction of ['ltr','rtl'])test(()=>{
    const [s]=fixture('hidden',direction,'display:flex;flex-direction:row-reverse');
    s.firstChild.style.flexShrink='0';s.scrollLeft=direction==='ltr'?-999:999;
    assert_equals(s.scrollLeft,(s.scrollWidth-s.clientWidth)*(direction==='ltr'?-1:1));
    assert_true(s.scrollWidth>s.clientWidth);
},`Row reverse uses correct horizontal scroll origin: ${direction}`);
test(()=>{
    const [s,c]=fixture('visible');c.style.overflow='hidden';
    c.innerHTML='<div style="width:1000px;height:1000px"></div>';
    assert_array_equals([s.scrollWidth,s.scrollHeight],[310,210]);
    c.style.overflow='visible';assert_array_equals([s.scrollWidth,s.scrollHeight],[1010,1010]);
},'Overflow propagation stops at nested clipping boundary');
test(()=>{
    const [s]=fixture();s.innerHTML='<span id=inline>hello</span>';const n=document.getElementById('inline');
    n.scrollTop=99;n.scrollLeft=99;assert_array_equals(metrics(n),[0,0,0,0]);
    const d=document.implementation.createHTMLDocument('inert');d.body.innerHTML='<div style="height:10000px"></div>';
    assert_array_equals(metrics(d.documentElement),[0,0,0,0]);
},'Inline and inert document nodes have no scrolling box');
test(()=>{
    for(const key of ['scrollLeft','scrollTop','scrollWidth','scrollHeight']) {
        const desc=Object.getOwnPropertyDescriptor(Element.prototype,key);assert_true(desc.enumerable);assert_true(desc.configurable);
        for(const value of [{},document,document.createTextNode('x')])assert_throws_js(TypeError,()=>desc.get.call(value));
        if(desc.set)assert_throws_js(TypeError,()=>desc.set.call({},3));
    }
    const [s]=fixture();assert_false(Reflect.set(s,'scrollWidth',1));assert_false(Reflect.set(s,'scrollHeight',1));
},'Scroll property descriptors and receiver checks');
test(()=>{
    fixture();document.body.innerHTML='<div id=tall style="width:2000px;height:2000px"></div>';
    const root=document.documentElement,c=document.getElementById('tall'),before=c.getBoundingClientRect();
    root.scrollTop=77;root.scrollLeft=31;
    assert_equals(scrollY,77);assert_equals(scrollX,31);assert_equals(pageYOffset,77);assert_equals(pageXOffset,31);
    assert_equals(c.getBoundingClientRect().y,before.y-77);assert_equals(c.getBoundingClientRect().x,before.x-31);
    assert_equals(document.body.scrollTop,0);assert_true(root.scrollHeight>=2000);
    root.scrollTop=0;root.scrollLeft=0;
},'Root scroll properties address the viewport');
test(()=>{
    const [s]=fixture();s.scrollTop=30;s.style.overflow='visible';assert_equals(s.scrollTop,0);
    s.scrollTop=99;s.style.overflow='hidden';assert_equals(s.scrollTop,30);
    s.remove();document.body.append(s);assert_equals(s.scrollTop,0);
},'Overflow changes preserve stored position but DOM moves reset it without a layout read');
test(()=>{
    const [s]=fixture();const inert=document.implementation.createHTMLDocument('adopt');
    s.scrollTop={valueOf(){inert.adoptNode(s);return 20;}};
    assert_equals(s.ownerDocument,inert);assert_equals(s.scrollTop,0);
},'Scroll conversion observes node adoption before resolving its document');
