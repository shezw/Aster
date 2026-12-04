/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
test(()=>{
  assert_true(CSS.supports('box-shadow','inset red 1em -2px 3px -4px,0 0 blue'));
  for(const value of ['1px','1px 2px -1px','1px red 2px','1% 2px','none,0 0','0 0,'])
    assert_false(CSS.supports('box-shadow',value),value);
},'supported shadow grammar rejects invalid lists and lengths');
test(()=>{
  const e=document.createElement('div');e.style.boxShadow='inset red 1px 2px 3px -4px';
  assert_equals(e.style.boxShadow,'red 1px 2px 3px -4px inset');
  assert_equals(e.style.getPropertyValue('box-shadow'),e.style.boxShadow);
  e.style.boxShadow='1px red 2px';assert_equals(e.style.boxShadow,'red 1px 2px 3px -4px inset');
  e.style.boxShadow='0 0 blue';assert_equals(e.style.boxShadow,'blue 0px 0px');
  assert_equals(e.style.removeProperty('box-shadow'),'blue 0px 0px');assert_equals(e.style.boxShadow,'');
},'specified CSSOM canonical order, zero units, invalid assignment and removal');
test(()=>{
  const parent=document.createElement('div'),child=document.createElement('div');document.body.appendChild(parent);parent.appendChild(child);
  parent.style.cssText='font-size:20px;color:blue;--s:inset 1em -2px 3px -4px;box-shadow:var(--s),rgba(255,0,0,.5) 0 0 calc(2px - 4px)';
  child.style.cssText='font-size:10px;color:red;box-shadow:inherit';
  assert_equals(getComputedStyle(parent).boxShadow,'rgb(0, 0, 255) 20px -2px 3px -4px inset, rgba(255, 0, 0, 0.5) 0px 0px 0px 0px');
  assert_equals(getComputedStyle(child).boxShadow,'rgb(255, 0, 0) 20px -2px 3px -4px inset, rgba(255, 0, 0, 0.5) 0px 0px 0px 0px');
  child.style.boxShadow='unset';assert_equals(getComputedStyle(child).boxShadow,'none');
  parent.remove();
},'computed units, variables, negative calc clamp, inherited currentColor and noninheritance');
test(()=>{
  const e=document.createElement('div');document.body.appendChild(e);
  e.style.cssText='--s:1px 2px;box-shadow:var(--s)';assert_equals(getComputedStyle(e).boxShadow,'rgb(0, 0, 0) 1px 2px 0px 0px');
  e.style.setProperty('--s','1px');assert_equals(getComputedStyle(e).boxShadow,'none');
  e.style.setProperty('box-shadow','2px 3px red','important');assert_equals(e.style.getPropertyPriority('box-shadow'),'important');
  e.style.all='initial';assert_equals(getComputedStyle(e).boxShadow,'none');
  e.style.setProperty('box-shadow','2px 3px red','important');
  e.style.setProperty('all','initial','important');assert_equals(getComputedStyle(e).boxShadow,'none');e.remove();
},'invalid-at-computed-value fallback and all CSSOM replacement');
