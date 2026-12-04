/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
'use strict';
const panel=window.asterPanel,attributes=panel.attributes,theme=panel.getAttributeNode('class');
let warm=false;
function update(){
    document.getElementById('attributeState').textContent='Attr: '+theme.value+' | attached: '+!!theme.ownerElement+' | attributes: '+attributes.length;
    console.log('ASTER_ATTRIBUTE_STATE='+JSON.stringify({value:theme.value,attached:!!theme.ownerElement,length:attributes.length}));
}
document.getElementById('themeButton').addEventListener('click',()=>{warm=!warm;theme.value=warm?'panel warm':'panel cool';update();});
document.getElementById('detachButton').addEventListener('click',()=>{if(theme.ownerElement)panel.removeAttributeNode(theme);else panel.setAttributeNode(theme);update();});
document.getElementById('adoptButton').addEventListener('click',()=>{
    const other=document.implementation.createHTMLDocument(),copy=panel.cloneNode(true),attr=copy.getAttributeNode('id');
    other.adoptNode(copy);
    if(attr.ownerElement!==copy||attr.ownerDocument!==other)throw Error('Adoption changed attribute identity');
    document.getElementById('adoptionState').textContent='Copy and its Attr now share the new ownerDocument; the original panel stays here.';
    console.log('ASTER_ATTRIBUTE_ADOPT=ok');
});
if(theme!==attributes.getNamedItem('class')||panel!==asterPanel)throw Error('DOM binding mismatch');
update();
const geometry={};
for(const id of ['themeButton','detachButton','adoptButton']){const r=document.getElementById(id).getBoundingClientRect();geometry[id]=[r.x,r.y,r.width,r.height];}
console.log('ASTER_ATTRIBUTE_GEOMETRY='+JSON.stringify(geometry));
