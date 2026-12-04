/* Aster | Public date interval witness in Blink | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
import {writeFile} from 'node:fs/promises';
import {join} from 'node:path';

export async function dateTask(call, output) {
    const read=async expression=>(await call('Runtime.evaluate',{expression,returnByValue:true})).result.value;
    const wait=async expression=>{
        for(let n=0;n<130;n++){
            const value=await read(expression);
            if(value)return value;
            await new Promise(resolve=>setTimeout(resolve,120));
        }
        throw Error('Missing date checkpoint '+expression);
    };
    const capture=async stage=>{
        const {data}=await call('Page.captureScreenshot',{format:'png',fromSurface:true});
        await writeFile(join(output,stage+'.png'),Buffer.from(data,'base64'));
    };
    const click=async selector=>{
        const point=await wait('(()=>{const e=document.querySelector('+JSON.stringify(selector)+');if(!e)return;'+
            'const r=e.getBoundingClientRect(),x=r.x+r.width/2,y=r.y+r.height/2;'+
            'if(document.elementFromPoint(x,y)===e)return {x,y}})()');
        for(const type of ['mousePressed','mouseReleased'])
            await call('Input.dispatchMouseEvent',{type,...point,button:'left',buttons:type==='mousePressed'?1:0,clickCount:1});
        return point;
    };
    await wait("document.getElementById('ageat_Day_ID') && document.readyState!=='loading'");
    await capture('entry');
    const controls=[];
    const {root}=await call('DOM.getDocument');
    for(const [id,label] of [['today_Month','Jan'],['today_Day','1'],['ageat_Month','Jan'],['ageat_Day','11']]){
        const selector='#'+id+'_ID';
        const {nodeId}=await call('DOM.querySelector',{nodeId:root.nodeId,selector});
        await call('DOM.focus',{nodeId});
        const element='document.querySelector('+JSON.stringify(selector)+')';
        const length=await read(element+'.options.length');
        // Repeating the initial character cycles matching options in the native control.
        const ch=label[0];
        for(let attempt=0;attempt<length;attempt++){
            if(await read(element+'.selectedOptions[0]?.text.trim()')===label)break;
            const keyCode=ch.toUpperCase().charCodeAt(0);
            const code=(/\d/.test(ch)?'Digit':'Key')+ch.toUpperCase();
            await call('Input.dispatchKeyEvent',{type:'keyDown',key:ch,code,text:ch,windowsVirtualKeyCode:keyCode});
            await call('Input.dispatchKeyEvent',{type:'keyUp',key:ch,code,windowsVirtualKeyCode:keyCode});
        }
        controls.push(await read(element+'.selectedIndex'));
    }
    const selected=await read("['today','ageat'].map(x=>document.forms.calcf.elements[x].value)");
    if(!/^01\/01\/(\d{4})$/.test(selected[0]) || selected[1]!==selected[0].replace('/01/','/11/'))
        throw Error('Incorrect selected dates '+JSON.stringify({selected,controls}));
    await capture('selected');
    await click('form[name=calcf] input[type=submit]');
    const result=await wait("document.querySelector('div.bigtext')?.innerText.includes('10 calendar days') && document.querySelector('div.bigtext').innerText");
    const heading=await read("document.querySelector('p.bigtext>b').innerText");
    await capture('answer');
    return {controls,selected,heading,result,href:await read('location.href')};
}

export async function businessDaysTask(call, output) {
    const read=async expression=>(await call('Runtime.evaluate',{expression,returnByValue:true})).result.value;
    const states=[];
    for(const name of ['calendar','business','restored']){
        let state;
        for(let i=0;i<130;i++){
            state=await read(`(()=>{
                const label=document.querySelector('label[for=usebusinessday]'), control=document.getElementById('usebusinessday');
                const span=document.getElementById('c2daysspan'),month=document.getElementById('today2_Month_ID');
                if(!label||!control||!span||!month)return;
                let box=label.getBoundingClientRect();
                if(box.bottom<=0 || box.top>=innerHeight)label.scrollIntoView({block:'center'});
                box=(label.querySelector('.cbmark') || label).getBoundingClientRect();
                const x=box.x+box.width/2,y=box.y+box.height/2;
                if(!label.contains(document.elementFromPoint(x,y)))return;
                const r=span.getBoundingClientRect();
                const op=document.getElementById('c2op').getBoundingClientRect();
                const fields=['c2year','c2day'].map(k=>document.getElementById(k).getBoundingClientRect()).filter(r=>r.height);
                const top=fields[0].top,bottom=fields.at(-1).bottom;
                const inputStyle=getComputedStyle(document.getElementById('c2day'));
                const input_css={font:inputStyle.fontSize,padding:inputStyle.paddingTop,line:inputStyle.lineHeight,
                    border:inputStyle.borderTopWidth,height:inputStyle.height};
                const stylesheets=Array.from(document.querySelectorAll('link[rel=stylesheet]'),e=>e.getAttribute('href'));
                return {x,y,input_css,stylesheets,center_error:op.y+op.height/2-(top+bottom)/2, operator:[op.x,op.y,op.width,op.height],field_bounds:[top,bottom],checked:control.checked, unit:span.textContent.trim(),rect:[r.x,r.y,r.width,r.height],
                    years:document.getElementById('c2yeardiv').getClientRects().length>0,
                    settings:document.getElementById('settings2').getClientRects().length>0};
            })()`);
            const on=name==='business';
            if(state && state.checked===on && state.settings===on && state.years!==on && state.unit===(on?'business days':'days'))break;
            state=null;await new Promise(resolve=>setTimeout(resolve,120));
        }
        if(!state || Math.abs(state.center_error)>1)throw Error('Business-day geometry '+name+': '+JSON.stringify(state));
        const {data}=await call('Page.captureScreenshot',{format:'png',fromSurface:true});
        await writeFile(join(output,name+'.png'),Buffer.from(data,'base64'));
        states.push({name,...state});
        if(name!=='restored')for(const type of ['mousePressed','mouseReleased'])
            await call('Input.dispatchMouseEvent',{type,x:state.x,y:state.y,button:'left',buttons:type==='mousePressed'?1:0,clickCount:1});
    }
    return states;
}
