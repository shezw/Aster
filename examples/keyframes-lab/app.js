/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
var card=document.getElementById('card'),signal=document.getElementById('signal');
var pauseButton=document.getElementById('pause'),speedButton=document.getElementById('speed');
var paused=false,fast=false,automatic=false,eventCount=0,lastEvent='';
var restartFrame=0,restartCount=0,lastRestartTime=0;
function report(){
    pauseButton.textContent=paused?'Resume all':'Pause all';
    speedButton.textContent=fast?'Speed ×1':'Speed ×2';
    document.getElementById('status').textContent=(paused?'Paused':'Running')+' · '+(fast?'double speed':'normal speed');
}
function setPaused(value){paused=value;for(var node of [card,signal])node.style.animationPlayState=value?'paused':'running';report();}
function setFast(value){fast=value;card.style.animationDuration=value?'2s':'4s';report();}
function restart(){
    card.style.animationName='none';signal.style.animationName='none';
    cancelAnimationFrame(restartFrame);
    restartFrame=requestAnimationFrame(time=>{
        restartFrame=0;++restartCount;lastRestartTime=time;
        card.style.animationName='travel';signal.style.animationName='pulse';
    });
    setPaused(false);
}
pauseButton.addEventListener('click',()=>setPaused(!paused));
speedButton.addEventListener('click',()=>setFast(!fast));
document.getElementById('restart').addEventListener('click',restart);
document.getElementById('auto').addEventListener('click',()=>{
    if(automatic)return;automatic=true;restart();setFast(false);
    setTimeout(()=>setPaused(true),300);
    setTimeout(()=>setPaused(false),700);
    setTimeout(()=>setFast(true),1000);
    setTimeout(()=>setPaused(true),1600);
    setTimeout(()=>{automatic=false;report();},1800);
});
for(var type of ['animationstart','animationiteration','animationend','animationcancel'])
    card.addEventListener(type,event=>{
        ++eventCount;lastEvent=event.type;
        document.getElementById('events').textContent='Animation events: '+eventCount+' · '+event.animationName+' / '+event.type;
    });
