/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
const ids=['brightness','temperature','gain','level'];
function state(){const data={};for(const id of ids){const n=document.getElementById(id);data[id]=n.valueAsNumber;document.getElementById(id+'-value').textContent=n.value;}document.getElementById('fill').style.width=data.brightness+'%';console.log('ASTER_RANGE_STATE='+JSON.stringify(data));}
document.getElementById('panel').addEventListener('input',e=>{document.getElementById('status').textContent='Adjusting '+e.target.id;state();});
document.getElementById('panel').addEventListener('change',e=>{document.getElementById('status').textContent='Saved '+e.target.id;console.log('ASTER_RANGE_COMMIT='+e.target.id);});
document.getElementById('panel').addEventListener('reset',()=>queueMicrotask(state));
state();const geometry={};for(const id of [...ids,'reset']){const r=document.getElementById(id).getBoundingClientRect();geometry[id]=[r.x,r.y,r.width,r.height];}console.log('ASTER_RANGE_GEOMETRY='+JSON.stringify(geometry));
