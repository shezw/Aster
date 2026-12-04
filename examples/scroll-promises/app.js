/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
const left=document.getElementById('left'),right=document.getElementById('right');
for(let index=1;index<=30;++index){
    const a=document.createElement('div');a.className='row';a.textContent=`Local item ${index} · 本地数据`;
    const b=document.createElement('div');b.className='row';b.textContent=`العنصر ${index}`;
    left.append(a);right.append(b);
}
async function run(){
    document.getElementById('status').textContent='Waiting for both lists';
    const previous=left.scrollTo({top:600,behavior:'smooth'});
    const replacement=left.scrollTo({top:132,behavior:'smooth'});
    const parallel=right.scrollBy({top:220,behavior:'smooth'});
    const results=await Promise.all([previous,replacement,parallel]);
    if(!results[0].interrupted || results[1].interrupted || results[2].interrupted ||
       left.scrollTop!==132 || right.scrollTop!==220)throw Error('Unexpected scroll completion');
    document.getElementById('status').textContent='Cancellation confirmed · final offsets 132 / 220 px';
    console.log('ASTER_SCROLL_PROMISES_DONE '+JSON.stringify({results,positions:[left.scrollTop,right.scrollTop]}));
}
run().catch(error=>console.error(String(error)));
