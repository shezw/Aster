/* Aster | Read ref() and navigate to the adjacent Vue guide | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
import {writeFile} from 'node:fs/promises';
import {join} from 'node:path';

export async function vueReading(call, directory) {
    const wait = ms => new Promise(resolve=>setTimeout(resolve,ms));
    const stages = [];
    const read = async expression => (await call('Runtime.evaluate',{expression,returnByValue:true})).result.value;
    async function until(expression) {
        const deadline = Date.now()+12000;
        do {
            const result = await read(expression).catch(()=>null);
            if (result) return result;
            await wait(150);
        } while(Date.now()<deadline);
        throw Error('Missing Vue reading state: '+expression);
    }
    async function click(selector) {
        const point = await until(`(()=>{
            for(const e of document.querySelectorAll(${JSON.stringify(selector)})){
                const b=e.getBoundingClientRect(),x=b.left+b.width/2,y=b.top+b.height/2;
                if(b.width && b.height && e.contains(document.elementFromPoint(x,y)))return {x,y};
            }
        })()`);
        for(const type of ['mousePressed','mouseReleased'])
            await call('Input.dispatchMouseEvent',{type,...point,button:'left',clickCount:1});
        await wait(750);
    }
    async function capture(name) {
        const state=await read(`(()=>{
            const visible=e=>{if(!e)return false;const r=e.getBoundingClientRect();return r.height>0&&r.bottom>0&&r.top<innerHeight};
            const ref=document.getElementById('ref');
            const sample=[...document.querySelectorAll('main pre')].find(e=>visible(e)&&/\\bref\\s*\\(/.test(e.innerText));
            return {title:document.title,heading:document.querySelector('h1')?.innerText,href:location.href,
                refVisible:visible(ref),refY:ref?.getBoundingClientRect().y,code:sample?.innerText.slice(0,240),scroll:scrollY,
                preference:document.querySelector('.api-switch')?.getAttribute('aria-checked'),
                savedPreference:localStorage.getItem('vue-docs-prefer-composition'),
                optionsCode:[...document.querySelectorAll('main pre')].some(e=>e.getBoundingClientRect().height>0 &&
                     /\\bdata\\s*\\(/.test(e.innerText))};
        })()`);
        stages.push({name,...state});
        if(directory) {
            const shot=await call('Page.captureScreenshot',{format:'png',fromSurface:true});
            await writeFile(join(directory,name+'.png'),Buffer.from(shot.data,'base64'));
        }
        return state;
    }
    await call('Emulation.setDeviceMetricsOverride',{width:1366,height:768,deviceScaleFactor:1,mobile:false});
    await until("document.readyState==='complete' && document.querySelector('h1')?.textContent.includes('响应式基础')");
    await wait(600);
    const initial=await capture('entry');
    if(initial.preference==='false') await click('button.api-switch');
    await click('a.outline-link[href="#ref"]');
    const ref=await capture('ref');
    await click('aside a[href*="/guide/essentials/computed"],.VPSidebar a[href*="/guide/essentials/computed"]');
    await until("document.querySelector('h1')?.innerText.includes('计算属性')");
    const next=await capture('adjacent');
    const nav=await call('Page.getNavigationHistory',{});
    const previousChapter=nav.entries[nav.currentIndex-1];
    await call('Page.navigateToHistoryEntry',{entryId:previousChapter.id});
    await until("document.querySelector('h1')?.innerText.includes('响应式基础') && location.hash==='#ref'");
    await wait(1000);
    const back=await capture('back');
    // Start the preference task on the plain chapter URL. A #ref deep link
    // can reveal its required API section independently of the saved mode.
    await call('Page.navigate',{url:'https://cn.vuejs.org/guide/essentials/reactivity-fundamentals'});
    await until("document.readyState==='complete' && document.querySelector('h1')?.textContent.includes('响应式基础')");
    const preference=value=>`document.querySelector('button.api-switch')?.getAttribute('aria-checked')===${JSON.stringify(value)}`;
    await click('button.api-switch');
    await until(preference('false'));
    const options=await capture('options');
    const previous=await read('performance.timeOrigin');
    await call('Page.reload',{});
    await until(`performance.timeOrigin!==${previous} && document.readyState!=='loading' && document.querySelector('button.api-switch')`);
    await wait(1500);
    const persisted=await capture('options-reload');
    return {passed:ref.refVisible && !!ref.code && next.heading.includes('计算属性') && back.refVisible &&
        !!back.code && Math.abs(back.scroll-ref.scroll)<=3 && Math.abs(back.refY-ref.refY)<=3,
        preferencePassed:options.preference==='false' && persisted.savedPreference==='false' &&
        persisted.optionsCode,stages};
}
