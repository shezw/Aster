/* Aster | A S T E R | 2026-11-16
@link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
const byId=id=>document.getElementById(id);
const form=byId('settings'),alerts=byId('alerts'),offline=byId('offline'),full=byId('full'),name=byId('name');
function show(){const state={alerts:alerts.checked,offline:offline.checked,power:full.checked?'full':'low',name:name.value};byId('status').textContent=(state.alerts?'Alerts on':'Alerts off')+' / '+state.power+' / '+state.name;console.log('ASTER_FORM_STATE='+JSON.stringify(state));}
form.addEventListener('change',show);form.addEventListener('input',show);form.addEventListener('reset',()=>setTimeout(show,0));
window.addEventListener('load',()=>{show();const geometry={};for(const id of ['alerts-label','offline-label','low-label','full-label','name','reset']){const r=byId(id).getBoundingClientRect();geometry[id]=[r.x,r.y,r.width,r.height];}console.log('ASTER_FORM_GEOMETRY='+JSON.stringify(geometry));});
