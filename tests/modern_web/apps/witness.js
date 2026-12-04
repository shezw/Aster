/* Aster | Read-only reference observations | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
Object.defineProperty(window,'__wptResults',{get(){
  const el=s=>document.querySelector(s), rows=el('#rows');
  return {summary:el('#summary')?.textContent,heading:el('h1')?.textContent,
    detail:el('dialog[open] #detail')?.textContent, input:el('input')?.value,
    scroll:rows?.scrollTop, count:rows?.children.length, path:location.pathname,hash:location.hash};
}});
window.__inputReady=window.__wptFinished=true;
