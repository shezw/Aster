/* Aster | Resize observer rendering and lifecycle | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
promise_test(async t=>{
    await new Promise(resolve=>setTimeout(resolve,0));
    const svg=document.createElementNS('http://www.w3.org/2000/svg','svg');
    const r=document.createElementNS(svg.namespaceURI,'rect');
    r.setAttribute('x','4');r.setAttribute('y','9');r.setAttribute('width','70');r.setAttribute('height','24');
    svg.appendChild(r);document.body.appendChild(svg);t.add_cleanup(()=>svg.remove());
    const e=await one(t,r,'border-box');
    assert_array_equals([e.contentRect.x,e.contentRect.y,e.contentRect.width,e.contentRect.height],[0,0,70,24]);
},'SVG graphics without a CSS box report their object bounding box');
