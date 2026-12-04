/* Aster | Blink reference for opening and closing the frozen news task | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
import {writeFile} from 'node:fs/promises';
import {join} from 'node:path';
const article='https://www.news.cn/politics/leaders/20261124/b8a2245bb4a64325b1a61a4c042c4870/c.html';
const pause=ms=>new Promise(resolve=>setTimeout(resolve,ms));
async function until(read,description){
    const end=Date.now()+18000;
    do{const result=await read();if(result)return result;await pause(120);}while(Date.now()<end);
    throw Error('Missing '+description);
}
export async function readNews(call,parent,parentId,directory){
    const evaluate=async(id,expression)=>{
        const result=await call('Runtime.evaluate',{expression,returnByValue:true},id);
        return result.result?.value;
    };
    const shot=async(id,name)=>{
        const image=await call('Page.captureScreenshot',{format:'png',fromSurface:true},id);
        await writeFile(join(directory,name+'.png'),Buffer.from(image.data,'base64'));
    };
    const wheel=(id,deltaY)=>call('Input.dispatchMouseEvent',{type:'mouseWheel',x:680,y:550,deltaX:0,deltaY},id);
    const anchor=`[...document.links].find(a=>a.href===${JSON.stringify(article)}&&a.innerText.trim()&&a.getBoundingClientRect().width)`;
    const geometry=`(()=>{const a=${anchor};if(!a)return null;const r=a.getBoundingClientRect();
        return {x:r.left+r.width/2,y:r.top+r.height/2,text:a.innerText.trim(),target:a.target,scroll:scrollY}})()`;
    const initial=await until(()=>evaluate(parent,geometry),'selected list headline');
    await wheel(parent,Math.round(initial.y-310));await pause(650);
    const link=await evaluate(parent,geometry);
    if(link.y<0 || link.y>=768)throw Error('Headline outside viewport '+JSON.stringify(link));
    await shot(parent,'list');
    for(const type of ['mousePressed','mouseReleased'])
        await call('Input.dispatchMouseEvent',{type,x:link.x,y:link.y,button:'left',clickCount:1},parent);
    const target=await until(async()=>(await call('Target.getTargets')).targetInfos.find(
        t=>t.type==='page'&&t.targetId!==parentId&&t.url===article),'article window');
    const {sessionId:child}=await call('Target.attachToTarget',{targetId:target.targetId,flatten:true});
    await call('Emulation.setDeviceMetricsOverride',{width:1366,height:768,deviceScaleFactor:1,mobile:false},child);
    const inspect=`(()=>{const p=[...document.querySelectorAll('#detailContent p')].filter(e=>e.innerText.trim());
        if(!p.length)return null; const get=e=>{const r=e.getBoundingClientRect();return {text:e.innerText.trim(),
        y:r.top,bottom:r.bottom}};return {title:document.title,opener:window.opener===null,
        paragraphs:p.length,first:get(p[0]),last:get(p.at(-1)),scroll:scrollY}})()`;
    await until(()=>evaluate(child,inspect),'article text');await pause(800);
    const first=await evaluate(child,inspect);await shot(child,'first');
    await wheel(child,Math.round(first.last.bottom-660));await pause(600);
    const last=await evaluate(child,inspect);await shot(child,'last');
    await call('Target.closeTarget',{targetId:target.targetId});await call('Target.activateTarget',{targetId:parentId});
    await pause(400);const restored=await evaluate(parent,geometry);await shot(parent,'returned');
    if(!first.opener || !first.title.includes(link.text) || last.last.y<0 || last.last.bottom>768 ||
        restored.scroll!==link.scroll || restored.text!==link.text)throw Error('Article or return mismatch');
    return {link,first,last,restored};
}
