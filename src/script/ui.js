/* Aster | A S T E R | 2026-11-21
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(native=>{
    'use strict';
    const TONES={none:0,info:1,success:2,warning:3,error:4};
    function toastTone(type) {
        if (type==null) return 0;
        const key=String(type).toLowerCase();
        if (!(key in TONES)) throw new RangeError('Invalid toast type');
        return TONES[key];
    }
    const dialog=(kind,message='',initial='',options={})=>new Promise(resolve=>{
        const title=options&&options.title!=null?String(options.title):'';
        native(kind,String(message),String(initial),-1,false,0,resolve,title,0,false);
    });
    function amount(value,max) {
        if (value==null) return -1;
        if (!Number.isFinite(value) || !Number.isFinite(max) || max<=0)
            throw new RangeError('Finite progress and a positive maximum are required');
        return Math.max(0,Math.min(1,value/max));
    }
    function notice(kind,message,options) {
        const cancellable=kind===4 && !!options.cancellable;
        const closable=kind===3 && !!options.closable;
        const tone=kind===3?toastTone(options.type):0;
        const title=options&&options.title!=null?String(options.title):'';
        let duration=kind===3?Number(options.duration??2500):0;
        if (!Number.isFinite(duration) || duration<0 || duration>2147483647)
            throw new RangeError('Invalid toast duration');
        let max=Number(options.max??1),value=options.value??null;
        const fraction=amount(value,max);
        const onCancel=options.onCancel;
        if (onCancel!=null && typeof onCancel!=='function') throw new TypeError('onCancel must be a function');
        let finish;const closed=new Promise(resolve=>{finish=resolve;});
        const id=native(kind,String(message),'',fraction,cancellable,duration,finish,title,tone,closable);
        if (onCancel) closed.then(reason=>{if(reason==='cancelled')onCancel();});
        const handle={closed,close(){return native(6,id,false);}};
        if (kind===4) {
            handle.update=options=>{
                if (typeof options==='number') options={value:options};
                const nextMax=Number(options.max??max),nextValue='value' in options?options.value:value;
                const updated=native(5,id,options.message===undefined?undefined:String(options.message),amount(nextValue,nextMax));
                if (updated) {max=nextMax;value=nextValue;}
                return updated;
            };
            if (cancellable) handle.cancel=()=>native(6,id,true);
        }
        return Object.freeze(handle);
    }
    return Object.freeze({
        alert:(message='',options={})=>dialog(0,message,'',options),
        confirm:(message='',options={})=>dialog(1,message,'',options),
        prompt:(message='',initial='',options={})=>dialog(2,message,initial,options),
        toast:(message,options={})=>notice(3,message,options),
        progress:(options={})=>notice(4,options.message??'',options)
    });
})
