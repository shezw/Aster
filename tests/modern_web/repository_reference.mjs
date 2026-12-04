/* Aster | Reference repository, issue list and discussion interaction | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
import {writeFile} from 'node:fs/promises';
import {join} from 'node:path';

export async function readRepository(call, output) {
    const sleep=ms=>new Promise(done=>setTimeout(done,ms));
    async function read(expression) {
        const r=await call('Runtime.evaluate',{expression,returnByValue:true});
        return r.result?.value;
    }
    async function point(selector, pathPattern) {
        const query=JSON.stringify(selector);
        const pattern=JSON.stringify(pathPattern);
        for(let i=0;i<70;i++){
            const box=await read(`(() => {
                const links=[...document.querySelectorAll(${query})].filter(a=>new RegExp(${pattern}).test(a.pathname));
                for(const link of links){
                    for(const r of link.getClientRects()){
                        const x=r.x+Math.min(12,r.width/2),y=r.y+Math.min(9,r.height/2);
                        if(r.width && r.height && link.contains(document.elementFromPoint(x,y)))
                            return {x,y,w:r.width,h:r.height,label:link.textContent.trim(),path:link.pathname,rect:[r.x,r.y,r.width,r.height]};
                    }
                }
                links.find(a=>a.getClientRects().length)?.scrollIntoView({block:'center'});
            })()`);
            if(box)return box;
            await sleep(240);
        }
        return null;
    }
    async function click(box) {
        for(const type of ['mousePressed','mouseReleased'])
            await call('Input.dispatchMouseEvent',{type,x:box.x,y:box.y,button:'left',clickCount:1});
    }
    async function save(name){
        if(!output)return;
        const {data}=await call('Page.captureScreenshot',{format:'png'});
        await writeFile(join(output,name+'.png'),Buffer.from(data,'base64'));
    }
    const code=await point('nav[aria-label="Repository"] a','^/react/react$');
    const issues=await point('nav a','^/react/react/issues$');
    const heading=await read(`(() => {
        const el=[...document.querySelectorAll('h2')].find(h=>h.textContent.trim()==='Repository navigation');
        if(!el)return null;
        const r=el.getBoundingClientRect();return [r.width,r.height];
    })()`);
    await save('repository');
    if(!issues)return {code,issues,heading,body:false};
    await click(issues);
    const row=await point('a[data-testid="issue-listitem-title-link"]','^/react/react/issues/[0-9]+$');
    await save('issues');
    if(!row)return {code,issues,heading,row,body:false,path:await read('location.pathname')};
    await click(row);
    let body;
    for(let i=0;i<70;i++){
        body=await read(`(() => {
            if(location.pathname!==${JSON.stringify(row.path)})return;
            const p=[...document.querySelectorAll('.markdown-body p, [data-testid="issue-body"] p')]
                .find(el=>el.getBoundingClientRect().height>0 && el.textContent.trim());
            return p?.textContent.trim().slice(0,140);
        })()`);
        if(body)break;
        await sleep(240);
    }
    await save('discussion');
    return {code,issues,heading,row,body:Boolean(body),paragraph:body,path:await read('location.pathname')};
}
