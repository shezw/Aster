/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
/* Development witness: real browser time/rendering, Node >= 22, no npm modules. */
import {spawn} from 'node:child_process';
import {mkdtemp,rm,readFile,writeFile} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
const [binary,url,driverPath]=process.argv.slice(2);
if(!binary || !url)throw Error('usage: chromium_reference.mjs chrome file-or-loopback-http-url');
const targetURL=new URL(url);
const publicBing=driverPath==='--bing-search' && targetURL.href==='https://www.bing.com/';
const publicSearch=['--baidu-search','--baidu-enter'].includes(driverPath) && targetURL.href==='https://www.baidu.com/';
const businessDays=driverPath==='--public-business-days' && targetURL.href==='https://www.calculator.net/date-calculator.html#addsubtractdate';
const publicDate=businessDays || (driverPath==='--public-date' && targetURL.href==='https://www.calculator.net/date-calculator.html');
const publicTypescript=driverPath==='--public-typescript' && targetURL.href==='https://www.typescriptlang.org/play/';
const publicCaniuse=driverPath==='--public-caniuse' && targetURL.href==='https://caniuse.com/';
const publicBlog=driverPath==='--public-blog' && targetURL.href==='https://www.zhangxinxu.com/wordpress/';
const publicRepository=driverPath==='--public-repository' && targetURL.href==='https://github.com/facebook/react';
const ikeaProduct=driverPath==='--ikea-product' && targetURL.href==='https://www.ikea.cn/cn/zh/p/sandsberg-sang-de-bei-li-yi-zi-bai-se-20605428/';
const publicEntry=driverPath==='--public-entry' || ikeaProduct;
const appleMedia=['--apple-media-available','--apple-media-denied'].includes(driverPath)
    && targetURL.href==='https://www.apple.com.cn/macbook-air/';
const publicForm=driverPath==='--public-govuk' && targetURL.href==='https://www.gov.uk/calculate-your-holiday-entitlement';
const vueHydration=driverPath==='--public-vue-hydration';
const publicVue=(driverPath==='--public-vue' || vueHydration) && targetURL.href==='https://cn.vuejs.org/guide/essentials/reactivity-fundamentals.html';
const keyboardDrawing=driverPath==='--public-excalidraw-keyboard';
const libraryDrawing=driverPath==='--public-excalidraw-library';
const publicDrawing=(driverPath==='--public-excalidraw' || keyboardDrawing || libraryDrawing) && targetURL.href==='https://excalidraw.com/';
const publicNews=driverPath==='--public-xinhua' && targetURL.href==='https://www.news.cn/';
if(publicEntry && !ikeaProduct){
    const corpus=JSON.parse(await readFile(new URL('../tests/modern_web/public_sites.json',import.meta.url),'utf8'));
    if(!corpus.some(site=>site.url===targetURL.href))throw Error('Entry URL outside the fixed corpus');
}
if(!publicBing && !appleMedia && !publicRepository && !publicTypescript && !publicCaniuse && !publicDate && !publicBlog && !publicSearch && !publicEntry && !publicForm && !publicVue && !publicNews && !publicDrawing && targetURL.protocol!=='file:' && !(['http:','https:'].includes(targetURL.protocol) &&
    ['127.0.0.1','localhost','[::1]'].includes(targetURL.hostname)))throw Error('Only local files or loopback HTTP test servers are accepted');
const profile=await mkdtemp(join(tmpdir(),'aster-chromium-'));
const browser=spawn(binary,['--headless=new','--disable-gpu','--no-first-run','--disable-background-networking',
    '--disable-background-timer-throttling','--disable-renderer-backgrounding',
    '--remote-debugging-port=0','--user-data-dir='+profile,'about:blank'],{stdio:['ignore','ignore','pipe']});
