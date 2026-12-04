/* Aster | Public gallery interaction witness | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
import {mkdir,writeFile} from 'node:fs/promises';
import {join} from 'node:path';

export async function ikeaGallery(call, directory) {
    const pause=ms=>new Promise(resolve=>setTimeout(resolve,ms));
    const inspect=async expression=>{
        const r=await call('Runtime.evaluate',{expression,returnByValue:true});
        if(r.exceptionDetails)throw Error(r.exceptionDetails.exception?.description||r.exceptionDetails.text);
        return r.result.value;
    };
    const poll=async expression=>{
        const deadline=Date.now()+18000;
        do{
            const result=await inspect(expression);
            if(result)return result;
            await pause(100);
        }while(Date.now()<deadline);
        const observed=await inspect(`[...document.querySelectorAll('#product_gallery .swiper')].slice(0,2).map(e=>{
            const img=e.querySelector('img'),r=img?.getBoundingClientRect();
            return [e.className,img?.currentSrc,img?.naturalWidth,r?.x,r?.y,r&&document.elementFromPoint(r.x+r.width/2,r.y+r.height/2)?.className];
        })`);
        throw Error('Gallery timed out: '+expression+' '+JSON.stringify(observed));
    };
    const root='#product_gallery ';
    const main=root+'.main-carousel.swiper .swiper-slide-active img';
    const slides=root+'.pagination.swiper .swiper-slide';
    const results=[];
    if(directory)await mkdir(directory,{recursive:true});
    for(const [step,index] of [['first',0],['second',1],['restored',0]]){
        const thumb=slides+':nth-child('+(index+1)+') img';
        if(step==='restored'){
            // Swiper translates the thumbnail rail; drag it back to its start.
            const rail=await inspect("(()=>{const r=document.querySelector('#product_gallery .pagination.swiper').getBoundingClientRect();return [r.x+r.width/2,r.y+130]})()");
            const [x,y]=rail;
            await call('Input.dispatchMouseEvent',{type:'mouseMoved',x,y});
            await call('Input.dispatchMouseEvent',{type:'mousePressed',button:'left',buttons:1,clickCount:1,x,y});
            for(let i=1;i<=12;i++){
                await call('Input.dispatchMouseEvent',{type:'mouseMoved',button:'left',buttons:1,x,y:y+i*16});
                await pause(16);
            }
            await call('Input.dispatchMouseEvent',{type:'mouseReleased',button:'left',clickCount:1,x,y:y+192});
            await pause(400);
        }
        const point=await poll(`(()=>{const e=document.querySelector(${JSON.stringify(thumb)});
            if(!e?.naturalWidth||!e.closest('.swiper-vertical'))return;
            const r=e.getBoundingClientRect(),clip=e.closest('.swiper').getBoundingClientRect();
            const left=Math.max(0,r.left,clip.left),right=Math.min(innerWidth,r.right,clip.right);
            const top=Math.max(0,r.top,clip.top),bottom=Math.min(innerHeight,r.bottom,clip.bottom);
            if(right<=left||bottom<=top)return;
            const x=(left+right)/2,y=(top+bottom)/2;
            return e.closest('.pagination-item').contains(document.elementFromPoint(x,y))&&{x,y,src:new URL(e.currentSrc).pathname};
        })()`);
        if(step!=='first'){
            for(const type of ['mouseMoved','mousePressed','mouseReleased'])
                await call('Input.dispatchMouseEvent',{type,x:point.x,y:point.y,
                    ...(type==='mouseMoved'?{}:{button:'left',clickCount:1})});
        }
        const state=await poll(`(()=>{const e=document.querySelector(${JSON.stringify(main)});
            if(!e?.naturalWidth || new URL(e.currentSrc).pathname!==${JSON.stringify(point.src)})return;
            const rect=e.getBoundingClientRect(),viewport=e.closest('.swiper').getBoundingClientRect();
            if(Math.abs(rect.x-viewport.x)>2)return;
            return {src:e.currentSrc,rect:[rect.x,rect.y,rect.width,rect.height]};
        })()`);
        await pause(250);
        if(directory){
            const shot=await call('Page.captureScreenshot',{format:'png',fromSurface:true});
            await writeFile(join(directory,step+'.png'),Buffer.from(shot.data,'base64'));
        }
        results.push({step,...state,point});
    }
    if(results[0].src===results[1].src || results[0].src!==results[2].src)throw Error('Unexpected gallery sequence');
    return results;
}
