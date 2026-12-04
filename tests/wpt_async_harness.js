/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
/* async_test assertion transport. Pending tests remain failures until done();
 * no platform APIs or tested behavior are substituted. */
globalThis.async_test=(callback,name)=>{
    if(typeof callback!=='function'){name=callback;callback=null;}
    const result={name,passed:false,error:'async test not completed'},cleanup=[];
    __wptResults.push(result);let failed=false,finished=false;
    let notify=()=>{};
    if(globalThis.__wptPromiseTail){
        const completion=new Promise(resolve=>{notify=resolve;});
        __wptPromiseTail=Promise.all([__wptPromiseTail,completion]);
    }
    const fail=error=>{failed=true;result.passed=false;result.error=String(error);result.stack=error.stack;notify();};
    const context={
        add_cleanup(fn){cleanup.push(fn);},
        step(fn,...args){if(finished)return;try{return fn.apply(this,args);}catch(error){fail(error);}},
        step_func(fn){return (...args)=>context.step(fn,...args);},
        unreached_func(message){return ()=>fail(Error(message || 'unreachable callback'));},
        step_func_done(fn){return (...args)=>{context.step(fn,...args);context.done();};},
        done(){if(finished)return;for(const fn of cleanup.reverse())try{fn();}catch(error){fail(error);}finished=true;if(!failed){result.passed=true;delete result.error;}notify();}
    };
    if(callback)context.step(callback,context);return context;
};
