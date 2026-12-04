/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
'use strict';
const $=id=>document.getElementById(id);let swapped=false,dimmed=false,scrolled=false,last='none';
function update(){
    $('status').textContent='Front: '+(swapped?'AMBER':'TEAL')+' | Opacity: '+(dimmed?'0.55':'1')+' | Last click: '+last;
    console.log('ASTER_STACK_STATE='+JSON.stringify({swapped,dimmed,scrolled,last,scroll:[$('scene').scrollLeft,$('scene').scrollTop],hit:document.elementFromPoint(330,270)?.closest('.card')?.id}));
}
$('order').addEventListener('click',()=>{swapped=!swapped;$('a').style.zIndex=swapped?'4':'1';update();});
$('alpha').addEventListener('click',()=>{dimmed=!dimmed;$('group').style.opacity=dimmed?'.55':'1';update();});
$('scroll').addEventListener('click',()=>{scrolled=!scrolled;$('scene').scrollLeft=scrolled?40:0;$('scene').scrollTop=scrolled?20:0;update();});
for(const id of ['a','b'])$(id).addEventListener('click',()=>{last=id;update();});
update();
const rects={};for(const id of ['order','alpha','scroll','scene','a','b']){const r=$(id).getBoundingClientRect();rects[id]=[r.x,r.y,r.width,r.height];}
console.log('ASTER_STACK_RECTS='+JSON.stringify(rects));
