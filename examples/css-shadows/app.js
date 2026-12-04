/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
const shadowState={blur:10,inset:false,updates:0};
const shadowTarget=document.getElementById('target');
function updateShadow(){
    shadowTarget.style.boxShadow=`10px 6px ${shadowState.blur}px 3px rgba(10,40,90,.7)${shadowState.inset?' inset':''}`;
    document.getElementById('status').textContent=`${shadowState.inset?'Inset':'Outer'} / ${shadowState.blur}px`;
    ++shadowState.updates;
}
document.getElementById('blur').addEventListener('input',event=>{
    shadowState.blur=Number(event.target.value);updateShadow();
});
document.getElementById('mode').addEventListener('click',()=>{
    shadowState.inset=!shadowState.inset;updateShadow();
});
updateShadow();
