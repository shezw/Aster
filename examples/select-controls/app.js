/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
const ids=['language','profile','sensors','port'];
function state(){const data={};for(const id of ids){const n=document.getElementById(id);data[id]=n.multiple?Array.from(n.selectedOptions,o=>o.value):n.value;}document.getElementById('summary').textContent=data.language+' · '+data.profile+' · '+data.sensors.join(', ')+' · '+data.port;console.log('ASTER_SELECT_STATE='+JSON.stringify(data));}
const panel=document.getElementById('panel');panel.addEventListener('input',state);panel.addEventListener('change',e=>{document.getElementById('status').textContent='Saved '+e.target.id;console.log('ASTER_SELECT_COMMIT='+e.target.id);});panel.addEventListener('reset',()=>queueMicrotask(state));state();
const geometry={};for(const id of ids){const r=document.getElementById(id).getBoundingClientRect();geometry[id]=[r.x,r.y,r.width,r.height];}console.log('ASTER_SELECT_GEOMETRY='+JSON.stringify(geometry));
