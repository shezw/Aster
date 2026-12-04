/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
const nameField=document.getElementById('name'),notes=document.getElementById('notes'),status=document.getElementById('status');
function report(){console.log('ASTER_CONTROL_STATE='+JSON.stringify({name:nameField.value,notes:notes.value}));}
document.addEventListener('input',e=>{status.textContent=e.target.id+' · '+e.inputType+' · '+e.target.value.length+' UTF-16 units';report();});
document.getElementById('clear').onclick=()=>{notes.value='';notes.focus();status.textContent='Notes cleared';report();};
report();
