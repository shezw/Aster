/* Aster | Read a technical post and return to its list on the original site | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
import {writeFile} from 'node:fs/promises';
import {join} from 'node:path';
export async function readBlog(call,output) {
    const read=async expression=>(await call('Runtime.evaluate',{expression,returnByValue:true})).result.value;
    const sleep=ms=>new Promise(resolve=>setTimeout(resolve,ms));
    const wait=async expression=>{
        for(let n=0;n<90;++n){const value=await read(expression);if(value)return value;await sleep(120);}
        throw Error('Missing reading checkpoint: '+expression);
    };
    const shot=async name=>{
        const png=await call('Page.captureScreenshot',{format:'png',fromSurface:true});
        await writeFile(join(output,name+'.png'),Buffer.from(png.data,'base64'));
    };
    const wheel=async dy=>{await call('Input.dispatchMouseEvent',{type:'mouseWheel',x:630,y:520,deltaX:0,deltaY:dy});await sleep(420);};
    const clickable="document.querySelector('#content .post:not(.sticky) h2 a.entry-title')";
    const linkExpr=`(()=>{const a=${clickable};if(!a)return null;const r=a.getBoundingClientRect();
        const x=r.left+r.width/2,y=r.top+r.height/2;return {text:a.innerText,href:a.href,x,y,
        hit:a.contains(document.elementFromPoint(x,y)),scroll:scrollY}})()`;
    const visible=async()=>{
        let link=await wait(linkExpr);
        if(!link.hit || link.y>660 || link.y<100){await wheel(Math.round(link.y-370));link=await wait(linkExpr);}
        if(!link.hit)throw Error('List link not visible');
        return link;
    };
    await wait(linkExpr);
    await visible();await shot('list');
    const list=await visible();
    for(const type of ['mousePressed','mouseReleased'])await call('Input.dispatchMouseEvent',
        {type,x:list.x,y:list.y,button:'left',buttons:type==='mousePressed'?1:0,clickCount:1});
    const articleExpr=`(()=>{const expected=new URL(${JSON.stringify(list.href)});
        if(location.origin!==expected.origin || location.pathname!==expected.pathname)return null;
        const root=document.querySelector('#content .entry article');
        const ps=root&&[...root.children].filter(p=>p.localName==='p'&&!p.classList.contains('link')&&p.innerText.trim()&&p.getBoundingClientRect().height>0);
        if(!ps?.length)return null;
        const last=ps.at(-1);
        const info=p=>{const r=p.getBoundingClientRect();return {sample:p.innerText.trim().slice(0,20),y:r.top,bottom:r.bottom};};
        const links=[...document.querySelectorAll('#entryNav a.title-nav-li')];
        const chapters=links.map(a=>a.textContent);
        const chapterBoxes=links.map(a=>{const r=a.getBoundingClientRect();return [r.x,r.y,r.width,r.height];});
        return {title:document.title,first:info(ps[0]),last:info(last),paragraphs:ps.length,scroll:scrollY,
            share:last.querySelector('.ins_txt a')?.textContent,chapters,chapterBoxes,screenWidth:screen.width};})()`;
    let first;
    try { first=await wait(articleExpr); }
    catch {
        await shot('after-click');
        const observed=await read(`({href:location.href,title:document.title,
            visibleHeading:document.querySelector('h1')?.innerText,
            firstParagraph:document.querySelector('p')?.innerText.slice(0,30),
            bodyClass:document.body?.className,postClass:document.querySelector('.post')?.className,
            firstParent:document.querySelector('.post p')?.parentElement?.className})`);
        const targets=(await call('Target.getTargets')).targetInfos.filter(t=>t.type==='page').map(t=>t.url);
        return {passed:false,list,afterClick:observed,targets};
    }
    if(first.first.y<0 || first.first.bottom>768){await wheel(Math.round(first.first.y-260));first=await wait(articleExpr);}
    await shot('first');await wheel(Math.round(first.last.bottom-600));
    let last=await read(articleExpr);
    if(!last){
        await shot('after-scroll');
        const observed=await read(`({href:location.href,title:document.title,scroll:scrollY,
          articles:[...document.querySelectorAll('article')].map(a=>[a.className,a.parentElement.className]),
          end:[...document.querySelectorAll('p')].filter(p=>p.textContent.includes('本篇完')).map(p=>({text:p.innerText.slice(0,30),html:p.parentElement.tagName}))})`);
        return {passed:false,list,first,afterScroll:observed};
    }
    // The article and its deferred theme arrive independently. Take the final
    // geometry after the theme has had a chance to build the links.
    const ready=state=>state && (state.screenWidth<=640 || state.share==='分享到微信') &&
        (state.screenWidth<1280 || state.chapters.length===3);
    const themeDeadline=Date.now()+45000;
    while(!ready(last) && Date.now()<themeDeadline){await sleep(250);last=await read(articleExpr);}
    if(!last)return {passed:false,list,first,missing:'article after theme load'};
    if(last.last.y<0 || last.last.bottom>768){await wheel(Math.round(last.last.bottom-600));last=await wait(articleExpr);}
    await shot('last');
    let chapter=null;
    const chapterBox=last.chapterBoxes[1];
    if(chapterBox && chapterBox[2]>0 && chapterBox[3]>0){
        const [left,top,width,height]=chapterBox,x=left+width/2,y=top+height/2;
        for(const type of ['mousePressed','mouseReleased'])await call('Input.dispatchMouseEvent',
            {type,x,y,button:'left',buttons:type==='mousePressed'?1:0,clickCount:1});
        chapter=await wait(`(()=>{const e=document.querySelector('article > h3:nth-of-type(2)');
            if(!e)return null;const r=e.getBoundingClientRect();
            return r.top>=-1 && r.bottom<=innerHeight?{text:e.textContent,y:r.top,scroll:scrollY}:null;})()`);
        await shot('chapterTarget');
    }
    const hist=await call('Page.getNavigationHistory');
    await call('Page.navigateToHistoryEntry',{entryId:hist.entries[hist.currentIndex-1].id});
    const back=await wait(linkExpr);await shot('back');
    return {passed:ready(last)&&first.title.includes(list.text)&&first.first.y>=0&&first.first.bottom<=768&&
        first.first.sample.includes('textarea')&&last.last.sample.includes('本篇完')&&last.last.y>=0&&last.last.bottom<=768&&back.hit&&back.href===list.href,list,first,last,chapter,back};
}
