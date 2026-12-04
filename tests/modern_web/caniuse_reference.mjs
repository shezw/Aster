/* Aster | Can I use real browser search and feature table witness | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
import {writeFile} from 'node:fs/promises';
import {join} from 'node:path';

export async function searchGrid(call, output) {
    const read=async expression=>{
        const r=await call('Runtime.evaluate',{expression,returnByValue:true});
        if(r.exceptionDetails)throw Error(r.exceptionDetails.text);
        return r.result.value;
    };
    const delay=ms=>new Promise(resolve=>setTimeout(resolve,ms));
    const wait=async expression=>{
        for(let i=0;i<170;i++){
            const value=await read(expression);
            if(value)return value;
            await delay(100);
        }
        throw Error('Missing Can I use checkpoint '+expression.slice(0,120));
    };
    const capture=async name=>{
        if(!output)return;
        const {data}=await call('Page.captureScreenshot',{format:'png',fromSurface:true});
        await writeFile(join(output,name+'.png'),Buffer.from(data,'base64'));
    };
    const click=async point=>{
        for(const type of ['mousePressed','mouseReleased'])
            await call('Input.dispatchMouseEvent',{type,...point,button:'left',buttons:type==='mousePressed'?1:0,clickCount:1});
    };
    const point=await wait(`(()=>{const e=document.querySelector('#feat_search');if(!e || document.readyState!=='complete')return;
        const b=e.getBoundingClientRect(),x=b.x+b.width/2,y=b.y+b.height/2;
        if(document.elementFromPoint(x,y)===e)return {x,y};})()`);
    await capture('entry');
    await click(point);
    for(const key of 'CSS Grid'){
        await call('Input.dispatchKeyEvent',{type:'keyDown',key,text:key});
        await call('Input.dispatchKeyEvent',{type:'keyUp',key});
    }

    // Read actual open shadow trees. Light DOM contains only the feature-list host.
    function inspect(){
        const root=document.querySelector('ciu-feature-list')?.shadowRoot;
        if(!root)return null;
        const cards=[...root.querySelectorAll('ciu-feature')];
        const grid=cards.find(e=>e.shadowRoot?.querySelector('a.permalink')?.pathname==='/css-grid');
        const link=grid?.shadowRoot.querySelector('a.permalink');
        if(!link)return null;
        const b=link.getBoundingClientRect(),table=grid.shadowRoot.querySelector('ciu-support-table');
        const headings=[],versions=[];
        const scan=r=>{
            for(const e of r.querySelectorAll('*')){
                if(e.matches('h4.browser-heading'))headings.push(e.textContent.trim());
                if(e.localName==='ciu-version-support' && e.shadowRoot){
                    const visible=[...e.shadowRoot.querySelectorAll('*')].filter(child=>{
                        const box=child.getBoundingClientRect();
                        return box.width>0 && box.height>0 && child.matches(':not(style):not(script)');
                    });
                    const cell=visible.find(child=>child.matches('div') && /\d/.test(child.textContent));
                    if(cell && versions.length<16){
                        const box=cell.getBoundingClientRect();
                        versions.push({label:cell.textContent.trim().replace(/\s+/g,' '),color:getComputedStyle(cell).backgroundColor,
                            sample:{x:Math.round(box.left+3),y:Math.round(box.top+box.height/2)}});
                    }
                } else if(e.shadowRoot)scan(e.shadowRoot);
            }
        };
        if(table?.shadowRoot)scan(table.shadowRoot);
        const x=b.x+b.width/2,y=b.y+b.height/2;
        const hit=y>=0 && y<innerHeight && grid.shadowRoot.elementFromPoint(x,y)===link;
        return {query:document.querySelector('#feat_search').value,url:location.href,cards:cards.length,
            title:grid.shadowRoot.querySelector('h3.title')?.textContent.trim(),link:{x,y,hit},headings,versions};
    }
    const inspectExpr='('+inspect.toString()+')()';
    const search=await wait(inspectExpr);
    if(search.query!=='CSS Grid' || !search.title?.includes('Grid Layout'))throw Error('Wrong search result');
    await capture('search');
    let observed=search;
    for(let i=0;!observed.link.hit && i<14;i++){
        const deltaY=Math.sign(observed.link.y-320)*Math.min(1500,Math.abs(observed.link.y-320));
        await call('Input.dispatchMouseEvent',{type:'mouseWheel',x:760,y:440,deltaX:0,deltaY});
        await delay(250);
        observed=await wait(inspectExpr);
    }
    if(!observed.link.hit)throw Error('Grid Layout permalink could not be hit '+JSON.stringify(observed.link));
    await click({x:observed.link.x,y:observed.link.y});
    const feature=await wait(`(()=>{if(location.pathname!=='/css-grid')return;const state=${inspectExpr};return state?.versions.length && state;})()`);
    if(!feature.headings.some(name=>name==='Chrome') || !feature.versions.some(v=>/\d/.test(v.label)))
        throw Error('Missing feature version or browser column '+JSON.stringify(feature));
    await capture('feature');
    return {search,feature};
}
