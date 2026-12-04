/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
/* Sequential promise_test transport. Tests run unchanged; no API substitutes. */
globalThis.__wptPromiseTail=Promise.resolve();
globalThis.promise_setup=callback=>{__wptPromiseTail=__wptPromiseTail.then(callback);};
globalThis.promise_test=(callback,name)=>{
    __wptPromiseTail=__wptPromiseTail.then(async()=>{
        let result={name,passed:true};
        const cleanup=[],context={
            add_cleanup(fn){cleanup.push(fn);},
            step_timeout(fn,ms,...args){return setTimeout(()=>fn.apply(context,args),ms);},
            unreached_func(message){return ()=>{result.passed=false;result.error=message || 'unreachable callback';};}
        };
        try{await callback(context);}catch(error){result={name,passed:false,error:String(error),stack:error.stack};}
        finally{for(const fn of cleanup.reverse())try{await fn();}catch(error){result={name,passed:false,error:String(error),stack:error.stack};}}
        __wptResults.push(result);
    });
};
globalThis.promise_rejects_js=async(test,constructor,promise,message='')=>{
    try{await promise;}catch(error){assert_true(error instanceof constructor,message+': '+error);return;}
    assert_unreached(message+': expected rejected promise');
};
