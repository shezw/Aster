/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
globalThis.textShadowState={blur:3,transparent:false};
const target=document.getElementById('target'),blur=document.getElementById('blur');
function update(){
  target.style.textShadow=`8px 5px ${textShadowState.blur}px #bd5577`;
  target.style.color=textShadowState.transparent?'transparent':'#203040';
  document.getElementById('status').textContent=(textShadowState.transparent?'Shadow only':'Text + shadow')+' / '+textShadowState.blur+'px';
}
blur.addEventListener('input',()=>{textShadowState.blur=Number(blur.value);update()});
document.getElementById('mode').addEventListener('click',()=>{textShadowState.transparent=!textShadowState.transparent;update()});
update();
