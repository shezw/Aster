/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
'use strict';
const $=id=>document.getElementById(id),card=$('card');
let moved=false,dark=false,faded=false,clicks=0,eventCount=0,sequence=false;
function state(){
    $('status').textContent='Position: '+(moved?'right':'left')+' | Theme: '+(dark?'teal':'amber')+' | Card clicks: '+clicks;
    console.log('ASTER_MOTION_STATE='+JSON.stringify({moved,dark,faded,clicks}));
}
function move(){moved=!moved;card.style.transform=moved?'translateX(360px) rotate(9deg)':'none';state();}
function theme(){
    dark=!dark;card.style.color=dark?'#e7f6f5':'#4b310b';card.style.backgroundColor=dark?'#376e7b':'#f2c573';
    card.style.borderColor=dark?'#17434c':'#bc7a29';$('swatch').style.color=dark?'#376e7b':'#bc7a29';state();
}
function fade(){faded=!faded;card.style.opacity=faded?'.25':'1';state();}
$('move').addEventListener('click',move);$('theme').addEventListener('click',theme);$('fade').addEventListener('click',fade);
card.addEventListener('click',()=>{++clicks;move();});
for(const type of ['transitionrun','transitionstart','transitionend','transitioncancel'])card.addEventListener(type,e=>{
    ++eventCount;$('events').textContent='Events: '+eventCount+' | '+e.type+' | '+e.propertyName+' | '+e.elapsedTime.toFixed(2)+'s';
    console.log('ASTER_MOTION_EVENT='+e.type+':'+e.propertyName+':'+e.elapsedTime.toFixed(2));
});
$('auto').addEventListener('click',()=>{
    if(sequence)return;sequence=true;move();
    setTimeout(theme,200);setTimeout(move,450);setTimeout(fade,650);
    setTimeout(()=>{move();fade();},1100);setTimeout(()=>{sequence=false;},2600);
});
state();
