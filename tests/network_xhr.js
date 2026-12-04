/* Aster | XMLHttpRequest against the controlled HTTP fixture | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
const request=(path,type='',body=null)=>new Promise((resolve,reject)=>{
    const x=new XMLHttpRequest();
    x.open(body===null?'GET':'POST',BASE+path);
    x.responseType=type;x.onload=()=>resolve(x);x.onerror=()=>reject(Error(path));x.send(body);
});
let x=await request('/redirect','json');
eq(x.status,200);eq(x.responseURL,BASE+'/get');eq(x.response.value,42);eq(x.response,x.response);
eq(x.getResponseHeader('set-cookie'),null);eq(x.getResponseHeader('X-test'),'one, two');
eq(x.getAllResponseHeaders().includes('x-test: one, two\r\n'),true);
x=await request('/missing');eq(x.status,404);eq(x.responseText,'missing');
x=await request('/compressed');eq(x.responseText,'compressed');
x=await request('/post','arraybuffer',new Uint8Array([0,255,42]));eq(new Uint8Array(x.response).join(','),'0,255,42');
x=await request('/post','blob','测试');eq(await x.response.text(),'测试');
x=await request('/post','json','bad json');eq(x.response,null);
const parts=[],states=[];
await new Promise((resolve,reject)=>{
    const r=new XMLHttpRequest();r.onreadystatechange=()=>states.push(r.readyState);
    r.onprogress=e=>{
        try{
            eq(e.isTrusted,true);eq(e.lengthComputable,true);eq(e.total,6);
            parts.push([e.loaded,r.responseText].join(':'));
            if(e.loaded===3)fetch(BASE+'/release-parts').catch(reject);
        }catch(error){reject(error);}
    };
    r.onloadend=resolve;r.open('GET',BASE+'/parts');r.send();
});
eq(states.join(','),'1,2,3,4');eq(parts[0],'3:abc');eq(parts.at(-1),'6:abcdef');
const uploads=[];
await new Promise((resolve,reject)=>{
    const r=new XMLHttpRequest();
    for(const name of ['loadstart','progress','load','loadend'])
        r.upload.addEventListener(name,e=>uploads.push([name,e.loaded,e.total].join(':')));
    r.onload=resolve;r.onerror=()=>reject(Error('upload'));r.open('POST',BASE+'/post');r.send('hello');
});
eq(uploads.join(','),'loadstart:0:5,progress:5:5,load:5:5,loadend:5:5');
for(const expected of ['abort','timeout','error']){
    const events=[],r=new XMLHttpRequest();
    r.open('GET',BASE+(expected==='error'?'/short':'/slow'));
    if(expected==='abort')r.onreadystatechange=()=>{if(r.readyState===2)r.abort();};
    if(expected==='timeout')r.timeout=15;
    await new Promise(resolve=>{
        for(const name of ['load','error','timeout','abort','loadend'])
            r.addEventListener(name,()=>{events.push(name);if(name==='loadend')resolve();});
        r.send();
    });
    eq(events.join(','),expected+',loadend');eq(r.status,0);eq(r.responseText,'');
    eq(r.readyState,expected==='abort'?0:4);
}
const reuse=new XMLHttpRequest();
await new Promise((resolve,reject)=>{
    reuse.open('GET',BASE+'/slow');
    reuse.onreadystatechange=()=>{
        if(reuse.readyState===2 && reuse.responseURL.endsWith('/slow')){
            reuse.open('GET',BASE+'/get');reuse.send();
        }
    };
    reuse.onload=resolve;reuse.onerror=()=>reject(Error('reopen'));reuse.send();
});
eq(JSON.parse(reuse.responseText).value,42);
