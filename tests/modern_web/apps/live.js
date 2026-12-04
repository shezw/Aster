/* Aster | Live readings and scroll selection | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
const list=document.getElementById('rows'),summary=document.getElementById('summary');
const socket=new WebSocket(service.replace('http:','ws:')+'/readings');
socket.onmessage=e=>{
  const batch=JSON.parse(e.data);
  for(const reading of batch){
    const row=document.createElement('button');row.className='row';row.textContent=reading;
    row.onclick=()=>{summary.className='ok';summary.textContent='Selected '+reading};
    list.appendChild(row);
  }
  summary.className='';summary.textContent=list.children.length+' readings';
};
