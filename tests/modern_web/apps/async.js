/* Aster | Cancel an outstanding request when the selection changes | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
const summary=document.getElementById('summary');
let current;
async function choose(city){
  if(current)current.abort();
  const controller=new AbortController();current=controller;
  summary.className='warm';summary.textContent='Loading '+city;
  try {
    const response=await fetch(service+'/weather/'+city,{signal:controller.signal});
    const data=await response.json();
    summary.className='ok';summary.textContent=data.city+' '+data.temperature+' C';
  } catch(error){
    if(error.name==='AbortError')console.log('ABORT '+city);
    else throw error;
  }
}
document.querySelector('#slow').onclick=()=>choose('Oslo');
document.querySelector('#fast').onclick=()=>choose('Bern');
