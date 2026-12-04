/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
const left=document.getElementById('left'),right=document.getElementById('right');
for(let index=1;index<=30;++index) {
    const a=document.createElement('div');a.className='row';a.textContent=`Local item ${index} · 本地数据`;
    const b=document.createElement('div');b.className='row';b.textContent=`العنصر ${index}`;
    left.appendChild(a);right.appendChild(b);
}
let remaining=2;
function ended(){
    if(--remaining)return;
    left.removeEventListener('scrollend',ended);right.removeEventListener('scrollend',ended);
    left.scrollTo({top:132,behavior:'instant'});right.scrollTo({top:220,behavior:'instant'});
    document.getElementById('status').textContent='Motion complete · final offsets 132 / 220 px';
    console.log('ASTER_SCROLL_MOTION_DONE');
}
left.addEventListener('scrollend',ended);right.addEventListener('scrollend',ended);
document.getElementById('status').textContent='Smooth scrolling in progress';
left.scrollTo({top:300,behavior:'smooth'});right.scrollBy({top:400,behavior:'smooth'});
