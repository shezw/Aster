/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
'use strict';
const scene=document.getElementById('scene'),card=document.getElementById('card'),badge=document.getElementById('badge');
let moved=false,scrolled=false;
function update(){
    const r=card.getBoundingClientRect(),b=badge.getBoundingClientRect();
    document.getElementById('status').textContent='Card: '+r.x.toFixed(0)+', '+r.y.toFixed(0)+' | Scroll: '+scene.scrollLeft+', '+scene.scrollTop+' | Fixed badge: '+b.x.toFixed(0)+', '+b.y.toFixed(0);
    console.log('ASTER_POSITION_STATE='+JSON.stringify({moved,scrolled,card:[r.x,r.y,r.width,r.height],badge:[b.x,b.y,b.width,b.height],scroll:[scene.scrollLeft,scene.scrollTop]}));
}
document.getElementById('move').addEventListener('click',()=>{moved=!moved;card.style.left=(moved?200:85)+'px';card.style.top=(moved?90:56)+'px';update();});
document.getElementById('scroll').addEventListener('click',()=>{scrolled=!scrolled;scene.scrollLeft=scrolled?100:0;scene.scrollTop=scrolled?50:0;update();});
document.getElementById('reset').addEventListener('click',()=>{moved=scrolled=false;card.style.left='85px';card.style.top='56px';scene.scrollLeft=scene.scrollTop=0;update();});
update();
const geometry={};for(const id of ['move','scroll','reset']){const r=document.getElementById(id).getBoundingClientRect();geometry[id]=[r.x,r.y,r.width,r.height];}
console.log('ASTER_POSITION_BUTTONS='+JSON.stringify(geometry));
