/* Aster | A S T E R | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
// Public witness with ordinary browser input and an ephemeral profile.
// Record the first delivered destination, including a verification page.
export async function search(call,openedPages,mode) {
    const read=async expression=>(await call('Runtime.evaluate',{expression,returnByValue:true})).result.value;
    const pause=ms=>new Promise(resolve=>setTimeout(resolve,ms));
    const click=async ({x,y})=>{
        for(const type of ['mousePressed','mouseReleased'])
            await call('Input.dispatchMouseEvent',{type,x,y,button:'left',buttons:Number(type==='mousePressed'),clickCount:1});
    };
    const center=(selector,label)=>read(`(() => {
        for(const e of document.querySelectorAll(${JSON.stringify(selector)})){
            const label=${JSON.stringify(label??'')};
            if(label && String(e.value || e.innerText || e.getAttribute('aria-label') || '').trim()!==label)continue;
            const r=e.getBoundingClientRect(),x=r.left+r.width/2,y=r.top+r.height/2;
            if(r.width && r.height && e.contains(document.elementFromPoint(x,y)))
                return {x,y,id:e.id,tag:e.localName,label:String(e.value || e.innerText || '').trim().slice(0,35)};
        }return null;
    })()`);
    const page=()=>read(`({path:location.origin+location.pathname,title:document.title,
        resultLinks:[...document.querySelectorAll('#content_left h3 a')].filter(e=>e.getBoundingClientRect().width>0).length,
        ready:document.readyState,visibleText:(document.body?.innerText||'').slice(0,380)})`);
    const end=Date.now()+11000;
    let field,button;
    do {
        field=await center('input[name=wd],textarea[name=wd],#chat-textarea');
        button=await center('#su,#chat-submit-button,button[type=submit],input[type=submit]') ||
            await center('button,input,[role=button],a,span,div','百度一下');
        if(field && button && await read("document.readyState==='complete'"))break;
        await pause(120);
    }while(Date.now()<end);
    const initial=await page();
    if(!field||!button)return {initial,field,button,observation:'missing visible search controls'};
    await click(field);
    await call('Input.insertText',{text:'HTML 标准'});
    const edited=await read("document.activeElement.value ?? document.activeElement.textContent");
    if(mode==='click')await click(button);
    else {
        await call('Input.dispatchKeyEvent',{type:'keyDown',key:'Enter',code:'Enter',windowsVirtualKeyCode:13,text:'\r'});
        await call('Input.dispatchKeyEvent',{type:'keyUp',key:'Enter',code:'Enter',windowsVirtualKeyCode:13});
    }
    const deadline=Date.now()+9000;
    let last,opened=[];
    do {
        await pause(150);
        last=await page();
        opened=await openedPages();
        if(opened.some(p=>p.url.startsWith('https://') && p.title && !p.title.startsWith('https://')))break;
        if(last?.ready==='complete' && (last.resultLinks || /安全验证/.test(last.title)))break;
    }while(Date.now()<deadline);
    return {mode,initial,field,button,edited,delivered:last,opened};
}
