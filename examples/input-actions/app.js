/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
let actions=0,dark=false;
function report(){console.log('ASTER_INPUT_STATE='+JSON.stringify({actions,dark}));}
document.getElementById('increment').onclick=()=>{document.getElementById('count').textContent=++actions+' actions';report();};
document.getElementById('theme').onclick=()=>{dark=!dark;document.documentElement.setAttribute('data-theme',dark?'dark':'light');document.getElementById('mode').textContent=dark?'Dark theme':'Light theme';report();};
for(const tile of document.querySelectorAll('.tile')){
    let pointer=null,start=0,offset=0;
    tile.onpointerdown=e=>{e.preventDefault();pointer=e.pointerId;start=e.clientX-offset;tile.setPointerCapture(pointer);};
    tile.onpointermove=e=>{if(e.pointerId===pointer){offset=Math.max(0,Math.min(270,e.clientX-start));tile.style.marginLeft=offset+'px';document.getElementById('pointer').textContent=tile.id+' / '+e.pointerType+' / '+Math.round(offset)+' px';}};
    tile.onlostpointercapture=()=>{pointer=null;};
}
const list=document.getElementById('list');
for(let i=1;i<=50;i++){const row=document.createElement('div');row.className='row';row.textContent='Local data row '+String(i).padStart(2,'0');list.append(row);}
report();
