/* Aster | Window adapter for navigator.any.js async registration | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
globalThis.async_test=(callback,name)=>{
    promise_test(()=>new Promise((resolve,reject)=>{
        const timeout=setTimeout(()=>reject(Error('Timed out waiting for '+name)),4000);
        const context={
            step_func_done(fn){return (...args)=>{
                clearTimeout(timeout);
                try{fn.apply(context,args);resolve();}catch(error){reject(error);}
            };}
        };
        try{callback.call(context,context);}catch(error){clearTimeout(timeout);reject(error);}
    }),name);
};
globalThis.done=()=>{};
