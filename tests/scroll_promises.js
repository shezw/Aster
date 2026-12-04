/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
const pause=ms=>new Promise(resolve=>setTimeout(resolve,ms));
function fixture(){
    document.documentElement.style.cssText='margin:0;padding:0';document.body.style.cssText='margin:0;padding:0';
    document.body.innerHTML='<div id=s style="width:100px;height:80px;overflow:hidden"><div style="width:400px;height:1000px"></div></div>';
    return document.getElementById('s');
}
function result(value,interrupted){assert_object_equals(value,{interrupted});}
for(const method of ['scroll','scrollTo','scrollBy'])promise_test(async()=>{
    const s=fixture(),p=s[method](20,40);assert_true(p instanceof Promise);assert_equals(s.scrollTop,40);result(await p,false);
    const a=await s[method](),b=await s[method]();result(a,false);result(b,false);assert_not_equals(a,b);
    assert_equals(Object.getPrototypeOf(a),Object.prototype);
    const d=Object.getOwnPropertyDescriptor(a,'interrupted');assert_true(d.enumerable&&d.writable&&d.configurable);
},method+' returns fresh normal completion dictionaries');
promise_test(async()=>{
    const s=fixture(),order=[];
    const a=s.scrollTo(0,20),b=s.scrollTo(0,30);
    a.then(v=>{result(v,false);order.push('a');});b.then(v=>{result(v,false);order.push('b');});
    Promise.resolve().then(()=>order.push('micro'));await Promise.all([a,b]);
    assert_array_equals(order,['micro','a','b']);assert_equals(s.scrollTop,30);
},'Changed instant scroll settles after initiating microtasks, without false interruption');
promise_test(async()=>{
    const s=fixture(),order=[];s.onscrollend=()=>order.push('end');
    const p=s.scrollTo({top:120,behavior:'smooth'});assert_true(p instanceof Promise);assert_equals(s.scrollTop,0);
    result(await p,false);assert_equals(s.scrollTop,120);order.push('promise');await pause(60);
    assert_array_equals(order,['promise','end']);
},'Smooth promise waits for final position and precedes scrollend');
for(const interrupt of ['instant','smooth','property','same-current','same-target'])promise_test(async()=>{
    const s=fixture(),first=s.scrollTo({top:300,behavior:'smooth'});assert_true(first instanceof Promise);
    let second,target=60;
    if(interrupt==='property')s.scrollTop=target;
    else {if(interrupt==='same-current')target=s.scrollTop;if(interrupt==='same-target')target=300;
        second=s.scrollTo({top:target,behavior:interrupt==='instant'?'instant':'smooth'});}
    result(await first,true);if(second)result(await second,false);assert_equals(s.scrollTop,target);
},'Smooth request interrupted by '+interrupt);
promise_test(async()=>{
    const s=fixture(),other=s.cloneNode(true);document.body.append(other);
    const p=s.scrollTo({top:130,behavior:'smooth'});assert_true(p instanceof Promise);other.scrollTop=50;
    result(await p,false);assert_equals(s.scrollTop,130);
},'Different containers do not interrupt each other');
promise_test(async()=>{
    const s=fixture(),p=s.scrollTo({top:140,behavior:'smooth'});assert_true(p instanceof Promise);
    await promise_rejects_js(null,TypeError,s.scrollTo({behavior:'invalid'}));result(await p,false);assert_equals(s.scrollTop,140);
},'Rejected conversion leaves an existing scroll intact');
for(const action of ['remove','hide','adopt'])promise_test(async()=>{
    const s=fixture(),p=s.scrollTo({top:150,behavior:'smooth'});assert_true(p instanceof Promise);
    if(action==='remove')s.remove();else if(action==='hide'){s.style.display='none';s.getBoundingClientRect();}
    else document.implementation.createHTMLDocument('inert').body.append(s);
    result(await p,true);
},'Loss of scrolling box interrupts: '+action);
promise_test(async()=>{
    const s=fixture();s.remove();result(await s.scrollTo({top:150,behavior:'smooth'}),false);
    document.body.append(s);s.style.display='none';result(await s.scrollTo(10,20),false);
    const d=document.implementation.createHTMLDocument('inert');d.body.append(s);result(await s.scrollBy(10,20),false);
},'Missing boxes and inactive documents resolve normally');
promise_test(async()=>{
    fixture();document.body.innerHTML='<div style="height:3000px;width:3000px"></div>';
    const first=scrollTo({top:200,behavior:'smooth'});assert_true(first instanceof Promise);
    const second=document.documentElement.scrollTo({top:80,behavior:'instant'});result(await first,true);result(await second,false);assert_equals(scrollY,80);
    result(await scrollBy({top:20}),false);assert_equals(scrollY,100);await scrollTo(0,0);
},'Window and root share the same completion and interruption state');
promise_test(async()=>{
    const s=fixture(),NativePromise=Promise;let p;
    try{globalThis.Promise=function(){throw Error('replaced constructor');};p=s.scrollTo(0,30);}
    finally{globalThis.Promise=NativePromise;}
    assert_true(p instanceof NativePromise);result(await p,false);
},'Scroll uses the intrinsic Promise constructor');

for(const action of ['property','method','remove','hide'])promise_test(async()=>{
    const s=fixture(),order=[],p=s.scrollTo({top:300,behavior:'smooth'});
    assert_true(p instanceof Promise);p.then(v=>{result(v,true);order.push('cancelled');});
    if(action==='property')s.scrollTop=20;
    else if(action==='method')s.scrollTo(0,20);
    else if(action==='remove')s.remove();
    else{s.style.display='none';s.getBoundingClientRect();}
    Promise.resolve().then(()=>order.push('micro'));await p;
    assert_array_equals(order,['micro','cancelled']);
},'Cancellation is deferred past initiating microtasks: '+action);
promise_test(async()=>{
    const s=fixture(),order=[],p=s.scrollTo(0,0);assert_true(p instanceof Promise);
    p.then(v=>{result(v,false);order.push('noop');});Promise.resolve().then(()=>order.push('micro'));
    await Promise.resolve();assert_array_equals(order,['noop','micro']);
},'Idle no-op scroll returns an already fulfilled promise');
