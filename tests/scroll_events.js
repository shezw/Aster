/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
/* Real asynchronous witnesses; no DOM, timer or rendering API substitutions. */
const wait=ms=>new Promise(resolve=>setTimeout(resolve,ms));
async function caseAsync(name,callback){
    try {await callback();__wptResults.push({name,passed:true});}
    catch(error){__wptResults.push({name,passed:false,error:String(error),stack:error.stack});}
}
function scroller(){
    document.documentElement.style.cssText='margin:0;padding:0';document.body.style.cssText='margin:0;padding:0';
    document.body.innerHTML='<div id=s style="width:100px;height:80px;overflow:hidden"><div style="width:400px;height:600px"></div></div>';
    return document.getElementById('s');
}
globalThis.__asterAsync=(async()=>{
    await caseAsync('Coalesced trusted scroll follows the initiating microtask',async()=>{
        const s=scroller(),events=[];
        s.addEventListener('scroll',e=>events.push([e.type,e.isTrusted,e.bubbles,e.cancelable,e.target===s,s.scrollTop]));
        s.addEventListener('scrollend',e=>events.push([e.type,e.isTrusted,e.bubbles,e.cancelable,e.target===s,s.scrollTop]));
        s.scrollTop=20;s.scrollTop=40;Promise.resolve().then(()=>events.push('micro'));
        assert_equals(events.length,0);await wait(80);
        assert_equals(JSON.stringify(events),JSON.stringify(['micro',['scroll',true,false,false,true,40],['scrollend',true,false,false,true,40]]));
        events.length=0;s.scrollTop=40;await wait(60);assert_equals(events.length,0);
    });
    await caseAsync('Native listener cleanup runs microtasks between callbacks',async()=>{
        const s=scroller(),events=[];
        s.addEventListener('scroll',()=>{events.push('first');Promise.resolve().then(()=>events.push('micro'));});
        s.addEventListener('scroll',()=>events.push('second'));
        s.addEventListener('scrollend',()=>events.push('end'));s.scrollTop=20;await wait(80);
        assert_array_equals(events,['first','micro','second','end']);
    });
    await caseAsync('Script dispatch keeps microtasks after synchronous dispatch',async()=>{
        const s=scroller(),events=[];
        s.addEventListener('scroll',()=>{events.push('first');Promise.resolve().then(()=>events.push('micro'));});
        s.addEventListener('scroll',()=>events.push('second'));s.dispatchEvent(new Event('scroll'));events.push('returned');
        await Promise.resolve();assert_array_equals(events,['first','second','returned','micro']);
    });
    await caseAsync('Element scroll is captured but does not bubble',async()=>{
        const s=scroller(),events=[],capture=e=>{if(e.target===s)events.push('capture');},bubble=e=>{if(e.target===s)events.push('bubble');};
        document.addEventListener('scroll',capture,true);document.addEventListener('scroll',bubble);
        try{s.onscroll=()=>events.push('target');s.scrollTop=10;await wait(80);assert_array_equals(events,['capture','target']);}
        finally{document.removeEventListener('scroll',capture,true);document.removeEventListener('scroll',bubble);}
    });
    await caseAsync('Listener scrolling reaches a second notification without recursion',async()=>{
        const s=scroller(),positions=[];let depth=0,max=0;
        s.onscroll=()=>{max=Math.max(max,++depth);positions.push(s.scrollTop);if(s.scrollTop===10)s.scrollTop=40;--depth;};
        s.scrollTop=10;await wait(120);assert_array_equals(positions,[10,40]);assert_equals(max,1);
    });
    await caseAsync('Multiple targets preserve enqueue order and coalesce repeats',async()=>{
        const s=scroller(),q=s.cloneNode(true),events=[];q.id='q';document.body.append(q);
        for(const n of [s,q])for(const type of ['scroll','scrollend'])n.addEventListener(type,()=>events.push(n.id+':'+type));
        s.scrollTop=10;q.scrollTop=20;s.scrollTop=30;await wait(100);
        assert_array_equals(events,['s:scroll','s:scrollend','q:scroll','q:scrollend']);
    });
    await caseAsync('Reentrant movement queues a new batch after already completed events',async()=>{
        const s=scroller(),events=[];
        s.onscroll=()=>{events.push('scroll:'+s.scrollTop);if(s.scrollTop===10)s.scrollTop=40;};
        s.onscrollend=()=>events.push('end:'+s.scrollTop);s.scrollTop=10;await wait(120);
        assert_array_equals(events,['scroll:10','end:40','scroll:40','end:40']);
    });
    await caseAsync('Detached target retains already queued scroll and scrollend',async()=>{
        const s=scroller(),events=[];s.onscroll=e=>events.push(e.type);s.onscrollend=e=>events.push(e.type);
        s.scrollTop=10;s.remove();await wait(80);assert_array_equals(events,['scroll','scrollend']);assert_equals(s.scrollTop,0);
    });
    await caseAsync('Adopted target uses its current inert event path',async()=>{
        const s=scroller(),events=[],other=document.implementation.createHTMLDocument('inert');
        const main=e=>{if(e.target===s)events.push('main');},inert=e=>{if(e.target===s)events.push('inert');};
        addEventListener('scroll',main,true);other.addEventListener('scroll',inert,true);s.onscroll=()=>events.push('target');
        try{s.scrollTop=10;other.body.append(s);await wait(80);assert_array_equals(events,['inert','target']);}
        finally{removeEventListener('scroll',main,true);}
    });
    await caseAsync('Viewport scroll targets Document and bubbles to Window',async()=>{
        scroller();document.body.innerHTML='<div style="height:3000px"></div>';const events=[];
        const doc=e=>events.push(['document',e.target===document,e.bubbles,e.isTrusted]);
        const win=e=>events.push(['window',e.target===document,e.bubbles,e.isTrusted]);
        document.addEventListener('scroll',doc);addEventListener('scroll',win);
        try{scrollTo(0,50);await wait(80);assert_equals(JSON.stringify(events),JSON.stringify([['document',true,true,true],['window',true,true,true]]));}
        finally{document.removeEventListener('scroll',doc);removeEventListener('scroll',win);scrollTo(0,0);await wait(60);}
    });
    await caseAsync('Smooth scrolling eventually reaches target and ends once',async()=>{
        const s=scroller(),events=[];s.onscroll=()=>events.push(['scroll',s.scrollTop]);s.onscrollend=()=>events.push(['scrollend',s.scrollTop]);
        s.scrollTo({top:120,behavior:'smooth'});assert_equals(s.scrollTop,0);await wait(600);
        assert_equals(s.scrollTop,120);assert_true(events.some(e=>e[0]==='scroll'));assert_equals(events.filter(e=>e[0]==='scrollend').length,1);
        assert_array_equals(events[events.length-1],['scrollend',120]);
    });
    await caseAsync('Instant request cancels an active smooth destination',async()=>{
        const s=scroller();s.scrollTo({top:300,behavior:'smooth'});await wait(40);s.scrollTo({top:5,behavior:'instant'});
        assert_equals(s.scrollTop,5);await wait(600);assert_equals(s.scrollTop,5);
    });
})();
