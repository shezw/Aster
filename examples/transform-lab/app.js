/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
'use strict';
const $=id=>document.getElementById(id);let rotated=false,zoomed=false,scrolled=false,last='none';
function update(){
    $('a').style.transform='rotate('+(rotated?20:-8)+'deg) scale('+(zoomed?1.15:1)+')';
    $('status').textContent='Angle: '+(rotated?'20°':'−8°')+' | Scale: '+(zoomed?'1.15':'1')+' | Level: '+$('level').value+' | Last click: '+last;
    console.log('ASTER_TRANSFORM_STATE='+JSON.stringify({rotated,zoomed,scrolled,last,level:$('level').value,scroll:[$('scene').scrollLeft,$('scene').scrollTop],hit:document.elementFromPoint(190,290)?.closest('.card')?.id}));
}
$('rotate').addEventListener('click',()=>{rotated=!rotated;update();});
$('zoom').addEventListener('click',()=>{zoomed=!zoomed;update();});
$('scroll').addEventListener('click',()=>{scrolled=!scrolled;$('scene').scrollLeft=scrolled?40:0;$('scene').scrollTop=scrolled?20:0;update();});
$('level').addEventListener('input',update);
for(const id of ['a','b'])$(id).addEventListener('click',()=>{last=id;update();});
update();
