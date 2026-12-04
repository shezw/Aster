/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
// Owned behavior witnesses, not an upstream WPT suite.
function frameTask(test,body){return new Promise((resolve,reject)=>{
    const timer=setTimeout(()=>reject(Error('No animation frame within 1000 ms')),1000);
    test.add_cleanup(()=>clearTimeout(timer));
    body(value=>{clearTimeout(timer);resolve(value)},reject);
});}
test(()=>{
    for(const name of ['requestAnimationFrame','cancelAnimationFrame']){
        const d=Object.getOwnPropertyDescriptor(window,name);assert_true(d.enumerable&&d.configurable&&d.writable);assert_equals(window[name].length,1);
    }
    assert_throws_js(TypeError,()=>requestAnimationFrame());assert_throws_js(TypeError,()=>requestAnimationFrame(null));
    assert_throws_js(TypeError,()=>cancelAnimationFrame());assert_throws_js(TypeError,()=>requestAnimationFrame.call({},()=>{}));
    assert_throws_js(TypeError,()=>cancelAnimationFrame.call({},0));assert_throws_js(TypeError,()=>cancelAnimationFrame(Symbol()));
    cancelAnimationFrame(undefined);cancelAnimationFrame(-1);
},'Frame interface descriptors and conversions');
promise_test(async test=>{
    const result=await frameTask(test,resolve=>{const trace=[];
        const id=requestAnimationFrame(()=>trace.push('cancelled'));cancelAnimationFrame(id);
        let cancelled;requestAnimationFrame(function(t){'use strict';assert_equals(this,undefined);assert_equals(arguments.length,1);trace.push('first');cancelAnimationFrame(cancelled);Promise.resolve().then(()=>trace.push('micro'));});
        cancelled=requestAnimationFrame(()=>trace.push('cancelled in batch'));
        requestAnimationFrame(()=>{trace.push('last');resolve(trace)});
        trace.push('sync');
    });assert_array_equals(result,['sync','first','micro','last']);
},'Asynchronous snapshot, current-batch cancellation, receiver and microtasks');
promise_test(async test=>{
    const result=await frameTask(test,resolve=>{let first;requestAnimationFrame(t=>{first=t});requestAnimationFrame(t=>resolve([first,t,performance.now()]));});
    assert_equals(result[0],result[1]);assert_true(result[0]>=0&&result[0]<=result[2]);
},'One timestamp for a frame, in the performance clock domain');
promise_test(async test=>{
    const trace=await frameTask(test,resolve=>{const out=[];requestAnimationFrame(()=>{
        out.push('first');requestAnimationFrame(()=>{out.push('next');resolve(out)});
        Promise.resolve().then(()=>out.push('micro'));
    });requestAnimationFrame(()=>out.push('same'));});assert_array_equals(trace,['first','micro','same','next']);
},'Callback requested within a frame belongs to a later snapshot');
promise_test(async test=>{
    let ran=false;const value=await frameTask(test,resolve=>{
        const callback=()=>{ran=true};const first=requestAnimationFrame(callback),second=requestAnimationFrame(callback);
        assert_not_equals(first,second);cancelAnimationFrame(first);cancelAnimationFrame(second+4294967296);
        requestAnimationFrame(()=>resolve(ran));
    });assert_false(value);
},'Repeated function registrations have independent cancellable unsigned handles');
globalThis.__asterAsync=__wptPromiseTail;