let socket;
const deadline=setTimeout(()=>{console.error('Chromium witness timed out');browser.kill();process.exitCode=1;},publicBing||ikeaProduct||appleMedia||publicRepository||publicForm||publicVue||publicNews||publicDrawing||publicBlog||publicDate||publicCaniuse||publicTypescript?90000:30000);
try {
    const address=await new Promise((resolve,reject)=>{
        let stderr='';browser.stderr.on('data',chunk=>{stderr+=chunk;const m=stderr.match(/DevTools listening on (ws:\/\/\S+)/);if(m)resolve(m[1]);});
        browser.once('error',reject);browser.once('exit',code=>reject(Error('Chromium exited '+code+' '+stderr)));
    });
    socket=new WebSocket(address);await new Promise((resolve,reject)=>{socket.onopen=resolve;socket.onerror=reject;});
    let serial=0;const pending=new Map(),documents=[],responses=new Map(),images=new Map();
    socket.onmessage=event=>{const r=JSON.parse(event.data),p=pending.get(r.id);
        if(publicSearch && r.method==='Network.requestWillBeSent' && r.params.type==='Document')
            documents.push({path:r.params.request.url.split(/[?#]/,1)[0],redirect:r.params.redirectResponse?.status});
        if(publicEntry && r.method==='Network.responseReceived' && r.params.type==='Document')
            responses.set(r.params.frameId,r.params.response.status);
        if(publicEntry && process.env.ASTER_REFERENCE_MEDIA && r.method==='Network.responseReceived' && r.params.type==='Image'){
            const {requestId,response}=r.params;
            images.set(response.url,{requestId,mime:response.mimeType,status:response.status});
        }
        if(p){pending.delete(r.id);r.error?p.reject(Error(JSON.stringify(r.error))):p.resolve(r.result);}};
    socket.onclose=()=>{for(const p of pending.values())p.reject(Error('Chromium connection closed'));pending.clear();};
    const call=(method,params={},sessionId)=>new Promise((resolve,reject)=>{
        const id=++serial;pending.set(id,{resolve,reject});socket.send(JSON.stringify({id,method,params,sessionId}));
    });
    const {targetId}=await call('Target.createTarget',{url:'about:blank'});
    const {sessionId}=await call('Target.attachToTarget',{targetId,flatten:true});
    await call('Page.enable',{},sessionId);await call('Runtime.enable',{},sessionId);
    if(publicSearch || publicEntry)await call('Network.enable',{},sessionId);
    if(process.env.ASTER_REFERENCE_VIEWPORT){const [width,height]=process.env.ASTER_REFERENCE_VIEWPORT.split('x').map(Number);
        const metrics={width,height,deviceScaleFactor:1,mobile:false};
        if(process.env.ASTER_REFERENCE_SCREEN){
            [metrics.screenWidth,metrics.screenHeight]=process.env.ASTER_REFERENCE_SCREEN.split('x').map(Number);
        }
        await call('Emulation.setDeviceMetricsOverride',metrics,sessionId);}
    const capability=process.env.ASTER_VUE_DISABLE || 'none';
    if(vueHydration){
        const choices={none:[],url:['URL'],media:['matchMedia'],both:['URL','matchMedia']};
        if(!Object.hasOwn(choices,capability))throw Error('Unknown capability setting');
        await call('Page.addScriptToEvaluateOnNewDocument',{source:
            'for(const name of '+JSON.stringify(choices[capability])+') Reflect.deleteProperty(window,name);'},sessionId);
    }
    if(publicTypescript && process.env.ASTER_INTL_TRACE==='1'){
        await call('Page.addScriptToEvaluateOnNewDocument',{source:`
            const calls=new Set();Object.defineProperty(globalThis,'__asterIntlCalls',{get:()=>[...calls]});
            for(const key of ['NumberFormat','DateTimeFormat','PluralRules','RelativeTimeFormat','Locale','ListFormat','DisplayNames']){
                const C=Intl[key];if(!C)continue;
                Object.defineProperty(Intl,key,{configurable:true,get(){calls.add(key);return C}});
                if(typeof C.supportedLocalesOf==='function'){
                    const original=C.supportedLocalesOf;
                    Object.defineProperty(C,'supportedLocalesOf',{configurable:true,value:function(...args){
                        const result=Reflect.apply(original,this,args);
                        calls.add(key+'.supportedLocalesOf('+JSON.stringify(args[0])+')');return result;
                    }});
                }
            }`},sessionId);
    }
    let mediaWitness;
    if(appleMedia){
        const {observeHeroMedia}=await import('../tests/modern_web/apple_media_reference.mjs');
        mediaWitness=await observeHeroMedia((method,params)=>call(method,params,sessionId),driverPath==='--apple-media-denied');
    }
    const navigation=await call('Page.navigate',{url},sessionId);
    if(appleMedia){
        if(navigation.errorText)throw Error(navigation.errorText);
        const result=await mediaWitness();
        console.log(JSON.stringify(result));
        if(!result.passed)process.exitCode=1;
    }else if(vueHydration){
        const {vueHydrationTask}=await import('../tests/modern_web/vue_hydration.mjs');
        console.log(JSON.stringify(await vueHydrationTask((method,params)=>call(method,params,sessionId),
            capability,process.env.ASTER_REFERENCE_FRAMES)));
    }else if(publicVue){
        const {vueReading}=await import('../tests/modern_web/vue_reference.mjs');
        console.log(JSON.stringify(await vueReading((method,params)=>call(method,params,sessionId),process.env.ASTER_REFERENCE_FRAMES)));
    }else if(publicDrawing){
        const {drawRectangle}=await import('../tests/modern_web/excalidraw_reference.mjs');
        console.log(JSON.stringify(await drawRectangle((method,params)=>call(method,params,sessionId),process.env.ASTER_REFERENCE_FRAMES,keyboardDrawing,libraryDrawing)));
    }else if(publicTypescript){
        const {editTypeScript}=await import('../tests/modern_web/typescript_reference.mjs');
        const result=await editTypeScript((method,params)=>call(method,params,sessionId),process.env.ASTER_REFERENCE_FRAMES);
        console.log(JSON.stringify(result));
        if(!result.passed)process.exitCode=1;
    }else if(publicCaniuse){
        const {searchGrid}=await import('../tests/modern_web/caniuse_reference.mjs');
        console.log(JSON.stringify(await searchGrid((method,params)=>call(method,params,sessionId),process.env.ASTER_REFERENCE_FRAMES)));
    }else if(publicDate){
        const {dateTask,businessDaysTask}=await import('../tests/modern_web/date_reference.mjs');
        console.log(JSON.stringify(await (businessDays?businessDaysTask:dateTask)((method,params)=>call(method,params,sessionId),
            process.env.ASTER_REFERENCE_FRAMES)));
    }else if(publicRepository){
        const {readRepository}=await import('../tests/modern_web/repository_reference.mjs');
        console.log(JSON.stringify(await readRepository((method,params)=>call(method,params,sessionId),process.env.ASTER_REFERENCE_FRAMES)));
    }else if(publicBlog){
        const {readBlog}=await import('../tests/modern_web/blog_reference.mjs');
        console.log(JSON.stringify(await readBlog((method,params)=>call(method,params,sessionId),process.env.ASTER_REFERENCE_FRAMES)));
    }else if(publicNews){
        const {readNews}=await import('../tests/modern_web/news_reference.mjs');
        console.log(JSON.stringify(await readNews(call,sessionId,targetId,process.env.ASTER_REFERENCE_FRAMES)));
    }else if(publicForm){
        const {govukTask}=await import('../tests/modern_web/govuk_reference.mjs');
        console.log(JSON.stringify(await govukTask((method,params)=>call(method,params,sessionId),process.env.ASTER_REFERENCE_FRAMES)));
    }else if(ikeaProduct){
        const {ikeaGallery}=await import('../tests/modern_web/ikea_gallery_reference.mjs');
        console.log(JSON.stringify(await ikeaGallery((method,params)=>call(method,params,sessionId),process.env.ASTER_REFERENCE_FRAMES)));
    }else if(publicEntry){
        const deadline=performance.now()+9500;
        let context;
        const inspect=async expression=>{
            const v=await call('Runtime.evaluate',{expression,contextId:context.executionContextId,returnByValue:true},sessionId);
            if(v.exceptionDetails)throw Error(v.exceptionDetails.text);
            return v.result.value;
        };
        for(;;){
            context=await call('Page.createIsolatedWorld',{frameId:navigation.frameId,worldName:'Aster entry witness'},sessionId);
            if(await inspect("document.readyState !== 'loading'") || performance.now()>deadline)break;
            await new Promise(r=>setTimeout(r,100));
        }
        await new Promise(r=>setTimeout(r,2500));
        context=await call('Page.createIsolatedWorld',{frameId:navigation.frameId,worldName:'Aster entry witness'},sessionId);
        const state=await inspect(`(()=>{
            const visible=e=>{const r=e.getBoundingClientRect(),s=getComputedStyle(e);return r.width>0&&r.height>0&&r.bottom>0&&r.top<innerHeight&&r.right>0&&r.left<innerWidth&&s.visibility==='visible'&&s.display!=='none'};
            return {title:document.title,final_path:location.origin+location.pathname,
                ready:document.readyState,nodes:document.querySelectorAll('*').length,
                visible_h1:Array.from(document.querySelectorAll('h1')).filter(visible).length,
                visible_links:Array.from(document.links).filter(visible).length,
                visible_images:Array.from(document.images).filter(e=>e.naturalWidth>0&&visible(e)).length};
        })()`);
        if(process.env.ASTER_REFERENCE_MEDIA){
            state.media=await inspect(`(()=>{
                const path=url=>{try{const u=new URL(url,document.baseURI);return u.origin+u.pathname}catch{return null}};
                const surface=e=>{
                    const b=e.getBoundingClientRect(),s=getComputedStyle(e);
                    const width=Math.max(0,Math.min(innerWidth,b.right)-Math.max(0,b.left));
                    const height=Math.max(0,Math.min(innerHeight,b.bottom)-Math.max(0,b.top));
                    if(!width||!height||s.visibility!=='visible')return null;
                    const src=e.currentSrc||e.poster||e.src;
                    return {tag:e.localName,rect:[b.x,b.y,b.width,b.height],area:width*height,
                        resource:src?path(src):null,natural:[e.naturalWidth||e.videoWidth||0,e.naturalHeight||e.videoHeight||0],
                        fit:s.objectFit,position:s.objectPosition,background:s.backgroundImage.slice(0,220)};
                };
                const media=Array.from(document.querySelectorAll('img,video,canvas,picture,iframe'),surface).filter(Boolean);
                const stacks=[.2,.5,.8].map(y=>document.elementsFromPoint(innerWidth*.5,innerHeight*y)
                    .slice(0,9).map(surface).filter(Boolean));
                return {visible:media.sort((a,b)=>b.area-a.area).slice(0,10),stacks};
            })()`);
            const largest=state.media.visible.find(m=>m.tag==='img' && m.resource);
            if(largest){
                const current=await inspect(`[...document.images].find(e=>e.currentSrc.split(/[?#]/)[0]===${JSON.stringify(largest.resource)})?.currentSrc`);
                const asset=images.get(current);
                if(asset){
                    state.media.largestImageResponse={mime:asset.mime,status:asset.status};
                    if(process.env.ASTER_REFERENCE_HERO && ['image/jpeg','image/png','image/webp','image/avif'].includes(asset.mime)){
                        const result=await call('Network.getResponseBody',{requestId:asset.requestId},sessionId);
                        if(result.base64Encoded && result.body.length<=32*1024*1024)
                            await writeFile(process.env.ASTER_REFERENCE_HERO,Buffer.from(result.body,'base64'));
                    }
                }
            }
        }
        const shot=await call('Page.captureScreenshot',{format:'png',fromSurface:true},sessionId);
        if(process.env.ASTER_REFERENCE_PNG)await writeFile(process.env.ASTER_REFERENCE_PNG,Buffer.from(shot.data,'base64'));
        console.log(JSON.stringify({...state,http_status:responses.get(navigation.frameId)??null,navigation_error:navigation.errorText??null}));
    }else if(publicBing){
        const {bingSearch}=await import('../tests/modern_web/bing_reference.mjs');
        console.log(JSON.stringify(await bingSearch(call,sessionId,targetId,process.env.ASTER_REFERENCE_FRAMES)));
    }else if(publicSearch){
        const {search}=await import('../tests/modern_web/baidu_reference.mjs');
        const report=await search((method,params)=>call(method,params,sessionId),async()=>{
            const {targetInfos}=await call('Target.getTargets');
            return targetInfos.filter(t=>t.type==='page'&&t.targetId!==targetId&&t.url!=='about:blank')
                .map(t=>({url:t.url.split(/[?#]/,1)[0],title:t.title}));
        },driverPath==='--baidu-enter'?'enter':'click');
        if(process.env.ASTER_REFERENCE_PNG){
            const shot=await call('Page.captureScreenshot',{format:'png',fromSurface:true},sessionId);
            await writeFile(process.env.ASTER_REFERENCE_PNG,Buffer.from(shot.data,'base64'));
        }
        console.log(JSON.stringify({...report,documents},null,2));
    }else if(driverPath){
        const actions=JSON.parse(await readFile(driverPath,'utf8'));
        for(;;){const ready=await call('Runtime.evaluate',{expression:'!!globalThis.__inputReady',returnByValue:true},sessionId);if(ready.result?.value)break;await new Promise(r=>setTimeout(r,20));}
        const origin=performance.now();
        for(const action of actions){
            if(action.traverse){
                if(!['back','forward'].includes(action.traverse))throw Error('Invalid traversal direction');
                const history=await call('Page.getNavigationHistory',{},sessionId);
                const entry=history.entries[history.currentIndex+(action.traverse==='back'?-1:1)];
                if(!entry)throw Error('Missing navigation history entry');
                await call('Page.navigateToHistoryEntry',{entryId:entry.id},sessionId);
                continue;
            }
            if(action.at!==undefined){await new Promise(r=>setTimeout(r,Math.max(0,origin+action.at-performance.now())));continue;}
            if(action.delay!==undefined){await new Promise(r=>setTimeout(r,action.delay));continue;}
            if(action.snapshot){
                if(!process.env.ASTER_REFERENCE_FRAMES || !/^[a-z0-9-]+$/.test(action.snapshot))throw Error('Invalid frame output');
                const begin=performance.now();
                const shot=await call('Page.captureScreenshot',{format:'png',fromSurface:true},sessionId);
                const end=performance.now();
                await writeFile(join(process.env.ASTER_REFERENCE_FRAMES,action.snapshot+'.png'),Buffer.from(shot.data,'base64'));
                if (process.env.ASTER_REFERENCE_STATE) {
                    const state=await call('Runtime.evaluate',{expression:'JSON.stringify(globalThis.__wptResults)',returnByValue:true},sessionId);
                    if(state.exceptionDetails || typeof state.result.value!=='string')throw Error('Missing checkpoint observation');
                    console.error('APP_STATE',action.snapshot,state.result.value);
                }
                console.error('WITNESS',action.snapshot,begin,end);continue;
            }
            if(process.env.ASTER_REFERENCE_FRAMES && action.method==='Input.dispatchMouseEvent')console.error('WITNESS',action.params.type,performance.now());
            const result=await call(action.method,action.params,sessionId);
            if(result.exceptionDetails)throw Error(JSON.stringify(result.exceptionDetails));
        }
    }
    while(!publicBing && !appleMedia && !publicTypescript && !publicDate && !publicBlog && !publicSearch && !publicEntry && !publicForm && !publicVue && !publicNews && !publicDrawing){
        const r=await call('Runtime.evaluate',{expression:'globalThis.__wptFinished ? JSON.stringify({results:globalThis.__wptResults,userAgent:navigator.userAgent,trace:globalThis.__inputTrace}) : null',returnByValue:true},sessionId);
        if(r.result?.value){
            if(process.env.ASTER_REFERENCE_PNG){
                const shot=await call('Page.captureScreenshot',{format:'png',fromSurface:true},sessionId);
                await writeFile(process.env.ASTER_REFERENCE_PNG,Buffer.from(shot.data,'base64'));
            }
            if(process.env.ASTER_REFERENCE_PDF){
                await call('Emulation.setEmulatedMedia',{media:'screen'},sessionId);
                const pdf=await call('Page.printToPDF',{printBackground:true,paperWidth:800/96,paperHeight:480/96,
                    marginTop:0,marginBottom:0,marginLeft:0,marginRight:0,scale:1},sessionId);
                await writeFile(process.env.ASTER_REFERENCE_PDF,Buffer.from(pdf.data,'base64'));
            }
            console.log(r.result.value);break;
        }
        await new Promise(resolve=>setTimeout(resolve,20));
    }
    await call('Browser.close');
} finally {
    clearTimeout(deadline);socket?.close();
    if(browser.exitCode===null){browser.kill();await new Promise(resolve=>browser.once('exit',resolve));}
    await rm(profile,{recursive:true,force:true,maxRetries:5,retryDelay:100});
}
