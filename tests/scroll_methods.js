/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
function fixture(){
    document.documentElement.style.cssText='margin:0;padding:0';document.body.style.cssText='margin:0;padding:0';
    document.body.innerHTML='<div id=s style="width:100px;height:80px;overflow:hidden"><div style="width:400px;height:600px"></div></div>';
    return document.getElementById('s');
}
for(const name of ['scroll','scrollTo'])promise_test(async()=>{
    const s=fixture();const result=s[name](30,40);assert_true(result instanceof Promise);assert_array_equals([s.scrollLeft,s.scrollTop],[30,40]);
    s[name]({top:60});assert_array_equals([s.scrollLeft,s.scrollTop],[30,60]);
    for(const value of [undefined,null,{},function(){}]){s[name](value);assert_array_equals([s.scrollLeft,s.scrollTop],[30,60]);}
    s[name]();assert_equals(s.scrollTop,60);s[name](5,undefined);assert_array_equals([s.scrollLeft,s.scrollTop],[5,0]);
},`${name} overloads preserve omitted axes`);
promise_test(async()=>{
    const s=fixture();s.scroll(40,50);s.scrollBy(10,20);assert_array_equals([s.scrollLeft,s.scrollTop],[50,70]);
    s.scrollBy({top:-30});assert_array_equals([s.scrollLeft,s.scrollTop],[50,40]);
    s.scrollBy();s.scrollBy(null);assert_equals(s.scrollTop,40);
    s.scrollBy(NaN,Infinity);assert_array_equals([s.scrollLeft,s.scrollTop],[50,40]);
},'scrollBy normalizes deltas before adding current position');
for(const name of ['scroll','scrollTo','scrollBy'])promise_test(async()=>{
    const s=fixture(),reads=[];
    const options={get behavior(){reads.push('behavior');return 'instant';},get left(){reads.push('left');return {valueOf(){reads.push('x');return 13;}};},get top(){reads.push('top');return {valueOf(){reads.push('y');return 17;}};}};
    s[name](options);assert_array_equals(reads,['behavior','left','x','top','y']);
    assert_array_equals([s.scrollLeft,s.scrollTop],[13,17]);
    reads.length=0;await promise_rejects_js(null,TypeError,s[name]({get behavior(){reads.push('behavior');return 'bad';},get left(){reads.push('left');return 1;}}));
    assert_array_equals(reads,['behavior']);
},`${name} reads dictionary members in Web IDL order`);
promise_test(async()=>{
    const s=fixture(),reads=[];
    s.scrollTo({get left(){s.scrollTop=40;return 10;},get top(){return undefined;}});assert_array_equals([s.scrollLeft,s.scrollTop],[10,40]);
    s.scrollBy({get left(){s.scrollLeft=20;return 5;},get top(){s.scrollTop=30;return 2;}});assert_array_equals([s.scrollLeft,s.scrollTop],[25,32]);
    s.scroll({valueOf(){reads.push('first');return 7;}},{valueOf(){reads.push('second');return 9;}});assert_array_equals(reads,['first','second']);
},'Argument side effects precede current-position reads');
promise_test(async()=>{
    const s=fixture();for(const name of ['scroll','scrollTo','scrollBy']) {
        for(const value of [1,'x',true,Symbol(),1n])await promise_rejects_js(null,TypeError,s[name](value));
        await promise_rejects_js(null,TypeError,s[name]({behavior:Symbol()}));
        await promise_rejects_js(null,TypeError,s[name](1n,0));
    }
    s.scroll(Infinity,NaN);assert_array_equals([s.scrollLeft,s.scrollTop],[0,0]);
},'Invalid dictionaries and numeric conversions reject');
promise_test(async()=>{
    const s=fixture();let read=false;
    for(const name of ['scroll','scrollTo','scrollBy']) {
        const method=Element.prototype[name];assert_equals(method.length,0);assert_equals(method.name,name);
        const d=Object.getOwnPropertyDescriptor(Element.prototype,name);assert_true(d.enumerable&&d.writable&&d.configurable);
        assert_throws_js(TypeError,()=>new method());
        for(const receiver of [{},null,document])await promise_rejects_js(null,TypeError,method.call(receiver,{get left(){read=true;return 1;}}));
    }
    assert_false(read);assert_false(Element.prototype.scroll===Element.prototype.scrollTo);
},'Method descriptors, brand checks and non-constructibility');
promise_test(async()=>{
    const s=fixture();s.remove();s.scrollTo(10,20);assert_array_equals([s.scrollLeft,s.scrollTop],[0,0]);
    document.body.append(s);s.style.display='none';s.scrollBy(10,20);assert_equals(s.scrollTop,0);
    const inert=document.implementation.createHTMLDocument('inert');inert.body.append(s);s.scrollTo(10,20);assert_equals(s.scrollTop,0);
},'Missing boxes and inactive documents ignore valid scroll requests');
promise_test(async()=>{
    const s=fixture(),d=document.implementation.createHTMLDocument('inert');
    s.scrollTo({get top(){d.adoptNode(s);return 20;}});assert_equals(s.ownerDocument,d);assert_equals(s.scrollTop,0);
},'Method argument conversion observes node adoption');
promise_test(async()=>{
    fixture();document.body.innerHTML='<div style="width:3000px;height:3000px"></div>';
    assert_equals(document.scrollingElement,document.documentElement);
    scrollTo(20,40);assert_array_equals([scrollX,scrollY],[20,40]);
    scrollBy({top:10});assert_array_equals([scrollX,scrollY],[20,50]);scroll({left:30});assert_array_equals([scrollX,scrollY],[30,50]);
    const fn=scrollTo;fn(0,0);assert_array_equals([scrollX,scrollY],[0,0]);await promise_rejects_js(null,TypeError,scrollTo.call({},1,2));
},'Window scrolling uses viewport and accepts detached function calls');
promise_test(async()=>{
    fixture();assert_equals(document.scrollingElement,document.documentElement);
    document.documentElement.style.display='none';assert_equals(document.scrollingElement,document.documentElement);document.documentElement.style.display='';
    const d=document.implementation.createHTMLDocument('x');assert_equals(d.scrollingElement,d.documentElement);
    d.documentElement.remove();assert_equals(d.scrollingElement,null);
    const desc=Object.getOwnPropertyDescriptor(Document.prototype,'scrollingElement');assert_true(desc.enumerable&&desc.configurable);assert_equals(desc.set,undefined);
    assert_throws_js(TypeError,()=>desc.get.call({}));assert_throws_js(TypeError,()=>desc.get.call(document.body));
},'scrollingElement identity, inactive documents and brand checks');
