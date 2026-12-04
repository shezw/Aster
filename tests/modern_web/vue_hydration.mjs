/* Aster | Visible Vue API preference across client initialization and reload | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
import {writeFile} from 'node:fs/promises';
import {join} from 'node:path';

export async function vueHydrationTask(call, disabled, directory) {
    const wait=ms=>new Promise(resolve=>setTimeout(resolve,ms));
    const read=async expression=>{
        const result=await call('Runtime.evaluate',{expression,returnByValue:true});
        if(result.exceptionDetails)throw Error(result.exceptionDetails.text);
        return result.result.value;
    };
    const observe=()=>read(`(()=>{
        const button=document.querySelector('button.api-switch');
        const main=document.querySelector('main');
        const rect=button?.getBoundingClientRect();
        if(!rect?.height || !main || document.readyState!=='complete')return null;
        const x=rect.left+rect.width/2,y=rect.top+rect.height/2;
        const examples=Array.from(main.querySelectorAll('pre')).filter(e=>{
            const r=e.getBoundingClientRect();
            return r.width>0 && r.height>0 && r.top<innerHeight && r.bottom>0;
        }).map(e=>e.innerText);
        return {x,y,hit:button.contains(document.elementFromPoint(x,y)),
            api:button.getAttribute('aria-checked'),stored:localStorage.getItem('vue-docs-prefer-composition'),
            ref:examples.some(s=>s.includes('ref(0)')),options:examples.some(s=>/\\bdata\\s*\\(/.test(s)),
            vueMounted:!!document.querySelector('#app')?.__vue_app__,url:typeof URL,media:typeof matchMedia,
            scripts:performance.getEntriesByType('resource').filter(r=>r.name.includes('/assets/app.')).map(r=>r.name),
            text:examples[0]?.slice(0,150)};
    })()`);
    async function capture(name) {
        const deadline=Date.now()+15000;
        let state;
        do{state=await observe().catch(()=>null);if(state?.hit && state.text)break;await wait(100);}while(Date.now()<deadline);
        if(!state?.hit || !state.text)throw Error('Missing visible switch or code sample at '+name);
        if(directory){
            const frame=await call('Page.captureScreenshot',{format:'png',fromSurface:true});
            await writeFile(join(directory,name+'.png'),Buffer.from(frame.data,'base64'));
        }
        return state;
    }
    await call('Emulation.setDeviceMetricsOverride',{width:1366,height:768,deviceScaleFactor:1,mobile:false});
    await capture('ready');await wait(1200);
    const entry=await capture('entry');
    for(const type of ['mousePressed','mouseReleased'])
        await call('Input.dispatchMouseEvent',{type,x:entry.x,y:entry.y,button:'left',clickCount:1});
    await wait(900);
    const toggle=await capture('switch');
    const origin=await read('performance.timeOrigin');
    await call('Page.reload',{});
    const deadline=Date.now()+15000;
    while((await read('performance.timeOrigin').catch(()=>origin))===origin){
        if(Date.now()>deadline)throw Error('Reload did not start');await wait(100);
    }
    await capture('reload-ready');await wait(1000);
    const reopened=await capture('reopened');
    const expected={none:['function','function'], url:['undefined','function'],media:['function','undefined'],both:['undefined','undefined']}[disabled];
    for(const s of [entry,toggle,reopened])if(s.url!==expected[0]||s.media!==expected[1])
        throw Error('Environment did not apply requested capability removal');
    if(entry.stored!==null || !entry.ref)throw Error('Expected a fresh profile and the composition example');
    return {disabled,passed:toggle.stored==='false' && toggle.options && !toggle.ref &&
        reopened.stored==='false' && reopened.options && !reopened.ref,entry,toggle,reopened};
}
