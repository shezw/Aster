/* Aster | A S T E R | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
import {writeFile} from 'node:fs/promises';
import {join} from 'node:path';

export async function govukTask(call, directory) {
    const states=[];
    const sleep=ms=>new Promise(resolve=>setTimeout(resolve,ms));
    async function read(expression) {
        const value=await call('Runtime.evaluate',{expression,returnByValue:true});
        return value.result?.value;
    }
    async function capture(stage) {
        const state=await read(`({title:document.title,heading:document.querySelector('h1')?.innerText,
            selected:document.querySelector('input:checked')?.labels[0]?.innerText?.trim() ?? null,
            path:location.pathname})`);
        states.push({stage,...state});
        if(directory){
            const png=await call('Page.captureScreenshot',{format:'png',fromSurface:true});
            await writeFile(join(directory,stage+'.png'),Buffer.from(png.data,'base64'));
        }
    }
    async function click(label) {
        const deadline=Date.now()+16000;
        let lastTarget;
        while(Date.now()<deadline){
            const target=await read(`(()=>{
                const text=e=>(e.innerText||e.value||'').trim().toLowerCase();
                const node=Array.from(document.querySelectorAll('a,button,label,input[type=submit]')).find(e=>text(e)===${JSON.stringify(label.toLowerCase())} && e.getBoundingClientRect().width>0);
                if(!node)return null;
                const r=node.getBoundingClientRect(),x=r.left+r.width/2,y=r.top+r.height/2;
                const hit=document.elementFromPoint(x,y);return {x,y,visible:!!hit&&(hit===node||node.contains(hit)),height:innerHeight};
            })()`).catch(()=>null);
            lastTarget=target;
            if(target?.visible){
                const {x,y}=target;
                await call('Input.dispatchMouseEvent',{type:'mousePressed',button:'left',buttons:1,clickCount:1,x,y});
                await call('Input.dispatchMouseEvent',{type:'mouseReleased',button:'left',buttons:0,clickCount:1,x,y});
                await sleep(280);return;
            }
            if(target && (target.y>=target.height || target.y<1)){
                await call('Input.dispatchMouseEvent',{type:'mouseWheel',x:700,y:420,deltaX:0,deltaY:target.y-target.height/2});
            }
            await sleep(120);
        }
        await capture('blocked');
        throw Error('Visible control missing: '+label+' '+JSON.stringify(lastTarget)+' '+states.at(-1)?.title);
    }
    const entryDeadline=Date.now()+9500;
    while(Date.now()<entryDeadline){
        if(await read("document.querySelector('h1')?.innerText?.includes('Calculate holiday entitlement')").catch(()=>false))break;
        await sleep(120);
    }
    await capture('entry');
    await click('Start now');await click('No');await capture('irregular-selected');
    await click('Continue');await click('days worked per week');await capture('basis-selected');
    await click('Continue');
    const deadline=Date.now()+8500;
    while(Date.now()<deadline){
        const changed=await read("document.readyState!=='loading' && document.title && !document.title.startsWith('Is the holiday entitlement based on')").catch(()=>false);
        if(changed)break;
        await sleep(120);
    }
    await capture('next');
    if(!states[0].heading?.includes('Calculate holiday entitlement') ||
       states[1].selected!=='No' || states[2].selected?.toLowerCase()!=='days worked per week' ||
       !states[3].title?.startsWith('Do you want to work out holiday') ||
       !states[3].path?.endsWith('/regular/days-worked-per-week'))throw Error('Unexpected public form outcome');
    return states;
}
