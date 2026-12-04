/* Aster | TypeScript Playground editor and output witness | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
import {readFile,writeFile} from 'node:fs/promises';
import {join} from 'node:path';

export async function editTypeScript(call, output) {
    const read=async expression=>{
        const response=await call('Runtime.evaluate',{expression,returnByValue:true});
        if(response.exceptionDetails)throw Error(response.exceptionDetails.text);
        return response.result.value;
    };
    const snapshot=async name=>{
        if(!output)return;
        const {data}=await call('Page.captureScreenshot',{format:'png',fromSurface:true});
        await writeFile(join(output,name+'.png'),Buffer.from(data,'base64'));
    };
    function state(){
        const editors=[...document.querySelectorAll('.monaco-editor')].map(editor=>{
            const r=editor.getBoundingClientRect();
            return {x:r.x,y:r.y,w:r.width,h:r.height,
                text:editor.querySelector('.view-lines')?.innerText?.slice(0,220)};
        });
        const outputs=[...document.querySelectorAll('pre,code')].filter(e=>{
            const b=e.getBoundingClientRect();
            return b.width && b.height && b.left>innerWidth/2 && b.top<innerHeight;
        }).map(e=>e.innerText.slice(0,220));
        return {title:document.title,editors,outputs,loading:document.querySelector('#loading-message')?.innerText,
            body:document.body?.innerText.slice(0,280),intl:globalThis.__asterIntlCalls};
    }
    const expression='('+state.toString()+')()';
    const delay=ms=>new Promise(resolve=>setTimeout(resolve,ms));
    let initial;
    for(let i=0;i<90;i++){
        initial=await read(expression);
        if(initial.editors.some(e=>e.w && e.h && e.text))break;
        await delay(500);
    }
    await snapshot('entry');
    const editor=initial.editors.find(e=>e.w && e.h && e.text);
    if(!editor)return {passed:false,initial};
    const point={x:Math.round(editor.x+Math.min(125,editor.w/2)),y:Math.round(editor.y+17)};
    for(const type of ['mousePressed','mouseReleased'])
        await call('Input.dispatchMouseEvent',{type,...point,button:'left',clickCount:1});
    await call('Input.dispatchKeyEvent',{type:'rawKeyDown',key:'a',code:'KeyA',
        windowsVirtualKeyCode:65,modifiers:4,commands:['selectAll']});
    await call('Input.dispatchKeyEvent',{type:'keyUp',key:'a',code:'KeyA',windowsVirtualKeyCode:65,modifiers:4});
    await call('Input.insertText',{text:'const x: number = 2'});
    let final;
    for(let i=0;i<50;i++){
        final=await read(expression);
        const text=final.editors.map(e=>(e.text||'').replace(/\s/g,''));
        if(text.includes('constx:number=2') && final.outputs.some(s=>/^(?:"usestrict";)?(?:const|var|let)x=2;?$/.test(s.replace(/\s/g,'')))) {
            await snapshot('edited');
            if(!process.env.ASTER_REFERENCE_TS_HOVER)return {passed:true,point,initial,final};
            const probe=await readFile(new URL('./typescript_hover_state.js',import.meta.url),'utf8');
            const before=await read(probe),target=before.target;
            if(!target)return {passed:false,before};
            await call('Input.dispatchMouseEvent',{type:'mouseMoved',x:target[0],y:target[1]});
            let hover;
            for(let j=0;j<50;j++){
                await delay(200);hover=await read(probe);
                if(hover.cards.length===1 && /^const\s+x\s*:\s*number$/.test(hover.cards[0].trim()))break;
            }
            await snapshot('hover');
            await call('Input.dispatchMouseEvent',{type:'mouseMoved',x:22,y:20});
            await delay(1200);
            const away=await read(probe);await snapshot('away');
            return {passed:hover.cards.length===1 && /^const\s+x\s*:\s*number$/.test(hover.cards[0].trim()) && !away.cards.length,before,hover,away};
        }
        await delay(200);
    }
    await snapshot('edited');
    return {passed:false,point,initial,final};
}
