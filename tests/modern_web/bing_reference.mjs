/* Aster | Public Bing search witness | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
import {mkdir, writeFile} from 'node:fs/promises';
import {join} from 'node:path';

export async function bingSearch(call, parent, target, output) {
    const states = {};
    async function read(session, expression) {
        const reply = await call('Runtime.evaluate', {expression, returnByValue:true}, session);
        return reply.result.value;
    }
    async function until(probe, timeout=10000) {
        const end = Date.now()+timeout;
        do {
            const value = await probe();
            if(value)return value;
            await new Promise(resolve=>setTimeout(resolve,200));
        } while(Date.now()<end);
    }
    async function picture(session, name) {
        if(!output)return;
        await mkdir(output, {recursive:true});
        const shot=await call('Page.captureScreenshot',{format:'png',fromSurface:true},session);
        await writeFile(join(output,name+'.png'),Buffer.from(shot.data,'base64'));
    }
    function visible(selector) {
        return read(parent,`(() => {
            for (const el of document.querySelectorAll(${JSON.stringify(selector)})) {
                const r=el.getBoundingClientRect(),x=r.x+r.width/2,y=r.y+r.height/2;
                if(r.width && r.height && el.contains(document.elementFromPoint(x,y)))
                    return {x,y,text:el.innerText||'',value:el.value||''};
            }
        })()`);
    }
    async function click({x,y}) {
        for(const type of ['mousePressed','mouseReleased'])
            await call('Input.dispatchMouseEvent',{type,x,y,button:'left',buttons:Number(type==='mousePressed'),clickCount:1},parent);
    }
    const field='#sb_form_q,input[name=q],textarea[name=q]';
    const result='#b_results li.b_algo h2 a';
    const editor=await until(()=>visible(field));
    if(!editor)return {states,stopped:'search field'};
    await click(editor);
    await call('Input.insertText',{text:'CSS Grid'},parent);
    states.typed=await visible(field);
    await picture(parent,'typed');
    await call('Input.dispatchKeyEvent',{type:'keyDown',key:'Enter',code:'Enter',windowsVirtualKeyCode:13,text:'\r'},parent);
    await call('Input.dispatchKeyEvent',{type:'keyUp',key:'Enter',code:'Enter',windowsVirtualKeyCode:13},parent);
    const row=await until(()=>visible(result),17000);
    states.results={first:row, title:await read(parent,'document.title'),field:await visible(field)};
    await picture(parent,'results');
    if(!row)return {states,stopped:'result title',text:await read(parent,"document.body?.innerText.slice(0,360)")};
    const url=await read(parent,'location.href');
    await click(row);
    const dest=await until(async()=>{
        const {targetInfos}=await call('Target.getTargets');
        const tab=targetInfos.find(t=>t.openerId===target && t.type==='page' && /^https?:/.test(t.url));
        if(tab)return {id:tab.targetId,session:(await call('Target.attachToTarget',{targetId:tab.targetId,flatten:true})).sessionId};
        if(await read(parent,'location.href')!==url)return {id:target,session:parent};
    });
    if(!dest)return {states,stopped:'open article'};
    states.article=await until(()=>read(dest.session,`document.readyState!=='loading' && document.body?.innerText.length>100 &&
        {title:document.title, path:location.origin+location.pathname, text:document.body.innerText.slice(0,460)}`));
    await picture(dest.session,'article');
    if(!states.article)return {states,stopped:'article body'};
    if(dest.id!==target)await call('Target.closeTarget',{targetId:dest.id});
    else {
        const {currentIndex,entries}=await call('Page.getNavigationHistory',{},parent);
        if(currentIndex<1)return {states,stopped:'return history'};
        await call('Page.navigateToHistoryEntry',{entryId:entries[currentIndex-1].id},parent);
    }
    states.returned={first:await until(()=>visible(result)),field:await visible(field)};
    await picture(parent,'returned');
    return {states};
}
