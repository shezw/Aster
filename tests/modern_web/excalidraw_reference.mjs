/* Aster | A S T E R | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
import {writeFile} from 'node:fs/promises';
import {join} from 'node:path';
import {createHash} from 'node:crypto';

export async function drawRectangle(call,directory,keyboard=false,library=false) {
    const wait=ms=>new Promise(resolve=>setTimeout(resolve,ms));
    async function until(expression) {
        const end=Date.now()+15000;
        do {
            const {result}=await call('Runtime.evaluate',{expression,returnByValue:true,awaitPromise:true});
            if(result.value)return result.value;
            await wait(150);
        } while(Date.now()<end);
        throw Error('Editor state unavailable: '+expression);
    }
    async function click(selector) {
        const point=await until(`(()=>{
            const control=document.querySelector(${JSON.stringify(selector)});
            if(!control)return;
            const r=(control.closest('label,button')||control).getBoundingClientRect();
            if(r.width && r.height)return {x:r.x+r.width/2,y:r.y+r.height/2};
        })()`);
        for(const type of ['mousePressed','mouseReleased'])
            await call('Input.dispatchMouseEvent',{type,...point,button:'left',clickCount:1});
    }
    async function capture(stage,clip={x:850,y:420,width:270,height:175,scale:1}) {
        await wait(350);
        const {data}=await call('Page.captureScreenshot',{format:'png',clip,fromSurface:true});
        const pixels=Buffer.from(data,'base64');
        if(directory)await writeFile(join(directory,stage+'.png'),pixels);
        return createHash('sha256').update(pixels).digest('hex');
    }
    await call('Emulation.setDeviceMetricsOverride',{width:1366,height:768,deviceScaleFactor:1,mobile:false});
    await until("document.querySelector('canvas')?.width>0");
    const toolCenter=await until(`(()=>{
        const e=document.querySelector('[data-testid=toolbar-rectangle]');
        const box=(e?.closest('label,button')||e)?.getBoundingClientRect();
        return box?.width?{x:box.x+box.width/2,y:box.y+box.height/2}:null;
    })()`);
    if(keyboard){
        for(const type of ['keyDown','keyUp'])
            await call('Input.dispatchKeyEvent',{type,key:'r',code:'KeyR',windowsVirtualKeyCode:82});
    }else await click('[data-testid="toolbar-rectangle"]');
    await until(`(()=>{
        const e=document.querySelector('[data-testid=toolbar-rectangle]');
        const label=e?.closest('label')||e;
        return label?.querySelector('input:checked') || e?.matches('input:checked,[aria-pressed=true],[aria-checked=true]') ? true : false;
    })()`);
    await call('Input.dispatchMouseEvent',{type:'mouseMoved',x:850,y:400,buttons:0});
    const initial=await capture('before-drag');
    for(const [type,x,y,buttons] of [['mousePressed',885,450,1],['mouseMoved',940,485,1],
        ['mouseMoved',1070,555,1],['mouseReleased',1070,555,0]])
        await call('Input.dispatchMouseEvent',{type,x,y,button:'left',buttons,clickCount:1});
    const drawn=await capture('after-drag');
    if(library){
        if(initial===drawn)throw Error('Rectangle did not change the observed pixels');
        const sidebar='button.sidebar-trigger__label-element';
        await click(sidebar);
        await click('.library-unit__dragger.library-unit__pulse');
        const record=await until(`(async()=>{
            const name='excalidraw-library-db';
            if(!(await indexedDB.databases()).some(d=>d.name===name))return;
            const db=await new Promise((resolve,reject)=>{const r=indexedDB.open(name);r.onsuccess=()=>resolve(r.result);r.onerror=()=>reject(r.error)});
            try{
                const store='excalidraw-library-store',key='libraryData';
                const value=await new Promise((resolve,reject)=>{const r=db.transaction(store).objectStore(store).get(key);r.onsuccess=()=>resolve(r.result);r.onerror=()=>reject(r.error)});
                const items=value?.libraryItems;
                if(items?.length===1 && items[0].elements[0].type==='rectangle')
                    return {name,store,key,version:db.version,id:items[0].id,element:items[0].elements[0].id};
            }finally{db.close()}
        })()`);
        const scene="JSON.parse(localStorage.getItem('excalidraw')||'[]').filter(e=>e.type==='rectangle' && !e.isDeleted)";
        await until(scene+'.length===1');
        await call('Page.navigate',{url:'about:blank'});
        await until("location.href==='about:blank'");
        await call('Page.navigate',{url:'https://excalidraw.com/'});
        await until("document.querySelector('canvas')?.width>0");
        await until("!!document.querySelector('button.sidebar-trigger__label-element')");
        const {result}=await call('Runtime.evaluate',{expression:"!!document.querySelector('.layer-ui__library')"});
        if(!result.value)await click(sidebar);
        const item='.library-unit__dragger:not(.library-unit__pulse)';
        await until(`!!document.querySelector('${item} svg')`);
        if(directory){
            const {data}=await call('Page.captureScreenshot',{format:'png',fromSurface:true});
            await writeFile(join(directory,'reopened-library.png'),Buffer.from(data,'base64'));
        }
        const center={x:565,y:305,width:240,height:160,scale:1};
        const emptyCenter=await capture('before-library-insert',center);
        await click(item);
        const elements=await until(`(()=>{const rows=${scene};return rows.length===2 && rows.map(e=>({id:e.id,x:e.x,y:e.y,width:e.width,height:e.height}))})()`);
        if(new Set(elements.map(e=>e.id)).size!==2 || !elements.some(e=>e.id===record.element) ||
            elements[0].width!==elements[1].width || elements[0].height!==elements[1].height)
            throw Error('Inserted rectangle differs from the saved rectangle');
        const insertedCenter=await capture('after-library-insert',center);
        if(emptyCenter===insertedCenter)throw Error('Inserted rectangle did not change the center of the canvas');
        return {rectangleDrawn:true,record,reopenedPreview:true,inserted:elements,
            centerPixelsChanged:true,emptyCenter,insertedCenter};
    }
    await click('[data-testid="button-undo"],button[aria-label*="Undo" i],button[title*="Undo" i],button[title*="撤销"]');
    const undone=await capture('after-undo');
    if(initial===drawn || initial!==undone)throw Error('Canvas region did not change and return to its original pixels');
    return {canvas:true,toolInput:keyboard?'keyboard':'pointer',toolCenter,rectangleSelected:true,areaChanged:initial!==drawn,
        areaRestored:initial===undone,initial,drawn,undone};
}
