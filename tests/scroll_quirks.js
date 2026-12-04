/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
test(()=>assert_equals(document.compatMode,'BackCompat'),'Quirks fixture is active');
const root=document.documentElement,body=document.body;
for(const display of ['block','inline','none'])for(const parentOverflow of ['visible','clip','hidden','auto','scroll'])for(const childOverflow of ['visible','clip','hidden','auto','scroll'])test(()=>{
    root.style.cssText=`display:block;overflow:${parentOverflow}`;
    body.style.cssText=`display:${display};overflow:${childOverflow}`;
    const potential=display!=='none' && parentOverflow!=='visible' && childOverflow!=='visible' && childOverflow!=='clip';
    assert_equals(document.scrollingElement,potential?null:body);
},`Quirks scrollingElement: body ${display}, root ${parentOverflow}, body ${childOverflow}`);
test(()=>{
    root.style.cssText='display:none;overflow:hidden';body.style.cssText='overflow:hidden';assert_equals(document.scrollingElement,body);
    root.style.cssText='';body.style.cssText='';body.remove();assert_equals(document.scrollingElement,null);
    const foreign=document.createElementNS('urn:test','body');root.append(foreign);assert_equals(document.scrollingElement,null);foreign.remove();
    const frame=document.createElement('frameset');root.append(frame);assert_equals(document.scrollingElement,null);frame.remove();root.append(body);
},'Hidden root, missing body, foreign body and frameset');
