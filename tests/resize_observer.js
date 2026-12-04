/* Aster | Resize observer rendering and lifecycle | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
function element(test,css,parent=document.body,tag='div'){
    const e=document.createElement(tag);e.style.cssText=css;parent.appendChild(e);
    test.add_cleanup(()=>e.remove());return e;
}
function observer(test,callback){
    const o=new ResizeObserver(callback);test.add_cleanup(()=>o.disconnect());return o;
}
function waitFrames(n) {
    return new Promise((resolve,reject)=>{
        let frame;
        const deadline=setTimeout(()=>{
            cancelAnimationFrame(frame);
            reject(Error('Animation frame did not arrive'));
        },1500);
        function tick(){
            if(--n)frame=requestAnimationFrame(tick);
            else{clearTimeout(deadline);resolve();}
        }
        frame=requestAnimationFrame(tick);
    });
}
function one(test,el,box){
    return new Promise((resolve,reject)=>{
        const timer=setTimeout(()=>reject(Error('Missing initial delivery')),800);
        const o=observer(test,entries=>{clearTimeout(timer);o.disconnect();resolve(entries[0]);});
        o.observe(el,{box});
    });
}
test(()=>{
    assert_throws_js(TypeError,()=>new ResizeObserver());
    assert_throws_js(TypeError,()=>new ResizeObserver({}));
    const o=new ResizeObserver(()=>{}), target=document.createElement('div');
    assert_throws_js(TypeError,()=>o.observe(document));
    assert_throws_js(TypeError,()=>o.observe(target,{box:'wrong'}));
    assert_throws_js(TypeError,()=>o.observe(target,{box:Symbol()}));
    assert_throws_js(TypeError,()=>o.unobserve({}));
    assert_throws_js(TypeError,()=>new ResizeObserverEntry());
    assert_throws_js(TypeError,()=>new ResizeObserverSize());
    let read=false;
    assert_throws_js(TypeError,()=>o.observe({}, {get box(){read=true;}}));
    assert_false(read);
},'Web IDL rejects invalid receiver, target, callback and box');
promise_test(async t=>{
    await new Promise(resolve=>setTimeout(resolve,0));
    const el=element(t,'width:50.5px;height:20px;padding:2px 3px;border:4px solid;transform:scale(2)');
    const e=await one(t,el,'border-box');
    assert_equals(e.target,el);assert_true(e instanceof ResizeObserverEntry);
    assert_true(e.contentRect instanceof DOMRectReadOnly);
    assert_array_equals([e.contentRect.x,e.contentRect.y,e.contentRect.width,e.contentRect.height],[3,2,50.5,20]);
    assert_array_equals([e.borderBoxSize[0].inlineSize,e.borderBoxSize[0].blockSize],[64.5,32]);
    assert_equals(e.contentBoxSize[0].inlineSize,50.5);assert_true(Object.isFrozen(e.borderBoxSize));
    assert_true(e.contentBoxSize[0] instanceof ResizeObserverSize);
    assert_true(Number.isInteger(e.devicePixelContentBoxSize[0].inlineSize));
},'Entries expose untransformed content, border and device pixel boxes');
promise_test(async t=>{
    await new Promise(resolve=>setTimeout(resolve,0));
    const el=element(t,'width:40px;height:20px'),events=[];
    const a=observer(t,function(es,o){events.push([this===a && o===a,es[0].contentRect.width]);});
    const b=observer(t,es=>events.push(es[0].borderBoxSize[0].inlineSize));
    a.observe(el);a.observe(el);b.observe(el,{box:'border-box'});
    await waitFrames(2);el.style.padding='5px';await waitFrames(2);
    el.style.transform='scale(1.5)';await waitFrames(2);
    assert_equals(JSON.stringify(events),JSON.stringify([[true,40],40,50]));
    a.unobserve(el);b.disconnect();el.style.width='60px';await waitFrames(2);
    assert_equals(events.length,3);
},'Observed box filters changes and registrations stop independently');
promise_test(async t=>{
    await new Promise(resolve=>setTimeout(resolve,0));
    const el=element(t,'width:15px;height:10px'),o=observer(t,es=>values.push(es[0].contentRect.width));
    const values=[];o.observe(el);await waitFrames(2);
    el.style.display='none';await waitFrames(2);el.style.display='block';await waitFrames(2);
    el.remove();await waitFrames(2);document.body.appendChild(el);await waitFrames(2);
    assert_array_equals(values,[15,0,15,0,15]);
},'Display changes, removal and reinsertion deliver size changes');
promise_test(async t=>{
    await new Promise(resolve=>setTimeout(resolve,0));
    const el=element(t,'width:20px;height:20px'),child=element(t,'width:8px;height:8px',el);
    const order=[];
    const o=observer(t,entries=>{
        order.push(entries.map(e=>e.target===el?'parent':'child').join(','));
    });
    requestAnimationFrame(()=>{order.push('frame');});
    o.observe(el);o.observe(child);
    // Record the second delivery relative to the next rendering opportunity.
    requestAnimationFrame(()=>requestAnimationFrame(()=>order.push('next frame')));
    const changer=observer(t,()=>{child.style.width='16px';changer.disconnect();});
    changer.observe(el);
    await waitFrames(3);
    assert_array_equals(order,['frame','parent,child','child','next frame']);
},'After rAF a callback can resize a descendant again before the next frame');
promise_test(async t=>{
    await new Promise(resolve=>setTimeout(resolve,0));
    const el=element(t,'width:20px;height:20px'),order=[];
    const report=e=>{if(e.message?.startsWith('ResizeObserver loop')){order.push('loop');e.preventDefault();}};
    addEventListener('error',report);t.add_cleanup(()=>removeEventListener('error',report));
    const o=observer(t,es=>{
        order.push(es[0].contentRect.width);
        if(order.length===1)el.style.width='30px';
    });
    o.observe(el);await waitFrames(4);
    assert_array_equals(order,[20,'loop',30]);
},'Self-resize emits a loop error and is delivered next frame');
promise_test(async t=>{
    await new Promise(resolve=>setTimeout(resolve,0));
    const el=element(t,'',document.body,'span');el.textContent='abc';
    const e=await one(t,el,'content-box');
    assert_array_equals([e.contentRect.width,e.contentRect.height],[0,0]);
},'Non-replaced inline initial content box is empty');
promise_test(async t=>{
    await new Promise(resolve=>setTimeout(resolve,0));
    let tick=0,id=0;
    const el=element(t,'width:22px;height:10px'),log=[];
    const count=()=>{tick++;id=requestAnimationFrame(count);};
    t.add_cleanup(()=>cancelAnimationFrame(id));
    const error=e=>{if(e.message?.startsWith('ResizeObserver loop'))e.preventDefault();};
    addEventListener('error',error);t.add_cleanup(()=>removeEventListener('error',error));
    const o=observer(t,()=>{
        log.push(tick);
        if(log.length===1){id=requestAnimationFrame(count);el.style.width='24px';}
    });
    o.observe(el);
    await new Promise(resolve=>setTimeout(resolve,110));
    assert_array_equals(log,[0,1]);
},'Skipped targets resume on the first subsequent animation frame');
test(()=>{
    const orig=window.onload,f=()=>{};
    try{
        assert_equals(window.parent,window);assert_equals(window.top,window);
        document.body.onload=f;assert_equals(window.onload,f);
        const other=document.implementation.createHTMLDocument('');
        other.body.onload=f;assert_equals(other.body.onload,null);assert_equals(document.body.onload,f);
    }finally{window.onload=orig;}
},'The active body shares the Window load handler');
