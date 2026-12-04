/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
test(()=>{
  for(const value of ['none','0 0','red 1em -2px 3px','1px 2px blue,red 0 0 calc(1px - 3px)'])
    assert_true(CSS.supports('text-shadow',value),value);
  for(const value of ['1px','red','inset 0 0','0 0 inset','0 0 0 0','0 0 -1px','1px red 2px','1% 0','0 0,','none,0 0'])
    assert_false(CSS.supports('text-shadow',value),value);
},'text shadow accepts offsets/color/blur and rejects inset, spread, negative literal blur');
test(()=>{
  const e=document.createElement('div');e.style.textShadow='1px 2px 3px red';
  assert_equals(e.style.textShadow,'red 1px 2px 3px');
  e.style.textShadow='0 0 inset';assert_equals(e.style.textShadow,'red 1px 2px 3px');
  assert_equals(e.style.removeProperty('text-shadow'),'red 1px 2px 3px');
  assert_equals(e.style.textShadow,'');
},'text shadow specified CSSOM and invalid assignment preserve previous value');
test(()=>{
  const p=document.createElement('div'),c=document.createElement('span');p.appendChild(c);document.body.appendChild(p);
  p.style.cssText='color:blue;font-size:20px;--s:1em -2px 3px;text-shadow:var(--s),red 0 0 calc(1px - 3px)';
  c.style.cssText='color:red;font-size:10px';
  assert_equals(getComputedStyle(p).textShadow,'rgb(0, 0, 255) 20px -2px 3px, rgb(255, 0, 0) 0px 0px 0px');
  assert_equals(getComputedStyle(c).textShadow,'rgb(255, 0, 0) 20px -2px 3px, rgb(255, 0, 0) 0px 0px 0px');
  c.style.textShadow='unset';assert_equals(getComputedStyle(c).textShadow,getComputedStyle(c).getPropertyValue('text-shadow'));
  c.style.textShadow='initial';assert_equals(getComputedStyle(c).textShadow,'none');
  c.style.textShadow='var(--missing)';assert_equals(getComputedStyle(c).textShadow,'rgb(255, 0, 0) 20px -2px 3px, rgb(255, 0, 0) 0px 0px 0px');
  p.remove();
},'text shadow inherits computed lengths and symbolic currentColor, including invalid variables');
test(()=>{
  const e=document.createElement('div');document.body.appendChild(e);
  e.style.cssText='text-shadow:1px 2px red !important';assert_equals(e.style.getPropertyPriority('text-shadow'),'important');
  e.style.setProperty('all','initial','important');assert_equals(getComputedStyle(e).textShadow,'none');e.remove();
},'all resets text shadow with ordinary importance');
