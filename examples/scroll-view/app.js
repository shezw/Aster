/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
const left=document.getElementById('left'),right=document.getElementById('right');
for(let index=1;index<=30;++index) {
    const a=document.createElement('div');a.className='row';a.textContent=`Local item ${index} · 本地数据`;
    const b=document.createElement('div');b.className='row';b.textContent=`العنصر ${index}`;
    left.appendChild(a);right.appendChild(b);
}
left.scrollTop=132;right.scrollTop=220;
function showOffsets() {
    const leftOffset = left.scrollTop;
    const rightOffset = right.scrollTop;
    document.getElementById('status').textContent =
        `Scroll offsets: ${leftOffset} / ${rightOffset} px · content: ${left.scrollHeight} px`;
}
left.addEventListener('scroll', showOffsets);
right.addEventListener('scroll', showOffsets);
showOffsets();
console.log(JSON.stringify({left:left.scrollTop, right:right.scrollTop, height:left.scrollHeight}));
