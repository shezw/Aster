/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
'use strict';
const byId=id=>document.getElementById(id);
const rows=[];
let revision=0,timer=0,selected=-1,saves=0;
const list=byId('sample-list');
function element(tag,cls,text) {
    const node=document.createElement(tag);node.className=cls;
    if(text!==undefined)node.textContent=text;return node;
}
for(let i=0;i<50;i++) {
    const row=element('div','sample-row');row.setAttribute('data-index',String(i));
    const title=element('div','sample-title');
    title.appendChild(element('span','sample-name','Room '+String(i+1).padStart(2,'0')));
    title.appendChild(element('span','sample-detail',i<25?'North wing · Floor 1':'South wing · Floor 2'));
    const value=element('span','sample-value',(21+i%7*.4).toFixed(1)),state=element('span','sample-state','OK');state.setAttribute('data-state','normal');
    row.appendChild(element('span','sample-index',String(i+1).padStart(2,'0')));row.appendChild(title);
    row.appendChild(value);row.appendChild(element('span','sample-unit','°C'));row.appendChild(state);
    row.addEventListener('click',()=>{if(selected>=0)rows[selected].row.classList.remove('selected');selected=i;row.classList.add('selected');byId('selected-room').textContent='Room '+String(i+1).padStart(2,'0')+' · '+value.textContent+' °C';});
    rows.push({row,value,state});list.appendChild(row);
}
function update() {
    revision++;
    for(let i=0;i<rows.length;i++) {
        const n=21+((revision+i*3)%45)/10,warm=n>=25;
        rows[i].value.textContent=n.toFixed(1);rows[i].state.textContent=warm?'WARM':'OK';rows[i].state.setAttribute('data-state',warm?'warm':'normal');
    }
    byId('temperature').textContent=(23.4+(revision%9)/10).toFixed(1);
    byId('humidity').textContent=String(48+revision%7);
    byId('light').textContent=String(620+revision%11*5);
    byId('power').textContent=(18.2+revision%5/10).toFixed(1);
    byId('revision').textContent='Sample '+String(revision).padStart(4,'0');
    byId('footer-status').textContent='50 sensors · Sample '+revision;
}
function running(enabled) {
    if(timer)clearInterval(timer);timer=enabled?setInterval(update,750):0;
    byId('run').textContent=enabled?'Pause':'Start';byId('run-label').textContent=enabled?'Live':'Paused';
    byId('pulse').className=enabled?'pulse running':'pulse';
}
byId('run').addEventListener('click',()=>running(!timer));
byId('step').addEventListener('click',update);
byId('theme').addEventListener('click',()=>{
    const dark=document.body.getAttribute('data-theme')!=='dark';document.body.setAttribute('data-theme',dark?'dark':'light');byId('theme').textContent=dark?'Light theme':'Dark theme';
});
byId('level').addEventListener('input',()=>{byId('level-value').textContent=byId('level').value+'%';});
byId('locale').addEventListener('change',()=>{
    const value=byId('locale').value;byId('welcome').textContent=value==='zh'?'欢迎回家 · Welcome home':value==='ar'?'مرحبًا بك · Welcome home':'Welcome home · 欢迎回家';
});
byId('save').addEventListener('click',()=>{saves++;byId('save-status').className='save-status applied';byId('save-status').textContent='Applied to '+byId('station-name').value+'.';});
byId('settings-form').addEventListener('reset',()=>setTimeout(()=>{byId('level-value').textContent=byId('level').value+'%';byId('save-status').className='save-status';byId('save-status').textContent='Settings reset.';},0));
function countNodes(node) {let total=1;for(let child=node.firstChild;child;child=child.nextSibling)total+=countNodes(child);return total;}
/* Deterministic inspection hook also used by the cross-engine test runner. */
globalThis.AsterDemo={update,running,snapshot:()=>({revision,selected,saves,rows:rows.length,nodes:countNodes(document),theme:document.body.getAttribute('data-theme'),name:byId('station-name').value,notes:byId('notes').value,alerts:byId('alerts').checked,quiet:byId('quiet').checked,mode:byId('boost').checked?'boost':'eco',level:byId('level').value,locale:byId('locale').value,first:rows[0].value.textContent,last:rows[49].value.textContent,images:Array.from(document.querySelectorAll('.metric img'),img=>[img.complete,img.naturalWidth,img.naturalHeight])})};
window.addEventListener('load',()=>console.log('ASTER_DASHBOARD_READY='+JSON.stringify(AsterDemo.snapshot())));
